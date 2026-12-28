/*	$NetBSD$	*/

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
 * Kernel side of t_linux_mm: memory in the DRM compat layer
 * (drmkms_linux) -- the Linux DMA API and scatterlists on real
 * bus_dma(9) tags (the PCI bus's, on x86), page allocation, struct page,
 * vmap, ioremap and memremap.  Rump has no bus_dma, physical addresses
 * or page tables, so this runs in a real kernel.
 * kern.linux_mm_test.run = N runs case N; .result says "ok" or what
 * went wrong.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <linux/device_netbsd.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/bus.h>
#include <sys/kmem.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/proc.h>
#include <sys/kernel.h>
#include <sys/kauth.h>
#include <sys/uidinfo.h>

#include <uvm/uvm.h>
#include <uvm/uvm_aobj.h>
#include <uvm/uvm_loan.h>
#include <uvm/uvm_mirror.h>
#include <uvm/uvm_pin.h>
#include <uvm/uvm_swap.h>

#include <machine/pmap.h>
#include <machine/pmap_private.h>
#include <machine/pte.h>

#include <dev/mm.h>
#include <dev/pci/pcivar.h>

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/gfp.h>
#include <linux/highmem.h>
#include <linux/anon_inodes.h>
#include <linux/dma-fence.h>
#include <linux/fs.h>
#include <linux/hmm.h>
#include <linux/io.h>
#include <linux/mm.h>
#include <linux/interrupt.h>
#include <linux/irqflags.h>
#include <linux/mmu_notifier.h>
#include <linux/shmem_fs.h>
#include <linux/spinlock.h>
#include <linux/vmalloc.h>
#include <linux/workqueue.h>

#include <asm/pgtable.h>
#include <asm/set_memory.h>
#include <linux/dma-mapping.h>
#include <linux/mm_types.h>
#include <linux/scatterlist.h>

#include "../h_tester_run.h"

static char result[256];

#define	FAIL(...)	do {						      \
	snprintf(result, sizeof(result), "line %d: ", __LINE__);	      \
	snprintf(result + strlen(result), sizeof(result) - strlen(result),    \
	    __VA_ARGS__);						      \
	goto out;							      \
} while (0)
#define	CHECK(cond)	do {						      \
	if (!(cond))							      \
		FAIL("%s", #cond);					      \
} while (0)

static struct device dev;
static u64 dev_mask;

static int
dev_setup(void)
{

	memset(&dev, 0, sizeof(dev));
	dev_mask = DMA_BIT_MASK(32);
	dev.dma_mask = &dev_mask;
	dev.coherent_dma_mask = DMA_BIT_MASK(32);
	return linux_dma_init(&dev, &pci_bus_dma_tag, &pci_bus_dma64_tag);
}

static struct page *
to_page(struct vm_page *pg)
{

	return container_of(pg, struct page, p_vmp);
}

/* A page below or above 4GB, or NULL if there is no RAM there.  */
static struct vm_page *
alloc_page_in(paddr_t low, paddr_t high, struct pglist *pl)
{

	TAILQ_INIT(pl);
	if (uvm_pglistalloc(PAGE_SIZE, low, high, PAGE_SIZE, 0, pl, 1, 1))
		return NULL;
	return TAILQ_FIRST(pl);
}

/* 1. Masks and tags.  */
static void
test_masks(void)
{

	CHECK(dev_setup() == 0);
	CHECK(dma_get_mask(&dev) == DMA_BIT_MASK(32));
	CHECK(dma_set_mask_and_coherent(&dev, DMA_BIT_MASK(64)) == 0);
	CHECK(dma_get_mask(&dev) == DMA_BIT_MASK(64));
	CHECK(dev.coherent_dma_mask == DMA_BIT_MASK(64));
	CHECK(!dma_addressing_limited(&dev));
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(40)) == 0);	/* subregion */
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(32)) == 0);
	if (ptoa(uvm_physseg_get_highest_frame()) > DMA_BIT_MASK(32))
		CHECK(dma_addressing_limited(&dev));
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(16)) == -EIO);
	CHECK(dma_get_max_seg_size(&dev) == 65536);
	CHECK(dma_set_max_seg_size(&dev, UINT_MAX) == 0);
	CHECK(dma_get_max_seg_size(&dev) == UINT_MAX);
	strlcpy(result, "ok", sizeof(result));
out:	linux_dma_fini(&dev);
}

/* 2. Single mappings: within the mask 1:1; beyond, no bounce: error.  */
static void
test_single(void)
{
	struct pglist lo, hi;
	struct vm_page *plo = NULL, *phi = NULL;
	dma_addr_t a;

	CHECK(dev_setup() == 0);
	plo = alloc_page_in(0, DMA_BIT_MASK(32), &lo);
	if (plo == NULL)
		FAIL("no page below 4GB");
	phi = alloc_page_in((paddr_t)DMA_BIT_MASK(32) + 1, ~(paddr_t)0, &hi);

	a = dma_map_page(&dev, to_page(plo), 16, 100, DMA_TO_DEVICE);
	CHECK(!dma_mapping_error(&dev, a));
	CHECK(a == VM_PAGE_TO_PHYS(plo) + 16);
	dma_sync_single_for_cpu(&dev, a, 100, DMA_TO_DEVICE);
	dma_sync_single_for_device(&dev, a, 100, DMA_TO_DEVICE);
	dma_unmap_page(&dev, a, 100, DMA_TO_DEVICE);

	if (phi != NULL) {
		/* 32-bit mask, page above 4GB: refused, not silently bad.  */
		a = dma_map_page(&dev, to_page(phi), 0, PAGE_SIZE,
		    DMA_BIDIRECTIONAL);
		CHECK(dma_mapping_error(&dev, a));
		/* With a 64-bit mask it maps 1:1.  */
		CHECK(dma_set_mask(&dev, DMA_BIT_MASK(64)) == 0);
		a = dma_map_page(&dev, to_page(phi), 0, PAGE_SIZE,
		    DMA_BIDIRECTIONAL);
		CHECK(!dma_mapping_error(&dev, a));
		CHECK(a == VM_PAGE_TO_PHYS(phi));
		dma_unmap_page(&dev, a, PAGE_SIZE, DMA_BIDIRECTIONAL);
	}

	/* Device memory, for peer-to-peer.  */
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(64)) == 0);
	a = dma_map_resource(&dev, 0xe0000000, PAGE_SIZE, DMA_BIDIRECTIONAL, 0);
	CHECK(a == 0xe0000000);
	dma_unmap_resource(&dev, a, PAGE_SIZE, DMA_BIDIRECTIONAL, 0);
	/* Without RAM above 4GB the beyond-the-mask part is not run.  */
	strlcpy(result, "ok", sizeof(result));
out:	if (plo != NULL)
		uvm_pglistfree(&lo);
	if (phi != NULL)
		uvm_pglistfree(&hi);
	linux_dma_fini(&dev);
}

/*
 * 3. Tables from pages: contiguous runs merge (up to the segment size),
 * long tables chain, the page iterator gives the pages back.
 */
#define	NRUN	64		/* contiguous pages */
#define	NSINGLE	200		/* separate pages */
#define	NPAGES	(NRUN + NSINGLE)

static struct page *pages[NPAGES];
static struct pglist run;

static int
alloc_pages_for_table(void)
{
	struct vm_page *pg;
	int i = 0;

	TAILQ_INIT(&run);
	if (uvm_pglistalloc(ptoa(NRUN), 0, ~(paddr_t)0, PAGE_SIZE, 0, &run,
		1, 1))
		return ENOMEM;
	TAILQ_FOREACH(pg, &run, pageq.queue)
		pages[i++] = to_page(pg);
	for (; i < NPAGES; i++) {
		/* Every other page, so that they cannot merge.  */
		pg = uvm_pagealloc(NULL, 0, NULL, 0);
		if (pg == NULL)
			return ENOMEM;
		pages[i] = to_page(pg);
	}
	return 0;
}

static void
free_pages_for_table(void)
{
	int i;

	for (i = NRUN; i < NPAGES; i++)
		if (pages[i] != NULL)
			uvm_pagefree(&pages[i]->p_vmp);
	uvm_pglistfree(&run);
	memset(pages, 0, sizeof(pages));
}

static int
count_runs(int from, int to, size_t maxseg)
{
	int i, n = 0;
	size_t len = 0;

	for (i = from; i < to; i++) {
		if (i > from && len + PAGE_SIZE <= maxseg &&
		    page_to_phys(pages[i]) == page_to_phys(pages[i - 1]) +
		    PAGE_SIZE) {
			len += PAGE_SIZE;
			continue;
		}
		n++;
		len = PAGE_SIZE;
	}
	return n;
}

