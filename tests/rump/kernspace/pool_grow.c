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
 * pool(9): a caller that may not sleep, finding one that may sleep in
 * the middle of growing the pool, grows the pool beside it rather than
 * fail (pool_grow; tests/models/kern/PoolGrow.tla).  The pool's backing
 * allocator here holds a caller that may sleep inside it until the
 * test lets it go, so the two always meet.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/kmem.h>
#include <sys/kernel.h>
#include <sys/kthread.h>
#include <sys/mutex.h>
#include <sys/pool.h>

#include "kernspace.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

#define	PG_PAGESZ	PAGE_SIZE

static struct {
	kmutex_t	lock;
	kcondvar_t	cv;
	bool		inside;		/* the sleeper is in the allocator */
	bool		release;	/* the sleeper may go on */
	bool		nowaitfail;	/* calls that may not sleep fail */
	bool		waitfail;	/* the sleeper's first call fails */
	unsigned	calls;		/* calls under way */
	unsigned	maxcalls;	/* most at once */
	unsigned	nowaitcalls;	/* calls that may not sleep, made */
} pg;

static void *
pg_alloc(struct pool *pp, int flags)
{
	unsigned n;
	bool fail;
	void *v;

	n = atomic_inc_uint_nv(&pg.calls);
	mutex_enter(&pg.lock);
	if (n > pg.maxcalls)
		pg.maxcalls = n;
	mutex_exit(&pg.lock);

	if (flags & PR_WAITOK) {
		mutex_enter(&pg.lock);
		pg.inside = true;
		cv_broadcast(&pg.cv);
		while (!pg.release)
			cv_wait(&pg.cv, &pg.lock);
		fail = pg.waitfail;
		pg.waitfail = false;
		mutex_exit(&pg.lock);
		v = fail ? NULL : kmem_alloc(PG_PAGESZ, KM_SLEEP);
	} else {
		atomic_inc_uint(&pg.nowaitcalls);
		v = pg.nowaitfail ? NULL : kmem_alloc(PG_PAGESZ, KM_NOSLEEP);
	}
	atomic_dec_uint(&pg.calls);
	return v;
}

static void
pg_free(struct pool *pp, void *v)
{

	kmem_free(v, PG_PAGESZ);
}

static struct pool_allocator pg_allocator = {
	.pa_alloc = pg_alloc,
	.pa_free = pg_free,
	/* .pa_pagesz: PAGE_SIZE is a run-time value on some ports. */
};

static struct pool pg_pool;
static void *pg_sleeperitem;

static void
pg_sleeper(void *arg)
{

	pg_sleeperitem = pool_get(&pg_pool, PR_WAITOK);
	kthread_exit(0);
}

/*
 * nowaitfail: the call of the one that may not sleep fails, as when
 * memory is short -- then, and only then, it gets no item.
 */
static const char *
pg_run(bool nowaitfail)
{
	struct lwp *l;
	void *v;
	int error;

	memset(&pg, 0, sizeof(pg));
	mutex_init(&pg.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&pg.cv, "pgtest");
	pg.nowaitfail = nowaitfail;
	pg_sleeperitem = NULL;
	pg_allocator.pa_pagesz = PG_PAGESZ;
	pool_init(&pg_pool, 64, 0, 0, PR_NOALIGN, "pgtest", &pg_allocator,
	    IPL_NONE);

	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, pg_sleeper, NULL, &l, "pgsleeper");
	CHECK(error == 0);

	/* The sleeper is in the allocator, PR_GROWING set. */
	mutex_enter(&pg.lock);
	while (!pg.inside)
		cv_wait(&pg.cv, &pg.lock);
	mutex_exit(&pg.lock);

	v = pool_get(&pg_pool, PR_NOWAIT);
	CHECK(pg.nowaitcalls == 1);	/* it called the allocator itself */
	if (nowaitfail)
		CHECK(v == NULL);
	else
		CHECK(v != NULL);

	mutex_enter(&pg.lock);
	pg.release = true;
	cv_broadcast(&pg.cv);
	mutex_exit(&pg.lock);
	error = kthread_join(l);
	CHECK(error == 0);

	/* The sleeper's growth ended as its own, with an item. */
	CHECK(pg_sleeperitem != NULL);
	CHECK(pg.maxcalls <= 2);

	pool_put(&pg_pool, pg_sleeperitem);
	if (v != NULL)
		pool_put(&pg_pool, v);
	pool_destroy(&pg_pool);
	cv_destroy(&pg.cv);
	mutex_destroy(&pg.lock);
	return NULL;
}

/*
 * Two callers that may sleep: the second waits for the first one's
 * growth, which fails.  It must wake up and grow the pool itself.
 * PR_LIMITFAIL lets the first get no item without an assertion.
 */
static void *pg_waiteritem;
static bool pg_waiterdone;

static void
pg_failer(void *arg)
{

	pg_sleeperitem = pool_get(&pg_pool, PR_WAITOK | PR_LIMITFAIL);
	kthread_exit(0);
}

static void
pg_waiter(void *arg)
{

	pg_waiteritem = pool_get(&pg_pool, PR_WAITOK);
	mutex_enter(&pg.lock);
	pg_waiterdone = true;
	cv_broadcast(&pg.cv);
	mutex_exit(&pg.lock);
	kthread_exit(0);
}

static const char *
pg_run_waiter(void)
{
	struct lwp *l, *w;
	int error;

	memset(&pg, 0, sizeof(pg));
	mutex_init(&pg.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&pg.cv, "pgtest");
	pg.waitfail = true;
	pg_sleeperitem = pg_waiteritem = NULL;
	pg_waiterdone = false;
	pg_allocator.pa_pagesz = PG_PAGESZ;
	pool_init(&pg_pool, 64, 0, 0, PR_NOALIGN, "pgtest", &pg_allocator,
	    IPL_NONE);

	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, pg_failer, NULL, &l, "pgfailer");
	CHECK(error == 0);
	mutex_enter(&pg.lock);
	while (!pg.inside)
		cv_wait(&pg.cv, &pg.lock);
	mutex_exit(&pg.lock);

	/* The second goes to sleep on the pool; there is no sign of it. */
	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, pg_waiter, NULL, &w, "pgwaiter");
	CHECK(error == 0);
	kpause("pgtest", false, hz / 2, NULL);

	mutex_enter(&pg.lock);
	pg.release = true;
	cv_broadcast(&pg.cv);
	error = 0;
	while (!pg_waiterdone && error == 0)
		error = cv_timedwait(&pg.cv, &pg.lock, 5 * hz);
	mutex_exit(&pg.lock);
	CHECK(pg_waiterdone);		/* it was woken */

	error = kthread_join(l);
	CHECK(error == 0);
	error = kthread_join(w);
	CHECK(error == 0);
	CHECK(pg_sleeperitem == NULL);
	CHECK(pg_waiteritem != NULL);

	pool_put(&pg_pool, pg_waiteritem);
	pool_destroy(&pg_pool);
	cv_destroy(&pg.cv);
	mutex_destroy(&pg.lock);
	return NULL;
}

void
rumptest_pool_grow(const char *name)
{
	const char *msg;

	if (strcmp(name, "beside") == 0)
		msg = pg_run(false);
	else if (strcmp(name, "beside_nomem") == 0)
		msg = pg_run(true);
	else if (strcmp(name, "waiter_nomem") == 0)
		msg = pg_run_waiter();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("pool_grow test %s: %s", name, msg);
}
