/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Pages and kernel mappings for Linux code.
 *
 * alloc_pages: 2^order contiguous, naturally aligned pages from UVM --
 * uvm_pagealloc for single pages (it can zero and use the reserve),
 * uvm_pglistalloc for the rest and for below-4GB requests.  Waiting
 * follows Linux's rules: a caller that may sleep waits for single pages
 * and small orders (up to PAGE_ALLOC_COSTLY_ORDER); larger orders are
 * opportunistic (TTM tries a large order first and falls back), and
 * waiting for them would make UVM evict pages until a contiguous run
 * appears.  __GFP_RETRY_MAYFAIL waits only while the page daemon can
 * still free memory.
 *
 * vmap, vmap_pfn, ioremap*, memremap: kernel virtual space mapped with
 * pmap_kenter_pa, recorded by address so that vunmap/iounmap/memunmap
 * know the size.  Every mapping of a page uses that page's cache mode
 * (pmap cache attributes) when it has one, so no mapping of RAM is
 * cached differently from the direct map.  Device memory is never in
 * the direct map (it holds RAM only), so it can be mapped in any mode.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kmem.h>
#include <sys/lockdebug.h>
#include <sys/mutex.h>
#include <sys/rbtree.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pdaemon.h>

#include <dev/mm.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/gfp.h>
#include <linux/highmem.h>
#include <linux/io.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/string.h>
#include <linux/vmalloc.h>

#include <asm/pgtable.h>

/* Pages */

static struct vm_page *
linux_alloc_one(gfp_t gfp, bool canwait)
{
	int flags = 0;
	struct vm_page *pg;
	uint64_t ticket;

	if (gfp & __GFP_ZERO)
		flags |= UVM_PGA_ZERO;
	if (gfp & __GFP_HIGH)
		flags |= UVM_PGA_USERESERVE;
	for (;;) {
		ticket = uvm_wait_prepare();
		pg = uvm_pagealloc(NULL, 0, NULL, flags);
		if (pg != NULL || !canwait)
			return pg;
		if ((gfp & __GFP_RETRY_MAYFAIL) && !uvm_reclaimable())
			return NULL;
		uvm_wait("lnxpage", ticket);
	}
}

static struct vm_page *
linux_alloc_run(gfp_t gfp, unsigned int order, bool canwait)
{
	const psize_t size = ptoa((psize_t)1 << order);
	const paddr_t high = (gfp & __GFP_DMA32) ?
	    LINUX_DMA32_LIMIT : ~(paddr_t)0;
	struct pglist pl;
	struct vm_page *pg;
	paddr_t pa;
	size_t i;
	int waitok;

	/*
	 * uvm_pglistalloc waits forever when asked to; bound
	 * __GFP_RETRY_MAYFAIL by trying without waiting while reclaim can
	 * still make progress.
	 */
	waitok = canwait && order <= PAGE_ALLOC_COSTLY_ORDER &&
	    !(gfp & __GFP_RETRY_MAYFAIL);
	TAILQ_INIT(&pl);
	for (;;) {
		uint64_t ticket = uvm_wait_prepare();

		if (uvm_pglistalloc(size, 0, high, size, 0, &pl, 1, waitok) == 0)
			break;
		if (!canwait || order > PAGE_ALLOC_COSTLY_ORDER ||
		    !uvm_reclaimable())
			return NULL;
		uvm_wait("lnxpages", ticket);
	}
	pg = TAILQ_FIRST(&pl);
	pa = VM_PAGE_TO_PHYS(pg);
	for (i = 0; i < ((size_t)1 << order); i++) {
		/* One physical segment: the vm_pages are an array.  */
		KASSERT(PHYS_TO_VM_PAGE(pa + ptoa(i)) == &pg[i]);
		if (gfp & __GFP_ZERO)
			clear_highpage(container_of(&pg[i], struct page,
				p_vmp));
	}
	return pg;
}

/* The one NUMA node (<linux/numa.h>, <linux/mmzone.h>).  */
pg_data_t linux_node_data;

