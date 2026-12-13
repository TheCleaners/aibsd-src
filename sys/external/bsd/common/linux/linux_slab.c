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
 * kmalloc above a page: physically contiguous memory, as Linux's.
 *
 * kmem's size classes stop at a page, and a pool never splits an item
 * across its pages, so kmalloc memory up to a page is physically
 * contiguous already.  Beyond a page kmem gives memory that is only
 * virtually contiguous, which a driver describing the buffer to a
 * device with one scatterlist entry gets wrong.  Such allocations are
 * runs of physically contiguous pages here instead, page-aligned as on
 * Linux, with no header in front: a page-aligned kmalloc pointer is
 * always a run (a header allocation never is), and a run's size is
 * kept in a tree by address.
 *
 * Taking a new run (uvm_pglistalloc) can sleep and stops every CPU's
 * page cache with cross-calls, so it is done only for callers that may
 * sleep.  Freed runs go to a cache by page count, bounded by a share
 * of RAM, which serves any caller, interrupts included; drivers
 * reallocate the same sizes over and over, so new runs are rare.  A
 * cache nothing was taken from for five seconds is given back.
 * NetBSD does not compact memory, so a long free run can be missing
 * after long uptimes: after a failed search no new run is tried for a
 * while (doubling up to ten seconds, reset by a success), so as not to
 * scan all of RAM with the free lists held on every call.  Without a
 * run, kmalloc falls back to kmem memory with a header, as before:
 * correct for the CPU; the virtio bridge walks it page by page and
 * dma_map_sg refuses it.  Counters: vmstat -e, "linux kmalloc".
 *
 * A run is seen through the direct map where all RAM is mapped (amd64,
 * aarch64) and mapped page by page elsewhere.  Giving pages back needs
 * thread context and, without the direct map, the kernel_map lock, so
 * a run that does not go to the cache is given back from a workqueue
 * when the caller is in interrupt context or there is no direct map;
 * the work item is stored in the run itself.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/cpu.h>
#include <sys/evcnt.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/queue.h>
#include <sys/rbtree.h>
#include <sys/workqueue.h>

#include <uvm/uvm_extern.h>
#include <uvm/uvm_page.h>

#include <linux/slab.h>

#ifdef _RUMPKERNEL

/*
 * A rump kernel has no physical pages to gather (no uvm_pglistalloc),
 * and its kmem is the host's malloc, which gives no alignment that
 * could tell a run from header memory: kmalloc above a page takes kmem
 * memory with a header there, and linux_kmalloc_is_run is false.
 */
void *
linux_kmalloc_large(size_t size, int kmflags, bool zero)
{
	struct linux_malloc *lm;

	lm = zero ? kmem_intr_zalloc(LINUX_KMALLOC_TOTAL(lm, size), kmflags) :
	    kmem_intr_alloc(LINUX_KMALLOC_TOTAL(lm, size), kmflags);
	if (lm == NULL)
		return NULL;
	lm->lm_size = size;
	return lm + 1;
}

void *
linux_kmalloc_run(size_t size __unused, bool zero __unused)
{

	return NULL;
}

void
linux_kfree_run(const void *p)
{

	panic("linux_kfree_run(%p) in a rump kernel", p);
}

size_t
linux_kmalloc_run_size(const void *p)
{

	panic("linux_kmalloc_run_size(%p) in a rump kernel", p);
}

void
linux_kmalloc_fini(void)
{
}

#else	/* !_RUMPKERNEL */

#if (defined(__x86_64__) && defined(__HAVE_DIRECT_MAP)) || \
    defined(__aarch64__)
#define	LINUX_KMALLOC_DIRECT	1	/* all RAM is direct-mapped */
#endif

#define	LK_NCLASS	128		/* runs up to 128 pages are cached */

struct lkrun {
	struct rb_node		lr_node;	/* in use, by address */
	LIST_ENTRY(lkrun)	lr_cache;	/* cached, by page count */
	vaddr_t			lr_va;
	size_t			lr_size;	/* asked for: ksize */
	size_t			lr_npages;
};

struct lkdefer {				/* stored in the run */
	struct work	ld_work;
	struct lkrun	*ld_run;
};

