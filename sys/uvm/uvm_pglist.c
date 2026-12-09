/*	$NetBSD: uvm_pglist.c,v 1.93 2026/08/23 22:08:41 riastradh Exp $	*/

/*-
 * Copyright (c) 1997, 2019 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jason R. Thorpe of the Numerical Aerospace Simulation Facility,
 * NASA Ames Research Center, and by Andrew Doran.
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
 * uvm_pglist.c: pglist functions
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: uvm_pglist.c,v 1.93 2026/08/23 22:08:41 riastradh Exp $");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/cpu.h>
#include <sys/atomic.h>
#include <sys/bitops.h>
#include <sys/condvar.h>
#include <sys/evcnt.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/mutex.h>
#include <sys/pool.h>
#include <sys/resourcevar.h>
#include <sys/sched.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pdpolicy.h>
#include <uvm/uvm_pgflcache.h>

#ifdef VM_PAGE_ALLOC_MEMORY_STATS
#define	STAT_INCR(v)	(v)++
#define	STAT_DECR(v)	do { \
		if ((v) == 0) \
			printf("%s:%d -- Already 0!\n", __FILE__, __LINE__); \
		else \
			(v)--; \
	} while (/*CONSTCOND*/ 0)
u_long	uvm_pglistalloc_npages;
#else
#define	STAT_INCR(v)
#define	STAT_DECR(v)
#endif

kmutex_t uvm_pglistalloc_contig_lock;

/*
 * Contiguous allocation statistics (vmstat -e, group "uvm contig"):
 * how each request was satisfied, the pages relocated to make runs,
 * by kind, and why pages refused to move, the pages the aggressive
 * loop allocated while searching (a measure of the pressure it
 * caused), and how long requests took, failed ones included, from
 * draining the per-CPU free page caches to the answer, sleeps for
 * memory included.  Aggregates only, readable by anyone.
 */