static void
test_table(void)
{
	struct sg_table sgt;
	struct sg_page_iter it;
	bool have = false;
	int i, expect;

	if (alloc_pages_for_table())
		FAIL("no pages");
	expect = count_runs(0, NPAGES, 65536);
	CHECK(sg_alloc_table_from_pages_segment(&sgt, pages, NPAGES, 0,
	    ptoa(NPAGES), 65536, GFP_KERNEL) == 0);
	have = true;
	CHECK((int)sgt.orig_nents == expect);
	CHECK(expect > (int)SG_MAX_SINGLE_ALLOC || sgt.orig_nents == sgt.nents);
	CHECK(sg_nents(sgt.sgl) == (int)sgt.orig_nents);

	i = 0;
	for_each_sgtable_page(&sgt, &it, 0) {
		CHECK(i < NPAGES);
		CHECK(sg_page_iter_page(&it) == pages[i]);
		i++;
	}
	CHECK(i == NPAGES);

	/* The contiguous run is in 64K segments.  */
	CHECK(sgt.sgl->length <= 65536);
	strlcpy(result, "ok", sizeof(result));
out:	if (have)
		sg_free_table(&sgt);
	free_pages_for_table();
}

/* 4. Mapping a table: DMA segments cover it, addresses 1:1.  */
static void
test_map_table(void)
{
	struct sg_table sgt;
	struct scatterlist *sg;
	bool have = false, mapped = false;
	size_t total = 0;
	int i;

	CHECK(dev_setup() == 0);
	CHECK(dma_set_mask_and_coherent(&dev, DMA_BIT_MASK(64)) == 0);
	CHECK(dma_set_max_seg_size(&dev, UINT_MAX) == 0);
	if (alloc_pages_for_table())
		FAIL("no pages");
	CHECK(sg_alloc_table_from_pages_segment(&sgt, pages, NPAGES, 0,
	    ptoa(NPAGES), 65536, GFP_KERNEL) == 0);
	have = true;
	CHECK(dma_map_sgtable(&dev, &sgt, DMA_BIDIRECTIONAL, 0) == 0);
	mapped = true;
	CHECK(sgt.nents >= 1 && sgt.nents <= sgt.orig_nents);
	for_each_sgtable_dma_sg(&sgt, sg, i) {
		CHECK(sg_dma_len(sg) > 0);
		total += sg_dma_len(sg);
	}
	CHECK(total == ptoa(NPAGES));
	/* x86: the first DMA address is the first page's.  */
	CHECK(sg_dma_address(sgt.sgl) == page_to_phys(pages[0]));
	dma_sync_sgtable_for_cpu(&dev, &sgt, DMA_BIDIRECTIONAL);
	dma_sync_sgtable_for_device(&dev, &sgt, DMA_BIDIRECTIONAL);
	strlcpy(result, "ok", sizeof(result));
out:	if (mapped)
		dma_unmap_sgtable(&dev, &sgt, DMA_BIDIRECTIONAL, 0);
	if (have)
		sg_free_table(&sgt);
	free_pages_for_table();
	linux_dma_fini(&dev);
}

/* 5. Coherent and write-combining allocations.  */
static void
test_coherent(void)
{
	dma_addr_t a = 0, w = 0;
	char *p = NULL, *q = NULL;
	paddr_t pa;
	size_t i;

	CHECK(dev_setup() == 0);
	p = dma_alloc_coherent(&dev, 3 * PAGE_SIZE + 1, &a, GFP_KERNEL);
	CHECK(p != NULL);
	for (i = 0; i < 4 * PAGE_SIZE; i++)
		if (p[i] != 0)
		{
			vaddr_t dva = 0;
			paddr_t ppa = 0;

			(void)pmap_extract(pmap_kernel(), (vaddr_t)p, &ppa);
			(void)mm_md_direct_mapped_phys(a, &dva);
			FAIL("p[%zu] = %#x (p %p -> pa %#jx, dma %#jx, "
			    "direct %#x)", i, (unsigned char)p[i], p,
			    (uintmax_t)ppa, (uintmax_t)a,
			    dva ? ((unsigned char *)dva)[i] : 0xfff);
		}
	CHECK(pmap_extract(pmap_kernel(), (vaddr_t)p, &pa) && pa == a);
	CHECK(a + 4 * PAGE_SIZE - 1 <= DMA_BIT_MASK(32));	/* mask */
	memset(p, 0x5a, 4 * PAGE_SIZE);

	q = dma_alloc_wc(&dev, PAGE_SIZE, &w, GFP_KERNEL);
	CHECK(q != NULL);
#ifdef __HAVE_PMAP_CACHEATTR
	CHECK(pmap_page_cacheattr(PHYS_TO_VM_PAGE(w)) == PMAP_WRITE_COMBINE);
#endif
	q[0] = 1;
	dma_free_wc(&dev, PAGE_SIZE, q, w);
#ifdef __HAVE_PMAP_CACHEATTR
	CHECK(pmap_page_cacheattr(PHYS_TO_VM_PAGE(w)) == PMAP_WRITE_BACK);
#endif
	q = NULL;
	strlcpy(result, "ok", sizeof(result));
out:	if (p != NULL)
		dma_free_coherent(&dev, 3 * PAGE_SIZE + 1, p, a);
	if (q != NULL)
		dma_free_wc(&dev, PAGE_SIZE, q, w);
	linux_dma_fini(&dev);
}

/* 6. alloc_pages: zeroed, contiguous, aligned, below 4GB on request.  */
static void
test_pages(void)
{
	struct page *p = NULL, *prun = NULL, *low = NULL;
	unsigned long addr = 0;
	const char *b;
	size_t i;

	p = alloc_page(GFP_KERNEL | __GFP_ZERO);
	CHECK(p != NULL);
	b = page_address(p);
	CHECK(b != NULL);
	for (i = 0; i < PAGE_SIZE; i++)
		CHECK(b[i] == 0);
	CHECK(p->private == 0 && p->mapping == NULL);
	CHECK(list_empty(&p->lru));

	prun = alloc_pages(GFP_KERNEL | __GFP_ZERO, 3);	/* 32K */
	CHECK(prun != NULL);
	CHECK((page_to_phys(prun) & (ptoa(8) - 1)) == 0);	/* aligned */
	for (i = 1; i < 8; i++) {
		CHECK(page_to_phys(&prun[i]) == page_to_phys(prun) + ptoa(i));
		CHECK(nth_page(prun, i) == &prun[i]);
	}
	b = page_address(prun);
	for (i = 0; i < ptoa(8); i++)
		CHECK(b[i] == 0);

	low = alloc_pages(GFP_KERNEL | GFP_DMA32, 1);
	CHECK(low != NULL);
	CHECK(page_to_phys(low) + ptoa(2) - 1 <= DMA_BIT_MASK(32));

	addr = get_zeroed_page(GFP_KERNEL);
	CHECK(addr != 0);
	CHECK(virt_to_page((void *)addr) != NULL);
	CHECK(*(const char *)addr == 0);

	CHECK(alloc_pages(GFP_KERNEL, MAX_PAGE_ORDER + 1) == NULL);
	strlcpy(result, "ok", sizeof(result));
out:	if (p != NULL)
		__free_page(p);
	if (prun != NULL)
		__free_pages(prun, 3);
	if (low != NULL)
		__free_pages(low, 1);
	free_page(addr);
}

/*
 * 7. struct page's Linux fields overlay vm_page fields; using them and
 * freeing the page must leave UVM's view intact.
 */
static void
test_page_fields(void)
{
	struct page *pgs[16], *p;
	struct list_head list;
	unsigned i, n = 0;

	INIT_LIST_HEAD(&list);
	for (i = 0; i < __arraycount(pgs); i++) {
		p = alloc_page(GFP_KERNEL);
		CHECK(p != NULL);
		pgs[n++] = p;
		set_page_private(p, 0x1000 + i);
		p->mapping = (struct address_space *)(uintptr_t)(0x2000 + i);
		list_add_tail(&p->lru, &list);
	}
	i = 0;
	list_for_each_entry(p, &list, lru) {
		CHECK(p == pgs[i]);
		CHECK(page_private(p) == 0x1000 + i);
		CHECK(VM_PAGE_TO_PHYS(&p->p_vmp) == page_to_phys(pgs[i]));
		i++;
	}
	CHECK(i == __arraycount(pgs));
	strlcpy(result, "ok", sizeof(result));
out:	while (n > 0)
		__free_page(pgs[--n]);
	/* Pages come back clean.  */
	p = alloc_page(GFP_KERNEL);
	if (p != NULL) {
		if (p->private != 0 || p->mapping != NULL)
			strlcpy(result, "reused page has stale fields",
			    sizeof(result));
		__free_page(p);
	}
}

static pt_entry_t
kva_cachebits(const volatile void *va)
{
	return *kvtopte((vaddr_t)va) & (PTE_PWT | PTE_PCD | PTE_PAT);
}

/*
 * 8. vmap: pages appear contiguously; a write-combining page is mapped
 * write-combining whatever the protection asked for.
 */