struct page *
alloc_pages(gfp_t gfp, unsigned int order)
{
	const bool canwait = (gfp & __GFP_WAIT) != 0 &&
	    !(gfp & __GFP_NORETRY);
	struct vm_page *pg;
	size_t i;

	if (order > MAX_PAGE_ORDER)
		return NULL;
	if (canwait)
		ASSERT_SLEEPABLE();
	if (order == 0 && !(gfp & __GFP_DMA32))
		pg = linux_alloc_one(gfp, canwait);
	else
		pg = linux_alloc_run(gfp, order, canwait);
	if (pg == NULL)
		return NULL;
	for (i = 0; i < ((size_t)1 << order); i++) {
		struct page *page = container_of(&pg[i], struct page, p_vmp);

		INIT_LIST_HEAD(&page->lru);
		page->private = 0;
		page->mapping = NULL;
	}
	return container_of(pg, struct page, p_vmp);
}

void
__free_pages(struct page *page, unsigned int order)
{
	struct vm_page *pg = &page->p_vmp;
	struct pglist pl;
	size_t i;

	if (page == NULL)
		return;
	/* Give UVM back its fields (see <linux/mm_types.h>).  */
	for (i = 0; i < ((size_t)1 << order); i++) {
		page[i].private = 0;
		page[i].mapping = NULL;
	}
	if (order == 0) {
		uvm_pagefree(pg);
		return;
	}
	TAILQ_INIT(&pl);
	for (i = 0; i < ((size_t)1 << order); i++)
		TAILQ_INSERT_TAIL(&pl, &pg[i], pageq.queue);
	uvm_pglistfree(&pl);
}

unsigned long
__get_free_pages(gfp_t gfp, unsigned int order)
{
	struct page *page;
	void *va;

	page = alloc_pages(gfp, order);
	if (page == NULL)
		return 0;
	va = page_address(page);
	if (va == NULL) {		/* no direct map */
		__free_pages(page, order);
		return 0;
	}
	return (unsigned long)va;
}

void
free_pages(unsigned long addr, unsigned int order)
{

	if (addr == 0)
		return;
	__free_pages(virt_to_page((const void *)addr), order);
}

/* Kernel mappings, recorded by address */

struct linux_kva {
	rb_node_t	lk_node;
	vaddr_t		lk_va;		/* page-aligned start */
	vsize_t		lk_size;
	bool		lk_vmalloc;	/* vmalloc memory, not a mapping */
	struct page	**lk_pages;	/* vfree puts these (VM_MAP_PUT_PAGES) */
};

static kmutex_t linux_kva_lock;
static rb_tree_t linux_kva_tree;

static int
linux_kva_compare_nodes(void *ctx __unused, const void *a, const void *b)
{
	const struct linux_kva *ka = a, *kb = b;

	if (ka->lk_va < kb->lk_va)
		return -1;
	if (ka->lk_va > kb->lk_va)
		return +1;
	return 0;
}

static int
linux_kva_compare_key(void *ctx __unused, const void *n, const void *k)
{
	const struct linux_kva *kn = n;
	const vaddr_t va = *(const vaddr_t *)k;

	if (kn->lk_va < va)
		return -1;
	if (kn->lk_va > va)
		return +1;
	return 0;
}

static const rb_tree_ops_t linux_kva_ops = {
	.rbto_compare_nodes = linux_kva_compare_nodes,
	.rbto_compare_key = linux_kva_compare_key,
	.rbto_node_offset = offsetof(struct linux_kva, lk_node),
};

void
linux_page_init(void)
{

	mutex_init(&linux_kva_lock, MUTEX_DEFAULT, IPL_NONE);
	rb_tree_init(&linux_kva_tree, &linux_kva_ops);
}

void
linux_page_fini(void)
{

	KASSERTMSG(RB_TREE_MIN(&linux_kva_tree) == NULL,
	    "vmap/ioremap mappings left at unload");
	mutex_destroy(&linux_kva_lock);
}

