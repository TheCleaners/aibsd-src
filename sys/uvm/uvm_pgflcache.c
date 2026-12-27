/*	$NetBSD: uvm_pgflcache.c,v 1.6 2020/10/18 18:31:31 chs Exp $	*/

/*-
 * Copyright (c) 2019 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Andrew Doran.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * uvm_pgflcache.c: page freelist cache.
 *
 * This implements a tiny per-CPU cache of pages that sits between the main
 * page allocator and the freelists.  By allocating and freeing pages in
 * batch, it reduces freelist contention by an order of magnitude.
 *
 * The cache can be paused & resumed at runtime so that UVM_HOTPLUG,
 * uvm_pglistalloc() and uvm_page_redim() can have a consistent view of the
 * world.  On system with one CPU per physical package (e.g. a uniprocessor)
 * the cache is not enabled.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: uvm_pgflcache.c,v 1.6 2020/10/18 18:31:31 chs Exp $");

#include "opt_uvm.h"
#include "opt_multiprocessor.h"

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/sched.h>
#include <sys/kernel.h>
#include <sys/vnode.h>
#include <sys/proc.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/xcall.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pglist.h>
#include <uvm/uvm_pgflcache.h>
#include <uvm/uvm_pgstore.h>

/* There is no point doing any of this on a uniprocessor. */
#ifdef MULTIPROCESSOR

/*
 * A stack of free pages for each CPU and freelist, so that most allocations
 * and frees need no lock, and those that do move many pages at once.
 *
 * It is filled to half, and half is given back when it is full: a CPU that
 * goes back and forth between allocating and freeing then stays off the lock.
 * What is given back are the pages that were freed the longest ago; the ones
 * freed last may still be in the CPU's caches.
 *
 * We don't want to cause too much pressure by hiding away memory that could
 * otherwise be put to good use: all CPUs together have less than 1/256 of the
 * memory, unless there is very little.
 */
#define	PGFLCACHE_MAX		256	/* no more than a CPU's own cache holds */
#define	PGFLCACHE_BATCH		64	/* to move with the lock held */
#define	PGFLCACHE_MIN		8

static u_int		uvm_pgflcache_max;	/* even */
static u_int		uvm_pgflcache_batch;	/* no more than half of that */

struct pgflcache {
	u_int		count;
	struct vm_page	*pages[PGFLCACHE_MAX];
} __aligned(COHERENCY_UNIT);

/* How far down in the stack to look for a page of a color. */
#define	COLOR_TRIES		8

static kmutex_t		uvm_pgflcache_lock;
static int		uvm_pgflcache_sem;

/*
 * uvm_pgflcache_fill: fill specified freelist's cache from global list
 *
 * => must be called at IPL_VM
 * => must be called with given bucket lock held
 * => must only fill from the correct bucket for this CPU
 */

void
uvm_pgflcache_fill(struct uvm_cpu *ucpu, int fl, int b)
{
	struct pgflbucket *pgb;
	struct pgflcache *pc;
	struct vm_page *pg;
	u_int count, want, got, i;

	KASSERT(mutex_owned(&uvm_freelist_locks[b].lock));
	KASSERT(ucpu->pgflbucket == b);

	/* If caching is off, then bail out. */
	if (__predict_false((pc = ucpu->pgflcache[fl]) == NULL)) {
		return;
	}

	/* Fill only to the limit, and not out of the reserve. */
	pgb = uvm.page_free[fl].pgfl_buckets[b];
	count = pc->count;
	if (count >= uvm_pgflcache_batch ||
	    pgb->pgb_nfree <= uvmexp.reserve_kernel) {
		return;
	}
	want = MIN(uvm_pgflcache_batch - count,
	    pgb->pgb_nfree - uvmexp.reserve_kernel);
	got = uvm_pgstore_get_pages(pgb, &pc->pages[count], want);
	CPU_COUNT(CPU_COUNT_FREEPAGES, -(int64_t)got);
	pc->count = count + got;

	/* Hand them out in the order of their addresses. */
	for (i = 0; i < got / 2; i++) {
		pg = pc->pages[count + i];
		pc->pages[count + i] = pc->pages[count + got - 1 - i];
		pc->pages[count + got - 1 - i] = pg;
	}
}

/*
 * uvm_pgflcache_spill: give pages back until only some are left
 *
 * => must be called at IPL_VM
 * => mark __noinline so we don't pull it into uvm_pgflcache_free()
 */