static void
test_vmap(void)
{
	struct page *pgs[3] = { NULL, NULL, NULL };
	char *va = NULL;
	bool wc = false;
	unsigned i;

	for (i = 0; i < 3; i++) {
		pgs[i] = alloc_page(GFP_KERNEL);
		CHECK(pgs[i] != NULL);
	}
	va = vmap(pgs, 3, VM_MAP, PAGE_KERNEL);
	CHECK(va != NULL);
	for (i = 0; i < 3; i++) {
		memset(va + ptoa(i), 'a' + i, PAGE_SIZE);
		CHECK(((char *)page_address(pgs[i]))[PAGE_SIZE - 1] ==
		    (char)('a' + i));
		CHECK(kva_cachebits(va + ptoa(i)) ==
		    pmap_pat_flags(PMAP_WRITE_BACK));
	}
	vunmap(va);
	va = NULL;

	CHECK(set_pages_array_wc(pgs, 1) == 0);
	wc = true;
	va = vmap(pgs, 3, VM_MAP, PAGE_KERNEL);
	CHECK(va != NULL);
	CHECK(kva_cachebits(va) == pmap_pat_flags(PMAP_WRITE_COMBINE));
	CHECK(kva_cachebits(va + PAGE_SIZE) ==
	    pmap_pat_flags(PMAP_WRITE_BACK));
	vunmap(va);
	va = vmap(pgs, 1, VM_MAP, pgprot_writecombine(PAGE_KERNEL));
	CHECK(va != NULL);
	CHECK(kva_cachebits(va) == pmap_pat_flags(PMAP_WRITE_COMBINE));
	strlcpy(result, "ok", sizeof(result));
out:	if (va != NULL)
		vunmap(va);
	if (wc)
		set_pages_array_wb(pgs, 1);
	for (i = 0; i < 3; i++)
		if (pgs[i] != NULL)
			__free_page(pgs[i]);
}

/*
 * 9. ioremap maps device memory in the mode asked for and refuses RAM;
 * memremap(WB) of RAM is the direct map.  The device memory is the I/O
 * APIC's window, which is mapped only, never touched.
 */
#define	IOAPIC_PA	0xfec00000

static void
test_ioremap(void)
{
	struct page *p = NULL;
	volatile char *io = NULL;
	void *m;

	io = ioremap(IOAPIC_PA + 0x10, 16);
	CHECK(io != NULL);
	CHECK(((vaddr_t)io & (PAGE_SIZE - 1)) == 0x10);
	CHECK(kva_cachebits(io) == pmap_pat_flags(PMAP_NOCACHE));
	iounmap(io);
	io = ioremap_wc(IOAPIC_PA, PAGE_SIZE);
	CHECK(io != NULL);
	CHECK(kva_cachebits(io) == pmap_pat_flags(PMAP_WRITE_COMBINE));
	iounmap(io);
	io = NULL;

	p = alloc_page(GFP_KERNEL);
	CHECK(p != NULL);
	CHECK(ioremap(page_to_phys(p), PAGE_SIZE) == NULL);	/* RAM */
	m = memremap(page_to_phys(p) + 8, 8, MEMREMAP_WB);
	CHECK(m == (char *)page_address(p) + 8);
	memunmap(m);
	strlcpy(result, "ok", sizeof(result));
out:	if (io != NULL)
		iounmap(io);
	if (p != NULL)
		__free_page(p);
}

/* Fill page i of a shmem file with the byte i + 1.  */
#define	SHM_NPAGES	64

static int
shmem_fill(struct file *f)
{
	struct folio *folio;
	pgoff_t i;
	char *va;

	for (i = 0; i < SHM_NPAGES; i++) {
		folio = shmem_read_folio_gfp(f->f_mapping, i,
		    mapping_gfp_mask(f->f_mapping));
		if (IS_ERR(folio))
			return -PTR_ERR(folio);
		folio_lock(folio);
		va = kmap_local_page(&folio->page);
		memset(va, (int)(i + 1), PAGE_SIZE);
		kunmap_local(va);
		folio_mark_dirty(folio);
		folio_unlock(folio);
		folio_put(folio);
	}
	return 0;
}

/* The page's first and last byte, or -1 if it could not be read.  */
static int
shmem_byte(struct file *f, pgoff_t i)
{
	struct page *page;
	const unsigned char *va;
	int b;

	page = shmem_read_mapping_page(f->f_mapping, i);
	if (IS_ERR(page))
		return -1;
	va = kmap_local_page(page);
	b = va[0] == va[PAGE_SIZE - 1] ? va[0] : -2;
	kunmap_local(va);
	put_page(page);
	return b;
}

static int
shmem_resident(struct file *f)
{
	struct uvm_object *uobj = f->f_mapping->a_obj;
	int i, n = 0;

	rw_enter(uobj->vmobjlock, RW_READER);
	for (i = 0; i < SHM_NPAGES; i++)
		if (uvm_pagelookup(uobj, ptoa(i)) != NULL)
			n++;
	rw_exit(uobj->vmobjlock);
	return n;
}

/*
 * 10. shmem files: pages keep their data across references; references
 * nest; truncation frees pages; partial truncation zeroes.
 */
static void
test_shmem(void)
{
	struct file *f = NULL;
	struct page *page;
	pgoff_t i;
	unsigned char *va;

	f = shmem_file_setup("test", ptoa(SHM_NPAGES), EMPTY_VMA_FLAGS);
	CHECK(!IS_ERR(f));
	CHECK(shmem_fill(f) == 0);
	for (i = 0; i < SHM_NPAGES; i++)
		CHECK(shmem_byte(f, i) == (int)(i + 1));
	CHECK(shmem_resident(f) == SHM_NPAGES);

	/* Two references, two puts: the page stays wired until the last.  */
	page = shmem_read_mapping_page(f->f_mapping, 3);
	CHECK(!IS_ERR(page));
	get_page(page);
	CHECK(page->p_vmp.wire_count == 2);
	put_page(page);
	CHECK(page->p_vmp.wire_count == 1);
	put_page(page);

	/* Whole pages go; the next read is a fresh zero page.  */
	shmem_truncate_range(file_inode(f), ptoa(10), ptoa(12) - 1);
	CHECK(shmem_resident(f) == SHM_NPAGES - 2);
	CHECK(shmem_byte(f, 10) == 0 && shmem_byte(f, 11) == 0);
	CHECK(shmem_byte(f, 12) == 13);

	/* A partial page is zeroed from the offset on.  */
	shmem_truncate_range(file_inode(f), ptoa(20) + 100, ptoa(21) - 1);
	page = shmem_read_mapping_page(f->f_mapping, 20);
	CHECK(!IS_ERR(page));
	va = kmap_local_page(page);
	CHECK(va[99] == 21 && va[100] == 0 && va[PAGE_SIZE - 1] == 0);
	kunmap_local(va);
	put_page(page);

	shmem_truncate_range(file_inode(f), 0, -1);
	CHECK(shmem_resident(f) == 0);
	strlcpy(result, "ok", sizeof(result));
out:	if (f != NULL && !IS_ERR(f))
		fput(f);
}

/*
 * 14. Wiring a shmem page that is on loan (uvm_obj_wirepages breaks the
 * loan): the object gets a copy of its own, the borrower keeps the
 * loaned page, both hold the data.
 */
static void
test_shmem_loaned(void)
{
	struct uvm_object *uobj;
	struct vm_page *loan = NULL;
	struct file *f = NULL;
	struct page *page;
	unsigned char *va;

	f = shmem_file_setup("test", ptoa(SHM_NPAGES), EMPTY_VMA_FLAGS);
	CHECK(!IS_ERR(f));
	CHECK(shmem_fill(f) == 0);
	uobj = f->f_mapping->a_obj;
	CHECK(uvm_loanuobjpages(uobj, ptoa(5), 1, &loan) == 0);
	CHECK(loan->loan_count == 1);

	page = shmem_read_mapping_page(f->f_mapping, 5);
	CHECK(!IS_ERR(page));
	CHECK(&page->p_vmp != loan);
	CHECK(page->p_vmp.loan_count == 0);
	CHECK(page->p_vmp.wire_count == 1);
	va = kmap_local_page(page);
	CHECK(va[0] == 6 && va[PAGE_SIZE - 1] == 6);
	kunmap_local(va);
	put_page(page);
	CHECK(loan->loan_count == 1 && loan->uobject == NULL);
	va = kmap_local_page(container_of(loan, struct page, p_vmp));
	CHECK(va[0] == 6 && va[PAGE_SIZE - 1] == 6);
	kunmap_local(va);
	strlcpy(result, "ok", sizeof(result));
out:	if (loan != NULL)
		uvm_unloan(&loan, 1, UVM_LOAN_TOPAGE);
	if (f != NULL && !IS_ERR(f))
		fput(f);
}

/*
 * 15. A synchronous swap write (PGO_SYNCIO) completes once: the
 * vnode's count of writes in progress goes back to where it was, and
 * the slots read back what was written.
 */