static ONCE_DECL(lk_once);
static volatile bool lk_ready;
static kmutex_t lk_lock;
static struct rb_tree lk_tree;			/* lk_lock */
static LIST_HEAD(, lkrun) lk_cache[LK_NCLASS + 1]; /* lk_lock */
static size_t lk_cached, lk_cachemax;		/* pages; lk_lock */
static struct workqueue *lk_wq;
static volatile unsigned lk_pending;
static volatile int lk_failtick, lk_backoff;	/* ticks; races harmless */
static struct callout lk_trim_ch;
static bool lk_reused;				/* lk_lock */

#define	LK_TRIM_INTERVAL	(5 * hz)

static struct evcnt lk_ev_new = EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL,
    "linux kmalloc", "contig new");
static struct evcnt lk_ev_reuse = EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL,
    "linux kmalloc", "contig reused");
static struct evcnt lk_ev_fallback = EVCNT_INITIALIZER(EVCNT_TYPE_MISC,
    NULL, "linux kmalloc", "contig fallback");

static void
lk_count(struct evcnt *ev)
{

#ifdef __HAVE_ATOMIC64_OPS
	atomic_inc_64(&ev->ev_count);
#else
	ev->ev_count++;			/* statistics: a lost count is fine */
#endif
}

static int
lk_compare_nodes(void *ctx, const void *a, const void *b)
{
	const struct lkrun *ra = a, *rb = b;

	return ra->lr_va < rb->lr_va ? -1 : ra->lr_va > rb->lr_va;
}

static int
lk_compare_key(void *ctx, const void *n, const void *key)
{
	const struct lkrun *r = n;
	const vaddr_t va = *(const vaddr_t *)key;

	return r->lr_va < va ? -1 : r->lr_va > va;
}

static const rb_tree_ops_t lk_tree_ops = {
	.rbto_compare_nodes = lk_compare_nodes,
	.rbto_compare_key = lk_compare_key,
	.rbto_node_offset = offsetof(struct lkrun, lr_node),
};

static void	lk_free_work(struct work *, void *);
static void	lk_trim(void *);

static int
lk_init(void)
{
	int error, i;

	error = workqueue_create(&lk_wq, "lnxkfree", lk_free_work, NULL,
	    PRI_NONE, IPL_VM, WQ_MPSAFE);
	if (error)
		return error;
	mutex_init(&lk_lock, MUTEX_DEFAULT, IPL_VM);
	rb_tree_init(&lk_tree, &lk_tree_ops);
	for (i = 0; i <= LK_NCLASS; i++)
		LIST_INIT(&lk_cache[i]);
	lk_cachemax = MAX(LK_NCLASS, uvmexp.npages / 512);
	callout_init(&lk_trim_ch, CALLOUT_MPSAFE);
	callout_setfunc(&lk_trim_ch, lk_trim, NULL);
	evcnt_attach_static(&lk_ev_new);
	evcnt_attach_static(&lk_ev_reuse);
	evcnt_attach_static(&lk_ev_fallback);
	membar_release();
	lk_ready = true;
	return 0;
}

/* Take a new run of npages; may sleep.  */
static vaddr_t
lk_run_take(size_t npages)
{
	struct pglist pglist;
	vsize_t len = ptoa(npages);
	paddr_t pa;
	vaddr_t va;

	if (uvm_pglistalloc(len, 0, ~(paddr_t)0, PAGE_SIZE, 0, &pglist, 1,
		0) != 0)
		return 0;
	pa = VM_PAGE_TO_PHYS(TAILQ_FIRST(&pglist));
#ifdef LINUX_KMALLOC_DIRECT
	va = PMAP_MAP_POOLPAGE(pa);
#else
	va = uvm_km_alloc(kernel_map, len, 0, UVM_KMF_VAONLY | UVM_KMF_WAITVA);
	for (vsize_t off = 0; off < len; off += PAGE_SIZE) {
		pmap_kenter_pa(va + off, pa + off,
		    VM_PROT_READ | VM_PROT_WRITE, 0);
	}
	pmap_update(pmap_kernel());
#endif
	return va;
}

