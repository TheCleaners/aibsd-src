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
 * Contiguous allocation under controlled fragmentation, for the
 * baseline of UVM's contiguous allocator (t_contig).
 *
 *	kern.contig_test.fragment = P	pin every even-numbered page of P
 *					percent of each free list, leaving
 *					the odd ones free: no free run
 *					longer than one page among them
 *	kern.contig_test.fragment_movable = P
 *					the same, but the held pages are
 *					movable: unwired pages of an
 *					anonymous memory object, on the
 *					paging queues, mapped in the kernel
 *					and filled with a pattern
 *	kern.contig_test.verify = 1	check the pattern in every held
 *					movable page, through the mapping
 *	kern.contig_test.alloc = N	one contiguous request of N pages
 *					that may not wait (N > 0) or may
 *					(N < 0, for -N pages), then freed
 *	kern.contig_test.hold = N	one request of N pages that may
 *					wait, kept until release, so that
 *					further requests look elsewhere
 *	kern.contig_test.sweep = N	a request that may wait for each
 *					run of N pages of physical memory
 *					in turn, freed at once: relocates
 *					every movable page there is
 *	kern.contig_test.straddle = N	ask for a free run of N pages that
 *					lies across the point where the
 *					search of its segment starts
 *	kern.contig_test.fill_movable = N
 *					take N percent of the free pages
 *					and hold them all as movable pages,
 *					with no gaps
 *	kern.contig_test.squeeze = N	starve, then a request of N pages
 *					that may wait, while a thread takes
 *					the first pages the page daemon frees
 *	kern.contig_test.served = N	a request of N pages that has to
 *					wait for memory and must then be
 *					served; releases everything
 *	kern.contig_test.served2 = N	the same, two requests at once
 *	kern.contig_test.served_same = N the same, both for the same run
 *	kern.contig_test.starve = 1	take every free page a process may
 *					have, until release
 *	kern.contig_test.drain = 1	have every pool give back its idle
 *					pages, as the page daemon does when
 *					memory is short
 *	kern.contig_test.census = N	what is in memory, and what stands
 *					in the way of each run of N pages
 *	kern.contig_test.profile = 1	what each page would cost to free,
 *					and for aligned blocks of several
 *					sizes the costliest page in each
 *	kern.contig_test.release = 1	free the pinned and the kept pages
 *	kern.contig_test.result		"ok <ns>", "<errno> <ns>", or
 *					what fragment pinned
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kthread.h>
#include <sys/pool.h>
#include <sys/types.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/time.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pdpolicy.h>
#include <uvm/uvm_physseg.h>

#include "../h_tester_run.h"

static char result[1280];
static kmutex_t run_lock;		/* one operation at a time */
static struct pglist pinned;
static size_t npinned;
static struct uvm_object *holder;	/* owns the movable held pages */
static vaddr_t holder_va;		/* where it is mapped, or 0 */
static vsize_t holder_size;		/* of the mapping */
static bool holder_fill;		/* no page was freed to make gaps */
static voff_t holder_used;		/* offsets below this have had pages */
static struct pglist kept;		/* runs kept by hold */

/* What a held movable page contains, from its offset in the holder. */
#define	PATTERN(o)	((uint64_t)(o) * 0x9e3779b97f4a7c15ULL + 0x636f6e746967ULL)

static void
release(void)
{
	struct vm_page *pg;

	while ((pg = TAILQ_FIRST(&pinned)) != NULL) {
		TAILQ_REMOVE(&pinned, pg, pageq.queue);
		uvm_pagefree(pg);
	}
	if (holder != NULL) {
		if (holder_va != 0) {
			/* Drops the mapping's reference. */
			uvm_unmap(kernel_map, holder_va,
			    holder_va + holder_size);
			holder_va = 0;
		}
		uao_detach(holder);	/* frees its pages */
		holder = NULL;
	}
	uvm_pglistfree(&kept);
	npinned = 0;
}

/*
 * Write the pattern in every page that will be held, or check it in
 * every page that is, through the kernel mapping: the pages are found under the holder's lock a batch
 * at a time, and touched without it, as a fault takes it.  Returns the
 * pages that did not hold their pattern; *np is the pages visited.
 */
static size_t
holder_walk(bool write, size_t *np)
{
	static voff_t batch[512];	/* run_lock */
	struct vm_page *pg;
	volatile uint64_t *p;
	const size_t last = PAGE_SIZE / sizeof(*p) - 1;
	size_t bad = 0, n, i;
	voff_t o;

	*np = 0;
	for (o = 0; o < holder_used;) {
		n = 0;
		rw_enter(holder->vmobjlock, RW_READER);
		for (; o < holder_used && n < __arraycount(batch);
		     o += PAGE_SIZE) {
			pg = uvm_pagelookup(holder, o);
			/* To fill: those that will stay. */
			if (pg != NULL && (!write || holder_fill ||
			    (atop(VM_PAGE_TO_PHYS(pg)) & 1) == 0))
				batch[n++] = o;
		}
		rw_exit(holder->vmobjlock);
		for (i = 0; i < n; i++) {
			p = (void *)(holder_va + (vaddr_t)batch[i]);
			if (write) {
				p[0] = PATTERN(batch[i]);
				p[last] = ~PATTERN(batch[i]);
			} else if (p[0] != PATTERN(batch[i]) ||
			    p[last] != ~PATTERN(batch[i]))
				bad++;
		}
		*np += n;
	}
	return bad;
}

