/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pool(9) and pool_cache(9).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/pool.h>

#include "kernspace.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

#define	PT_N	1000

/*
 * Objects go back to the cache, and then the memory is wanted: draining
 * the pool once gives back the pages.
 */
static const char *
pt_reclaim(void)
{
	pool_cache_t pc;
	void **v;
	unsigned i, before;

	pc = pool_cache_init(256, 0, 0, 0, "ptreclaim", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	v = kmem_alloc(PT_N * sizeof(*v), KM_SLEEP);
	for (i = 0; i < PT_N; i++)
		v[i] = pool_cache_get(pc, PR_WAITOK);
	for (i = 0; i < PT_N; i++)
		pool_cache_put(pc, v[i]);
	kmem_free(v, PT_N * sizeof(*v));

	before = pc->pc_pool.pr_npages;
	CHECK(before >= PT_N * 256 / PAGE_SIZE);
	CHECK(pool_cache_reclaim(pc));
	CHECK(pc->pc_pool.pr_nout == 0);
	CHECK(pc->pc_pool.pr_npages == 0);

	pool_cache_destroy(pc);
	return NULL;
}

/*
 * The limit is lowered below what is in use: no item is had until enough
 * have come back.
 */
static const char *
pt_limit_lower(void)
{
	struct pool pp;
	void *v[10], *w;
	unsigned i;

	pool_init(&pp, 64, 0, 0, 0, "ptlower", NULL, IPL_NONE);
	for (i = 0; i < 10; i++)
		v[i] = pool_get(&pp, PR_WAITOK);
	pool_sethardlimit(&pp, 5, NULL, 0);
	CHECK(pool_get(&pp, PR_NOWAIT) == NULL);
	for (i = 5; i < 10; i++)
		pool_put(&pp, v[i]);
	CHECK(pool_get(&pp, PR_NOWAIT) == NULL);
	pool_put(&pp, v[4]);
	w = pool_get(&pp, PR_NOWAIT);
	CHECK(w != NULL);
	CHECK(pool_get(&pp, PR_NOWAIT) == NULL);
	pool_put(&pp, w);
	for (i = 0; i < 4; i++)
		pool_put(&pp, v[i]);
	pool_destroy(&pp);
	return NULL;
}

/*
 * A thread that takes one object, waiting for it if need be.
 */
static struct {
	struct pool	*pp;
	pool_cache_t	pc;
	void		*item;
	volatile bool	done;
} pt;

static void
pt_getter(void *arg)
{

	pt.item = pt.pc != NULL ? pool_cache_get(pt.pc, PR_WAITOK) :
	    pool_get(pt.pp, PR_WAITOK);
	pt.done = true;
	kthread_exit(0);
}

/* Wait up to five seconds for the thread to have its object. */
static bool
pt_wait(void)
{
	unsigned i;

	for (i = 0; i < 50 && !pt.done; i++)
		kpause("pttest", false, MAX(hz / 10, 1), NULL);
	return pt.done;
}

/*
 * Somebody waits at the limit, and it is raised.
 */
static const char *
pt_limit_raise(void)
{
	struct pool pp;
	struct lwp *l;
	void *v[2];

	pool_init(&pp, 64, 0, 0, 0, "ptraise", NULL, IPL_NONE);
	pool_sethardlimit(&pp, 2, NULL, 0);
	v[0] = pool_get(&pp, PR_WAITOK);
	v[1] = pool_get(&pp, PR_WAITOK);

	memset(&pt, 0, sizeof(pt));
	pt.pp = &pp;
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, pt_getter, NULL, &l, "ptgetter") == 0);
	kpause("pttest", false, hz / 2, NULL);
	CHECK(!pt.done);

	pool_sethardlimit(&pp, 3, NULL, 0);
	CHECK(pt_wait());
	CHECK(kthread_join(l) == 0);
	CHECK(pt.item != NULL);

	pool_put(&pp, pt.item);
	pool_put(&pp, v[0]);
	pool_put(&pp, v[1]);
	pool_destroy(&pp);
	return NULL;
}

void
rumptest_pool(const char *name)
{
	const char *msg;

	if (strcmp(name, "reclaim") == 0)
		msg = pt_reclaim();
	else if (strcmp(name, "limit_lower") == 0)
		msg = pt_limit_lower();
	else if (strcmp(name, "limit_raise") == 0)
		msg = pt_limit_raise();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("pool test %s: %s", name, msg);
}