static bool
pages_hold(struct vm_page **pgs, int n, const unsigned char *bytes)
{
	const unsigned char *va;
	int i, j;
	bool ok = true;

	va = (const unsigned char *)uvm_pagermapin(pgs, n,
	    UVMPAGER_MAPIN_WAITOK);
	for (i = 0; i < n; i++)
		for (j = 0; j < PAGE_SIZE; j++)
			if (va[i * PAGE_SIZE + j] != bytes[i])
				ok = false;
	uvm_pagermapout((vaddr_t)va, n);
	return ok;
}

static void
test_swap_sync(void)
{
	static const unsigned char bytes[2] = { 0x5a, 0xa5 };
	struct vm_page *pgs[2] = { NULL, NULL };
	unsigned char *va;
	int i, n = 2, slot = 0;

	if (uvmexp.swpages == 0) {
		strlcpy(result, "skip: no swap configured", sizeof(result));
		return;
	}
	slot = uvm_swap_alloc(&n, false);
	if (slot == 0) {
		strlcpy(result, "skip: no two free swap slots",
		    sizeof(result));
		return;
	}
	for (i = 0; i < 2; i++) {
		pgs[i] = uvm_pagealloc(NULL, 0, NULL, UVM_PGA_ZERO);
		CHECK(pgs[i] != NULL);
	}
	va = (unsigned char *)uvm_pagermapin(pgs, 2,
	    UVMPAGER_MAPIN_WAITOK | UVMPAGER_MAPIN_READ);
	memset(va, bytes[0], PAGE_SIZE);
	memset(va + PAGE_SIZE, bytes[1], PAGE_SIZE);
	uvm_pagermapout((vaddr_t)va, 2);

	/* A second completion panics on the count, or on its lock. */
	CHECK(uvm_swap_put(slot, pgs, 2, PGO_SYNCIO) == 0);

	/* Back, one page at a time, over zeroed pages. */
	for (i = 0; i < 2; i++) {
		uvm_pagezero(pgs[i]);
		atomic_inc_uint(&uvmexp.swpgonly);	/* swap_get's -1 */
		CHECK(uvm_swap_get(pgs[i], slot + i, PGO_SYNCIO) == 0);
	}
	CHECK(pages_hold(pgs, 2, bytes));
	strlcpy(result, "ok", sizeof(result));
out:	for (i = 0; i < 2; i++)
		if (pgs[i] != NULL)
			uvm_pagefree(pgs[i]);
	if (slot != 0)
		uvm_swap_free(slot, 2);
}

/* How many of the file's pages [from, to) have a swap copy.  */
static int
shmem_swapped(struct file *f, int from, int to)
{
	struct uvm_object *uobj = f->f_mapping->a_obj;
	int i, n = 0;

	rw_enter(uobj->vmobjlock, RW_READER);
	for (i = from; i < to; i++)
		if (uao_find_swslot(uobj, i) != 0)
			n++;
	rw_exit(uobj->vmobjlock);
	return n;
}

/*
 * Make the page daemon page the file out: deactivate its pages, then
 * hold free pages until none of the file's pages is resident (or time
 * runs out).  Returns the number still resident.
 */
#define	SHM_SWAP_SECONDS	120

static int
shmem_page_out(struct file *f, unsigned long *held)
{
	struct uvm_object *uobj = f->f_mapping->a_obj;
	struct pglist hoard;
	struct vm_page *pg;
	int start, resident = SHM_NPAGES;

	TAILQ_INIT(&hoard);
	*held = 0;
	rw_enter(uobj->vmobjlock, RW_WRITER);
	(*uobj->pgops->pgo_put)(uobj, 0, 0, PGO_DEACTIVATE | PGO_ALLPAGES);
	start = getticks();
	while (getticks() - start < SHM_SWAP_SECONDS * hz) {
		pg = uvm_pagealloc(NULL, 0, NULL, 0);
		if (pg != NULL) {
			TAILQ_INSERT_TAIL(&hoard, pg, pageq.queue);
			if (++*held % 4096 != 0)
				continue;
		} else
			kpause("hoard", false, 1, NULL);
		if ((resident = shmem_resident(f)) == 0)
			break;
	}
	while ((pg = TAILQ_FIRST(&hoard)) != NULL) {
		TAILQ_REMOVE(&hoard, pg, pageq.queue);
		uvm_pagefree(pg);
	}
	return resident;
}

/*
 * 11. shmem pages go to swap when unreferenced and come back intact.
 * Reading a page frees its own swap copy and no other page's; page 20
 * alone is read first.  Truncating paged-out pages frees their swap.
 */
static void
test_shmem_swap(void)
{
	struct file *f = NULL;
	unsigned long held;
	int i, b, r;

	if (uvmexp.swpages == 0) {
		strlcpy(result, "skip: no swap configured", sizeof(result));
		return;
	}
	f = shmem_file_setup("test", ptoa(SHM_NPAGES), EMPTY_VMA_FLAGS);
	CHECK(!IS_ERR(f));
	CHECK(shmem_fill(f) == 0);
	if ((r = shmem_page_out(f, &held)) != 0)
		FAIL("%d of %d pages still resident after %d s, %lu pages held",
		    r, SHM_NPAGES, SHM_SWAP_SECONDS, held);
	if ((r = shmem_swapped(f, 0, SHM_NPAGES)) != SHM_NPAGES) {
		char map[SHM_NPAGES + 1];

		for (i = 0; i < SHM_NPAGES; i++) {
			rw_enter(f->f_mapping->a_obj->vmobjlock, RW_READER);
			b = uao_find_swslot(f->f_mapping->a_obj, i);
			rw_exit(f->f_mapping->a_obj->vmobjlock);
			map[i] = b == 0 ? '0' : b < 0 ? '-' : 's';
		}
		map[SHM_NPAGES] = '\0';
		FAIL("paged out, but only %d with swap: %s", r, map);
	}

	b = shmem_byte(f, 20);
	if (b != 21)
		FAIL("page 20 came back from swap as %d", b);
	CHECK(shmem_swapped(f, 20, 21) == 0);	/* its own copy freed */
	CHECK(shmem_swapped(f, 0, 20) == 20);	/* nobody else's */
	for (i = 0; i < SHM_NPAGES; i++) {
		b = shmem_byte(f, i);
		if (b != i + 1)
			FAIL("page %d came back from swap as %d, not %d "
			    "(after page 20 was read)", i, b, i + 1);
	}
	CHECK(shmem_swapped(f, 0, SHM_NPAGES) == 0);

	/* Out again; truncate the first half while it is on swap.  */
	if ((r = shmem_page_out(f, &held)) != 0)
		FAIL("second page-out: %d pages still resident", r);
	CHECK(shmem_swapped(f, 0, SHM_NPAGES) == SHM_NPAGES);
	shmem_truncate_range(file_inode(f), 0, ptoa(SHM_NPAGES / 2) - 1);
	CHECK(shmem_swapped(f, 0, SHM_NPAGES / 2) == 0);
	CHECK(shmem_swapped(f, SHM_NPAGES / 2, SHM_NPAGES) == SHM_NPAGES / 2);
	for (i = 0; i < SHM_NPAGES; i++) {
		b = shmem_byte(f, i);
		if (b != (i < SHM_NPAGES / 2 ? 0 : i + 1))
			FAIL("page %d after truncation: %d", i, b);
	}
	strlcpy(result, "ok", sizeof(result));
out:	if (f != NULL && !IS_ERR(f))
		fput(f);
}

/*
 * 12. Reading with __GFP_DMA32 moves a page that is above 4GB below it,
 * keeping its contents.
 */
static void
test_shmem_dma32(void)
{
	struct file *f = NULL;
	struct folio *folio;
	const unsigned char *va;
	int i, high = 0;

	f = shmem_file_setup("test", ptoa(SHM_NPAGES), EMPTY_VMA_FLAGS);
	CHECK(!IS_ERR(f));
	CHECK(shmem_fill(f) == 0);
	for (i = 0; i < SHM_NPAGES; i++) {
		struct vm_page *pg;

		rw_enter(f->f_mapping->a_obj->vmobjlock, RW_READER);
		pg = uvm_pagelookup(f->f_mapping->a_obj, ptoa(i));
		if (pg != NULL && VM_PAGE_TO_PHYS(pg) >= DMA_BIT_MASK(32))
			high++;
		rw_exit(f->f_mapping->a_obj->vmobjlock);
	}
	mapping_set_gfp_mask(f->f_mapping, GFP_KERNEL | __GFP_DMA32);
	for (i = 0; i < SHM_NPAGES; i++) {
		folio = shmem_read_folio_gfp(f->f_mapping, i,
		    mapping_gfp_mask(f->f_mapping));
		CHECK(!IS_ERR(folio));
		if (ptoa((paddr_t)folio_pfn(folio)) + PAGE_SIZE - 1 >
		    DMA_BIT_MASK(32)) {
			folio_put(folio);
			FAIL("page %d above 4GB after a DMA32 read", i);
		}
		va = kmap_local_page(&folio->page);
		if (va[0] != i + 1 || va[PAGE_SIZE - 1] != i + 1) {
			kunmap_local(va);
			folio_put(folio);
			FAIL("page %d lost its contents moving below 4GB", i);
		}
		kunmap_local(va);
		folio_put(folio);
	}
	if (high == 0)
		strlcpy(result, "skip: no page was above 4GB to move",
		    sizeof(result));
	else
		strlcpy(result, "ok", sizeof(result));
out:	if (f != NULL && !IS_ERR(f))
		fput(f);
}

