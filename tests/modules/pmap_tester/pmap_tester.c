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
 * The pmap interface with address spaces that no process uses: pages are
 * mapped at many places at once, replaced in place and taken away again in
 * random order, and after that pmap_extract() has to say what a plain table
 * says.  Few pages and many places make each page's list of mappings long,
 * and the places lie on both sides of the end of a page table.
 *
 *	kern.pmap_test.run = 1		one thread, everything
 *	kern.pmap_test.run = 2		a thread for each CPU with an address
 *					space of its own; the pages are common
 *	kern.pmap_test.seed = N		start of the random numbers
 *	kern.pmap_test.result		"ok", or what was wrong
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>

#include "../h_tester_run.h"

/* Not shown to modules, which have little reason to call them. */
#ifndef pmap_create
struct pmap	*pmap_create(void);
#endif
#ifndef pmap_destroy
void		pmap_destroy(struct pmap *);
#endif
#ifndef pmap_remove_all
bool		pmap_remove_all(struct pmap *);
#endif

#define	NPMAP	3
#define	NPLACE	80
#define	NPAGE	6
#define	NTHREAD	8
#define	NOPS	60000
/* So that a page table ends in the middle, whatever its size. */
#define	BASE	((vaddr_t)0x40000000 - NPLACE / 2 * PAGE_SIZE)
#define	PLACE(v) (BASE + (vaddr_t)(v) * PAGE_SIZE)

struct space {
	struct pmap	*s_pmap;
	int8_t		s_page[NPLACE];		/* page mapped there, or -1 */
};

struct worker {
	uint32_t	w_seed;
	bool		w_alone;
	u_int		w_around;		/* entered by op_around */
	struct space	w_space[NPMAP];
	lwp_t		*w_lwp;
};

static char result[256];
static kmutex_t run_lock;		/* one run at a time */
static int seed = 1;
static struct vm_page *pages[NPAGE];
static krwlock_t pages_lock;		/* the lock of the pages' owner */
static volatile u_int failed;

static void __printflike(1, 2)
wrong(const char *fmt, ...)
{
	va_list ap;

	if (atomic_swap_uint(&failed, 1) != 0)
		return;
	va_start(ap, fmt);
	vsnprintf(result, sizeof(result), fmt, ap);
	va_end(ap);
}

static u_int
rnd(struct worker *w, u_int n)
{

	w->w_seed = w->w_seed * 1664525 + 1013904223;
	return (w->w_seed >> 12) % n;
}

static void
space_init(struct space *s)
{

	s->s_pmap = pmap_create();
	memset(s->s_page, -1, sizeof(s->s_page));
}

/*
 * Compare an address space with the table.  Others may have taken pages out
 * of it unless the worker is alone, but never put another one in.
 */
static void
space_check(struct worker *w, struct space *s, const char *after)
{
	paddr_t pa;
	int v, g;

	for (v = 0; v < NPLACE; v++) {
		g = s->s_page[v];
		if (!pmap_extract(s->s_pmap, PLACE(v), &pa)) {
			if (g != -1 && w->w_alone)
				wrong("after %s: page %d is not at place %d",
				    after, g, v);
			s->s_page[v] = -1;
		} else if (g == -1) {
			wrong("after %s: something is at place %d",
			    after, v);
		} else if (trunc_page(pa) != VM_PAGE_TO_PHYS(pages[g])) {
			wrong("after %s: not page %d is at place %d",
			    after, g, v);
		}
	}
}

static void
op_enter(struct worker *w, struct space *s)
{
	const u_int v = rnd(w, NPLACE), g = rnd(w, NPAGE);
	const vm_prot_t prot = VM_PROT_READ |
	    (rnd(w, 2) ? VM_PROT_WRITE : 0);
	int error;

	rw_enter(&pages_lock, RW_READER);
	error = pmap_enter(s->s_pmap, PLACE(v), VM_PAGE_TO_PHYS(pages[g]),
	    prot, PMAP_CANFAIL | (rnd(w, 2) ? prot : 0));
	pmap_update(s->s_pmap);
	if (error == 0) {
		s->s_page[v] = g;
	} else {
		/* What was there may be gone or not. */
		pmap_remove(s->s_pmap, PLACE(v), PLACE(v + 1));
		pmap_update(s->s_pmap);
		s->s_page[v] = -1;
	}
	rw_exit(&pages_lock);
}

#ifdef __HAVE_PMAP_ENTER_AROUND
/*
 * Pages where nothing is yet, in one go.  It may leave out any of them, but
 * what is there already has to stay.
 */
static void
op_around(struct worker *w, struct space *s)
{
	const u_int v = rnd(w, NPLACE);
	const u_int most = MIN(NPLACE - v, 16);
	const u_int n = 1 + rnd(w, most);
	struct vm_page *pgs[16];
	int8_t want[16];
	paddr_t pa;
	bool done;
	u_int i;

	for (i = 0; i < n; i++) {
		want[i] = (int)rnd(w, NPAGE + 1) - 1;
		pgs[i] = want[i] == -1 ? NULL : pages[want[i]];
	}
	rw_enter(&pages_lock, RW_READER);
	for (i = 0; i < n && !w->w_alone; i++) {
		if (!pmap_extract(s->s_pmap, PLACE(v + i), &pa))
			s->s_page[v + i] = -1;
	}
	done = pmap_enter_around(s->s_pmap, PLACE(v), pgs, n,
	    VM_PROT_READ | VM_PROT_WRITE, rnd(w, 0x10000));
	pmap_update(s->s_pmap);
	for (i = 0; i < n && done; i++) {
		if (s->s_page[v + i] == -1 && want[i] != -1 &&
		    pmap_extract(s->s_pmap, PLACE(v + i), &pa)) {
			s->s_page[v + i] = want[i];
			w->w_around++;
		}
	}
	rw_exit(&pages_lock);
}
#endif