#define	CONTIG_EVCNT_DEFINE(name, desc)					\
static struct evcnt uvm_contig_ev_##name =				\
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "uvm contig", desc);	\
EVCNT_ATTACH_STATIC(uvm_contig_ev_##name)

CONTIG_EVCNT_DEFINE(requests, "requests");
CONTIG_EVCNT_DEFINE(freerun, "free run found");
CONTIG_EVCNT_DEFINE(aggrruns, "aggressive loop runs");
CONTIG_EVCNT_DEFINE(aggressive, "aggressive loop succeeded");
CONTIG_EVCNT_DEFINE(aggrpages, "aggressive loop pages taken");
CONTIG_EVCNT_DEFINE(waits, "waits for memory to relocate to");
CONTIG_EVCNT_DEFINE(retries, "searches repeated: pages in use");
CONTIG_EVCNT_DEFINE(pooldrains, "searches repeated: pools drained");
CONTIG_EVCNT_DEFINE(failed, "failed");
CONTIG_EVCNT_DEFINE(failednowait, "failed, could not wait");
CONTIG_EVCNT_DEFINE(relocated, "relocation succeeded");
CONTIG_EVCNT_DEFINE(relocanon, "anon pages relocated");
CONTIG_EVCNT_DEFINE(relocaobj, "anonymous object pages relocated");
CONTIG_EVCNT_DEFINE(relocfile, "file pages relocated");
CONTIG_EVCNT_DEFINE(abandoned, "relocation runs abandoned");
CONTIG_EVCNT_DEFINE(reflocked, "relocation refused: owner locked");
CONTIG_EVCNT_DEFINE(refbusy, "relocation refused: page busy");
CONTIG_EVCNT_DEFINE(refpinned, "relocation refused: page wired or loaned");
CONTIG_EVCNT_DEFINE(refnomem, "relocation refused: no memory");
CONTIG_EVCNT_DEFINE(refunmovable, "relocation refused: page not movable");
CONTIG_EVCNT_DEFINE(lat1ms, "latency under 1 ms");
CONTIG_EVCNT_DEFINE(lat10ms, "latency under 10 ms");
CONTIG_EVCNT_DEFINE(lat100ms, "latency under 100 ms");
CONTIG_EVCNT_DEFINE(lat1s, "latency under 1 s");
CONTIG_EVCNT_DEFINE(latlong, "latency 1 s or more");

/*
 * Serialises the counters above, but aggrruns, aggrpages and the
 * relocation ones (contig lock).
 */
static kmutex_t uvm_contig_stat_lock;
static kmutex_t uvm_frag_lock;		/* vm.fragmentation, below */
static kcondvar_t uvm_frag_cv;		/* its work and results */
static void uvm_contig_account(int, int, uint64_t, bool);

#define	CONTIG_FREERUN		1
#define	CONTIG_AGGRESSIVE	2
#define	CONTIG_RELOCATE		3

/* The pages the kernel pools hold when drained; 0: not drained yet. */
static int uvm_contig_poolfloor;

extern u_int uvm_extrapages;

/* vm.contig.relocate: make runs by relocating pages. */
static bool uvm_contig_relocate = true;

/* Arguments are a word wide: pages and microseconds fit everywhere. */
SDT_PROBE_DEFINE4(sdt, uvm, contig, request,
    "int"/*npages*/, "u_long"/*alignment in pages*/,
    "u_long"/*boundary in pages*/, "int"/*waitok*/);
SDT_PROBE_DEFINE3(sdt, uvm, contig, done,
    "int"/*error*/, "int"/*path*/, "u_long"/*microseconds*/);

/*
 * uvm_pglistalloc: allocate a list of pages
 *
 * => allocated pages are placed onto an rlist.  rlist is
 *    initialized by uvm_pglistalloc.
 * => returns 0 on success or errno on failure
 * => implementation allocates a single segment if any constraints are
 *	imposed by call arguments.
 * => doesn't take into account clean non-busy pages on inactive list
 *	that could be used(?)
 * => params:
 *	size		the size of the allocation, rounded to page size.
 *	low		the low address of the allowed allocation range.
 *	high		the high address of the allowed allocation range.
 *	alignment	memory must be aligned to this power-of-two boundary.
 *	boundary	no segment in the allocation may cross this
 *			power-of-two boundary (relative to zero).
 */

static void
uvm_pglist_add(struct vm_page *pg, struct pglist *rlist)
{
	struct pgfreelist *pgfl;
	struct pgflbucket *pgb;

	pgfl = &uvm.page_free[uvm_page_get_freelist(pg)];
	pgb = pgfl->pgfl_buckets[uvm_page_get_bucket(pg)];

#ifdef UVMDEBUG
	struct vm_page *tp;
	LIST_FOREACH(tp, &pgb->pgb_colors[VM_PGCOLOR(pg)], pageq.list) {
		if (tp == pg)
			break;
	}
	if (tp == NULL)
		panic("uvm_pglistalloc: page not on freelist");
#endif
	LIST_REMOVE(pg, pageq.list);
	pgb->pgb_nfree--;
    	CPU_COUNT(CPU_COUNT_FREEPAGES, -1);
	pg->flags = PG_CLEAN;
	pg->uobject = NULL;
	pg->uanon = NULL;
	TAILQ_INSERT_TAIL(rlist, pg, pageq.queue);
	STAT_INCR(uvm_pglistalloc_npages);
}

static int
uvm_pglistalloc_contig_aggressive(int num, paddr_t low, paddr_t high,
    paddr_t alignment, paddr_t boundary, struct pglist *rlist)
{
	uint64_t ticket;
	struct vm_page *pg;
	struct pglist tmp;
	paddr_t pa, off, spa, amask, bmask, rlo, rhi;
	uvm_physseg_t upm;
	int error, i, run, acnt;

	/*
	 * Allocate pages the normal way and for each new page, check if
	 * the page completes a range satisfying the request.
	 * The pagedaemon will evict pages as we go and we are very likely
	 * to get compatible pages eventually.
	 */

	error = ENOMEM;
	TAILQ_INIT(&tmp);
	acnt = atop(alignment);
	amask = ~(alignment - 1);
	bmask = ~(boundary - 1);
	KASSERT(bmask <= amask);
	mutex_enter(&uvm_pglistalloc_contig_lock);
	uvm_contig_ev_aggrruns.ev_count++;
	while (uvm_reclaimable()) {
		ticket = uvm_wait_prepare();
		pg = uvm_pagealloc(NULL, 0, NULL, 0);
		if (pg == NULL) {
			uvm_wait("pglac2", ticket);
			continue;
		}
		uvm_contig_ev_aggrpages.ev_count++;	/* contig lock held */
		pg->flags |= PG_PGLCA;
		TAILQ_INSERT_HEAD(&tmp, pg, pageq.queue);

		pa = VM_PAGE_TO_PHYS(pg);
		if (pa < low || pa >= high) {
			continue;
		}

		upm = uvm_physseg_find(atop(pa), &off);
		KASSERT(uvm_physseg_valid_p(upm));

		spa = pa & amask;

		/*
		 * Look backward for at most num - 1 pages, back to
		 * the highest of:
		 *  - the first page in the physseg
		 *  - the specified low address
		 *  - num-1 pages before the one we just allocated
		 *  - the start of the boundary range containing pa
		 * all rounded up to alignment.
		 */

		rlo = roundup2(ptoa(uvm_physseg_get_avail_start(upm)), alignment);
		rlo = MAX(rlo, roundup2(low, alignment));
		rlo = MAX(rlo, roundup2(pa - ptoa(num - 1), alignment));
		if (boundary) {
			rlo = MAX(rlo, spa & bmask);
		}

		/*
		 * Look forward as far as the lowest of:
		 *  - the last page of the physseg
		 *  - the specified high address
		 *  - the boundary after pa
		 */

		rhi = ptoa(uvm_physseg_get_avail_end(upm));
		rhi = MIN(rhi, high);
		if (boundary) {
			rhi = MIN(rhi, rounddown2(pa, boundary) + boundary);
		}

		/*
		 * Make sure our range to consider is big enough.
		 */

		if (rhi - rlo < ptoa(num)) {
			continue;
		}

		run = 0;
		while (spa > rlo) {

			/*
			 * Examine pages before spa in groups of acnt.
			 * If all the pages in a group are marked then add
			 * these pages to the run.
			 */

			for (i = 0; i < acnt; i++) {
				pg = PHYS_TO_VM_PAGE(spa - alignment + ptoa(i));
				if ((pg->flags & PG_PGLCA) == 0) {
					break;
				}
			}
			if (i < acnt) {
				break;
			}
			spa -= alignment;
			run += acnt;
		}

		/*
		 * Look forward for any remaining pages.
		 */

		if (spa + ptoa(num) > rhi) {
			continue;
		}
		for (; run < num; run++) {
			pg = PHYS_TO_VM_PAGE(spa + ptoa(run));
			if ((pg->flags & PG_PGLCA) == 0) {
				break;
			}
		}
		if (run < num) {
			continue;
		}

		/*
		 * We found a match.  Move these pages from the tmp list to
		 * the caller's list.
		 */

		for (i = 0; i < num; i++) {
			pg = PHYS_TO_VM_PAGE(spa + ptoa(i));
			TAILQ_REMOVE(&tmp, pg, pageq.queue);
			pg->flags &= ~PG_PGLCA;
			TAILQ_INSERT_TAIL(rlist, pg, pageq.queue);
			STAT_INCR(uvm_pglistalloc_npages);
		}

		error = 0;
		break;
	}

	/*
	 * Free all the pages that we didn't need.
	 */

	while (!TAILQ_EMPTY(&tmp)) {
		pg = TAILQ_FIRST(&tmp);
		TAILQ_REMOVE(&tmp, pg, pageq.queue);
		pg->flags &= ~PG_PGLCA;
		uvm_pagefree(pg);
	}
	mutex_exit(&uvm_pglistalloc_contig_lock);
	return error;
}

/*
 * Runs of contiguous pages.
 *
 * A segment is searched without a lock for a run in which every page
 * is free, or, for a request that may have pages relocated, free or
 * movable.  The free pages are then taken off the free lists, whose
 * locks are held for that long only, and the others' contents and
 * identities moved elsewhere (uvm_page_relocate).  What the search saw
 * is a hint: taking the pages looks again, with the locks.  A run that
 * stays free while it is searched for is found.
 */

/* Why a search with relocation made no run: what to do about it. */
struct uvm_contig_why {
	bool	nomem;		/* no page to move a page to */
	u_int	transient;	/* candidates lost to a page in use just then */
};

/* Unlocked: a hint that saves trying runs that cannot work. */
static bool
uvm_contig_page_hint(struct vm_page *pg, bool relocate)
{
	const uint32_t flags = atomic_load_relaxed(&pg->flags);

	if ((flags & PG_FREE) != 0)
		return true;
	if (!relocate || (flags & PG_STAT) == 0 ||
	    (flags & (PG_BUSY | PG_RELEASED | PG_PAGEOUT | PG_PGLCA)) != 0)
		return false;
	return atomic_load_relaxed(&pg->wire_count) == 0 &&
	    atomic_load_relaxed(&pg->loan_count) == 0 &&
	    uvmpdpol_pageisqueued_p(pg);
}

/*
 * Take the num pages from index base of the segment, in order onto
 * rlist, if every one of them is free.  Returns num, or with nothing
 * taken, the offset of the last page that is not free.
 */
static int
uvm_contig_take_free(uvm_physseg_t psi, long base, int num,
    struct pglist *rlist)
{
	int i;

	uvm_pgfl_lock();
	for (i = num - 1; i >= 0; i--) {
		if ((uvm_physseg_get_pg(psi, base + i)->flags & PG_FREE) == 0)
			break;
	}
	if (i < 0) {
		for (i = 0; i < num; i++)
			uvm_pglist_add(uvm_physseg_get_pg(psi, base + i),
			    rlist);
	}
	uvm_pgfl_unlock();
	return i;
}

/*
 * Make the num pages from index base of the segment ours, in order on
 * rlist.  Returns num, or with nothing kept, the offset of the page
 * that would not move; *why says whether there was no page to move it
 * to, which no other run will cure, or it was in use at that moment.
 * Called with the contig lock held.
 */
static int
uvm_contig_take(uvm_physseg_t psi, long base, int num, struct pglist *rlist,
    struct uvm_contig_why *why)
{
	struct pglist held;
	struct vm_page *pg;
	struct evcnt *ev;
	uint32_t kind;
	int i, r, try, nfree = 0;

	/*
	 * The free pages first: the pages the others move to are then
	 * allocated outside the run.
	 */
	TAILQ_INIT(&held);
	uvm_pgfl_lock();
	for (i = 0; i < num; i++) {
		pg = uvm_physseg_get_pg(psi, base + i);
		if ((pg->flags & PG_FREE) != 0) {
			uvm_pglist_add(pg, &held);
			pg->flags |= PG_PGLCA;
			nfree++;
		}
	}
	uvm_pgfl_unlock();

	/*
	 * The others each move to a free page.  Not out of the reserves,
	 * which a kernel thread would be given, and not at all when there
	 * are too few for the whole run: pages moved for a run that is
	 * then abandoned were moved for nothing.
	 */
	if (uvm_availmem(false) < num - nfree +
	    uvmexp.reserve_pagedaemon + uvmexp.reserve_kernel) {
		r = UVM_RELOC_NOMEM;
		i = 0;
		goto out;
	}

	r = UVM_RELOC_OK;
	for (i = 0; i < num; i++) {
		pg = uvm_physseg_get_pg(psi, base + i);
		if ((pg->flags & PG_PGLCA) != 0)
			continue;
		for (try = 0;; try++) {
			kind = atomic_load_relaxed(&pg->flags) & PG_STAT;
			r = uvm_page_relocate(pg);
			if (r == UVM_RELOC_OK) {
				TAILQ_INSERT_TAIL(&held, pg, pageq.queue);
				STAT_INCR(uvm_pglistalloc_npages);
				if (kind == PG_ANON)
					uvm_contig_ev_relocanon.ev_count++;
				else if (kind == PG_AOBJ)
					uvm_contig_ev_relocaobj.ev_count++;
				else
					uvm_contig_ev_relocfile.ev_count++;
				break;
			}
			if (r != UVM_RELOC_FREE || try == 2)
				break;
			/* Freed since we looked: take it if it still is. */
			uvm_pgfl_lock();
			if ((pg->flags & PG_FREE) != 0) {
				uvm_pglist_add(pg, &held);
				r = UVM_RELOC_OK;
			}
			uvm_pgfl_unlock();
			if (r == UVM_RELOC_OK)
				break;
		}
		if (r != UVM_RELOC_OK) {
			/* Free, taken, free again: someone is using it. */
			if (r == UVM_RELOC_FREE)
				r = UVM_RELOC_BUSY;
			break;
		}
		pg->flags |= PG_PGLCA;
	}

out:
	if (i < num) {
		switch (r) {
		case UVM_RELOC_LOCKED:
			ev = &uvm_contig_ev_reflocked;
			why->transient++;
			break;
		case UVM_RELOC_BUSY:
			ev = &uvm_contig_ev_refbusy;
			why->transient++;
			break;
		case UVM_RELOC_PINNED:	ev = &uvm_contig_ev_refpinned; break;
		case UVM_RELOC_NOMEM:
			ev = &uvm_contig_ev_refnomem;
			why->nomem = true;
			break;
		default:		ev = &uvm_contig_ev_refunmovable; break;
		}
		ev->ev_count++;
		uvm_contig_ev_abandoned.ev_count++;
		TAILQ_FOREACH(pg, &held, pageq.queue)
			pg->flags &= ~PG_PGLCA;
		uvm_pglistfree(&held);
		return i;
	}

	for (i = 0; i < num; i++) {
		pg = uvm_physseg_get_pg(psi, base + i);
		KASSERT((pg->flags & PG_PGLCA) != 0);
		pg->flags &= ~PG_PGLCA;
		TAILQ_REMOVE(&held, pg, pageq.queue);
		TAILQ_INSERT_TAIL(rlist, pg, pageq.queue);
	}
	KASSERT(TAILQ_EMPTY(&held));
	return num;
}

/*
 * One segment.  Returns whether rlist now holds the run; why->nomem,
 * that the search is over for want of memory to move pages to.
 *
 * The search starts where the last run taken from the segment ended,
 * so that a series of requests does not walk the same pages each time,
 * and wraps around to the candidates that start before that point.
 */
static bool
uvm_contig_scan_ps(uvm_physseg_t psi, int num, paddr_t low, paddr_t high,
    paddr_t alignment, paddr_t boundary, struct pglist *rlist, bool relocate,
    struct uvm_contig_why *why)
{
	const paddr_t start = uvm_physseg_get_start(psi);
	const paddr_t astart = uvm_physseg_get_avail_start(psi);
	const paddr_t align = atop(alignment);
	const paddr_t bmask = ~(atop(boundary) - 1);
	const paddr_t first = roundup2(MAX(atop(low), astart), align);
	const paddr_t end = MIN(atop(high), uvm_physseg_get_avail_end(psi));
	const paddr_t hint = astart + uvm_physseg_get_start_hint(psi);
	paddr_t cand, limit;
	u_int looked = 0;
	bool wrapped = false;
	int i;

	cand = roundup2(MAX(first, hint), align);
	limit = end;
	for (;;) {
		if (cand + num > limit) {
			if (wrapped || hint <= first)
				return false;
			wrapped = true;
			cand = first;
			limit = MIN(end, hint + num - 1);
			continue;
		}
		if (boundary != 0 &&
		    ((cand ^ (cand + num - 1)) & bmask) != 0) {
			/* Crosses a boundary: start at the boundary. */
			cand = roundup2((cand + num - 1) & bmask, align);
			continue;
		}
		/* From the end: one page that will not do rules out most. */
		for (i = num - 1; i >= 0; i--) {
			if (!uvm_contig_page_hint(uvm_physseg_get_pg(psi,
			    cand - start + i), relocate))
				break;
		}
		looked += num - i;
		if (i < 0) {
			if (relocate)
				i = uvm_contig_take(psi, cand - start, num,
				    rlist, why);
			else
				i = uvm_contig_take_free(psi, cand - start,
				    num, rlist);
			if (i == num) {
				uvm_physseg_set_start_hint(psi,
				    cand + num - astart);
				return true;
			}
			if (why->nomem)
				return false;
		}
		/* No run holds page i: go on after it. */
		cand = roundup2(cand + i + 1, align);
		if (looked >= 65536) {
			looked = 0;
			preempt_point();
		}
	}
}

/* Every segment that has part of the range, free list by free list. */
static int
uvm_contig_scan(int num, paddr_t low, paddr_t high, paddr_t alignment,
    paddr_t boundary, struct pglist *rlist, bool relocate,
    struct uvm_contig_why *why)
{
	uvm_physseg_t psi;
	int fl;

	for (fl = 0; fl < VM_NFREELIST; fl++) {
#if (VM_PHYSSEG_STRAT == VM_PSTRAT_BIGFIRST)
		for (psi = uvm_physseg_get_last(); uvm_physseg_valid_p(psi);
		     psi = uvm_physseg_get_prev(psi))
#else
		for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
		     psi = uvm_physseg_get_next(psi))
#endif
		{
			if (uvm_physseg_get_free_list(psi) != fl ||
			    atop(high) <= uvm_physseg_get_avail_start(psi) ||
			    atop(low) >= uvm_physseg_get_avail_end(psi))
				continue;
			if (uvm_contig_scan_ps(psi, num, low, high, alignment,
			    boundary, rlist, relocate, why))
				return 0;
			if (why->nomem)
				return ENOMEM;
		}
	}
	return ENOMEM;
}