static void __noinline
uvm_pgflcache_spill(struct uvm_cpu *ucpu, int fl, u_int keep)
{
	struct pgflcache *pc = ucpu->pgflcache[fl];
	const u_int b = ucpu->pgflbucket;
	struct vm_page *pg;
	struct pgflbucket *pgb;
	kmutex_t *lock;
	u_int i, n, run;

	if (pc == NULL || pc->count <= keep) {
		return;
	}
	n = pc->count - keep;
	lock = &uvm_freelist_locks[b].lock;

	mutex_spin_enter(lock);
	pgb = uvm.page_free[fl].pgfl_buckets[b];
	for (i = 0; i < n; i += run) {
		pg = pc->pages[i];
		KASSERT(pg->flags & PG_FREE);

		/*
		 * Memory is often given up in the order of its addresses.
		 * Pages in a row are cheaper to give back together.
		 */
		for (run = 1; i + run < n && pc->pages[i + run] == pg + run &&
		    VM_PAGE_TO_PHYS(pg + run) == VM_PAGE_TO_PHYS(pg) +
		    ptoa((paddr_t)run); run++)
			KASSERT(pg[run].flags & PG_FREE);
		uvm_pgstore_add(pgb, pg, run);
	}
	CPU_COUNT(CPU_COUNT_FREEPAGES, n);
	mutex_spin_exit(lock);

	for (i = 0; i < keep; i++)
		pc->pages[i] = pc->pages[n + i];
	pc->count = keep;
}

/*
 * uvm_pgflcache_alloc: try to allocate a cached page.
 *
 * => must be called at IPL_VM
 * => allocate only from the given freelist
 * => and only a page of the given color, unless that is -1
 */

struct vm_page *
uvm_pgflcache_alloc(struct uvm_cpu *ucpu, int fl, int c)
{
	struct pgflcache *pc;
	struct vm_page *pg;
	u_int i;

	/* If caching is off, then bail out. */
	if (__predict_false((pc = ucpu->pgflcache[fl]) == NULL)) {
		return NULL;
	}

	/* Very simple: if we have a page then return it. */
	if (__predict_false(pc->count == 0)) {
		return NULL;
	}
	i = pc->count - 1;
	pg = pc->pages[i];
	if (__predict_false(c != -1 && VM_PGCOLOR(pg) != c)) {
		const u_int last = i < COLOR_TRIES ? 0 : i - (COLOR_TRIES - 1);

		do {
			if (i == last)
				return NULL;
			pg = pc->pages[--i];
		} while (VM_PGCOLOR(pg) != c);
		pc->pages[i] = pc->pages[pc->count - 1];
	}
	pc->count--;
	KASSERT(pg != NULL);
	KASSERT(pg->flags == PG_FREE);
	KASSERT(uvm_page_get_freelist(pg) == fl);
	KASSERT(uvm_page_get_bucket(pg) == ucpu->pgflbucket);
	pg->flags = PG_BUSY | PG_CLEAN | PG_FAKE;
	return pg;
}

/*
 * uvm_pgflcache_free: cache a page, if possible.
 *
 * => must be called at IPL_VM
 * => must only send pages for the correct bucket for this CPU
 */

bool
uvm_pgflcache_free(struct uvm_cpu *ucpu, struct vm_page *pg)
{
	struct pgflcache *pc;
	int fl;

	KASSERT(uvm_page_get_bucket(pg) == ucpu->pgflbucket);

	/* If caching is off, then bail out. */
 	fl = uvm_page_get_freelist(pg);
	if (__predict_false((pc = ucpu->pgflcache[fl]) == NULL)) {
		return false;
	}

	/* If the stack is full spill it first, then add page to it. */
	KASSERT((pg->flags & PG_FREE) == 0);
	if (__predict_false(pc->count >= uvm_pgflcache_max)) {
		uvm_pgflcache_spill(ucpu, fl,
		    uvm_pgflcache_max - uvm_pgflcache_batch);
	}
	pg->flags = PG_FREE;
	pc->pages[pc->count++] = pg;
	return true;
}

/*
 * uvm_pgflcache_init: allocate and initialize per-CPU data structures for
 * the free page cache.  Don't set anything in motion - that's taken care
 * of by uvm_pgflcache_resume().
 */

static void
uvm_pgflcache_init_cpu(struct cpu_info *ci)
{
	struct uvm_cpu *ucpu;

	ucpu = ci->ci_data.cpu_uvm;
	KASSERT(ucpu->pgflcachemem == NULL);
	KASSERT(ucpu->pgflcache[0] == NULL);

	ucpu->pgflcachememsz = sizeof(struct pgflcache) * VM_NFREELIST +
	    COHERENCY_UNIT - 1;
	ucpu->pgflcachemem = kmem_zalloc(ucpu->pgflcachememsz, KM_SLEEP);
}