/*
 * 13. vmalloc memory is page-aligned and recognized (is_vmalloc_addr,
 * also inside it); kmalloc memory is not.  kvmalloc gives kmalloc memory
 * up to a page; beyond, a run of pages if one is free or else vmalloc
 * memory, and vmalloc memory past the longest run it tries for; kvfree
 * frees either; kvrealloc moves between them, keeping the contents.
 * vmalloc_to_page follows the mapping page by page.  A size that cannot
 * be had gives NULL, at once.
 */
static void
test_vmalloc(void)
{
	char *v = NULL, *k = NULL, *kv = NULL;
	paddr_t pa;
	unsigned i;

	v = vmalloc(3 * PAGE_SIZE + 100);
	CHECK(v != NULL);
	CHECK(((uintptr_t)v & (PAGE_SIZE - 1)) == 0);	/* page-aligned */
	CHECK(is_vmalloc_addr(v));
	CHECK(is_vmalloc_addr(v + 3 * PAGE_SIZE + 50));
	CHECK(vmalloc_size(v) == 4 * PAGE_SIZE);
	for (i = 0; i < 4; i++) {
		v[i * PAGE_SIZE] = (char)i;
		CHECK(pmap_extract(pmap_kernel(), (vaddr_t)v + ptoa(i), &pa));
		CHECK(page_to_phys(vmalloc_to_page(v + ptoa(i))) == pa);
	}
	vfree(v);
	v = NULL;

	v = vzalloc(PAGE_SIZE);
	CHECK(v != NULL && v[0] == 0 && v[PAGE_SIZE - 1] == 0);
	vfree(v);
	v = NULL;

	k = kmalloc(100, GFP_KERNEL);
	CHECK(k != NULL);
	CHECK(!is_vmalloc_addr(k));
	kvfree(k);
	k = NULL;

	kv = kvmalloc(64, GFP_KERNEL);
	CHECK(kv != NULL && !is_vmalloc_addr(kv));
	memset(kv, 'x', 64);
	kv = kvrealloc(kv, 5 * PAGE_SIZE, GFP_KERNEL);
	CHECK(kv != NULL);
	CHECK(kv[0] == 'x' && kv[63] == 'x');
	kv[5 * PAGE_SIZE - 1] = 'y';
	kvfree(kv);
	kv = NULL;

	/* A free run of pages, or vmalloc memory: either is right. */
	kv = kvmalloc(2 * PAGE_SIZE, GFP_KERNEL);
	CHECK(kv != NULL);
	kv[2 * PAGE_SIZE - 1] = 'y';
	kvfree(kv);
	kv = NULL;
	/* Past the longest run it tries for: vmalloc memory. */
	kv = kvmalloc(4UL * 1024 * 1024 + PAGE_SIZE, GFP_KERNEL);
	CHECK(kv != NULL && is_vmalloc_addr(kv));
	kvfree(kv);
	kv = NULL;
	kv = kvmalloc(2 * PAGE_SIZE, GFP_NOWAIT);	/* cannot sleep */
	CHECK(kv == NULL || !is_vmalloc_addr(kv));
	kvfree(kv);
	kv = NULL;

	k = kmalloc(KMALLOC_MAX_SIZE, GFP_KERNEL);
	CHECK(k != NULL);
	kfree(k);
	k = kmalloc(KMALLOC_MAX_SIZE + 1, GFP_KERNEL);
	CHECK(k == NULL);
	k = kmalloc(SIZE_MAX, GFP_KERNEL);
	CHECK(k == NULL);
	k = kmalloc_array(UINT_MAX, sizeof(uint32_t), GFP_KERNEL);
	CHECK(k == NULL);
	v = vmalloc(ptoa((unsigned long)physmem));
	CHECK(v == NULL);
	v = vmalloc(ULONG_MAX);
	CHECK(v == NULL);
	kv = kvmalloc(ptoa((unsigned long)physmem), GFP_KERNEL);
	CHECK(kv == NULL);
	strlcpy(result, "ok", sizeof(result));
out:	vfree(v);
	kfree(k);
	kvfree(kv);
}

/*
 * 16. Any address in a vmap or ioremap mapping is a vmalloc address, by
 * which i915 decides whether to vunmap.  A mapping made with
 * VM_MAP_PUT_PAGES owns the array and the page references: vfree puts
 * them.
 */
static void
test_vmap_owned(void)
{
	struct file *f;
	struct page **pgs = NULL, *mine[3] = { NULL, NULL, NULL };
	volatile char *io;
	char *va;
	bool known;
	unsigned i;

	f = shmem_file_setup("vmap_owned", ptoa(3), EMPTY_VMA_FLAGS);
	if (IS_ERR(f)) {
		strlcpy(result, "no shmem file", sizeof(result));
		return;
	}
	pgs = kvmalloc_array(3, sizeof(pgs[0]), GFP_KERNEL);
	CHECK(pgs != NULL);
	for (i = 0; i < 3; i++) {
		struct page *pg = shmem_read_mapping_page(f->f_mapping, i);

		CHECK(!IS_ERR(pg));
		pgs[i] = mine[i] = pg;
	}
	va = vmap(pgs, 3, VM_MAP, PAGE_KERNEL);
	CHECK(va != NULL);
	known = is_vmalloc_addr(va) && is_vmalloc_addr(va + ptoa(3) - 1);
	vunmap(va);
	CHECK(known);
	CHECK(!is_vmalloc_addr(va));

	io = ioremap(IOAPIC_PA, PAGE_SIZE);
	CHECK(io != NULL);
	known = is_vmalloc_addr(__UNVOLATILE(io));
	iounmap(io);
	CHECK(known);

	/* A second reference each, for the mapping to own.  */
	for (i = 0; i < 3; i++)
		get_page(mine[i]);
	va = vmap(pgs, 3, VM_MAP_PUT_PAGES, PAGE_KERNEL);
	CHECK(va != NULL);
	pgs = NULL;		/* the mapping's now */
	memset(va, 0, ptoa(3));
	for (i = 0; i < 3; i++)
		CHECK(mine[i]->p_vmp.wire_count == 2);
	vfree(va);
	for (i = 0; i < 3; i++)
		CHECK(mine[i]->p_vmp.wire_count == 1);
	strlcpy(result, "ok", sizeof(result));
out:	kvfree(pgs);
	for (i = 0; i < 3; i++)
		if (mine[i] != NULL)
			put_page(mine[i]);
	fput(f);
}

/*
 * 17. A thread holding a tasklet's lock with bottom halves off is not
 * preempted by that tasklet on its CPU, where it would spin for the
 * lock forever.
 */
static volatile unsigned bh_ran;

static void
bh_tasklet(struct tasklet_struct *t __unused)
{

	atomic_inc_uint(&bh_ran);
}

static void
test_bh_disable(void)
{
	static struct tasklet_struct t;
	static spinlock_t lock;
	unsigned during, i;
	bool locked, off;

	bh_ran = 0;
	tasklet_setup(&t, bh_tasklet);
	spin_lock_init(&lock);

	for (i = 0; i < 100; i++) {
		local_bh_disable();
		local_bh_disable();
		locked = tasklet_trylock(&t);
		tasklet_hi_schedule(&t);
		local_bh_enable();
		udelay(10);
		during = bh_ran;
		if (locked)
			tasklet_unlock(&t);
		local_bh_enable();	/* it runs here */
		CHECK(locked);
		CHECK(during == i);
		CHECK(bh_ran == i + 1);
	}

	CHECK(!irqs_disabled());
	local_bh_disable();
	off = irqs_disabled();
	local_bh_enable();
	CHECK(!off);
	spin_lock(&lock);
	off = irqs_disabled();
	spin_unlock(&lock);
	CHECK(off);
	local_irq_disable();
	off = irqs_disabled();
	local_irq_enable();
	CHECK(off);
	CHECK(!irqs_disabled());
	strlcpy(result, "ok", sizeof(result));
out:	tasklet_kill(&t);
}

/*
 * Pages of the calling process (linux_gup.c), in memory mapped here for it.
 * What keeps such pages in every case is uvm_pin(9)'s business, and tested
 * in t_uvm_pin.
 */
static u_long
gup_charged(void)
{

	return uid_find(kauth_cred_geteuid(curlwp->l_cred))->ui_pincnt;
}