static void
op_remove(struct worker *w, struct space *s)
{
	const u_int v = rnd(w, NPLACE);
	const u_int most = 1 + rnd(w, 24);
	const u_int n = 1 + rnd(w, MIN(NPLACE - v, most));

	/* As uvm_unmap_remove() does: not at once with pmap_page_protect. */
	rw_enter(&pages_lock, RW_READER);
	pmap_remove(s->s_pmap, PLACE(v), PLACE(v + n));
	pmap_update(s->s_pmap);
	rw_exit(&pages_lock);
	memset(&s->s_page[v], -1, n);
}

static void
op_protect(struct worker *w)
{
	const u_int g = rnd(w, NPAGE);
	const bool all = rnd(w, 2);
	u_int i, v;

	rw_enter(&pages_lock, RW_WRITER);
	pmap_page_protect(pages[g], all ? VM_PROT_NONE : VM_PROT_READ);
	pmap_update(pmap_kernel());
	rw_exit(&pages_lock);
	if (!all)
		return;
	for (i = 0; i < NPMAP; i++) {
		for (v = 0; v < NPLACE; v++) {
			if (w->w_space[i].s_page[v] == (int)g)
				w->w_space[i].s_page[v] = -1;
		}
	}
}

/* The end of a process. */
static void
op_exit(struct space *s)
{

	if (!pmap_remove_all(s->s_pmap)) {
		rw_enter(&pages_lock, RW_READER);
		pmap_remove(s->s_pmap, PLACE(0), PLACE(NPLACE));
		pmap_update(s->s_pmap);
		rw_exit(&pages_lock);
	}
	pmap_destroy(s->s_pmap);
	s->s_pmap = NULL;
}

static void
work(struct worker *w)
{
	struct space *s;
	const char *what;
	u_int i, n, x;

	for (i = 0; i < NPMAP; i++)
		space_init(&w->w_space[i]);
	for (n = 0; n < NOPS && !failed; n++) {
		s = &w->w_space[rnd(w, NPMAP)];
		x = rnd(w, 1000);
#ifdef __HAVE_PMAP_ENTER_AROUND
		if (x < 100) {
			op_around(w, s);
			what = "pmap_enter_around";
		} else
#endif
		if (x < 850) {
			op_enter(w, s);
			what = "pmap_enter";
		} else if (x < 980) {
			op_remove(w, s);
			what = "pmap_remove";
		} else if (x < 997) {
			op_protect(w);
			what = "pmap_page_protect";
		} else {
			op_exit(s);
			space_init(s);
			what = "pmap_remove_all";
		}
		if (x >= 850 || n % 16 == 0) {
			for (i = 0; i < NPMAP; i++)
				space_check(w, &w->w_space[i], what);
		}
		preempt_point();
	}
#ifdef __HAVE_PMAP_ENTER_AROUND
	if (w->w_around == 0)
		wrong("pmap_enter_around never entered anything");
#endif
	for (i = 0; i < NPMAP; i++)
		op_exit(&w->w_space[i]);
}

static void
worker_thread(void *arg)
{

	work(arg);
	kthread_exit(0);
}

static int
run_test(int n)
{
	struct worker *w;
	u_int i, nw;
	int error = 0;

	if (n != 1 && n != 2)
		return EINVAL;
	for (i = 0; i < NPAGE; i++) {
		pages[i] = uvm_pagealloc(NULL, 0, NULL, 0);
		if (pages[i] == NULL) {
			error = ENOMEM;
			goto out;
		}
		/* It has contents, as far as the pmap is concerned. */
		pages[i]->flags &= ~PG_FAKE;
	}
	strlcpy(result, "ok", sizeof(result));
	failed = 0;
	nw = n == 1 ? 1 : MIN(MAX(ncpu, 2), NTHREAD);
	w = kmem_zalloc(nw * sizeof(*w), KM_SLEEP);
	for (i = 0; i < nw; i++) {
		w[i].w_seed = (uint32_t)seed * 2654435761U + i * 97;
		w[i].w_alone = nw == 1;
		if (kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
		    NULL, worker_thread, &w[i], &w[i].w_lwp, "pmaptest%u",
		    i) != 0) {
			w[i].w_lwp = NULL;
			wrong("no thread");
		}
	}
	for (i = 0; i < nw; i++) {
		if (w[i].w_lwp != NULL)
			kthread_join(w[i].w_lwp);
	}
	kmem_free(w, nw * sizeof(*w));
out:
	for (i = 0; i < NPAGE; i++) {
		if (pages[i] == NULL)
			continue;
		/* Nobody has it any more, unless something is wrong. */
		pmap_page_protect(pages[i], VM_PROT_NONE);
		pmap_update(pmap_kernel());
		uvm_pagefree(pages[i]);
		pages[i] = NULL;
	}
	return error;
}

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

static int
pmap_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	rw_init(&pages_lock);
	strlcpy(result, "not run", sizeof(result));
	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "pmap_test",
	    SYSCTL_DESCR("pmap(9) tests"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "run",
		    SYSCTL_DESCR("Run test number"),
		    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "seed",
		    SYSCTL_DESCR("Start of the random numbers"),
		    NULL, 0, &seed, 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
		    SYSCTL_DESCR("Outcome of the last test"),
		    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error) {
		sysctl_teardown(&clog);
		rw_destroy(&pages_lock);
		mutex_destroy(&run_lock);
	}
	return error;
}

MODULE(MODULE_CLASS_MISC, pmap_tester, NULL);

static int
pmap_tester_modcmd(modcmd_t cmd, void *arg __unused)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return pmap_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		rw_destroy(&pages_lock);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