/*
 * A run of contiguous pages.  Called with the per-CPU free page caches
 * paused: every free page is on the free lists.
 *
 * First a run of free pages.  Failing that, for a request that may
 * wait, a run made by relocating the pages in the way; such a caller
 * holds no lock that unmapping a page takes.  When that fails, why it
 * failed says whether trying again can help:
 *
 * - There were too few free pages to move the pages of a run to.  The
 *   page daemon can make some, as long as anything is reclaimable:
 *   wait for it, and search again, unless others take what it frees
 *   as fast as it frees it.
 * - Pages were busy or their owners locked at that moment.  Search
 *   again a tick later, as long as each search loses fewer candidates
 *   that way than the one before.
 * - Every candidate has a page that cannot move.  Many such pages are
 *   the kernel pools' own, held for items that have since been freed:
 *   have the pools release them, once, and search again -- unless the
 *   pools hold too little more than they did after the last time to
 *   make a run of.  Past that, nothing the caller could wait for
 *   helps.
 *
 * Where pages cannot be relocated, the last resort is to take free
 * pages one by one until a run turns up (the aggressive loop).
 */
static int
uvm_pglistalloc_contig(int num, paddr_t low, paddr_t high, paddr_t alignment,
    paddr_t boundary, struct pglist *rlist, int waitok, int *pathp)
{
	struct uvm_contig_why why;
	u_int transient = UINT_MAX;
	uint64_t ticket;
	int error, avail, pools, stalled = 0;
	bool drained = false;

	for (;;) {
		ticket = uvm_wait_prepare();
		avail = uvm_availmem(false);
		memset(&why, 0, sizeof(why));

		/* Free pages, unless free memory is down to the reserves. */
		if (uvm_availmem(false) >
		    uvmexp.reserve_pagedaemon + uvmexp.reserve_kernel) {
			error = uvm_contig_scan(num, low, high, alignment,
			    boundary, rlist, false, &why);
			if (error == 0) {
				*pathp = CONTIG_FREERUN;
				return 0;
			}
		}
		if (!waitok) {
			uvm_kick_pdaemon();
			return ENOMEM;
		}
		if (!uvm_contig_relocate || !uvm_page_relocate_safe)
			break;

		mutex_enter(&uvm_pglistalloc_contig_lock);
		error = uvm_contig_scan(num, low, high, alignment, boundary,
		    rlist, true, &why);
		mutex_exit(&uvm_pglistalloc_contig_lock);
		if (error == 0) {
			*pathp = CONTIG_RELOCATE;
			return 0;
		}

		if (why.nomem) {
			if (!uvm_reclaimable())
				return ENOMEM;
			/* The other CPUs get their caches back meanwhile. */
			mutex_enter(&uvm_contig_stat_lock);
			uvm_contig_ev_waits.ev_count++;
			mutex_exit(&uvm_contig_stat_lock);
			/*
			 * The page daemon frees up to its target, which
			 * may be less than this run takes: tell it.
			 */
			atomic_add_int(&uvm_extrapages, num);
			uvm_pgflcache_resume();
			uvm_wait("pglcontig", ticket);
			uvm_pgflcache_pause();
			/*
			 * Twice running no more free than when the search
			 * began: others take what the page daemon frees as
			 * fast as it frees it.
			 */
			if (uvm_availmem(false) > avail)
				stalled = 0;
			else if (++stalled == 2)
				return ENOMEM;
			transient = UINT_MAX;
		} else if (why.transient != 0 && why.transient < transient) {
			mutex_enter(&uvm_contig_stat_lock);
			uvm_contig_ev_retries.ev_count++;
			mutex_exit(&uvm_contig_stat_lock);
			transient = why.transient;
			/* A tick, for whoever has them to be done. */
			kpause("pglcontig", false, 1, NULL);
		} else if (!drained) {
			/*
			 * Not unless the pools hold a run's worth more
			 * than they do when drained: what they held after
			 * the last time, or less if they have shrunk since.
			 */
			pools = pool_totalpages();
			if (pools < atomic_load_relaxed(&uvm_contig_poolfloor))
				atomic_store_relaxed(&uvm_contig_poolfloor,
				    pools);
			if (pools <
			    atomic_load_relaxed(&uvm_contig_poolfloor) + num)
				return ENOMEM;
			drained = true;
			mutex_enter(&uvm_contig_stat_lock);
			uvm_contig_ev_pooldrains.ev_count++;
			mutex_exit(&uvm_contig_stat_lock);
			uvm_pool_drain_all();
			atomic_store_relaxed(&uvm_contig_poolfloor,
			    pool_totalpages());
			transient = UINT_MAX;
		} else
			return ENOMEM;
	}

	error = uvm_pglistalloc_contig_aggressive(num, low, high, alignment,
	    boundary, rlist);
	if (error == 0)
		*pathp = CONTIG_AGGRESSIVE;
	return error;
}

