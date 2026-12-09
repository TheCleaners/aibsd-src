/*	$NetBSD: pdsim.c,v 1.2 2006/10/14 04:43:41 yamt Exp $	*/

/*-
 * Copyright (c)2006 YAMAMOTO Takashi,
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include "pdsim.h"

#define	SHOWFAULT
#if defined(SHOWQLEN) || defined(SHOWIRR)
#undef SHOWFAULT
#endif

#undef	READAHEAD

struct vm_page *pages;

struct uvmexp uvmexp;

/* The one CPU, and the lock of the one owner of every page. */
static struct uvm_cpu pdsim_ucpu;
struct cpu_info pdsim_cpu = { .ci_data = { .cpu_uvm = &pdsim_ucpu } };
int pdsim_ticks;
static krwlock_t pdsim_ownerlock;

int npagein;
int nfault;
int raio;
int rahit;

int lastacc[MAXID];
int irr[MAXID];
int ts;

struct {
	int fault;
	int hit;
} stats[MAXID];

TAILQ_HEAD(, vm_page) freeq;

/*
 * As uvm_pageunlock(): what was meant for the page while it was
 * locked, the policy is now told to make real.
 */
static void
pdsim_pageunlock(struct vm_page *pg)
{

	if ((pg->pqflags & PQ_INTENT_SET) == 0 ||
	    (pg->pqflags & PQ_INTENT_QUEUED) != 0) {
		mutex_exit(&pg->interlock);
		return;
	}
	pg->pqflags |= PQ_INTENT_QUEUED;
	mutex_exit(&pg->interlock);
	uvmpdpol_pagerealize(pg);
}

/* As uvm_pageactivate() and uvm_pageenqueue(), page lock and all. */
static void
pdsim_pageactivate(struct vm_page *pg)
{

	uvm_pagelock(pg);
	uvmpdpol_pageactivate(pg);
	pdsim_pageunlock(pg);
}

#if defined(READAHEAD)
static void
pdsim_pageenqueue(struct vm_page *pg)
{

	uvm_pagelock(pg);
	if (!uvmpdpol_pageisqueued_p(pg)) {
		uvmpdpol_pageenqueue(pg);
	}
	pdsim_pageunlock(pg);
}
#endif /* defined(READAHEAD) */

/*
 * The page daemon's way to the lock of a page's owner.  Called with
 * the page locked; there is one owner, and nobody else to have its
 * lock.
 */
krwlock_t *
uvmpd_trylockowner(struct vm_page *pg)
{

	KASSERT(mutex_owned(&pg->interlock));
	mutex_exit(&pg->interlock);
	if (pg->uobject == NULL) {
		return NULL;
	}
	rw_enter(&pdsim_ownerlock, RW_WRITER);
	return &pdsim_ownerlock;
}

struct vm_page *
pdsim_pagealloc(struct uvm_object *obj, int idx)
{
	struct vm_page *pg;

	pg = TAILQ_FIRST(&freeq);
	if (pg == NULL) {
		return NULL;
	}
	TAILQ_REMOVE(&freeq, pg, pageq);
	pg->offset = idx << PAGE_SHIFT;
	pg->uanon = NULL;
	pg->uobject = obj;
	pg->flags = PG_FILE;
	pg->_mdflags = 0;
	obj->pages[idx] = pg;
	uvmexp.free--;
	uvmexp.filepages++;

	return pg;
}

void
pdsim_pagefree(struct vm_page *pg)
{
	struct uvm_object *obj;

	KASSERT(pg != NULL);

#if defined(SHOWFREE)
	if (pg->offset != -1) {
		int idx = pg->offset >> PAGE_SHIFT;
		printf("%d %d	# FREE IRR\n", idx, irr[idx]);
	}
#endif /* defined(SHOWFREE) */

	/* As uvm_pagefree() does, with the owner's lock held. */
	uvm_pagelock(pg);
	if (uvmpdpol_pageisqueued_p(pg)) {
		uvmpdpol_pagedequeue(pg);
	}
	pdsim_pageunlock(pg);

	KASSERT(pg->uanon == NULL);
	obj = pg->uobject;
	if (obj != NULL) {
		int idx;

		idx = pg->offset >> PAGE_SHIFT;
		KASSERT(obj->pages[idx] == pg);
		obj->pages[idx] = NULL;
		uvmexp.filepages--;
		pg->uobject = NULL;
	}
	pg->flags = 0;
	TAILQ_INSERT_HEAD(&freeq, pg, pageq);
	uvmexp.free++;
}

static struct vm_page *
pdsim_pagelookup(struct uvm_object *obj, int index)
{
	struct vm_page *pg;

	pg = obj->pages[index];

	return pg;
}

static void
pdsim_pagemarkreferenced(struct vm_page *pg)
{

	pg->_mdflags |= MDPG_REFERENCED;
}

bool
pmap_is_referenced(struct vm_page *pg)
{

	return (pg->_mdflags & MDPG_REFERENCED) != 0;
}