static void
test_gup(void)
{
	const unsigned int npages = 6;
	const vsize_t size = ptoa(npages);
	struct mm_struct *const mm = current->mm;
	struct vm_map *const map = &mm->vm_map;
	const u_long before = gup_charged(), orphaned = uvm_pin_orphaned;
	struct page *upages[6], *again[6];
	uint64_t v;
	uint64_t *p;
	vaddr_t va;
	long n = 0, m = 0;
	unsigned int i;
	bool mapped = false;

	va = curproc->p_emul->e_vm_default_addr(curproc,
	    (vaddr_t)mm->vm_daddr, size, map->flags & VM_MAP_TOPDOWN);
	CHECK(uvm_map(map, &va, size, NULL, UVM_UNKNOWN_OFFSET, 0,
	    UVM_MAPFLAG(UVM_PROT_RW, UVM_PROT_RW, UVM_INH_COPY,
	    UVM_ADV_NORMAL, UVM_FLAG_COPYONW)) == 0);
	mapped = true;
	for (i = 0; i < npages; i++) {
		v = i + 100;
		CHECK(copyout(&v, (void *)(va + ptoa(i)), sizeof(v)) == 0);
	}

	/* Without the lock, to write.  */
	n = pin_user_pages_fast(va, npages, FOLL_WRITE | FOLL_LONGTERM,
	    upages);
	CHECK(n == npages);
	CHECK(gup_charged() == before + npages);
	for (i = 0; i < npages; i++) {
		p = kmap_local_page(upages[i]);
		v = *p;
		*p = i + 200;
		kunmap_local(p);
		CHECK(v == i + 100);
		CHECK(copyin((void *)(va + ptoa(i)), &v, sizeof(v)) == 0);
		CHECK(v == i + 200);
	}

	/* With it, to read; and references to one of them.  */
	mmap_read_lock(mm);
	m = get_user_pages(va + 8, npages, 0, again);
	mmap_read_unlock(mm);
	CHECK(m == npages);
	CHECK(memcmp(upages, again, sizeof(upages)) == 0);
	CHECK(upages[0]->p_vmp.pin_count == 2);
	get_page(again[0]);
	CHECK(upages[0]->p_vmp.pin_count == 3);
	CHECK(gup_charged() == before + 2 * npages);
	put_page(again[0]);
	set_page_dirty(again[0]);
	release_pages(again, m);
	m = 0;
	CHECK(upages[0]->p_vmp.pin_count == 1);
	CHECK(gup_charged() == before + npages);

	/* As much as there is, and an error where there is nothing.  */
	uvm_unmap(map, va + ptoa(4), va + size);
	m = pin_user_pages_fast(va, npages, FOLL_LONGTERM, again);
	CHECK(m == 4);
	CHECK(gup_charged() == before + npages + 4);
	unpin_user_pages(again, m);
	m = 0;
	CHECK(pin_user_pages_fast(va + ptoa(4), 1, 0, again) == -EFAULT);
	mmap_read_lock(mm);
	n = pin_user_pages(va + ptoa(5), 1, 0, again);
	mmap_read_unlock(mm);
	m = n;
	n = npages;
	CHECK(m == -EFAULT);
	m = 0;
	CHECK(pin_user_pages_fast(va, 1, 0x40000000, again) == -EINVAL);
	CHECK(pin_user_pages_fast(va, 0, 0, again) == 0);
	CHECK(gup_charged() == before + npages);

	/* The memory goes first.  */
	uvm_unmap(map, va, va + ptoa(4));
	mapped = false;
	CHECK(upages[0]->p_vmp.uanon == NULL);
	CHECK(uvm_pin_orphaned >= orphaned + npages);
	p = kmap_local_page(upages[3]);
	v = *p;
	kunmap_local(p);
	CHECK(v == 203);
	unpin_user_page(upages[0]);
	unpin_user_pages_dirty_lock(upages + 1, npages - 1, true);
	n = 0;
	CHECK(gup_charged() == before);
	strlcpy(result, "ok", sizeof(result));
out:	if (n > 0)
		unpin_user_pages(upages, n);
	if (m > 0)
		unpin_user_pages(again, m);
	if (mapped)
		uvm_unmap(map, va, va + size);
}

/*
 * 19. A buffer on the process's memory, as amdgpu has it: an interval
 * notifier, hmm_range_fault, a table mapped for DMA; and when the buffer is
 * freed the notifier goes first, and the mapping when the device is idle.
 */
#define	UPTR_NPAGES	6

struct uptr {
	struct mmu_interval_notifier	u_mni;
	struct mutex			u_lock;
	struct sg_table			u_sgt;
	struct dma_fence		u_fence;
	struct work_struct		u_delete;
	unsigned int			u_calls;
	enum mmu_notifier_event		u_event;
	unsigned long			u_start, u_end;
};

static const char *
uptr_name(struct dma_fence *fence)
{

	return "userptr";
}

static const struct dma_fence_ops uptr_fence_ops = {
	.get_driver_name = uptr_name,
	.get_timeline_name = uptr_name,
};

static bool
uptr_invalidate(struct mmu_interval_notifier *mni,
    const struct mmu_notifier_range *range, unsigned long seq)
{
	struct uptr *const u = container_of(mni, struct uptr, u_mni);

	mutex_lock(&u->u_lock);
	mmu_interval_set_seq(mni, seq);
	u->u_calls++;
	u->u_event = range->event;
	u->u_start = range->start;
	u->u_end = range->end;
	mutex_unlock(&u->u_lock);
	return true;
}

static const struct mmu_interval_notifier_ops uptr_ops = {
	.invalidate = uptr_invalidate,
};

/* TTM's delayed delete.  */
static void
uptr_delete(struct work_struct *work)
{
	struct uptr *const u = container_of(work, struct uptr, u_delete);

	(void)dma_fence_wait(&u->u_fence, false);
	dma_unmap_sgtable(&dev, &u->u_sgt, DMA_BIDIRECTIONAL, 0);
	sg_free_table(&u->u_sgt);
}

static int
uptr_fault(struct uptr *u, unsigned long va, unsigned long req,
    unsigned long seq, unsigned long *pfns)
{
	struct hmm_range range = {
		.notifier = &u->u_mni,
		.notifier_seq = seq,
		.start = va,
		.end = va + ptoa(UPTR_NPAGES),
		.hmm_pfns = pfns,
		.default_flags = req,
	};
	int ret;

	mmap_read_lock(u->u_mni.mm);
	ret = hmm_range_fault(&range);
	mmap_read_unlock(u->u_mni.mm);
	return ret;
}

static int
uptr_map(struct uptr *u, const unsigned long *pfns, struct page **pgs)
{
	int ret;

	for (unsigned int i = 0; i < UPTR_NPAGES; i++)
		pgs[i] = hmm_pfn_to_page(pfns[i]);
	ret = sg_alloc_table_from_pages(&u->u_sgt, pgs, UPTR_NPAGES, 0,
	    ptoa(UPTR_NPAGES), GFP_KERNEL);
	if (ret != 0)
		return ret;
	ret = dma_map_sgtable(&dev, &u->u_sgt, DMA_BIDIRECTIONAL, 0);
	if (ret != 0)
		sg_free_table(&u->u_sgt);
	return ret;
}

/*
 * How far memory is mapped without a hole from va on, at most to end, as
 * i915 asks it; *np: in how many VMAs.
 */
static vaddr_t
uptr_walk(struct mm_struct *mm, vaddr_t va, vaddr_t end, unsigned *np)
{
	VMA_ITERATOR(vmi, mm, va);
	struct vm_area_struct *vma;

	*np = 0;
	mmap_read_lock(mm);
	for_each_vma_range(vmi, vma, end) {
		if (vma->vm_start > va ||
		    (vma->vm_flags & (VM_PFNMAP | VM_MIXEDMAP)) != 0)
			break;
		va = vma->vm_end;
		++*np;
	}
	mmap_read_unlock(mm);
	return MIN(va, end);
}

