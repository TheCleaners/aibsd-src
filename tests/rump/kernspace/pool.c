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
#include <sys/atomic.h>
#include <sys/cpu.h>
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
 * PR_ZERO: a new object, one of this CPU's groups and one of the global
 * lists are all zero.
 */
static bool
pt_iszero(const void *v, size_t len)
{
	const uint8_t *p = v;

	while (len-- > 0) {
		if (*p++ != 0)
			return false;
	}
	return true;
}

static const char *
pt_zero(void)
{
	pool_cache_t pc;
	void *v[40];
	unsigned i, round;

	pc = pool_cache_init(200, 0, 0, 0, "ptzero", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	for (round = 0; round < 3; round++) {
		for (i = 0; i < __arraycount(v); i++) {
			v[i] = pool_cache_get(pc, PR_WAITOK | PR_ZERO);
			CHECK(pt_iszero(v[i], 200));
			memset(v[i], 0xa5, 200);
		}
		for (i = 0; i < __arraycount(v); i++)
			pool_cache_put(pc, v[i]);
	}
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

/*
 * Every object the limit allows is free, but in the cache of this CPU.
 * One on another CPU who waits for an object gets one.
 */
#define	PT_LIMIT	20

static const char *
pt_limit_cache(void)
{
	pool_cache_t pc;
	struct cpu_info *ci;
	struct lwp *l;
	void *v[PT_LIMIT];
	unsigned i;

	pc = pool_cache_init(256, 0, 0, 0, "ptlimit", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	pool_cache_sethardlimit(pc, PT_LIMIT, NULL, 0);
	kpreempt_disable();
	ci = curcpu();
	kpreempt_enable();
	CHECK(ncpu > 1);
	for (i = 0; i < PT_LIMIT; i++)
		v[i] = pool_cache_get(pc, PR_WAITOK);

	/* All out: it waits, and is woken by a put into the cache. */
	memset(&pt, 0, sizeof(pt));
	pt.pc = pc;
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    cpu_lookup(cpu_index(ci) == 0), pt_getter, NULL, &l,
	    "ptgetter") == 0);
	kpause("pttest", false, hz / 2, NULL);
	CHECK(!pt.done);
	pool_cache_put(pc, v[0]);
	CHECK(pt_wait());
	CHECK(kthread_join(l) == 0);
	CHECK(pt.item == v[0]);
	CHECK((pc->pc_pool.pr_roflags & PR_LIMITWAIT) == 0);

	/* All in the caches: it finds one. */
	for (i = 0; i < PT_LIMIT; i++)
		pool_cache_put(pc, v[i]);
	for (i = 0; i < ncpu; i++) {
		memset(&pt, 0, sizeof(pt));
		pt.pc = pc;
		CHECK(kthread_create(PRI_NONE,
		    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, cpu_lookup(i),
		    pt_getter, NULL, &l, "ptgetter") == 0);
		CHECK(pt_wait());
		CHECK(kthread_join(l) == 0);
		pool_cache_put(pc, pt.item);
	}
	CHECK((pc->pc_pool.pr_roflags & PR_LIMITWAIT) == 0);
	CHECK(pc->pc_pool.pr_nout <= PT_LIMIT);

	pool_cache_destroy(pc);
	return NULL;
}

/*
 * More threads than the limit has objects, on all CPUs: all get along.
 */
#define	PT_THREADS	12
#define	PT_ROUNDS	3000

static struct {
	pool_cache_t	pc;
	volatile unsigned out, most;
} ps;

static void
pt_stress_thread(void *arg)
{
	unsigned i, n;
	void *v;

	for (i = 0; i < PT_ROUNDS; i++) {
		v = pool_cache_get(ps.pc, PR_WAITOK);
		n = atomic_inc_uint_nv(&ps.out);
		if (n > ps.most)
			ps.most = n;
		if ((i % 64) == 0)
			kpause("pthold", false, 1, NULL);
		atomic_dec_uint(&ps.out);
		pool_cache_put(ps.pc, v);
		/*
		 * A drain helps those who wait: one thread does some, and
		 * none in its second half.
		 */
		if (arg != NULL && i < PT_ROUNDS / 2 && (i % 100) == 0)
			(void)pool_cache_reclaim(ps.pc);
	}
	kthread_exit(0);
}

static const char *
pt_limit_stress(void)
{
	struct lwp *l[PT_THREADS];
	unsigned i;

	ps.pc = pool_cache_init(256, 0, 0, 0, "ptstress", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	pool_cache_sethardlimit(ps.pc, 3, NULL, 0);
	for (i = 0; i < PT_THREADS; i++) {
		CHECK(kthread_create(PRI_NONE,
		    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL,
		    pt_stress_thread, i == 0 ? &ps : NULL, &l[i], "ptstress") == 0);
	}
	for (i = 0; i < PT_THREADS; i++)
		CHECK(kthread_join(l[i]) == 0);
	CHECK(ps.out == 0);
	CHECK(ps.most <= 3);
	CHECK((ps.pc->pc_pool.pr_roflags & PR_LIMITWAIT) == 0);
	(void)pool_cache_reclaim(ps.pc);
	CHECK(ps.pc->pc_pool.pr_nout == 0);
	pool_cache_destroy(ps.pc);
	return NULL;
}

/*
 * Requests on CPUs of our choice, for the numbers of kern.poolstat.  The
 * caches stay for the caller, who reads them.
 */
struct pt_work {
	pool_cache_t	pc;
	void		**v;
	unsigned	n;
	size_t		asked;
	bool		get;
};

static void
pt_worker(void *arg)
{
	struct pt_work *w = arg;
	unsigned i;

	for (i = 0; i < w->n; i++) {
		if (w->get) {
			w->v[i] = pool_cache_get_sized(w->pc, PR_WAITOK,
			    w->asked);
		} else
			pool_cache_put_sized(w->pc, w->v[i], w->asked);
	}
	kthread_exit(0);
}

static bool
pt_on_cpu(u_int cpu, struct pt_work w)
{
	struct lwp *l;

	return kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    cpu_lookup(cpu), pt_worker, &w, &l, "ptworker") == 0 &&
	    kthread_join(l) == 0;
}

static const char *
pt_counters(void)
{
	pool_cache_t pc;
	void **v;
	unsigned g;

	CHECK(ncpu > 2);
	v = kmem_alloc(PT_N * sizeof(*v), KM_SLEEP);

	/* Four groups of objects from the pool, put on another CPU ... */
	pc = pool_cache_init(64, 0, 0, 0, "ptcount", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	g = pc->pc_pcgsize;
	CHECK(4 * g <= PT_N);
	CHECK(pt_on_cpu(0, (struct pt_work){ pc, v, 4 * g, 40, true }));
	CHECK(pt_on_cpu(1, (struct pt_work){ pc, v, 4 * g, 40, false }));
	/* ... and the third CPU gets one and a bit of those. */
	CHECK(pt_on_cpu(2, (struct pt_work){ pc, v, g + 1, 30, true }));

	/* Pages that are gone at once, and needed again. */
	pc = pool_cache_init(1024, 0, 0, 0, "ptshort", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	v[0] = pool_cache_get(pc, PR_WAITOK);
	pool_cache_put(pc, v[0]);
	CHECK(pool_cache_reclaim(pc));
	v[0] = pool_cache_get(pc, PR_WAITOK);

	/* For kern.poolsample: here, from CPU to CPU, and there not. */
	pc = pool_cache_init(64, 0, 0, 0, "ptcross", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	CHECK(pt_on_cpu(0, (struct pt_work){ pc, v, PT_N, 0, true }));
	CHECK(pt_on_cpu(1, (struct pt_work){ pc, v, PT_N, 0, false }));
	pc = pool_cache_init(64, 0, 0, 0, "ptstay", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	CHECK(pt_on_cpu(1, (struct pt_work){ pc, v, PT_N, 0, true }));
	CHECK(pt_on_cpu(1, (struct pt_work){ pc, v, PT_N, 0, false }));

	kmem_free(v, PT_N * sizeof(*v));
	return NULL;
}

void
rumptest_pool(const char *name)
{
	const char *msg;

	if (strcmp(name, "reclaim") == 0)
		msg = pt_reclaim();
	else if (strcmp(name, "zero") == 0)
		msg = pt_zero();
	else if (strcmp(name, "limit_lower") == 0)
		msg = pt_limit_lower();
	else if (strcmp(name, "limit_raise") == 0)
		msg = pt_limit_raise();
	else if (strcmp(name, "limit_cache") == 0)
		msg = pt_limit_cache();
	else if (strcmp(name, "limit_stress") == 0)
		msg = pt_limit_stress();
	else if (strcmp(name, "counters") == 0)
		msg = pt_counters();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("pool test %s: %s", name, msg);
}
