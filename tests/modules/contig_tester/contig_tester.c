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
 *					paging queues, mapped nowhere
 *	kern.contig_test.alloc = N	one contiguous request of N pages
 *					that may not wait (N > 0) or may
 *					(N < 0, for -N pages), then freed
 *	kern.contig_test.release = 1	free the pinned pages
 *	kern.contig_test.result		"ok <ns>", "<errno> <ns>", or
 *					what fragment pinned
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/time.h>

#include <uvm/uvm.h>
#include <uvm/uvm_physseg.h>

static char result[128];
static kmutex_t run_lock;		/* one operation at a time */
static struct pglist pinned;
static size_t npinned;
static struct uvm_object *holder;	/* owns the movable held pages */

static void
release(void)
{
	struct vm_page *pg;

	while ((pg = TAILQ_FIRST(&pinned)) != NULL) {
		TAILQ_REMOVE(&pinned, pg, pageq.queue);
		uvm_pagefree(pg);
	}
	if (holder != NULL) {
		uao_detach(holder);	/* frees its pages */
		holder = NULL;
	}
	npinned = 0;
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
fragment(int percent, bool movable)
{
	struct pglist odd;
	struct vm_page *pg;
	uvm_physseg_t psi;
	size_t want[VM_NFREELIST], i, nodd, total;
	voff_t off, o;
	int fl;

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
		/* Free the odd ones; the even ones go on the paging queues. */
		for (o = 0; o < off; o += PAGE_SIZE) {
			pg = uvm_pagelookup(holder, o);
			KASSERT(pg != NULL);
			if ((atop(VM_PAGE_TO_PHYS(pg)) & 1) != 0) {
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
		snprintf(result, sizeof(result), "pinned %zu freed %zu",
		    npinned, nodd);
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
alloc(int n)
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
	if (error == 0)
		uvm_pglistfree(&list);
	timespecsub(&t1, &t0, &t1);
	ns = (uint64_t)t1.tv_sec * 1000000000 + t1.tv_nsec;
	if (error == 0)
		snprintf(result, sizeof(result), "ok %" PRIu64, ns);
	else
		snprintf(result, sizeof(result), "%d %" PRIu64, error, ns);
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
	mutex_enter(&run_lock);
	switch (node.sysctl_num) {
	case 1:		/* fragment */
		if (n < 1 || n > 100)
			error = EINVAL;
		else
			fragment(n, false);
		break;
	case 4:		/* fragment_movable */
		if (n < 1 || n > 100)
			error = EINVAL;
		else
			fragment(n, true);
		break;
	case 2:		/* alloc */
		if (n == 0)
			error = EINVAL;
		else
			alloc(n);
		break;
	case 3:		/* release */
		release();
		snprintf(result, sizeof(result), "released");
		break;
	}
	mutex_exit(&run_lock);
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
		{ "release", "Free the pinned pages", 3 },
		{ "fragment_movable", "The same, held as movable pages of "
		    "an anonymous object", 4 },
	};
	const struct sysctlnode *rnode;
	int error;
	size_t i;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		TAILQ_INIT(&pinned);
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
			mutex_destroy(&run_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		/* No operation can start once the nodes are gone.  */
		sysctl_teardown(&clog);
		mutex_enter(&run_lock);
		release();
		mutex_exit(&run_lock);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