static void
test_userptr(void)
{
	static spinlock_t fence_lock;
	const vsize_t size = ptoa(UPTR_NPAGES);
	const unsigned long rw = HMM_PFN_REQ_FAULT | HMM_PFN_REQ_WRITE;
	struct mm_struct *const mm = current->mm;
	struct vm_map *const map = &mm->vm_map;
	const u_long orphaned = uvm_pin_orphaned, mirrored = uvm_mirrored;
	unsigned long pfns[UPTR_NPAGES], seq;
	struct page *pgs[UPTR_NPAGES];
	struct vm_area_struct *vma;
	struct pglist others;
	struct vm_page *pg;
	struct uptr *u;
	uint64_t v, *p;
	vaddr_t va = 0;
	unsigned int i;
	bool mapped = false, inserted = false, dma = false, fence = false;
	bool have, reused;

	u = kzalloc(sizeof(*u), GFP_KERNEL);
	mutex_init(&u->u_lock);
	INIT_WORK(&u->u_delete, uptr_delete);
	spin_lock_init(&fence_lock);
	CHECK(dev_setup() == 0);
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(64)) == 0);

	va = curproc->p_emul->e_vm_default_addr(curproc,
	    (vaddr_t)mm->vm_daddr, size, map->flags & VM_MAP_TOPDOWN);
	CHECK(uvm_map(map, &va, size, NULL, UVM_UNKNOWN_OFFSET, 0,
	    UVM_MAPFLAG(UVM_PROT_RW, UVM_PROT_RW, UVM_INH_COPY,
	    UVM_ADV_NORMAL, UVM_FLAG_COPYONW)) == 0);
	mapped = true;
	for (i = 0; i < UPTR_NPAGES; i++) {
		v = i + 100;
		CHECK(copyout(&v, (void *)(va + ptoa(i)), sizeof(v)) == 0);
	}
	mmap_read_lock(mm);
	vma = vma_lookup(mm, va + 8);
	have = vma != NULL && vma->vm_start <= va &&
	    vma->vm_end >= va + size && vma->vm_file == NULL;
	mmap_read_unlock(mm);
	CHECK(have);
	CHECK(uptr_walk(mm, va, va + size, &i) == va + size);
	CHECK(i == 1);
	CHECK(uptr_walk(mm, va, va, &i) == va && i == 0);

	/* The pages are the process's, and stay so.  */
	CHECK(mmu_interval_notifier_insert(&u->u_mni, mm, va, size,
	    &uptr_ops) == 0);
	inserted = true;
	seq = mmu_interval_read_begin(&u->u_mni);
	CHECK(uptr_fault(u, va, rw, seq, pfns) == 0);
	CHECK(uvm_mirrored == mirrored + UPTR_NPAGES);
	for (i = 0; i < UPTR_NPAGES; i++) {
		CHECK((pfns[i] & HMM_PFN_FLAGS) ==
		    (HMM_PFN_VALID | HMM_PFN_WRITE));
		p = kmap_local_page(hmm_pfn_to_page(pfns[i]));
		v = *p;
		*p = i + 200;
		kunmap_local(p);
		CHECK(v == i + 100);
		CHECK(copyin((void *)(va + ptoa(i)), &v, sizeof(v)) == 0);
		CHECK(v == i + 200);
	}
	CHECK(uptr_map(u, pfns, pgs) == 0);
	dma = true;
	CHECK(!mmu_interval_read_retry(&u->u_mni, seq));
	CHECK(u->u_calls == 0);

	/* A change calls, and what was got before it is out of date.  */
	CHECK(uvm_map_protect(map, va, va + PAGE_SIZE, VM_PROT_READ,
	    false) == 0);
	CHECK(u->u_calls == 1);
	CHECK(u->u_event == MMU_NOTIFY_PROTECTION_VMA);
	CHECK(u->u_start == va && u->u_end == va + PAGE_SIZE);
	CHECK(uptr_walk(mm, va, va + size, &i) == va + size);
	CHECK(i == 2);
	CHECK(mmu_interval_read_retry(&u->u_mni, seq));
	CHECK(uptr_fault(u, va, rw, seq, pfns) == -EBUSY);
	dma_unmap_sgtable(&dev, &u->u_sgt, DMA_BIDIRECTIONAL, 0);
	sg_free_table(&u->u_sgt);
	dma = false;

	seq = mmu_interval_read_begin(&u->u_mni);
	CHECK(uptr_fault(u, va, rw, seq, pfns) == -EFAULT);
	CHECK(uptr_fault(u, va, HMM_PFN_REQ_FAULT, seq, pfns) == 0);
	CHECK(uvm_map_protect(map, va, va + PAGE_SIZE, UVM_PROT_RW,
	    false) == 0);
	seq = mmu_interval_read_begin(&u->u_mni);
	CHECK(uptr_fault(u, va, rw, seq, pfns) == 0);
	CHECK(uptr_map(u, pfns, pgs) == 0);
	dma = true;

	/* The buffer is freed while the device is at work.  */
	dma_fence_init(&u->u_fence, &uptr_fence_ops, &fence_lock, 1, 1);
	fence = true;
	mmu_interval_notifier_remove(&u->u_mni);
	inserted = false;
	dma = false;
	schedule_work(&u->u_delete);
	i = u->u_calls;
	uvm_unmap(map, va, va + size);
	mapped = false;
	CHECK(u->u_calls == i);
	CHECK(uptr_walk(mm, va, va + size, &i) == va && i == 0);

	/* Nobody else gets the pages.  */
	reused = false;
	TAILQ_INIT(&others);
	CHECK(uvm_pglistalloc(ptoa(4096), 0, ~(paddr_t)0, 0, 0, &others,
	    4096, 1) == 0);
	TAILQ_FOREACH(pg, &others, pageq.queue) {
		for (i = 0; i < UPTR_NPAGES; i++)
			reused |= pg == &pgs[i]->p_vmp;
	}
	uvm_pglistfree(&others);
	CHECK(!reused);
	for (i = 0; i < UPTR_NPAGES; i++) {
		CHECK(pgs[i]->p_vmp.pin_count == 1);
		CHECK(pgs[i]->p_vmp.uanon == NULL);
		p = kmap_local_page(pgs[i]);
		v = *p;
		kunmap_local(p);
		CHECK(v == i + 200);
	}
	CHECK(uvm_pin_orphaned >= orphaned + UPTR_NPAGES);

	/* Until it is idle.  */
	dma_fence_signal(&u->u_fence);
	fence = false;
	flush_work(&u->u_delete);
	for (i = 0; i < UPTR_NPAGES; i++)
		CHECK(pgs[i]->p_vmp.pin_count == 0);
	CHECK(uvm_mirrored == mirrored);
	strlcpy(result, "ok", sizeof(result));
out:	if (fence) {
		dma_fence_signal(&u->u_fence);
		flush_work(&u->u_delete);
	}
	if (inserted)
		mmu_interval_notifier_remove(&u->u_mni);
	if (dma) {
		dma_unmap_sgtable(&dev, &u->u_sgt, DMA_BIDIRECTIONAL, 0);
		sg_free_table(&u->u_sgt);
	}
	if (mapped)
		uvm_unmap(map, va, va + size);
	linux_dma_fini(&dev);
	mutex_destroy(&u->u_lock);
	kfree(u);
}

static int
run_test(int n)
{

	strlcpy(result, "not run", sizeof(result));
	switch (n) {
	case 1:	test_masks();		break;
	case 2:	test_single();		break;
	case 3:	test_table();		break;
	case 4:	test_map_table();	break;
	case 5:	test_coherent();	break;
	case 6:	test_pages();		break;
	case 7:	test_page_fields();	break;
	case 8:	test_vmap();		break;
	case 9:	test_ioremap();		break;
	case 10: test_shmem();		break;
	case 11: test_shmem_swap();	break;
	case 12: test_shmem_dma32();	break;
	case 13: test_vmalloc();	break;
	case 14: test_shmem_loaned();	break;
	case 15: test_swap_sync();	break;
	case 16: test_vmap_owned();	break;
	case 17: test_bh_disable();	break;
	case 18: test_gup();		break;
	case 19: test_userptr();	break;
	default: return EINVAL;
	}
	return 0;
}

/*
 * mmap of Linux files (linux_mmap.c): kern.linux_mm_test.mmapfd and
 * .mmapfd_remap each create a Linux file in the reading process and
 * return its descriptor.  Its 8 pages hold the bytes 'a' + i; page 7
 * is write-combining.  The fault handler (mmapfd) behaves:
 *	page 2	also enters page 3 (prefault)
 *	page 5	first fault: mmap_read_unlock + VM_FAULT_RETRY
 *	page 6	first fault: VM_FAULT_NOPAGE without entering anything
 *	>= 8	VM_FAULT_SIGBUS
 * The _remap file enters all pages at mmap time (remap_pfn_range).
 * Writing page i to .mmap_revoke "moves" it (or all pages, for -1):
 * later faults map a second set of pages holding 'A' + i, and
 * unmap_mapping_range revokes the old mappings.
 * .mmap_stats counts what happened; .ptebits takes a user address of
 * the reading process and gives its cache mode (0 write-back,
 * 1 write-combining, 2 other, -1 not mapped).
 */
#define	MT_NPAGES	8

struct mt_file {
	struct page	*mf_pages[MT_NPAGES];
	struct page	*mf_moved[MT_NPAGES];	/* 'A' + i */
	bool		mf_ismoved[MT_NPAGES];
	struct address_space *mf_mapping;
	bool		mf_remap;
	bool		mf_retried;
	bool		mf_nopaged;
};

static volatile unsigned mt_live;
static struct mt_file *mt_cur;		/* the latest test file */
static volatile unsigned mt_orphans;
static volatile unsigned mt_mmaps, mt_opens, mt_closes, mt_faults,
    mt_retries, mt_nopages, mt_prefaults, mt_releases;