static struct linux_kva *
linux_kva_alloc(vsize_t size)
{
	struct linux_kva *lk;

	lk = kmem_alloc(sizeof(*lk), KM_SLEEP);
	lk->lk_size = size;
	lk->lk_vmalloc = false;
	lk->lk_pages = NULL;
	lk->lk_va = uvm_km_alloc(kernel_map, size, 0,
	    UVM_KMF_VAONLY | UVM_KMF_WAITVA);
	if (lk->lk_va == 0) {
		kmem_free(lk, sizeof(*lk));
		return NULL;
	}
	return lk;
}

static void *
linux_kva_commit(struct linux_kva *lk)
{
	struct linux_kva *other __diagused;

	pmap_update(pmap_kernel());
	mutex_enter(&linux_kva_lock);
	other = rb_tree_insert_node(&linux_kva_tree, lk);
	KASSERT(other == lk);
	mutex_exit(&linux_kva_lock);
	return (void *)lk->lk_va;
}

/* Undo a mapping; false if addr is not one of ours.  */
static bool
linux_kva_unmap(const volatile void *addr)
{
	vaddr_t va = trunc_page((vaddr_t)addr);
	struct linux_kva *lk;

	mutex_enter(&linux_kva_lock);
	lk = rb_tree_find_node(&linux_kva_tree, &va);
	if (lk != NULL && lk->lk_vmalloc)
		lk = NULL;		/* vfree's, not ours */
	if (lk != NULL)
		rb_tree_remove_node(&linux_kva_tree, lk);
	mutex_exit(&linux_kva_lock);
	if (lk == NULL)
		return false;
	pmap_kremove(lk->lk_va, lk->lk_size);
	pmap_update(pmap_kernel());
	uvm_km_free(kernel_map, lk->lk_va, lk->lk_size, UVM_KMF_VAONLY);
	kmem_free(lk, sizeof(*lk));
	return true;
}

/*
 * vmalloc: wired, page-aligned kernel memory, virtually contiguous only,
 * as Linux's.  Recorded with the mappings, so that is_vmalloc_addr tells
 * both from kmalloc memory (callers walk vmalloc memory page by page,
 * vmalloc_to_page) and so that unload catches leaks.
 *
 * The size may come from outside: NULL if the machine cannot have it, or
 * has nothing left to reclaim.
 */
void *
vmalloc_gfp(unsigned long size, gfp_t gfp)
{
	const bool sleep = (gfp & __GFP_WAIT) != 0;
	struct linux_kva *lk, *other __diagused;
	uvm_flag_t flags;

	if (size == 0 || size > uvm_km_maxsize())
		return NULL;
	lk = kmem_alloc(sizeof(*lk), sleep ? KM_SLEEP : KM_NOSLEEP);
	if (lk == NULL)
		return NULL;
	lk->lk_size = round_page(size);
	lk->lk_vmalloc = true;
	lk->lk_pages = NULL;
	flags = UVM_KMF_WIRED |
	    (sleep ? UVM_KMF_WAITVA | UVM_KMF_CANFAIL : UVM_KMF_NOWAIT);
	if (gfp & __GFP_ZERO)
		flags |= UVM_KMF_ZERO;
	lk->lk_va = uvm_km_alloc(kernel_map, lk->lk_size, 0, flags);
	if (lk->lk_va == 0) {
		kmem_free(lk, sizeof(*lk));
		return NULL;
	}
	mutex_enter(&linux_kva_lock);
	other = rb_tree_insert_node(&linux_kva_tree, lk);
	KASSERT(other == lk);
	mutex_exit(&linux_kva_lock);
	return (void *)lk->lk_va;
}

/*
 * The area addr is in, or NULL: vmalloc memory or, as on Linux, whose
 * vmalloc range holds them too, a mapping by vmap or ioremap (i915
 * vunmaps only what is_vmalloc_addr knows).  Caller holds linux_kva_lock.
 */
static struct linux_kva *
linux_vmalloc_area(const void *addr)
{
	vaddr_t va = (vaddr_t)addr;
	struct linux_kva *lk;

	KASSERT(mutex_owned(&linux_kva_lock));
	lk = rb_tree_find_node_leq(&linux_kva_tree, &va);
	if (lk == NULL || va - lk->lk_va >= lk->lk_size)
		return NULL;
	return lk;
}