static int
uvm_pglistalloc_s_ps(uvm_physseg_t psi, int num, paddr_t low, paddr_t high,
    struct pglist *rlist)
{
	/* Read once: the search for runs moves it without our lock. */
	const u_long hint = uvm_physseg_get_start_hint(psi);
	int todo;
	long limit, candidate;
	struct vm_page *pg;
	bool second_pass;
#ifdef PGALLOC_VERBOSE
	printf("pgalloc: simple %d pgs from psi %d\n", num, psi);
#endif

	KASSERT(uvm_physseg_get_start(psi) <= uvm_physseg_get_avail_start(psi));
	KASSERT(uvm_physseg_get_start(psi) <= uvm_physseg_get_avail_end(psi));
	KASSERT(uvm_physseg_get_avail_start(psi) <= uvm_physseg_get_end(psi));
	KASSERT(uvm_physseg_get_avail_end(psi) <= uvm_physseg_get_end(psi));

	low = atop(low);
	high = atop(high);

	/*
	 * Make sure that physseg falls within with range to be allocated from.
	 */
	if (high <= uvm_physseg_get_avail_start(psi) ||
	    low >= uvm_physseg_get_avail_end(psi))
		return -1;

	todo = num;
	candidate = ulmax(low, uvm_physseg_get_avail_start(psi) + hint);
	limit = ulmin(high, uvm_physseg_get_avail_end(psi));
	pg = uvm_physseg_get_pg(psi, candidate - uvm_physseg_get_start(psi));
	second_pass = false;

again:
	for (;; candidate++, pg++) {
		if (candidate >= limit) {
			if (hint == 0 || second_pass) {
				candidate = limit - 1;
				break;
			}
			second_pass = true;
			candidate = ulmax(low, uvm_physseg_get_avail_start(psi));
			limit = ulmin(limit, uvm_physseg_get_avail_start(psi) +
			    hint);
			pg = uvm_physseg_get_pg(psi, candidate - uvm_physseg_get_start(psi));
			goto again;
		}
#if defined(DEBUG)
		{
			paddr_t cidx = 0;
			const uvm_physseg_t bank = uvm_physseg_find(candidate, &cidx);
			KDASSERTMSG(bank == psi,
			    "uvm_physseg_find(%#lx) (%"PRIxPHYSSEG ") != psi %"PRIxPHYSSEG,
			     candidate, bank, psi);
			KDASSERTMSG(cidx == candidate - uvm_physseg_get_start(psi),
			    "uvm_physseg_find(%#lx): %#"PRIxPADDR" != off %"PRIxPADDR,
			     candidate, cidx, (paddr_t)candidate - uvm_physseg_get_start(psi));
		}
#endif
		if (VM_PAGE_IS_FREE(pg) == 0)
			continue;

		uvm_pglist_add(pg, rlist);
		if (--todo == 0) {
			break;
		}
	}