bool
pmap_clear_reference(struct vm_page *pg)
{
	bool referenced = pmap_is_referenced(pg);

	pg->_mdflags &= ~MDPG_REFERENCED;

	return referenced;
}

static void
pdsim_init(int n)
{
	struct vm_page *pg;
	int i;

	uvmpdpol_init();
	uvmpdpol_init_cpu(&pdsim_ucpu);
	uvmexp.npages = n;
	uvmpdpol_reinit();

	TAILQ_INIT(&freeq);
	pages = calloc(n, sizeof(*pg));
	for (i = 0; i < n; i++) {
		pg = &pages[i];
		pg->offset = -1;
		pdsim_pagefree(pg);
	}
}

static void
pdsim_reclaimone(void)
{
	struct vm_page *pg;
	krwlock_t *lock;

	/* A pass of the page daemon that is after one page. */
	uvmexp.freetarg = 1;
	while (uvmexp.free < uvmexp.freetarg) {
		pdsim_ticks += hz;
		uvmpdpol_tune();
		uvmpdpol_scaninit();
		lock = NULL;
		pg = uvmpdpol_selectvictim(&lock);
		if (pg != NULL) {
			KASSERT(lock == &pdsim_ownerlock);
			pdsim_pagefree(pg);
			rw_exit(lock);
		}
		uvmpdpol_scanfini();
		uvmpdpol_balancequeue(0);
	}
}

static void
fault(struct uvm_object *obj, int index)
{
	struct vm_page *pg;

	DPRINTF("fault: %d -> ", index);
	nfault++;
	ts++;
	if (lastacc[index]) {
		irr[index] = ts - lastacc[index];
	}
	lastacc[index] = ts;
	stats[index].fault++;
	pg = pdsim_pagelookup(obj, index);
	if (pg) {
		DPRINTF("cached\n");
		pdsim_pagemarkreferenced(pg);
		stats[index].hit++;
		if ((pg->_mdflags & MDPG_SPECULATIVE) != 0) {
			pg->_mdflags &= ~MDPG_SPECULATIVE;
			rahit++;
		}
		return;
	}
	DPRINTF("miss\n");
retry:
	pg = pdsim_pagealloc(obj, index);
	if (pg == NULL) {
		pdsim_reclaimone();
		goto retry;
	}
	npagein++;
#if defined(SHOWFAULT)
	printf("%d	# FLT\n", index);
#endif
	pdsim_pagemarkreferenced(pg);
	pdsim_pageactivate(pg);
	dump("fault");
#if defined(READAHEAD)
	pg = pdsim_pagelookup(obj, index + 1);
	if (pg == NULL) {
ra_retry:
		pg = pdsim_pagealloc(obj, index + 1);
		if (pg == NULL) {
			pdsim_reclaimone();
			goto ra_retry;
		}
		raio++;
		pg->_mdflags |= MDPG_SPECULATIVE;
#if defined(SHOWFAULT)
		printf("%d	# READ-AHEAD\n", index + 1);
#endif
	}
	pdsim_pageenqueue(pg);
	dump("read-ahead");
#endif /* defined(READAHEAD) */
}

struct uvm_object obj;

static void
test(void)
{
	char ln[64];

	memset(&obj, 0, sizeof(obj));
	while (fgets(ln, sizeof(ln), stdin) != NULL) {
		int i;
		int ch;

		ch = *ln;
		if (ch == '\0' || ch == '\n') {
			break;
		}
		if (ch == 'd') {
			dump("test");
			continue;
		}
		i = atoi(ln);
		if (i < 0 || i >= MAXID - 1) {
			fprintf(stderr, "page %d: not in 0..%d\n", i,
			    MAXID - 2);
			exit(1);
		}
		fault(&obj, i);
#if defined(SHOWQLEN)
		showqlen();
#endif
	}
}

#if defined(DEBUG)
static void
dumpstats(void)
{
	int i;
	for (i = 0; i < MAXID; i++) {
		if (stats[i].fault == 0) {
			continue;
		}
		DPRINTF("[%d] %d/%d %d\n", i,
		    stats[i].hit, stats[i].fault, irr[i]);
	}
}
#endif /* defined(DEBUG) */

int
main(int argc, char *argv[])
{

	if (argc != 2 || atoi(argv[1]) < 1) {
		fprintf(stderr, "usage: %s npages < trace\n", argv[0]);
		exit(1);
	}
	pdsim_init(atoi(argv[1]));
	test();
	/* The count the policies are compared by. */
	fprintf(stderr, "%d references, %d page-ins\n", nfault, npagein);
	DPRINTF("io %d (%d + ra %d) / flt %d\n",
	    npagein + raio, npagein, raio, nfault);
	DPRINTF("rahit / raio= %d / %d\n", rahit, raio);
#if defined(DEBUG)
	dumpstats();
#endif
	exit(0);
}