/*
 * Pin every even-numbered page of P percent of each free list's pages,
 * so that every list is fragmented, not only the one ordinary
 * allocations prefer.  Stays clear of the reserves: at 100 percent,
 * all that is left free is the reserves and the odd pages.
 *
 * Wired: the held pages belong to nobody and can never move.  Movable:
 * they belong to an anonymous memory object, dirty and active, as a
 * process's memory would be, so the page daemon may page them out
 * where there is swap, and whatever relocates pages may move them.
 */
static void
fragment(int percent, bool movable, bool fill)
{
	struct pglist odd;
	struct vm_page *pg;
	uvm_physseg_t psi;
	size_t want[VM_NFREELIST], i, nodd, total, n;
	voff_t off, o;
	int fl, error;

	release();
	TAILQ_INIT(&odd);
	memset(want, 0, sizeof(want));
	for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi))
		want[uvm_physseg_get_free_list(psi)] +=
		    (uvm_physseg_get_end(psi) - uvm_physseg_get_start(psi)) *
		    percent / 100;
	nodd = 0;
	if (movable) {
		total = 0;
		for (fl = 0; fl < VM_NFREELIST; fl++)
			total += want[fl];
		holder = uao_create(ptoa((voff_t)total), 0);
		holder_fill = fill;

		/*
		 * Map the holder in the kernel before it has pages, and
		 * fill the pages that will stay before the others are
		 * freed: the page tables and whatever else mapping takes
		 * are then allocated elsewhere, not in the gaps to come,
		 * where each such page would rule out the run it is in.
		 * The mapping holds a reference of its own.
		 */
		holder_size = (vsize_t)ptoa(total);
		holder_va = vm_map_min(kernel_map);
		uao_reference(holder);
		error = total == 0 ? ENOMEM :
		    uvm_map(kernel_map, &holder_va, holder_size, holder, 0, 0,
		    UVM_MAPFLAG(UVM_PROT_RW, UVM_PROT_RW, UVM_INH_NONE,
		    UVM_ADV_RANDOM, 0));
		if (error) {
			uao_detach(holder);
			holder_va = 0;
		}

		off = 0;
		rw_enter(holder->vmobjlock, RW_WRITER);
		for (fl = VM_NFREELIST - 1; fl >= 0; fl--) {
			for (i = 0; i < want[fl]; i++) {
				if (uvm_availmem(false) <= uvmexp.freetarg * 2)
					break;
				pg = uvm_pagealloc_strat(holder, off, NULL, 0,
				    UVM_PGA_STRAT_ONLY, fl);
				if (pg == NULL)
					break;
				off += PAGE_SIZE;
				pg->flags &= ~PG_FAKE;
				uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
				uvm_page_unbusy(&pg, 1);
			}
		}
		rw_exit(holder->vmobjlock);
		holder_used = off;

		/*
		 * Fill the even ones through the mapping: they are then
		 * mapped, referenced and dirty, as memory in use is, and
		 * verify can tell whether each still holds its own
		 * contents.
		 */
		if (holder_va != 0)
			(void)holder_walk(true, &n);

		/* Free the odd ones; the even ones go on the paging queues. */
		rw_enter(holder->vmobjlock, RW_WRITER);
		for (o = 0; o < off; o += PAGE_SIZE) {
			pg = uvm_pagelookup(holder, o);
			KASSERT(pg != NULL);
			if (!fill && (atop(VM_PAGE_TO_PHYS(pg)) & 1) != 0) {
				uvm_pagefree(pg);
				nodd++;
			} else {
				uvm_pagelock(pg);
				uvm_pageactivate(pg);
				uvm_pageunlock(pg);
				npinned++;
			}
		}
		rw_exit(holder->vmobjlock);
		snprintf(result, sizeof(result), "pinned %zu freed %zu%s",
		    npinned, nodd, holder_va != 0 ? "" : ", not mapped");
		return;
	}
	/*
	 * Highest list first: on most ports the small, low-address lists
	 * come last, and the reserve floor would otherwise spare them.
	 */
	for (fl = VM_NFREELIST - 1; fl >= 0; fl--) {
		for (i = 0; i < want[fl]; i++) {
			if (uvm_availmem(false) <= uvmexp.freetarg * 2)
				break;
			pg = uvm_pagealloc_strat(NULL, 0, NULL, 0,
			    UVM_PGA_STRAT_ONLY, fl);
			if (pg == NULL)
				break;
			if ((atop(VM_PAGE_TO_PHYS(pg)) & 1) == 0) {
				TAILQ_INSERT_TAIL(&pinned, pg, pageq.queue);
				npinned++;
			} else {
				TAILQ_INSERT_TAIL(&odd, pg, pageq.queue);
				nodd++;
			}
		}
	}
	while ((pg = TAILQ_FIRST(&odd)) != NULL) {
		TAILQ_REMOVE(&odd, pg, pageq.queue);
		uvm_pagefree(pg);
	}
	snprintf(result, sizeof(result), "pinned %zu freed %zu", npinned,
	    nodd);
}

static void
verify(void)
{
	size_t bad, n;

	if (holder == NULL || holder_va == 0) {
		snprintf(result, sizeof(result), "nothing to verify");
		return;
	}
	bad = holder_walk(false, &n);
	snprintf(result, sizeof(result), "verified %zu bad %zu", n, bad);
}