/*
 * uvm_pgflcache_fini_cpu: dump all cached pages back to global free list
 * and shut down caching on the CPU.  Called on each CPU in the system via
 * xcall.
 */

static void
uvm_pgflcache_fini_cpu(void *arg1 __unused, void *arg2 __unused)
{
	struct uvm_cpu *ucpu;
	int fl, s;

	ucpu = curcpu()->ci_data.cpu_uvm;
	for (fl = 0; fl < VM_NFREELIST; fl++) {
		s = splvm();
		uvm_pgflcache_spill(ucpu, fl, 0);
		ucpu->pgflcache[fl] = NULL;
		splx(s);
	}
}

/*
 * uvm_pgflcache_pause: pause operation of the caches
 */

void
uvm_pgflcache_pause(void)
{
	uint64_t where;

	/* First one in starts draining.  Everyone else waits. */
	mutex_enter(&uvm_pgflcache_lock);
	if (uvm_pgflcache_sem++ == 0) {
		where = xc_broadcast(XC_HIGHPRI, uvm_pgflcache_fini_cpu,
		    (void *)1, NULL);
		xc_wait(where);
	}
	mutex_exit(&uvm_pgflcache_lock);
}

/*
 * uvm_pgflcache_resume: resume operation of the caches
 */

void
uvm_pgflcache_resume(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct uvm_cpu *ucpu;
	struct pgflcache *pc;
	int fl;

	/* Last guy out takes care of business. */
	mutex_enter(&uvm_pgflcache_lock);
	KASSERT(uvm_pgflcache_sem > 0);
	if (uvm_pgflcache_sem-- > 1) {
		mutex_exit(&uvm_pgflcache_lock);
		return;
	}

	/*
	 * Make sure dependant data structure updates are remotely visible.
	 * Essentially this functions as a global memory barrier.
	 */
	xc_barrier(XC_HIGHPRI);

	/*
	 * Then set all of the pointers in place on each CPU.  As soon as
	 * each pointer is set, caching is operational in that dimension.
	 */
	for (CPU_INFO_FOREACH(cii, ci)) {
		ucpu = ci->ci_data.cpu_uvm;
		pc = (struct pgflcache *)roundup2(
		    (uintptr_t)ucpu->pgflcachemem, COHERENCY_UNIT);
		for (fl = 0; fl < VM_NFREELIST; fl++) {
			ucpu->pgflcache[fl] = &pc[fl];
		}
	}
	mutex_exit(&uvm_pgflcache_lock);
}

/*
 * uvm_pgflcache_start: start operation of the cache.
 *
 * => called once only, when init(8) is about to be started
 */

void
uvm_pgflcache_start(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	KASSERT(uvm_pgflcache_sem > 0);

	/*
	 * There's not much point doing this if every CPU has its own
	 * bucket (and that includes the uniprocessor case).
	 */
	if (ncpu == uvm.bucketcount) {
		return;
	}

	uvm_pgflcache_max = MAX(PGFLCACHE_MIN, MIN(PGFLCACHE_MAX,
	    rounddown2(uvmexp.npages / (ncpu * 256), 2)));
	uvm_pgflcache_batch = MIN(PGFLCACHE_BATCH, uvm_pgflcache_max / 2);

	/* Create data structures for each CPU. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		uvm_pgflcache_init_cpu(ci);
	}

	/* Kick it into action. */
	uvm_pgflcache_resume();
}

/*
 * uvm_pgflcache_init: set up data structures for the free page cache.
 */

void
uvm_pgflcache_init(void)
{

	uvm_pgflcache_sem = 1;
	mutex_init(&uvm_pgflcache_lock, MUTEX_DEFAULT, IPL_NONE);
}

#else	/* MULTIPROCESSOR */

struct vm_page *
uvm_pgflcache_alloc(struct uvm_cpu *ucpu, int fl, int c)
{

	return NULL;
}

bool
uvm_pgflcache_free(struct uvm_cpu *ucpu, struct vm_page *pg)
{

	return false;
}

void
uvm_pgflcache_fill(struct uvm_cpu *ucpu, int fl, int b)
{

}

void
uvm_pgflcache_pause(void)
{

}

void
uvm_pgflcache_resume(void)
{

}

void
uvm_pgflcache_start(void)
{

}

void
uvm_pgflcache_init(void)
{

}

#endif	/* MULTIPROCESSOR */