bool
is_vmalloc_addr(const void *addr)
{
	bool found;

	mutex_enter(&linux_kva_lock);
	found = linux_vmalloc_area(addr) != NULL;
	mutex_exit(&linux_kva_lock);
	return found;
}

/* The size of the vmalloc memory at addr (whole pages).  */
size_t
vmalloc_size(const void *addr)
{
	struct linux_kva *lk;
	size_t size;

	mutex_enter(&linux_kva_lock);
	lk = linux_vmalloc_area(addr);
	KASSERTMSG(lk != NULL && lk->lk_va == (vaddr_t)addr,
	    "%p is not vmalloc memory", addr);
	size = lk->lk_size;
	mutex_exit(&linux_kva_lock);
	return size;
}

void
vfree(const void *addr)
{
	vaddr_t va = (vaddr_t)addr;
	struct linux_kva *lk;

	if (addr == NULL)
		return;
	mutex_enter(&linux_kva_lock);
	lk = rb_tree_find_node(&linux_kva_tree, &va);
	KASSERTMSG(lk != NULL, "vfree(%p): neither vmalloc nor vmap", addr);
	if (!lk->lk_vmalloc) {
		/* From vmap; maybe the pages came with it.  */
		struct page **const pages = lk->lk_pages;
		const size_t n = atop(lk->lk_size);
		size_t i;

		mutex_exit(&linux_kva_lock);
		vunmap(addr);
		if (pages != NULL) {
			for (i = 0; i < n; i++)
				put_page(pages[i]);
			kvfree(pages);
		}
		return;
	}
	rb_tree_remove_node(&linux_kva_tree, lk);
	mutex_exit(&linux_kva_lock);
	LOCKDEBUG_MEM_RELEASE(addr, lk->lk_size);
	uvm_km_free(kernel_map, lk->lk_va, lk->lk_size, UVM_KMF_WIRED);
	kmem_free(lk, sizeof(*lk));
}

/*
 * kvmalloc: kmalloc memory up to a page, or when the caller cannot
 * sleep; beyond, a physically contiguous run if one is free (up to
 * KVMALLOC_RUN_MAX, as Linux tries kmalloc up to its largest order
 * first), else vmalloc memory.  A run is one segment to a device where
 * vmalloc memory is one per page.
 */
#define	KVMALLOC_RUN_MAX	(4UL * 1024 * 1024)

void *
kvmalloc(size_t size, gfp_t gfp)
{
	void *p;

	if (size <= PAGE_SIZE || (gfp & __GFP_WAIT) == 0)
		return kmalloc(size, gfp);
	if (size <= KVMALLOC_RUN_MAX &&
	    (p = linux_kmalloc_run(size, (gfp & __GFP_ZERO) != 0)) != NULL)
		return p;
	return vmalloc_gfp(size, gfp);
}

void *
vmemdup_user(const void *ubuf, size_t len)
{
	void *buf;
	int error;

	buf = kvmalloc(len, GFP_KERNEL);
	if (buf == NULL)
		return ERR_PTR(-ENOMEM);
	if ((error = copyin(ubuf, buf, len)) != 0) {
		kvfree(buf);
		return ERR_PTR(-error);
	}
	return buf;
}

void
kvfree(const void *addr)
{

	if (ZERO_OR_NULL_PTR(addr))
		return;
	if (is_vmalloc_addr(addr))
		vfree(addr);
	else
		kfree(__UNCONST(addr));
}

void *
kvrealloc(const void *addr, size_t size, gfp_t gfp)
{
	size_t oldsize;
	void *p;

	if (ZERO_OR_NULL_PTR(addr))
		return kvmalloc(size, gfp);
	if (!is_vmalloc_addr(addr) && size <= PAGE_SIZE)
		return krealloc(__UNCONST(addr), size, gfp);
	oldsize = is_vmalloc_addr(addr) ? vmalloc_size(addr) : ksize(addr);
	if (size <= oldsize && is_vmalloc_addr(addr))
		return __UNCONST(addr);
	p = kvmalloc(size, gfp);
	if (p == NULL)
		return NULL;
	memcpy(p, addr, MIN(oldsize, size));
	kvfree(addr);
	return p;
}