static void
alloc(int n, bool hold)
{
	struct pglist list;
	struct timespec t0, t1;
	const bool waitok = n < 0;
	const psize_t size = ptoa((psize_t)(waitok ? -n : n));
	uint64_t ns;
	int error;

	nanouptime(&t0);
	error = uvm_pglistalloc(size, 0, ~(paddr_t)0, PAGE_SIZE, 0, &list,
	    1, waitok);
	nanouptime(&t1);
	if (error == 0 && hold)
		TAILQ_CONCAT(&kept, &list, pageq.queue);
	else if (error == 0)
		uvm_pglistfree(&list);
	timespecsub(&t1, &t0, &t1);
	ns = (uint64_t)t1.tv_sec * 1000000000 + t1.tv_nsec;
	if (error == 0)
		snprintf(result, sizeof(result), "ok %" PRIu64, ns);
	else
		snprintf(result, sizeof(result), "%d %" PRIu64, error, ns);
}

/*
 * The search of a segment starts where the last request served from it
 * ended, and wraps around.  Make a free run of n pages that begins below
 * that point and ends above it, and ask for exactly that run.
 */
static void
straddle(int n)
{
	const psize_t size = ptoa((psize_t)n);
	struct pglist list;
	paddr_t a;
	int error, step = 1;

	/* Twice the run, anywhere. */
	error = uvm_pglistalloc(2 * size, 0, ~(paddr_t)0, PAGE_SIZE, 0,
	    &list, 1, 0);
	if (error)
		goto out;
	a = VM_PAGE_TO_PHYS(TAILQ_FIRST(&list));
	uvm_pglistfree(&list);

	/* Its first half: the next search starts in the middle. */
	step = 2;
	error = uvm_pglistalloc(size, a, a + size, PAGE_SIZE, 0, &list, 1, 0);
	if (error)
		goto out;
	uvm_pglistfree(&list);

	/* One page further on: this run lies across the middle. */
	step = 3;
	error = uvm_pglistalloc(size, a + PAGE_SIZE, a + size + PAGE_SIZE,
	    PAGE_SIZE, 0, &list, 1, 0);
	if (error == 0)
		uvm_pglistfree(&list);
out:
	if (error)
		snprintf(result, sizeof(result), "step %d: error %d", step,
		    error);
	else
		snprintf(result, sizeof(result), "ok");
}

/*
 * Take free pages until a process gets no more: a request that has to
 * move pages then finds none to move them to, until the page daemon
 * has freed some.
 */
static void
starve(void)
{
	struct vm_page *pg;
	size_t n = 0;

	while ((pg = uvm_pagealloc(NULL, 0, NULL, 0)) != NULL) {
		TAILQ_INSERT_TAIL(&pinned, pg, pageq.queue);
		n++;
	}
	snprintf(result, sizeof(result), "starved %zu", n);
}

/*
 * A request made with no page free, and a thread that takes what the
 * page daemon frees first, up to a few times the request: the request
 * finds no page to move pages to and has to wait for more.
 */
static struct pglist eaten;
static size_t eater_max;
static bool eater_stop;
static struct lwp *eater_watch;	/* stop once it waits for memory */
static kmutex_t eater_lock;	/* stopping, against taking one more page */

/* On return the thread takes no more pages. */
static void
eater_halt(void)
{

	mutex_enter(&eater_lock);
	eater_stop = true;
	mutex_exit(&eater_lock);
}

static void
eater(void *arg)
{
	struct lwp *const watch = eater_watch;
	const int start = getticks();
	const char *wmesg;
	struct vm_page *pg;
	size_t n = 0;

	while (n < eater_max) {
		if (watch != NULL) {
			/* The request's wait for the page daemon. */
			wmesg = atomic_load_relaxed(&watch->l_wmesg);
			if (watch->l_stat == LSSLEEP && wmesg != NULL &&
			    strcmp(wmesg, "pglcontig") == 0)
				break;
			if (getticks() - start > 10 * hz)
				break;
		}
		mutex_enter(&eater_lock);
		if (eater_stop) {
			mutex_exit(&eater_lock);
			break;
		}
		pg = uvm_pagealloc(NULL, 0, NULL, 0);
		mutex_exit(&eater_lock);
		if (pg == NULL) {
			/*
			 * Watching: not a tick's sleep, in which the page
			 * daemon would free enough for the request not to
			 * have to wait.
			 */
			if (watch != NULL && ncpu > 1)
				yield();
			else
				kpause("contigeat", false, 1, NULL);
			continue;
		}
		TAILQ_INSERT_TAIL(&eaten, pg, pageq.queue);
		n++;
	}
	kthread_exit(0);
}

static void
squeeze(int n)
{
	struct lwp *l;
	int error;

	starve();
	TAILQ_INIT(&eaten);
	eater_max = 4 * (size_t)n;
	eater_watch = NULL;
	eater_stop = false;
	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, eater, NULL, &l, "contigeat");
	if (error) {
		snprintf(result, sizeof(result), "kthread_create: %d", error);
		return;
	}
	alloc(-n, false);
	eater_halt();
	(void)kthread_join(l);
	TAILQ_CONCAT(&pinned, &eaten, pageq.queue);
}

/*
 * A request that has to wait for memory, and must then be served.
 *
 * Every free page a process may have is taken as a page of an
 * anonymous object.  A run of n of them is given contents and put on
 * the paging queues, so that those pages can move, and that run is
 * asked for (or two runs, by two requests at once): all of its pages
 * have to move, and there is nowhere to
 * move them to.  A thread takes what the page daemon frees until it
 * sees the request waiting for the page daemon; from then on what is
 * freed is there to be had, and nothing stands in the request's way.
 * The page daemon needs something it can free: the caller's business.
 */