	/*
	 * The next time we need to search this segment,
	 * start just after the pages we just allocated.
	 */
	uvm_physseg_set_start_hint(psi, candidate + 1 - uvm_physseg_get_avail_start(psi));
	KASSERTMSG(uvm_physseg_get_start_hint(psi) <= uvm_physseg_get_avail_end(psi) -
	    uvm_physseg_get_avail_start(psi),
	    "%#lx %lu (%#lx) <= %#"PRIxPADDR" - %#"PRIxPADDR" (%#"PRIxPADDR")",
	    candidate + 1,
	    uvm_physseg_get_start_hint(psi),
	    uvm_physseg_get_start_hint(psi),
	    uvm_physseg_get_avail_end(psi),
	    uvm_physseg_get_avail_start(psi),
	    uvm_physseg_get_avail_end(psi) - uvm_physseg_get_avail_start(psi));

#ifdef PGALLOC_VERBOSE
	printf("got %d pgs\n", num - todo);
#endif
	return (num - todo); /* number of pages allocated */
}

static int
uvm_pglistalloc_simple(int num, paddr_t low, paddr_t high,
    struct pglist *rlist, int waitok)
{
	int fl, error;
	uint64_t ticket;
	uvm_physseg_t psi;
	int count = 0;

	/* Default to "lose". */
	error = ENOMEM;
	bool valid = false;

again:
	ticket = uvm_wait_prepare();

	/*
	 * Block all memory allocation and lock the free list.
	 */
	uvm_pgfl_lock();
	count++;

	/* Are there even any free pages? */
	if (uvm_availmem(false) <=
	    (uvmexp.reserve_pagedaemon + uvmexp.reserve_kernel))
		goto out;

	for (fl = 0; fl < VM_NFREELIST; fl++) {
#if (VM_PHYSSEG_STRAT == VM_PSTRAT_BIGFIRST)
		for (psi = uvm_physseg_get_last(); uvm_physseg_valid_p(psi); psi = uvm_physseg_get_prev(psi))
#else
		for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi); psi = uvm_physseg_get_next(psi))
#endif
		{
			if (uvm_physseg_get_free_list(psi) != fl)
				continue;

			int done = uvm_pglistalloc_s_ps(psi, num, low, high,
                            rlist);
			if (done >= 0) {
				valid = true;
				num -= done;
			}
			if (num == 0) {
				error = 0;
				goto out;
			}
		}

	}
	if (!valid) {
		uvm_pgfl_unlock();
		return EINVAL;
	}