/* Give a run's pages back; thread context.  */
static void
lk_run_give(vaddr_t va, size_t npages)
{
	struct pglist pglist;
	vsize_t len = ptoa(npages);
	paddr_t pa;

#ifdef LINUX_KMALLOC_DIRECT
	pa = PMAP_UNMAP_POOLPAGE(va);
#else
	if (!pmap_extract(pmap_kernel(), va, &pa))
		panic("%s: %#" PRIxVADDR " not mapped", __func__, va);
	pmap_kremove(va, len);
	pmap_update(pmap_kernel());
	uvm_km_free(kernel_map, va, len, UVM_KMF_VAONLY);
#endif
	TAILQ_INIT(&pglist);
	for (vsize_t off = 0; off < len; off += PAGE_SIZE) {
		struct vm_page *pg = PHYS_TO_VM_PAGE(pa + off);

		KASSERT(pg != NULL);
		TAILQ_INSERT_TAIL(&pglist, pg, pageq.queue);
	}
	uvm_pglistfree(&pglist);
}

static void
lk_free_work(struct work *wk, void *arg __unused)
{
	struct lkdefer *ld = (void *)wk;
	struct lkrun *r = ld->ld_run;

	lk_run_give(r->lr_va, r->lr_npages);
	kmem_intr_free(r, sizeof(*r));
	atomic_dec_uint(&lk_pending);
}

/* Release a run no longer in use or cached.  */
static void
lk_run_release(struct lkrun *r)
{
#ifdef LINUX_KMALLOC_DIRECT
	if (!cpu_intr_p() && !cpu_softintr_p()) {
		lk_run_give(r->lr_va, r->lr_npages);
		kmem_intr_free(r, sizeof(*r));
		return;
	}
#endif
	struct lkdefer *ld = (void *)r->lr_va;

	/* PAGE_SIZE is a run-time value in some rump kernels. */
	KASSERT(sizeof(*ld) <= PAGE_SIZE);
	ld->ld_run = r;
	atomic_inc_uint(&lk_pending);
	workqueue_enqueue(lk_wq, &ld->ld_work, NULL);
}

/*
 * Every LK_TRIM_INTERVAL while runs are cached: if none was reused
 * since the last look, give them all back, so that a burst of large
 * allocations does not keep its pages for good.
 */
static void
lk_trim(void *arg __unused)
{
	struct lkrun *r, *list = NULL;
	bool again;
	int i;

	mutex_spin_enter(&lk_lock);
	if (!lk_reused) {
		for (i = 0; i <= LK_NCLASS; i++) {
			while ((r = LIST_FIRST(&lk_cache[i])) != NULL) {
				LIST_REMOVE(r, lr_cache);
				lk_cached -= r->lr_npages;
				LIST_NEXT(r, lr_cache) = list;	/* chain */
				list = r;
			}
		}
	}
	lk_reused = false;
	again = lk_cached != 0;
	mutex_spin_exit(&lk_lock);

	while ((r = list) != NULL) {
		list = LIST_NEXT(r, lr_cache);
		lk_run_release(r);		/* softint: deferred */
	}
	if (again)
		callout_schedule(&lk_trim_ch, LK_TRIM_INTERVAL);
}

/* A run for size bytes, cached or new, or 0.  */
static vaddr_t
lk_get_run(size_t size, int kmflags)
{
	struct lkrun *r = NULL;
	size_t npages = atop(round_page(size));
	vaddr_t va;

	if (atomic_load_acquire(&lk_ready) && npages <= LK_NCLASS) {
		mutex_spin_enter(&lk_lock);
		if ((r = LIST_FIRST(&lk_cache[npages])) != NULL) {
			LIST_REMOVE(r, lr_cache);
			lk_cached -= npages;
			r->lr_size = size;
			rb_tree_insert_node(&lk_tree, r);
			lk_ev_reuse.ev_count++;
			lk_reused = true;
		}
		mutex_spin_exit(&lk_lock);
		if (r != NULL)
			return r->lr_va;
	}

	if (kmflags != KM_SLEEP || cpu_intr_p() || cpu_softintr_p() ||
	    getticks() - lk_failtick < lk_backoff ||
	    RUN_ONCE(&lk_once, lk_init) != 0)
		return 0;
	if ((va = lk_run_take(npages)) == 0) {
		lk_failtick = getticks();
		lk_backoff = MIN(lk_backoff ? 2 * lk_backoff : MAX(hz / 10, 1),
		    10 * hz);
		return 0;
	}
	lk_backoff = 0;
	r = kmem_intr_alloc(sizeof(*r), KM_SLEEP);
	r->lr_va = va;
	r->lr_size = size;
	r->lr_npages = npages;
	mutex_spin_enter(&lk_lock);
	rb_tree_insert_node(&lk_tree, r);
	lk_ev_new.ev_count++;
	mutex_spin_exit(&lk_lock);
	return va;
}