struct served_req {
	paddr_t		base;
	int		n;
	int		error;
	bool		giveback;	/* free the run at once: another wants it */
	struct pglist	list;
};

static void
served_request(struct served_req *r)
{

	r->error = uvm_pglistalloc(ptoa((psize_t)r->n), ptoa(r->base),
	    ptoa(r->base + r->n), PAGE_SIZE, 0, &r->list, 1, 1);
	if (r->error == 0 && r->giveback) {
		/*
		 * The run is for the other request to have.  A page of it
		 * that the thread took would never move, and the other
		 * request would be right to fail.
		 */
		eater_halt();
		uvm_pglistfree(&r->list);
	}
}

static void
served_other(void *arg)
{

	served_request(arg);
	kthread_exit(0);
}

static void
served(int n, int nreq, bool same)
{
	/* Requests for the same run: one run, which each gives back. */
	const int nruns = same ? 1 : nreq;
	struct served_req req[2];
	struct timespec t0, t1;
	struct vm_page *pg, *spg = NULL;
	struct uvm_object *scratch;
	struct lwp *l, *l2 = NULL;
	uvm_physseg_t psi;
	paddr_t start, end, i, pa;
	vaddr_t sva;
	voff_t off, *offs;
	uint64_t *sp;
	size_t w;
	size_t moved = 0, bad = 0, taken = 0, paged = 0;
	int error, k, q, found = 0;

	KASSERT(nreq >= 1 && nreq <= (int)__arraycount(req));
	release();
	offs = kmem_alloc(nreq * n * sizeof(*offs), KM_SLEEP);

	/*
	 * A page to write contents from and read them into: mapped and
	 * wired now, while there is memory for that.
	 */
	scratch = uao_create(PAGE_SIZE, 0);
	sva = vm_map_min(kernel_map);
	error = uvm_map(kernel_map, &sva, PAGE_SIZE, scratch, 0, 0,
	    UVM_MAPFLAG(UVM_PROT_RW, UVM_PROT_RW, UVM_INH_NONE,
	    UVM_ADV_RANDOM, 0));
	if (error) {
		uao_detach(scratch);
		sva = 0;
	} else if ((error = uvm_map_pageable(kernel_map, sva,
	    sva + PAGE_SIZE, false, 0)) == 0) {
		rw_enter(scratch->vmobjlock, RW_READER);
		spg = uvm_pagelookup(scratch, 0);
		rw_exit(scratch->vmobjlock);
	}
	if (spg == NULL) {
		snprintf(result, sizeof(result), "no scratch page: %d",
		    error);
		goto out;
	}
	sp = (uint64_t *)sva;

	holder = uao_create(ptoa((voff_t)uvmexp.npages), 0);
	holder_va = 0;
	holder_fill = true;
	rw_enter(holder->vmobjlock, RW_WRITER);
	for (off = 0;; off += PAGE_SIZE) {
		pg = uvm_pagealloc(holder, off, NULL, 0);
		if (pg == NULL)
			break;
		pg->flags &= ~PG_FAKE;
		uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
		uvm_page_unbusy(&pg, 1);
	}
	holder_used = off;

	/* Runs that were free: all of each is the holder's now. */
	for (psi = uvm_physseg_get_first();
	     found < nruns && uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi)) {
		start = uvm_physseg_get_start(psi);
		end = uvm_physseg_get_avail_end(psi);
		for (i = roundup(uvm_physseg_get_avail_start(psi), n);
		     found < nruns && i + n <= end; i += n) {
			for (k = 0; k < n; k++) {
				pg = uvm_physseg_get_pg(psi, i + k - start);
				if ((pg->flags & PG_FREE) != 0 ||
				    pg->uobject != holder)
					break;
			}
			if (k < n)
				continue;
			for (k = 0; k < n; k++) {
				pg = uvm_physseg_get_pg(psi, i + k - start);
				offs[found * n + k] = pg->offset;
				for (w = 0; w < PAGE_SIZE / sizeof(*sp); w++)
					sp[w] = PATTERN(pg->offset) + w;
				uvm_pagecopy(spg, pg);
				uvm_pagelock(pg);
				uvm_pageactivate(pg);
				uvm_pageunlock(pg);
			}
			req[found].base = i;
			req[found].n = n;
			req[found].error = 0;
			req[found].giveback = same;
			TAILQ_INIT(&req[found].list);
			found++;
		}
	}
	rw_exit(holder->vmobjlock);
	if (found < nruns) {
		snprintf(result, sizeof(result),
		    "no free run of %d pages (%d of %d)", n, found + 1, nruns);
		goto out;
	}

	if (same) {
		req[1] = req[0];
		TAILQ_INIT(&req[1].list);
	}

	/*
	 * The thread takes what is freed until it sees the request
	 * waiting, but not all that the caller left for the page daemon
	 * to free.
	 */
	TAILQ_INIT(&eaten);
	eater_max = 64 * (size_t)n;
	eater_watch = curlwp;
	eater_stop = false;
	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, eater, NULL, &l, "contigeat");
	if (error) {
		snprintf(result, sizeof(result), "kthread_create: %d", error);
		goto out;
	}
	/* What the page daemon has freed in the meantime. */
	while ((pg = uvm_pagealloc(NULL, 0, NULL, 0)) != NULL)
		TAILQ_INSERT_TAIL(&pinned, pg, pageq.queue);

	/* The requests, the second one from a thread of its own. */
	nanouptime(&t0);
	if (nreq > 1 && kthread_create(PRI_NONE,
	    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL, served_other, &req[1],
	    &l2, "contigreq") != 0) {
		l2 = NULL;
		req[1].error = EAGAIN;
	}
	served_request(&req[0]);
	if (l2 != NULL)
		(void)kthread_join(l2);
	nanouptime(&t1);
	eater_halt();
	(void)kthread_join(l);
	TAILQ_FOREACH(pg, &eaten, pageq.queue) {
		pa = VM_PAGE_TO_PHYS(pg);
		for (q = 0; q < nruns; q++) {
			if (pa >= ptoa(req[q].base) &&
			    pa < ptoa(req[q].base + n))
				taken++;
		}
	}
	TAILQ_CONCAT(&pinned, &eaten, pageq.queue);
	error = 0;
	for (q = 0; q < nreq; q++) {
		if (req[q].error == 0 && !req[q].giveback)
			uvm_pglistfree(&req[q].list);
		else if (req[q].error != 0 && error == 0)
			error = req[q].error;
	}

	/* No longer needed, and paging in may need them. */
	while ((pg = TAILQ_FIRST(&pinned)) != NULL) {
		TAILQ_REMOVE(&pinned, pg, pageq.queue);
		uvm_pagefree(pg);
	}

	/*
	 * Each page of each run: elsewhere now, with what it had.  The
	 * page daemon may have paged one out meanwhile, or be at it: a
	 * page that is being written to swap is busy, and encrypted in
	 * place until that is done.  Then wait for it and read it back;
	 * if it is lost, a page of zeroes comes instead.
	 */
	for (q = 0; q < nruns; q++) {
		for (k = 0; k < n; k++) {
			bool out = false;

			rw_enter(holder->vmobjlock, RW_WRITER);
			pg = uvm_pagelookup(holder, offs[q * n + k]);
			if (pg == NULL || (pg->flags & PG_BUSY) != 0) {
				int npages = 1;

				/* Unlocks the object; the page is busy. */
				out = true;
				pg = NULL;
				if ((*holder->pgops->pgo_get)(holder,
				    offs[q * n + k], &pg, &npages, 0,
				    VM_PROT_READ, UVM_ADV_RANDOM,
				    PGO_SYNCIO) != 0) {
					bad++;
					continue;
				}
				rw_enter(holder->vmobjlock, RW_WRITER);
				uvm_page_unbusy(&pg, 1);
				paged++;
			}
			pa = VM_PAGE_TO_PHYS(pg);
			if (out || pa < ptoa(req[q].base) ||
			    pa >= ptoa(req[q].base + n))
				moved++;
			rw_enter(scratch->vmobjlock, RW_WRITER);
			uvm_pagecopy(pg, spg);
			rw_exit(scratch->vmobjlock);
			rw_exit(holder->vmobjlock);
			for (w = 0; w < PAGE_SIZE / sizeof(*sp); w++) {
				if (sp[w] != PATTERN(offs[q * n + k]) + w) {
					bad++;
					break;
				}
			}
		}
	}

	timespecsub(&t1, &t0, &t1);
	snprintf(result, sizeof(result),
	    "%s%.0d %" PRIu64 " moved %zu bad %zu taken %zu"
	    " paged out %zu",
	    error == 0 ? "ok" : "", error,
	    (uint64_t)t1.tv_sec * 1000000000 + t1.tv_nsec, moved, bad, taken,
	    paged);