/* The pmap flags for mapping pa with the cache mode asked for.  */
static u_int
linux_map_flags(paddr_t pa, u_int cachemode)
{
#ifdef __HAVE_PMAP_CACHEATTR
	struct vm_page *pg = PHYS_TO_VM_PAGE(pa);

	if (pg != NULL && pmap_page_cacheattr(pg) != PMAP_WRITE_BACK)
		return pmap_page_cacheattr(pg);
#endif
#ifdef PMAP_DEV
	if (cachemode == PMAP_NOCACHE && PHYS_TO_VM_PAGE(pa) == NULL)
		return PMAP_DEV;
#endif
	return cachemode;
}

/* vmap */

/*
 * With VM_MAP_PUT_PAGES, the array (from kvmalloc) and a reference to
 * each page belong to the mapping, and vfree gives them up.
 */
void *
vmap(struct page **pages, unsigned int count, unsigned long flags,
    pgprot_t prot)
{
	const vm_prot_t vmprot = prot & VM_PROT_ALL;
	const u_int cachemode = prot & PMAP_CACHE_MASK;
	struct linux_kva *lk;
	unsigned int i;

	if (count == 0)
		return NULL;
	lk = linux_kva_alloc(ptoa((vsize_t)count));
	if (lk == NULL)
		return NULL;
	for (i = 0; i < count; i++) {
		paddr_t pa = page_to_phys(pages[i]);

		pmap_kenter_pa(lk->lk_va + ptoa(i), pa, vmprot,
		    linux_map_flags(pa, cachemode));
	}
	if (flags & VM_MAP_PUT_PAGES)
		lk->lk_pages = pages;
	return linux_kva_commit(lk);
}

void *
vmap_pfn(unsigned long *pfns, unsigned int count, pgprot_t prot)
{
	const vm_prot_t vmprot = prot & VM_PROT_ALL;
	const u_int cachemode = prot & PMAP_CACHE_MASK;
	struct linux_kva *lk;
	unsigned int i;

	if (count == 0)
		return NULL;
	lk = linux_kva_alloc(ptoa((vsize_t)count));
	if (lk == NULL)
		return NULL;
	for (i = 0; i < count; i++) {
		paddr_t pa = ptoa((paddr_t)pfns[i]);

		pmap_kenter_pa(lk->lk_va + ptoa(i), pa, vmprot,
		    linux_map_flags(pa, cachemode));
	}
	return linux_kva_commit(lk);
}

void
vunmap(const void *addr)
{
	bool ok __diagused;

	if (addr == NULL)
		return;
	ok = linux_kva_unmap(addr);
	KASSERTMSG(ok, "vunmap of %p, which vmap did not return", addr);
}

/* ioremap, memremap */

/* Is any page of [pa, pa + size) RAM in the direct map?  */
static bool
linux_range_is_ram(paddr_t pa, size_t size)
{
#ifdef __HAVE_MM_MD_DIRECT_MAPPED_PHYS
	paddr_t p;
	vaddr_t va;

	for (p = trunc_page(pa); p < pa + size; p += PAGE_SIZE)
		if (mm_md_direct_mapped_phys(p, &va))
			return true;
#endif
	return false;
}

static void __iomem *
linux_ioremap_mode(resource_size_t pa, size_t size, u_int cachemode)
{
	const paddr_t start = trunc_page(pa);
	const vsize_t len = round_page(pa + size) - start;
	struct linux_kva *lk;
	vsize_t off;

	if (size == 0)
		return NULL;
	if (linux_range_is_ram(pa, size)) {
		printf("ioremap: %#jx+%#zx is RAM; not mapped\n",
		    (uintmax_t)pa, size);
		return NULL;
	}
	lk = linux_kva_alloc(len);
	if (lk == NULL)
		return NULL;
	for (off = 0; off < len; off += PAGE_SIZE)
		pmap_kenter_pa(lk->lk_va + off, start + off,
		    VM_PROT_READ | VM_PROT_WRITE,
		    linux_map_flags(start + off, cachemode));
	return (char *)linux_kva_commit(lk) + (pa - start);
}