out:
	/*
	 * check to see if we need to generate some free pages waking
	 * the pagedaemon.
	 */

	uvm_pgfl_unlock();
	uvm_kick_pdaemon();

	if (error) {
		if (waitok) {
			uvm_wait("pglalloc", ticket);
			goto again;
		} else
			uvm_pglistfree(rlist);
	}
#ifdef PGALLOC_VERBOSE
	if (!error)
		printf("pgalloc: %"PRIxMAX"..%"PRIxMAX"\n",
		       (uintmax_t) VM_PAGE_TO_PHYS(TAILQ_FIRST(rlist)),
		       (uintmax_t) VM_PAGE_TO_PHYS(TAILQ_LAST(rlist, pglist)));
#endif
	return (error);
}

int
uvm_pglistalloc(psize_t size, paddr_t low, paddr_t high, paddr_t alignment,
    paddr_t boundary, struct pglist *rlist, int nsegs, int waitok)
{
	uvm_physseg_t psi;
	int num, res;

	KASSERT(!cpu_intr_p());
	KASSERT(!cpu_softintr_p());
	KASSERT((alignment & (alignment - 1)) == 0);
	KASSERT((boundary & (boundary - 1)) == 0);

	/*
	 * Our allocations are always page granularity, so our alignment
	 * must be, too.
	 */
	if (alignment < PAGE_SIZE)
		alignment = PAGE_SIZE;
	if (boundary != 0 && boundary < size)
		return (EINVAL);
	num = atop(round_page(size));
	low = roundup2(low, alignment);

	TAILQ_INIT(rlist);

	/*
	 * A range that no segment has a page of is an error, and not one
	 * to wait out, however little memory is free.
	 */
	for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi)) {
		if (atop(high) > uvm_physseg_get_avail_start(psi) &&
		    atop(low) < uvm_physseg_get_avail_end(psi))
			break;
	}
	if (!uvm_physseg_valid_p(psi))
		return (EINVAL);

	if (nsegs < num || alignment != PAGE_SIZE || boundary != 0) {
		struct timespec t0, t1;
		uint64_t ns;
		int path = 0;

		/* Timed from the drain of the per-CPU free page caches. */
		SDT_PROBE4(sdt, uvm, contig, request, num, atop(alignment),
		    atop(boundary), waitok);
		nanouptime(&t0);
		uvm_pgflcache_pause();
		res = uvm_pglistalloc_contig(num, low, high, alignment,
					     boundary, rlist, waitok, &path);
		uvm_pgflcache_resume();
		nanouptime(&t1);
		timespecsub(&t1, &t0, &t1);
		ns = (uint64_t)t1.tv_sec * 1000000000 + t1.tv_nsec;
		SDT_PROBE3(sdt, uvm, contig, done, res, path, ns / 1000);
		uvm_contig_account(res, path, ns, waitok);
	} else {
		/*
		 * Turn off the caching of free pages - we need everything
		 * to be on the global freelists.
		 */
		uvm_pgflcache_pause();
		res = uvm_pglistalloc_simple(num, low, high, rlist, waitok);
		uvm_pgflcache_resume();
	}

	return (res);
}

/*
 * uvm_pglistfree: free a list of pages
 *
 * => pages should already be unmapped
 */

void
uvm_pglistfree(struct pglist *list)
{
	struct vm_page *pg;

	KASSERT(!cpu_intr_p());
	KASSERT(!cpu_softintr_p());

	while ((pg = TAILQ_FIRST(list)) != NULL) {
		TAILQ_REMOVE(list, pg, pageq.queue);
		uvm_pagefree(pg);
		STAT_DECR(uvm_pglistalloc_npages);
	}
}

void
uvm_pglistalloc_init(void)
{

	mutex_init(&uvm_pglistalloc_contig_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&uvm_contig_stat_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&uvm_frag_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&uvm_frag_cv, "fragwalk");
}

static void
uvm_contig_account(int error, int path, uint64_t ns, bool waitok)
{

	mutex_enter(&uvm_contig_stat_lock);
	uvm_contig_ev_requests.ev_count++;
	if (error != 0) {
		uvm_contig_ev_failed.ev_count++;
		/* These had only the free runs: nothing was moved for them. */
		if (!waitok && error == ENOMEM)
			uvm_contig_ev_failednowait.ev_count++;
	}
	else if (path == CONTIG_FREERUN)
		uvm_contig_ev_freerun.ev_count++;
	else if (path == CONTIG_RELOCATE)
		uvm_contig_ev_relocated.ev_count++;
	else if (path == CONTIG_AGGRESSIVE)
		uvm_contig_ev_aggressive.ev_count++;
	if (ns < 1000000)
		uvm_contig_ev_lat1ms.ev_count++;
	else if (ns < 10000000)
		uvm_contig_ev_lat10ms.ev_count++;
	else if (ns < 100000000)
		uvm_contig_ev_lat100ms.ev_count++;
	else if (ns < 1000000000)
		uvm_contig_ev_lat1s.ev_count++;
	else
		uvm_contig_ev_latlong.ev_count++;
	mutex_exit(&uvm_contig_stat_lock);
}

/*
 * vm.fragmentation: for each physical segment, the free-run histogram
 * (struct uvm_fragstat).
 *
 * Walking every page costs time in proportion to memory, so reads never
 * walk: they copy the last snapshot.  A kernel thread makes snapshots
 * on demand -- when a read finds the last one older than
 * vm.fragmentation.interval -- and paces itself to
 * vm.fragmentation.budget percent of one CPU, sleeping after each chunk
 * of pages in proportion to the CPU time the chunk took.  However
 * often anyone reads, the walk costs at most that share; allocation and
 * free pay nothing.  A reader with privilege does not get figures older
 * than the interval: its read, like a write to
 * vm.fragmentation.refresh, asks for one unpaced walk and waits for it.
 * A walker asleep for its budget wakes for such a request.
 *
 * The pages' free flags are read without the free list lock: a
 * snapshot, approximate while memory is being allocated, but every
 * free page counted is in exactly one counted run.  The segments are
 * walked without a lock: nothing unplugs physical memory at run time
 * (UVM_HOTPLUG is enabled in no configuration).
 */
#define	UVM_FRAG_CHUNK	16384		/* pages between pacing points */