out:
	release();
	if (sva != 0)	/* drops the mapping's reference */
		uvm_unmap(kernel_map, sva, sva + PAGE_SIZE);
	kmem_free(offs, nreq * n * sizeof(*offs));
}

/*
 * Every pool once around: pool_drain takes them in turn, leaving out
 * those with no pages, so the first may not come round again.
 */
static void
drain(void)
{
	struct pool *first = NULL, *pp;
	const int before = pool_totalpages();
	int n = 0;

	do {
		(void)pool_drain(&pp);
		if (first == NULL)
			first = pp;
	} while (++n < 1024 && (n == 1 || pp != first));
	snprintf(result, sizeof(result), "drained %d pools, pages %d -> %d",
	    n, before, pool_totalpages());
}

static void
sweep(int n)
{
	struct pglist list;
	struct timespec t0, t1;
	uvm_physseg_t psi;
	paddr_t base, end;
	size_t tried = 0, made = 0;

	nanouptime(&t0);
	for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi)) {
		end = uvm_physseg_get_avail_end(psi);
		for (base = roundup(uvm_physseg_get_avail_start(psi), n);
		     base + n <= end; base += n) {
			/* Long enough, on a machine with much memory. */
			if ((tried & 1023) == 0) {
				nanouptime(&t1);
				if (t1.tv_sec - t0.tv_sec >= 120)
					goto out;
			}
			/* A run that ends where addresses do cannot be asked for. */
			if (ptoa(base + n) < ptoa(base))
				break;
			tried++;
			if (uvm_pglistalloc(ptoa((psize_t)n), ptoa(base),
			    ptoa(base + n), PAGE_SIZE, 0, &list, 1, 1) == 0) {
				uvm_pglistfree(&list);
				made++;
			}
		}
	}
out:
	nanouptime(&t1);
	timespecsub(&t1, &t0, &t1);
	snprintf(result, sizeof(result), "swept %zu runs, made %zu, %lld ms",
	    tried, made, (long long)t1.tv_sec * 1000 + t1.tv_nsec / 1000000);
}