void __iomem *
ioremap(resource_size_t pa, size_t size)
{
	return linux_ioremap_mode(pa, size, PMAP_NOCACHE);
}

void __iomem *
ioremap_uc(resource_size_t pa, size_t size)
{
	return linux_ioremap_mode(pa, size, PMAP_NOCACHE);
}

void __iomem *
ioremap_wc(resource_size_t pa, size_t size)
{
	return linux_ioremap_mode(pa, size, PMAP_WRITE_COMBINE);
}

void __iomem *
ioremap_cache(resource_size_t pa, size_t size)
{
	return linux_ioremap_mode(pa, size, PMAP_WRITE_BACK);
}

void
iounmap(volatile void __iomem *addr)
{
	bool ok __diagused;

	if (addr == NULL)
		return;
	ok = linux_kva_unmap(addr);
	KASSERTMSG(ok, "iounmap of %p, which ioremap did not return",
	    __UNVOLATILE(addr));
}

/* The direct-map address of [pa, pa + size), if all of it is there.  */
static void *
linux_direct_map(paddr_t pa, size_t size)
{
#ifdef __HAVE_MM_MD_DIRECT_MAPPED_PHYS
	vaddr_t va, va0;
	paddr_t p;

	if (!mm_md_direct_mapped_phys(trunc_page(pa), &va0))
		return NULL;
	for (p = trunc_page(pa); p < pa + size; p += PAGE_SIZE)
		if (!mm_md_direct_mapped_phys(p, &va) ||
		    va != va0 + (p - trunc_page(pa)))
			return NULL;
	return (char *)va0 + (pa - trunc_page(pa));
#else
	return NULL;
#endif
}

void *
memremap(resource_size_t pa, size_t size, unsigned long flags)
{
	void *va;

	if (size == 0)
		return NULL;
	if (flags & MEMREMAP_WB) {
		if ((va = linux_direct_map(pa, size)) != NULL)
			return va;
		return __UNVOLATILE(linux_ioremap_mode(pa, size,
		    PMAP_WRITE_BACK));
	}
	if (flags & (MEMREMAP_WC | MEMREMAP_WT))
		return __UNVOLATILE(linux_ioremap_mode(pa, size,
		    PMAP_WRITE_COMBINE));
	return NULL;
}

void
memunmap(void *addr)
{

	if (addr == NULL)
		return;
	/* Direct-map addresses were not mapped by us: nothing to undo.  */
	(void)linux_kva_unmap(addr);
}

/* Device-managed: undone when the driver detaches.  */

static void
linux_devm_iounmap(void *addr)
{
	iounmap(addr);
}

static void
linux_devm_memunmap(void *addr)
{
	memunmap(addr);
}

static void __iomem *
linux_devm_ioremap_mode(struct device *dev, resource_size_t pa, size_t size,
    void __iomem *(*map)(resource_size_t, size_t))
{
	void __iomem *addr = (*map)(pa, size);

	if (addr == NULL)
		return NULL;
	if (devm_add_action_or_reset(dev, linux_devm_iounmap,
		__UNVOLATILE(addr)))
		return NULL;
	return addr;
}

void __iomem *
devm_ioremap(struct device *dev, resource_size_t pa, size_t size)
{
	return linux_devm_ioremap_mode(dev, pa, size, ioremap);
}

void __iomem *
devm_ioremap_uc(struct device *dev, resource_size_t pa, size_t size)
{
	return linux_devm_ioremap_mode(dev, pa, size, ioremap_uc);
}

void __iomem *
devm_ioremap_wc(struct device *dev, resource_size_t pa, size_t size)
{
	return linux_devm_ioremap_mode(dev, pa, size, ioremap_wc);
}

void *
devm_memremap(struct device *dev, resource_size_t pa, size_t size,
    unsigned long flags)
{
	void *addr = memremap(pa, size, flags);

	if (addr == NULL)
		return ERR_PTR(-ENXIO);
	if (devm_add_action_or_reset(dev, linux_devm_memunmap, addr))
		return ERR_PTR(-ENOMEM);
	return addr;
}