static struct lwp *uvm_frag_lwp;
static bool uvm_frag_starting;
static bool uvm_frag_busy;		/* a walk is running */
static u_int uvm_frag_urgent;		/* walk unpaced (atomic) */
static uint64_t uvm_frag_gen;		/* snapshots made */
static uint64_t uvm_frag_want;		/* snapshots asked for */
static struct uvm_fragstat *uvm_frag_snap;
static int uvm_frag_nsnap;		/* segments in the snapshot */
static int uvm_frag_asnap;		/* uvm_frag_snap allocated for */
static uint64_t uvm_frag_when;		/* uptime (ns) the walk ended */
static int uvm_frag_interval = 1000;	/* ms; tunable */
static int uvm_frag_budget = 1;		/* percent of a CPU; tunable */

struct uvm_frag_pace {
	u_int		budget;		/* percent; 100: unpaced */
	uint64_t	rt0;		/* run time at the chunk's start */
	uint64_t	debt;		/* ns still to sleep */
};

static uint64_t
uvm_frag_now(void)
{
	struct timespec ts;

	nanouptime(&ts);
	return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

/* The walker's own run time: time it waited for a CPU does not count. */
static uint64_t
uvm_frag_rtime(void)
{
	struct bintime bt = { 0, 0 };
	struct timespec ts;

	addrulwp(curlwp, &bt);
	bintime2timespec(&bt, &ts);
	return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

/*
 * Sleep off the chunk just walked, beyond the budget.  The sleep ends
 * early, and the debt is dropped, when a walk is wanted at once.
 */
static void
uvm_frag_pace(struct uvm_frag_pace *p)
{
	const uint64_t tick = 1000000000 / hz;
	const uint64_t rt = uvm_frag_rtime();
	uint64_t t0, now;

	if (atomic_load_relaxed(&uvm_frag_urgent))
		p->budget = 100;
	if (rt > p->rt0)
		p->debt += (rt - p->rt0) * (100 - p->budget) / p->budget;
	if (p->budget == 100)
		p->debt = 0;
	if (p->debt < tick) {
		preempt_point();
		p->rt0 = uvm_frag_rtime();
		return;
	}

	mutex_enter(&uvm_frag_lock);
	t0 = uvm_frag_now();
	while (p->debt >= tick && !atomic_load_relaxed(&uvm_frag_urgent)) {
		(void)cv_timedwait(&uvm_frag_cv, &uvm_frag_lock,
		    (int)MIN(p->debt / tick, INT_MAX));
		now = uvm_frag_now();
		p->debt -= MIN(p->debt, now - t0);
		t0 = now;
	}
	mutex_exit(&uvm_frag_lock);
	p->rt0 = uvm_frag_rtime();
}

static void
uvm_fragstat_seg(uvm_physseg_t psi, struct uvm_fragstat *uf,
    struct uvm_frag_pace *pace)
{
	paddr_t i, n;
	uint64_t run;

	memset(uf, 0, sizeof(*uf));
	n = uvm_physseg_get_end(psi) - uvm_physseg_get_start(psi);
	uf->uf_npages = n;
	uf->uf_freelist = uvm_physseg_get_free_list(psi);
	run = 0;
	for (i = 0; i <= n; i++) {
		const bool isfree = i < n &&
		    (atomic_load_relaxed(&uvm_physseg_get_pg(psi, i)->flags) &
		    PG_FREE) != 0;

		if (isfree) {
			run++;
			uf->uf_nfree++;
		} else if (run != 0) {
			u_int k = MIN(ilog2(run), UVM_FRAG_ORDERS - 1);

			uf->uf_runs[k]++;
			uf->uf_maxrun = MAX(uf->uf_maxrun, run);
			run = 0;
		}
		if ((i % UVM_FRAG_CHUNK) == UVM_FRAG_CHUNK - 1)
			uvm_frag_pace(pace);
	}
}

static int
uvm_frag_nseg(void)
{
	uvm_physseg_t psi;
	int n = 0;

	for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi))
		n++;
	return n;
}

static void
uvm_frag_thread(void *arg)
{
	struct uvm_fragstat *buf = NULL, *t;
	struct uvm_frag_pace pace;
	uvm_physseg_t psi;
	int abuf = 0, nseg, i;

	mutex_enter(&uvm_frag_lock);
	for (;;) {
		while (uvm_frag_want <= uvm_frag_gen)
			cv_wait(&uvm_frag_cv, &uvm_frag_lock);
		uvm_frag_busy = true;
		pace.budget = atomic_swap_uint(&uvm_frag_urgent, 0) ? 100 :
		    atomic_load_relaxed(&uvm_frag_budget);
		mutex_exit(&uvm_frag_lock);

		nseg = uvm_frag_nseg();
		if (nseg > abuf) {
			if (buf != NULL)
				kmem_free(buf, abuf * sizeof(*buf));
			buf = kmem_alloc(nseg * sizeof(*buf), KM_SLEEP);
			abuf = nseg;
		}
		pace.rt0 = uvm_frag_rtime();
		pace.debt = 0;
		i = 0;
		for (psi = uvm_physseg_get_first();
		     uvm_physseg_valid_p(psi) && i < nseg;
		     psi = uvm_physseg_get_next(psi))
			uvm_fragstat_seg(psi, &buf[i++], &pace);

		/* Publish: the walked buffer and the old one trade places. */
		mutex_enter(&uvm_frag_lock);
		t = uvm_frag_snap;
		uvm_frag_snap = buf;
		buf = t;
		nseg = uvm_frag_asnap;
		uvm_frag_asnap = abuf;
		abuf = nseg;
		uvm_frag_nsnap = i;
		uvm_frag_when = uvm_frag_now();
		uvm_frag_gen++;
		uvm_frag_busy = false;
		cv_broadcast(&uvm_frag_cv);
	}
}

/* Start the walker if it is not running.  Called with uvm_frag_lock. */
static int
uvm_frag_start(void)
{
	struct lwp *l;
	int error;

	while (uvm_frag_lwp == NULL) {
		if (uvm_frag_starting) {
			cv_wait(&uvm_frag_cv, &uvm_frag_lock);
			continue;
		}
		uvm_frag_starting = true;
		mutex_exit(&uvm_frag_lock);
		/* Time-sharing: even unpaced, user threads get the CPU. */
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_TS,
		    NULL, uvm_frag_thread, NULL, &l, "fragwalk");
		mutex_enter(&uvm_frag_lock);
		uvm_frag_starting = false;
		cv_broadcast(&uvm_frag_cv);
		if (error)
			return error;
		uvm_frag_lwp = l;
	}
	return 0;
}