/*
 * What memory holds, by what can be done with it, and for each run of
 * n pages, the first kind found in it that cannot move.  Read without
 * locks: a picture of a system at rest.
 */
static void
census(int n)
{
	enum { FREE, MOVABLE, UNOWNED, WIRED, LOANED, BUSY, UNQUEUED, NKIND };
	static const char *const name[NKIND] = { "free", "movable",
	    "unowned", "wired", "loaned", "busy", "unqueued" };
	size_t pages[NKIND], blocked[NKIND], runs = 0, clean = 0;
	uvm_physseg_t psi;
	struct vm_page *pg;
	paddr_t i, start, end;
	uint32_t flags;
	int k, first;
	size_t len;

	memset(pages, 0, sizeof(pages));
	memset(blocked, 0, sizeof(blocked));
	for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi)) {
		start = uvm_physseg_get_avail_start(psi);
		end = uvm_physseg_get_avail_end(psi);
		first = -1;
		for (i = roundup(start, n); i + n <= end; i++) {
			pg = uvm_physseg_get_pg(psi,
			    i - uvm_physseg_get_start(psi));
			flags = pg->flags;
			if ((flags & PG_FREE) != 0)
				k = FREE;
			else if ((flags & PG_STAT) == 0)
				k = UNOWNED;
			else if (pg->wire_count != 0)
				k = WIRED;
			else if (pg->loan_count != 0)
				k = LOANED;
			else if ((flags & (PG_BUSY | PG_RELEASED |
			    PG_PAGEOUT)) != 0)
				k = BUSY;
			else if (!uvmpdpol_pageisqueued_p(pg))
				k = UNQUEUED;
			else
				k = MOVABLE;
			pages[k]++;
			if (k > MOVABLE && first == -1)
				first = k;
			if ((i + 1) % n == 0) {
				runs++;
				if (first == -1)
					clean++;
				else
					blocked[first]++;
				first = -1;
			}
		}
	}
	if (n == 1) {
		/* Where the unowned pages of the largest segment are. */
		uvm_physseg_t big = uvm_physseg_get_first();
		size_t part[16], np, j = 0;
		paddr_t prev = 0;

		for (psi = big; uvm_physseg_valid_p(psi);
		     psi = uvm_physseg_get_next(psi))
			if (uvm_physseg_get_avail_end(psi) -
			    uvm_physseg_get_avail_start(psi) >
			    uvm_physseg_get_avail_end(big) -
			    uvm_physseg_get_avail_start(big))
				big = psi;
		start = uvm_physseg_get_avail_start(big);
		end = uvm_physseg_get_avail_end(big);
		np = end - start;
		memset(part, 0, sizeof(part));
		len = 0;
		for (i = start; i < end; i++) {
			pg = uvm_physseg_get_pg(big,
			    i - uvm_physseg_get_start(big));
			if ((pg->flags & (PG_FREE | PG_STAT)) != 0)
				continue;
			part[(i - start) * 16 / np]++;
			/* Gaps between them, from the middle on. */
			if (i >= start + np / 2 && j < 24 &&
			    len < sizeof(result)) {
				if (j++ != 0)
					len += snprintf(result + len,
					    sizeof(result) - len, "%s%lu",
					    j == 2 ? "gaps " : ",",
					    (u_long)(i - prev));
				prev = i;
			}
		}
		for (k = 0; k < 16 && len < sizeof(result); k++)
			len += snprintf(result + len, sizeof(result) - len,
			    "%s%zu", k == 0 ? "; 16ths " : ",", part[k]);
		return;
	}
	len = snprintf(result, sizeof(result), "runs %zu clean %zu;", runs,
	    clean);
	for (k = 0; k < NKIND && len < sizeof(result); k++)
		len += snprintf(result + len, sizeof(result) - len,
		    " %s %zu/%zu", name[k], pages[k], blocked[k]);
}

/*
 * What each page would cost to free -- nothing, dropping a clean file
 * page, moving it, or it cannot be freed -- and for aligned blocks of
 * several sizes the costliest page in each: how many blocks are free,
 * come free by dropping alone, by moving as well, or not at all.  The
 * classes and the per-size view are those of Halbuer et al., "The New
 * Costs of Physical Memory Fragmentation", DIMES 2024.  Read without
 * locks: a picture of a system at rest.
 */