static char mt_stats[160];

static void
mt_vm_open(struct vm_area_struct *vma)
{
	atomic_inc_uint(&mt_opens);
}

/* As TTM's ttm_bo_vm_close: the VMA's private data is gone after it.  */
static void
mt_vm_close(struct vm_area_struct *vma)
{
	atomic_inc_uint(&mt_closes);
	vma->vm_private_data = NULL;
}

static vm_fault_t
mt_vm_fault(struct vm_fault *vmf)
{
	struct mt_file *mf = vmf->vma->vm_private_data;
	pgoff_t i = vmf->pgoff;
	vm_fault_t ret;

	atomic_inc_uint(&mt_faults);
	if (mf == NULL) {		/* faulted after its ->close */
		atomic_inc_uint(&mt_orphans);
		return VM_FAULT_SIGBUS;
	}
	if (i >= MT_NPAGES)
		return VM_FAULT_SIGBUS;
	if (i == 5 && !mf->mf_retried) {
		mf->mf_retried = true;
		atomic_inc_uint(&mt_retries);
		mmap_read_unlock(vmf->vma->vm_mm);
		return VM_FAULT_RETRY;
	}
	if (i == 6 && !mf->mf_nopaged) {
		mf->mf_nopaged = true;
		atomic_inc_uint(&mt_nopages);
		return VM_FAULT_NOPAGE;
	}
	ret = vmf_insert_pfn(vmf->vma, vmf->address,
	    page_to_pfn(mf->mf_ismoved[i] ? mf->mf_moved[i] :
		mf->mf_pages[i]));
	if (i == 2 && !(ret & VM_FAULT_ERROR)) {
		atomic_inc_uint(&mt_prefaults);
		(void)vmf_insert_pfn(vmf->vma, vmf->address + PAGE_SIZE,
		    page_to_pfn(mf->mf_ismoved[3] ? mf->mf_moved[3] :
			mf->mf_pages[3]));
	}
	return ret;
}

static const struct vm_operations_struct mt_vm_ops = {
	.open = mt_vm_open,
	.close = mt_vm_close,
	.fault = mt_vm_fault,
};

static int
mt_mmap(struct file *file, struct vm_area_struct *vma)
{
	struct mt_file *mf = file->private_data;
	unsigned long i;
	int error;

	if (vma_is_cow_mapping(vma))
		return -EINVAL;
	atomic_inc_uint(&mt_mmaps);
	mf->mf_mapping = vma->vm_file->f_mapping;
	vma->vm_ops = &mt_vm_ops;
	vma->vm_private_data = mf;
	vm_flags_set(vma, VM_IO | VM_DONTEXPAND | VM_DONTDUMP);
	if (!mf->mf_remap)
		return 0;
	for (i = 0; i < vma_pages(vma) && vma->vm_pgoff + i < MT_NPAGES; i++) {
		error = remap_pfn_range(vma, vma->vm_start + ptoa(i),
		    page_to_pfn(mf->mf_pages[vma->vm_pgoff + i]), PAGE_SIZE,
		    vma->vm_page_prot);
		if (error)
			return error;
	}
	return 0;
}

static int
mt_release(struct inode *inode, struct file *file)
{
	struct mt_file *mf = file->private_data;
	int i;

	set_pages_array_wb(&mf->mf_pages[MT_NPAGES - 1], 1);
	for (i = 0; i < MT_NPAGES; i++) {
		__free_page(mf->mf_pages[i]);
		__free_page(mf->mf_moved[i]);
	}
	if (mt_cur == mf)
		mt_cur = NULL;
	kfree(mf);
	atomic_inc_uint(&mt_releases);
	atomic_dec_uint(&mt_live);
	return 0;
}

static const struct file_operations mt_fops = {
	.mmap = mt_mmap,
	.release = mt_release,
};

static int
mt_newfd(bool remap)
{
	struct mt_file *mf;
	int i, fd;

	mf = kzalloc(sizeof(*mf), GFP_KERNEL);
	mf->mf_remap = remap;
	for (i = 0; i < MT_NPAGES; i++) {
		mf->mf_pages[i] = alloc_page(GFP_KERNEL);
		memset(page_address(mf->mf_pages[i]), 'a' + i, PAGE_SIZE);
		mf->mf_moved[i] = alloc_page(GFP_KERNEL);
		memset(page_address(mf->mf_moved[i]), 'A' + i, PAGE_SIZE);
	}
	if (set_pages_array_wc(&mf->mf_pages[MT_NPAGES - 1], 1) != 0)
		printf("mt_newfd: set_pages_array_wc failed\n");
	mt_orphans = 0;
	mt_mmaps = mt_opens = mt_closes = mt_faults = mt_retries =
	    mt_nopages = mt_prefaults = mt_releases = 0;
	atomic_inc_uint(&mt_live);
	mt_cur = mf;
	fd = anon_inode_getfd("mt", &mt_fops, mf, O_RDWR);
	if (fd < 0) {
		mt_release(NULL, &(struct file){ .private_data = mf });
		return -1;
	}
	return fd;
}

static int
sysctl_mmapfd(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int fd;

	if (newp != NULL)
		return EPERM;
	fd = mt_newfd(rnode->sysctl_data == (void *)1);
	if (fd < 0)
		return ENOMEM;
	node.sysctl_data = &fd;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
sysctl_mmap_stats(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;

	snprintf(mt_stats, sizeof(mt_stats),
	    "mmaps %u opens %u closes %u faults %u retries %u nopages %u "
	    "prefaults %u releases %u orphans %u", mt_mmaps, mt_opens,
	    mt_closes, mt_faults, mt_retries, mt_nopages, mt_prefaults,
	    mt_releases, mt_orphans);
	node.sysctl_data = mt_stats;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
sysctl_mmap_revoke(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mt_file *mf = mt_cur;
	int i = 0, k, error;

	node.sysctl_data = &i;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (mf == NULL || mf->mf_mapping == NULL)
		return ENOENT;
	if (i == -1) {
		for (k = 0; k < MT_NPAGES; k++)
			mf->mf_ismoved[k] = true;
		unmap_mapping_range(mf->mf_mapping, 0, 0, 1);
	} else if (i >= 0 && i < MT_NPAGES) {
		mf->mf_ismoved[i] = true;
		unmap_mapping_range(mf->mf_mapping, ptoa(i), PAGE_SIZE, 1);
	} else
		return EINVAL;
	return 0;
}

static int64_t mt_ptebits = -1;

static int
sysctl_ptebits(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int64_t va = 0;
	int error;

	node.sysctl_data = &va;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL) {
		if (newp == NULL) {
			node.sysctl_data = &mt_ptebits;
			return sysctl_lookup(SYSCTLFN_CALL(&node));
		}
		return error;
	}
	if (!pmap_extract(vm_map_pmap(&curproc->p_vmspace->vm_map),
		(vaddr_t)va, NULL))
		mt_ptebits = -1;
	else {
		pt_entry_t bits = *vtopte((vaddr_t)va) &
		    (PTE_PWT | PTE_PCD | PTE_PAT);

		mt_ptebits = bits == pmap_pat_flags(PMAP_WRITE_BACK) ? 0 :
		    bits == pmap_pat_flags(PMAP_WRITE_COMBINE) ? 1 : 2;
	}
	return 0;
}

static kmutex_t run_lock;

static int
sysctl_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int n = 0, error;

	node.sysctl_data = &n;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	error = run_test(n);
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, linux_mm_tester, "drmkms_linux");

static int
linux_mm_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		strlcpy(result, "not run", sizeof(result));
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "linux_mm_test",
		    SYSCTL_DESCR("Linux DMA API tests"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_INT, "run", SYSCTL_DESCR("Run test N"),
			    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
			    SYSCTL_DESCR("Outcome"),
			    NULL, 0, result, sizeof(result), CTL_CREATE,
			    CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_INT, "mmapfd",
			    SYSCTL_DESCR("New mmap test file (fault)"),
			    sysctl_mmapfd, 0, (void *)0, 0, CTL_CREATE,
			    CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_INT, "mmapfd_remap",
			    SYSCTL_DESCR("New mmap test file (remap)"),
			    sysctl_mmapfd, 0, (void *)1, 0, CTL_CREATE,
			    CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_STRING, "mmap_stats",
			    SYSCTL_DESCR("mmap test counters"),
			    sysctl_mmap_stats, 0, NULL, 0, CTL_CREATE,
			    CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_INT, "mmap_revoke",
			    SYSCTL_DESCR("Move page N (-1: all) and revoke"),
			    sysctl_mmap_revoke, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_QUAD, "ptebits",
			    SYSCTL_DESCR("Cache mode of a user address"),
			    sysctl_ptebits, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error) {
			sysctl_teardown(&clog);
			mutex_destroy(&run_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		if (mt_live != 0) {	/* test files still open */
			tester_reopen();
			return EBUSY;
		}
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