/*
 * Ask for a snapshot that starts after this call and wait for it; a
 * running walk started before.  Called with uvm_frag_lock.
 */
static int
uvm_frag_fresh(void)
{
	const uint64_t target = uvm_frag_gen + (uvm_frag_busy ? 2 : 1);
	int error;

	if (uvm_frag_want < target)
		uvm_frag_want = target;
	atomic_store_relaxed(&uvm_frag_urgent, 1);
	cv_broadcast(&uvm_frag_cv);
	while (uvm_frag_gen < target) {
		error = cv_wait_sig(&uvm_frag_cv, &uvm_frag_lock);
		if (error)
			return error;
	}
	return 0;
}

static int
sysctl_vm_fragmentation(SYSCTLFN_ARGS)
{
	struct uvm_fragstat *buf;
	size_t need, have;
	bool stale, priv;
	int error;

	if (newp != NULL)
		return EPERM;
	have = uvm_frag_nseg() * sizeof(*buf);
	if (oldp == NULL) {
		*oldlenp = have;
		return 0;
	}
	priv = kauth_authorize_system(l->l_cred, KAUTH_SYSTEM_SYSCTL,
	    KAUTH_REQ_SYSTEM_SYSCTL_PRVT, NULL, NULL, NULL) == 0;

	/*
	 * We may wait for a walk: not with the sysctl tree locked.
	 * Allocate before taking our lock, so as not to hold up the
	 * walker.
	 */
	sysctl_unlock();
	buf = kmem_alloc(have, KM_SLEEP);
	mutex_enter(&uvm_frag_lock);
	error = uvm_frag_start();
	if (error == 0) {
		stale = uvm_frag_gen == 0 ||
		    uvm_frag_now() - uvm_frag_when >=
		    (uint64_t)atomic_load_relaxed(&uvm_frag_interval) *
		    1000000;
		if (uvm_frag_gen == 0 || (stale && priv)) {
			/* The first, or one who may have it now: wait. */
			error = uvm_frag_fresh();
		} else if (stale && uvm_frag_want <= uvm_frag_gen) {
			/* The others get the old one; a new one is coming. */
			uvm_frag_want = uvm_frag_gen + 1;
			cv_broadcast(&uvm_frag_cv);
		}
	}
	if (error == 0) {
		need = uvm_frag_nsnap * sizeof(*buf);
		if (*oldlenp < need || have < need) {
			/* Too small; or segments were added since we counted. */
			*oldlenp = need;
			error = ENOMEM;
		} else
			memcpy(buf, uvm_frag_snap, need);
	}
	mutex_exit(&uvm_frag_lock);

	if (error == 0) {
		error = sysctl_copyout(l, buf, oldp, need);
		if (error == 0)
			*oldlenp = need;
	}
	kmem_free(buf, have);
	sysctl_relock();
	return error;
}

static int
sysctl_vm_fragmentation_age(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int ms;

	mutex_enter(&uvm_frag_lock);
	ms = uvm_frag_gen == 0 ? -1 :
	    (int)MIN((uvm_frag_now() - uvm_frag_when) / 1000000, INT_MAX);
	mutex_exit(&uvm_frag_lock);
	node.sysctl_data = &ms;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
sysctl_vm_fragmentation_refresh(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int n = 0, error;

	node.sysctl_data = &n;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (n != 1)
		return EINVAL;
	sysctl_unlock();	/* not while we wait for the walk */
	mutex_enter(&uvm_frag_lock);
	error = uvm_frag_start();
	if (error == 0)
		error = uvm_frag_fresh();
	mutex_exit(&uvm_frag_lock);
	sysctl_relock();
	return error;
}

static int
sysctl_vm_fragmentation_tune(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int t, error;

	t = *(int *)rnode->sysctl_data;
	node.sysctl_data = &t;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (rnode->sysctl_data == &uvm_frag_budget ? t < 1 || t > 100 : t < 0)
		return EINVAL;
	atomic_store_relaxed((int *)rnode->sysctl_data, t);
	return 0;
}

SYSCTL_SETUP(sysctl_vm_fragmentation_setup, "vm.fragmentation")
{
	const struct sysctlnode *rnode;

	if (sysctl_createv(clog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "contig",
	    SYSCTL_DESCR("Contiguous physical memory allocation"),
	    NULL, 0, NULL, 0,
	    CTL_VM, CTL_CREATE, CTL_EOL) == 0) {
		/* Where pages cannot be relocated: off, and it stays off. */
		if (!uvm_page_relocate_safe)
			uvm_contig_relocate = false;
		sysctl_createv(clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT | (uvm_page_relocate_safe ?
		    CTLFLAG_READWRITE : CTLFLAG_READONLY),
		    CTLTYPE_BOOL, "relocate",
		    SYSCTL_DESCR("Relocate pages to make contiguous runs"),
		    NULL, 0, &uvm_contig_relocate, 0,
		    CTL_CREATE, CTL_EOL);
	}

	if (sysctl_createv(clog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "fragmentation",
	    SYSCTL_DESCR("Free physical memory by run length"),
	    NULL, 0, NULL, 0,
	    CTL_VM, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_STRUCT, "stats",
	    SYSCTL_DESCR("Free-run histogram of each physical segment "
		"(struct uvm_fragstat), from the last walk"),
	    sysctl_vm_fragmentation, 0, NULL, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_INT, "age",
	    SYSCTL_DESCR("Milliseconds since the last walk ended "
		"(-1: none yet)"),
	    sysctl_vm_fragmentation_age, 0, NULL, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
	    CTLTYPE_INT, "interval",
	    SYSCTL_DESCR("Age in milliseconds at which a read starts "
		"a new walk"),
	    sysctl_vm_fragmentation_tune, 0, &uvm_frag_interval, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
	    CTLTYPE_INT, "budget",
	    SYSCTL_DESCR("Percent of one CPU a walk may use (1-100)"),
	    sysctl_vm_fragmentation_tune, 0, &uvm_frag_budget, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
	    CTLTYPE_INT, "refresh",
	    SYSCTL_DESCR("Write 1: walk now, unpaced, and wait for it"),
	    sysctl_vm_fragmentation_refresh, 0, NULL, 0,
	    CTL_CREATE, CTL_EOL);
}