static void
profile(void)
{
	enum { C_FREE, C_DROP, C_MOVE, C_FIXED, C_N };
	enum { FREE, FILECLEAN, FILE, ANON, AOBJ, BUSY, UNOWNED, WIRED,
	    LOANED, UNQUEUED, NKIND };
	static const char *const name[NKIND] = { "free", "fileclean",
	    "file", "anon", "aobj", "busy", "unowned", "wired", "loaned",
	    "unqueued" };
	static const uint8_t cost[NKIND] = { C_FREE, C_DROP, C_MOVE, C_MOVE,
	    C_MOVE, C_MOVE, C_FIXED, C_FIXED, C_FIXED, C_FIXED };
	static const u_int shift[] = { 4, 6, 8, 9, 10, 12, 14, 16, 18 };
	enum { NSIZE = __arraycount(shift) };
	size_t pages[NKIND], blocks[NSIZE][C_N], cnt[NSIZE];
	uint8_t worst[NSIZE];
	uvm_physseg_t psi;
	struct vm_page *pg;
	paddr_t i, end, mask;
	uint32_t flags;
	size_t len;
	u_int j;
	int k;

	memset(pages, 0, sizeof(pages));
	memset(blocks, 0, sizeof(blocks));
	for (psi = uvm_physseg_get_first(); uvm_physseg_valid_p(psi);
	     psi = uvm_physseg_get_next(psi)) {
		/* A block is counted when all of it lies in the segment. */
		memset(cnt, 0, sizeof(cnt));
		memset(worst, 0, sizeof(worst));
		end = uvm_physseg_get_avail_end(psi);
		for (i = uvm_physseg_get_avail_start(psi); i < end; i++) {
			pg = uvm_physseg_get_pg(psi,
			    i - uvm_physseg_get_start(psi));
			flags = pg->flags;
			if ((flags & PG_FREE) != 0)
				k = FREE;
			else if ((flags & PG_STAT) == 0)
				k = UNOWNED;
			else if (pg->wire_count != 0)
				k = WIRED;
			else if (pg->loan_count != 0)
				k = LOANED;
			else if ((flags & (PG_BUSY | PG_RELEASED |
			    PG_PAGEOUT)) != 0)
				k = BUSY;
			else if (!uvmpdpol_pageisqueued_p(pg))
				k = UNQUEUED;
			else if ((flags & PG_ANON) != 0)
				k = ANON;
			else if ((flags & PG_AOBJ) != 0)
				k = AOBJ;
			else if ((flags & (PG_CLEAN | PG_DIRTY)) == PG_CLEAN)
				k = FILECLEAN;
			else
				k = FILE;
			pages[k]++;
			for (j = 0; j < NSIZE; j++) {
				mask = ((paddr_t)1 << shift[j]) - 1;
				if ((i & mask) == 0) {
					cnt[j] = 0;
					worst[j] = C_FREE;
				}
				cnt[j]++;
				if (cost[k] > worst[j])
					worst[j] = cost[k];
				if ((i & mask) == mask && cnt[j] == mask + 1)
					blocks[j][worst[j]]++;
			}
		}
	}
	len = snprintf(result, sizeof(result), "pages:");
	for (k = 0; k < NKIND && len < sizeof(result); k++)
		len += snprintf(result + len, sizeof(result) - len,
		    " %s %zu", name[k], pages[k]);
	if (len < sizeof(result))
		len += snprintf(result + len, sizeof(result) - len,
		    " (pools %d)\n", pool_totalpages());
	for (j = 0; j < NSIZE && len < sizeof(result); j++)
		len += snprintf(result + len, sizeof(result) - len,
		    "%u: blocks %zu free %zu drop %zu move %zu fixed %zu\n",
		    1U << shift[j], blocks[j][C_FREE] + blocks[j][C_DROP] +
		    blocks[j][C_MOVE] + blocks[j][C_FIXED],
		    blocks[j][C_FREE], blocks[j][C_DROP], blocks[j][C_MOVE],
		    blocks[j][C_FIXED]);
}

/*
 * Each dirty state a page of an anonymous object may have, through a
 * relocation: dirty stays dirty, clean stays clean, and unknown (an
 * object page read back from swap, unmodified since) stays unknown.
 * Made clean, a swap-backed page that is resident would be in a state
 * UVM has no use for: the fault code asserts an anon page never is,
 * and the page daemon frees such a page on sight.
 */
static void
relocate_status(void)
{
	static const unsigned int st[] = { UVM_PAGE_STATUS_DIRTY,
	    UVM_PAGE_STATUS_UNKNOWN, UVM_PAGE_STATUS_CLEAN };
	static const char *const stname[] = { "unknown", "clean", "dirty" };
	const int n = __arraycount(st);
	struct uvm_object *uobj;
	struct vm_page *pg;
	unsigned int got;
	int i, r, error;
	size_t len = 0;

	if (!uvm_page_relocate_safe) {
		snprintf(result, sizeof(result), "skip: pages are not "
		    "relocated here");
		return;
	}
	uobj = uao_create(ptoa((voff_t)n), 0);
	/* In, then on the paging queues, where relocation looks. */
	error = uvm_obj_wirepages(uobj, 0, ptoa((voff_t)n), NULL);
	if (error) {
		snprintf(result, sizeof(result), "wirepages: %d", error);
		uao_detach(uobj);
		return;
	}
	uvm_obj_unwirepages(uobj, 0, ptoa((voff_t)n));
	result[0] = '\0';
	for (i = 0; i < n; i++) {
		rw_enter(uobj->vmobjlock, RW_WRITER);
		pg = uvm_pagelookup(uobj, ptoa((voff_t)i));
		KASSERT(pg != NULL);
		pmap_clear_modify(pg);
		uvm_pagemarkdirty(pg, st[i]);
		rw_exit(uobj->vmobjlock);
		/* Someone may hold the page for a moment: try again. */
		for (int t = 0; t < 100; t++) {
			r = uvm_page_relocate(pg, NULL);
			if (r != UVM_RELOC_LOCKED && r != UVM_RELOC_BUSY &&
			    r != UVM_RELOC_NOMEM)
				break;
			kpause("relocst", false, 1, NULL);
		}
		if (r != UVM_RELOC_OK) {
			len += snprintf(result + len, sizeof(result) - len,
			    "%s: not moved (%d) ", stname[st[i]], r);
			continue;
		}
		uvm_pagefree(pg);
		rw_enter(uobj->vmobjlock, RW_WRITER);
		pg = uvm_pagelookup(uobj, ptoa((voff_t)i));
		got = pg == NULL ? ~0U : uvm_pagegetdirty(pg);
		rw_exit(uobj->vmobjlock);
		if (got != st[i]) {
			len += snprintf(result + len, sizeof(result) - len,
			    "%s became %s ", stname[st[i]],
			    got < __arraycount(stname) ? stname[got] : "gone");
		}
		if (len >= sizeof(result))
			break;
	}
	uao_detach(uobj);
	if (result[0] == '\0')
		strlcpy(result, "ok", sizeof(result));
}