/*
 * linux_kmalloc_large(size, kmflags, zero)
 *
 *	kmalloc above a page: a run, or kmem memory with a header.
 */
void *
linux_kmalloc_large(size_t size, int kmflags, bool zero)
{
	struct linux_malloc *lm;
	vaddr_t va;

	if ((va = lk_get_run(size, kmflags)) != 0) {
		if (zero)
			memset((void *)va, 0, size);
		return (void *)va;
	}
	lk_count(&lk_ev_fallback);
	lm = zero ? kmem_intr_zalloc(LINUX_KMALLOC_TOTAL(lm, size), kmflags) :
	    kmem_intr_alloc(LINUX_KMALLOC_TOTAL(lm, size), kmflags);
	if (lm == NULL)
		return NULL;
	lm->lm_size = size;
	return lm + 1;
}

/*
 * linux_kmalloc_run(size, zero)
 *
 *	A run of more than a page, or NULL; for a caller that may sleep
 *	and has another way (kvmalloc: vmalloc).  kfree frees it.
 */
void *
linux_kmalloc_run(size_t size, bool zero)
{
	vaddr_t va;

	KASSERT(size > PAGE_SIZE);
	if ((va = lk_get_run(size, KM_SLEEP)) == 0)
		return NULL;
	if (zero)
		memset((void *)va, 0, size);
	return (void *)va;
}

static struct lkrun *
lk_lookup(const void *p)
{
	vaddr_t va = (vaddr_t)p;
	struct lkrun *r;

	KASSERT(lk_ready);
	KASSERT(mutex_owned(&lk_lock));
	r = rb_tree_find_node(&lk_tree, &va);
	KASSERTMSG(r != NULL, "kfree/ksize of %p: not from kmalloc", p);
	return r;
}

void
linux_kfree_run(const void *p)
{
	struct lkrun *r;

	mutex_spin_enter(&lk_lock);
	r = lk_lookup(p);
	rb_tree_remove_node(&lk_tree, r);
	if (r->lr_npages <= LK_NCLASS &&
	    lk_cached + r->lr_npages <= lk_cachemax) {
		LIST_INSERT_HEAD(&lk_cache[r->lr_npages], r, lr_cache);
		if (lk_cached == 0)
			callout_schedule(&lk_trim_ch, LK_TRIM_INTERVAL);
		lk_cached += r->lr_npages;
		r = NULL;
	}
	mutex_spin_exit(&lk_lock);
	if (r != NULL)
		lk_run_release(r);
}

size_t
linux_kmalloc_run_size(const void *p)
{
	size_t size;

	mutex_spin_enter(&lk_lock);
	size = lk_lookup(p)->lr_size;
	mutex_spin_exit(&lk_lock);
	return size;
}

/*
 * linux_kmalloc_fini()
 *
 *	Give back the cached runs, wait for deferred ones, and destroy
 *	the workqueue, if runs were ever made; for the module's unload,
 *	when no kmalloc memory is left.
 */
void
linux_kmalloc_fini(void)
{
	struct lkrun *r;
	int i;

	if (!lk_ready)
		return;
	callout_halt(&lk_trim_ch, NULL);
	for (i = 0; i <= LK_NCLASS; i++) {
		while ((r = LIST_FIRST(&lk_cache[i])) != NULL) {
			LIST_REMOVE(r, lr_cache);
			lk_run_release(r);
		}
	}
	while (lk_pending != 0)
		kpause("lnxkfree", false, 1, NULL);
	KASSERTMSG(RB_TREE_MIN(&lk_tree) == NULL, "kmalloc runs in use");
	workqueue_destroy(lk_wq);
	callout_destroy(&lk_trim_ch);
	mutex_destroy(&lk_lock);
	evcnt_detach(&lk_ev_new);
	evcnt_detach(&lk_ev_reuse);
	evcnt_detach(&lk_ev_fallback);
	lk_ready = false;
}

#endif	/* _RUMPKERNEL */