static int
sysctl_op(SYSCTLFN_ARGS)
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
	switch (node.sysctl_num) {
	case 1:		/* fragment */
		if (n < 1 || n > 100)
			error = EINVAL;
		else
			fragment(n, false, false);
		break;
	case 5:		/* verify */
		verify();
		break;
	case 6:		/* hold */
		if (n < 1)
			error = EINVAL;
		else
			alloc(-n, true);
		break;
	case 7:		/* sweep */
		if (n < 1)
			error = EINVAL;
		else
			sweep(n);
		break;
	case 9:		/* straddle */
		if (n < 2)
			error = EINVAL;
		else
			straddle(n);
		break;
	case 12:	/* fill_movable */
		if (n < 1 || n > 100)
			error = EINVAL;
		else
			fragment(n, true, true);
		break;
	case 13:	/* squeeze */
		if (n < 1)
			error = EINVAL;
		else
			squeeze(n);
		break;
	case 15:	/* served */
		if (n < 1 || n > 65536)
			error = EINVAL;
		else
			served(n, 1, false);
		break;
	case 16:	/* served2 */
		if (n < 1 || n > 65536)
			error = EINVAL;
		else
			served(n, 2, false);
		break;
	case 17:	/* served_same */
		if (n < 1 || n > 65536)
			error = EINVAL;
		else
			served(n, 2, true);
		break;
	case 18:	/* relocate_status */
		relocate_status();
		break;
	case 11:	/* starve */
		starve();
		break;
	case 10:	/* drain */
		drain();
		break;
	case 14:	/* profile */
		profile();
		break;
	case 8:		/* census */
		if (n < 1)
			error = EINVAL;
		else
			census(n);
		break;
	case 4:		/* fragment_movable */
		if (n < 1 || n > 100)
			error = EINVAL;
		else
			fragment(n, true, false);
		break;
	case 2:		/* alloc */
		if (n == 0)
			error = EINVAL;
		else
			alloc(n, false);
		break;
	case 3:		/* release */
		release();
		snprintf(result, sizeof(result), "released");
		break;
	}
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, contig_tester, NULL);

static int
contig_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	static const struct {
		const char *name, *descr;
		int num;
	} ops[] = {
		{ "fragment", "Pin every other page of this percent of "
		    "each free list", 1 },
		{ "alloc", "One contiguous request of this many pages "
		    "(negative: may wait)", 2 },
		{ "release", "Free the pinned and the kept pages", 3 },
		{ "fragment_movable", "The same, held as movable pages of "
		    "an anonymous object", 4 },
		{ "verify", "Check the pattern in the held movable pages",
		    5 },
		{ "hold", "One request of this many pages that may wait, "
		    "kept until release", 6 },
		{ "sweep", "A request for each run of this many pages of "
		    "memory in turn", 7 },
		{ "straddle", "Ask for a free run of this many pages that "
		    "lies across the search's starting point", 9 },
		{ "drain", "Have every pool give back its idle pages", 10 },
		{ "starve", "Take every free page a process may have", 11 },
		{ "served", "A request of this many pages that has to "
		    "wait for memory and must then be served", 15 },
		{ "served2", "The same, with two requests at once", 16 },
		{ "served_same", "The same, with two requests at once for "
		    "the same run, which each gives back", 17 },
		{ "squeeze", "Starve, then a request of this many pages "
		    "that may wait, with a thread taking what is freed", 13 },
		{ "fill_movable", "Hold this percentage of the free pages "
		    "as movable pages, with no gaps", 12 },
		{ "census", "What stands in the way of each run of this "
		    "many pages", 8 },
		{ "relocate_status", "Each dirty state of an anonymous "
		    "object's page through a relocation", 18 },
		{ "profile", "What each page costs to free, and the "
		    "costliest page of each block of several sizes", 14 },
	};
	const struct sysctlnode *rnode;
	int error;
	size_t i;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		mutex_init(&eater_lock, MUTEX_DEFAULT, IPL_NONE);
		TAILQ_INIT(&pinned);
		TAILQ_INIT(&kept);
		strlcpy(result, "not run", sizeof(result));
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "contig_test",
		    SYSCTL_DESCR("UVM contiguous allocation test"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		for (i = 0; error == 0 && i < __arraycount(ops); i++)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_INT, ops[i].name,
			    SYSCTL_DESCR(ops[i].descr),
			    sysctl_op, 0, NULL, 0, ops[i].num, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
			    SYSCTL_DESCR("Outcome of the last operation"),
			    NULL, 0, result, sizeof(result), CTL_CREATE,
			    CTL_EOL);
		if (error) {
			sysctl_teardown(&clog);
			mutex_destroy(&eater_lock);
			mutex_destroy(&run_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		/* No operation can start once the nodes are gone.  */
		sysctl_teardown(&clog);
		mutex_enter(&run_lock);
		release();
		mutex_exit(&run_lock);
		mutex_destroy(&eater_lock);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
