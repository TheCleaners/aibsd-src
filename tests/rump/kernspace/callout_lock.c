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
 * Tests of callouts with a lock (callout_init_mtx,
 * callout_init_recmutex), run in a rump kernel (t_callout_lock) and
 * in the kernel (the callout_tester module).  Each test returns NULL,
 * or the place where it failed.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/cprng.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/recmutex.h>
#include <sys/sched.h>

#include "callout_lock_tests.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

static void
nap(int nticks)
{

	kpause("cotest", false, nticks, NULL);
}

/*
 * Let time pass with the lock of a callout held.  Not by sleeping: the
 * timer that ends a sleep is a callout too, and the soft interrupt
 * that would run it may be the one that waits for this lock.
 */
static void
hold(int nticks)
{
	int start = getticks();

	while (getticks() - start < nticks)
		yield();
}

/*
 * A callout with its lock, of either kind.  owed and calls are under
 * the lock: owed says that a time is set for which the function has
 * not been called.
 */
struct clt {
	bool		rec;
	bool		unlocked;	/* CALLOUT_RETURNUNLOCKED */
	kmutex_t	mtx;
	recmutex_t	rm;
	callout_t	ch;
	bool		owed;
	u_int		calls;
	int		again;		/* times the function reschedules */
	volatile u_int	errors;
	volatile u_int	running;
	volatile bool	quiet;		/* stress: leave the callout alone */
	int		loops;
};

static void
lk_enter(struct clt *t)
{

	if (t->rec)
		recmutex_enter(&t->rm);
	else
		mutex_enter(&t->mtx);
}

static void
lk_exit(struct clt *t)
{

	if (t->rec)
		recmutex_exit(&t->rm);
	else
		mutex_exit(&t->mtx);
}

static void *
lk_ptr(struct clt *t)
{

	return t->rec ? (void *)&t->rm : (void *)&t->mtx;
}

static void
clt_func(void *arg)
{
	struct clt *t = arg;

	/* With the lock held, entered once; and asked for. */
	if (t->rec) {
		if (!recmutex_owned(&t->rm) || recmutex_recursed(&t->rm))
			atomic_inc_uint(&t->errors);
	} else if (!mutex_owned(&t->mtx))
		atomic_inc_uint(&t->errors);
	if (!t->owed)
		atomic_inc_uint(&t->errors);
	t->owed = false;
	t->calls++;
	if (t->again > 0) {
		t->again--;
		t->owed = true;
		if (t->rec) {
			/* From within a recursed section, too. */
			recmutex_enter(&t->rm);
			callout_schedule(&t->ch, 1);
			recmutex_exit(&t->rm);
		} else
			callout_schedule(&t->ch, 1);
	}
	if (t->unlocked)
		lk_exit(t);
}

static struct clt *
clt_create(bool rec, bool unlocked)
{
	struct clt *t;
	u_int flags = unlocked ? CALLOUT_RETURNUNLOCKED : 0;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	t->rec = rec;
	t->unlocked = unlocked;
	if (rec) {
		recmutex_init(&t->rm, IPL_SOFTCLOCK);
		callout_init_recmutex(&t->ch, &t->rm, flags);
	} else {
		mutex_init(&t->mtx, MUTEX_DEFAULT, IPL_SOFTCLOCK);
		callout_init_mtx(&t->ch, &t->mtx, flags);
	}
	callout_setfunc(&t->ch, clt_func, t);
	return t;
}

static void
clt_destroy(struct clt *t)
{

	lk_enter(t);
	(void)callout_halt(&t->ch, lk_ptr(t));
	lk_exit(t);
	callout_destroy(&t->ch);
	if (t->rec)
		recmutex_destroy(&t->rm);
	else
		mutex_destroy(&t->mtx);
	kmem_free(t, sizeof(*t));
}

/* With the lock held: wait until the soft interrupt has taken it. */
static bool
clt_wait_taken(struct clt *t)
{
	int start = getticks();

	while (getticks() - start < 10 * hz && callout_pending(&t->ch))
		yield();
	hold(2);
	return !callout_pending(&t->ch) && callout_invoking(&t->ch);
}

static u_int
clt_calls(struct clt *t)
{
	u_int n;

	lk_enter(t);
	n = t->calls;
	lk_exit(t);
	return n;
}

/*
 * The function is called with the lock held, and schedules itself.
 */
static const char *
fire(bool rec, bool unlocked)
{
	struct clt *t = clt_create(rec, unlocked);
	int i;

	lk_enter(t);
	t->again = 3;
	t->owed = true;
	callout_schedule(&t->ch, 1);
	lk_exit(t);
	for (i = 0; i < 10 * hz && clt_calls(t) < 4; i++)
		nap(1);
	nap(5);
	CHECK(clt_calls(t) == 4);
	CHECK(t->errors == 0);
	lk_enter(t);
	CHECK(!t->owed);
	CHECK(callout_stop(&t->ch));	/* it has fired */
	CHECK(!callout_stop(&t->ch));
	lk_exit(t);
	clt_destroy(t);
	return NULL;
}

/*
 * The soft interrupt has taken the callout and waits for the lock.
 * Its holder stops the callout, gives it a new time, or halts it; if
 * 'depth' is two, from within a recursed section.
 */
enum { OP_STOP, OP_SCHEDULE, OP_HALT };

static const char *
taken(bool rec, int op, int depth)
{
	struct clt *t = clt_create(rec, false);
	int i;

	lk_enter(t);
	t->owed = true;
	callout_schedule(&t->ch, 1);
	CHECK(clt_wait_taken(t));
	CHECK(t->calls == 0);
	if (depth == 2)
		lk_enter(t);

	switch (op) {
	case OP_STOP:
		CHECK(!callout_stop(&t->ch));	/* never called */
		t->owed = false;
		CHECK(!callout_invoking(&t->ch));
		CHECK(!callout_expired(&t->ch));
		break;
	case OP_SCHEDULE:
		callout_schedule(&t->ch, 2);
		CHECK(callout_pending(&t->ch));
		break;
	case OP_HALT:
		CHECK(!callout_halt(&t->ch, lk_ptr(t)));
		t->owed = false;
		CHECK(!callout_pending(&t->ch));
		CHECK(t->calls == 0);
		break;
	}
	if (depth == 2)
		lk_exit(t);
	lk_exit(t);

	for (i = 0; i < 10 * hz && op == OP_SCHEDULE && clt_calls(t) == 0; i++)
		nap(1);
	nap(5);
	CHECK(clt_calls(t) == (op == OP_SCHEDULE ? 1u : 0u));
	CHECK(t->errors == 0);
	clt_destroy(t);
	return NULL;
}

/*
 * Stress: threads schedule, stop and halt one callout, each with the
 * lock held, some from within a recursed section.  The function is
 * called only for a time that was set and not stopped.
 *
 * Threads that never pause can keep the callout from ever coming due,
 * and then nothing is tested.  So they stand back now and then, when
 * told to, long enough for a time that is set to pass.
 */
static void
clt_stress_thread(void *arg)
{
	struct clt *t = arg;
	u_int r;
	bool twice;
	int i;

	for (i = 0; i < t->loops; i++) {
		while (atomic_load_relaxed(&t->quiet))
			nap(1);
		r = cprng_fast32();
		lk_enter(t);
		twice = t->rec && ((r >> 4) & 1) != 0;
		switch (r % 8) {
		case 0: case 1: case 2: case 3:
			if (twice)
				lk_enter(t);
			t->owed = true;
			callout_schedule(&t->ch, (r >> 8) % 3);
			break;
		case 4: case 5:
			if (twice)
				lk_enter(t);
			if (callout_stop(&t->ch) && t->owed)
				atomic_inc_uint(&t->errors);
			t->owed = false;
			break;
		case 6:
			twice = false;
			(void)callout_halt(&t->ch, lk_ptr(t));
			/* Whatever was set while the lock was given up. */
			t->owed = false;
			break;
		case 7:
			twice = false;
			if (!t->owed || ((r >> 16) & 7) != 0)
				break;
			/* Now and then hold the lock over the time it is due. */
			hold(2);
			break;
		}
		if (twice)
			lk_exit(t);
		lk_exit(t);
		if ((r >> 12) % 4 == 0)
			yield();
		if ((i & 127) == 0)
			nap(1);
	}
	atomic_dec_uint(&t->running);
	kthread_exit(0);
}

static const char *
stress(bool rec, bool unlocked)
{
	struct clt *t = clt_create(rec, unlocked);
	int i, nthreads = 6;
	u_int calls;

	t->loops = 6000;
	t->running = nthreads;
	for (i = 0; i < nthreads; i++)
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    clt_stress_thread, t, NULL, "costress%d", i) == 0);
	for (i = 0; i < 300 * hz && atomic_load_relaxed(&t->running) != 0; i++) {
		/* Every so often, four ticks in which a set time passes. */
		atomic_store_relaxed(&t->quiet, (i % 16) >= 12);
		nap(1);
	}
	atomic_store_relaxed(&t->quiet, false);
	CHECK(t->running == 0);

	lk_enter(t);
	(void)callout_halt(&t->ch, lk_ptr(t));
	t->owed = false;
	calls = t->calls;
	lk_exit(t);
	nap(5);
	CHECK(clt_calls(t) == calls);
	CHECK(calls != 0);
	CHECK(t->errors == 0);
	clt_destroy(t);
	return NULL;
}

/* The lock goes; the callout is gone already. */
static void
clt_free_lock(struct clt *t)
{

	if (t->rec)
		recmutex_destroy(&t->rm);
	else
		mutex_destroy(&t->mtx);
	kmem_free(t, sizeof(*t));
}

/*
 * A callout that was stopped may be destroyed at once, without
 * callout_halt(): when the soft interrupt had taken it and waited for
 * the lock, and when the function has just returned.
 */
static const char *
destroy(bool rec)
{
	struct clt *t;
	int i, j;

	/* Stopped while the soft interrupt waits for the lock. */
	for (i = 0; i < 20; i++) {
		t = clt_create(rec, false);
		lk_enter(t);
		t->owed = true;
		callout_schedule(&t->ch, 1);
		CHECK(clt_wait_taken(t));
		CHECK(!callout_stop(&t->ch));
		t->owed = false;
		if ((i & 1) != 0) {
			callout_destroy(&t->ch);	/* with the lock */
			lk_exit(t);
		} else {
			lk_exit(t);
			callout_destroy(&t->ch);	/* or without */
		}
		/* The soft interrupt takes the lock once more: let it. */
		nap(3);
		lk_enter(t);
		CHECK(t->calls == 0);
		CHECK(t->errors == 0);
		lk_exit(t);
		clt_free_lock(t);
	}

	/* Stopped as soon as the function has given up the lock. */
	for (i = 0; i < 300; i++) {
		t = clt_create(rec, false);
		lk_enter(t);
		t->owed = true;
		callout_schedule(&t->ch, 0);
		lk_exit(t);
		for (j = 0; j < 1000000; j++) {
			lk_enter(t);
			if (t->calls != 0)
				break;
			lk_exit(t);
			if ((j & 1023) == 1023)
				nap(1);
		}
		CHECK(j < 1000000);
		CHECK(callout_stop(&t->ch));	/* it has fired */
		lk_exit(t);
		callout_destroy(&t->ch);
		nap(1);
		CHECK(t->errors == 0);
		clt_free_lock(t);
	}
	return NULL;
}

/*
 * callout_halt() after callout_stop() still waits for a soft interrupt
 * that has the lock to take, so that the lock may be destroyed when it
 * returns.
 */
static const char *
halt_stopped(void)
{
	struct clt *t;
	int i;

	for (i = 0; i < 50; i++) {
		t = clt_create(false, false);
		lk_enter(t);
		t->owed = true;
		callout_schedule(&t->ch, 1);
		CHECK(clt_wait_taken(t));
		CHECK(!callout_stop(&t->ch));
		t->owed = false;
		CHECK(!callout_halt(&t->ch, lk_ptr(t)));
		CHECK(t->calls == 0);
		lk_exit(t);
		callout_destroy(&t->ch);
		/* No soft interrupt is left to come for the lock. */
		clt_free_lock(t);
	}
	return NULL;
}

/*
 * After callout_lock_barrier() the lock of a callout that was stopped
 * and freed may be destroyed: the soft interrupt that had the lock to
 * take has been and gone.
 */
static const char *
barrier(bool rec)
{
	struct clt *t;
	int i;

	for (i = 0; i < 50; i++) {
		t = clt_create(rec, false);
		lk_enter(t);
		t->owed = true;
		callout_schedule(&t->ch, 1);
		CHECK(clt_wait_taken(t));
		CHECK(!callout_stop(&t->ch));
		t->owed = false;
		callout_destroy(&t->ch);
		lk_exit(t);
		callout_lock_barrier(lk_ptr(t));
		CHECK(t->calls == 0);
		clt_free_lock(t);
	}
	/* With nothing on its way it returns at once. */
	t = clt_create(rec, false);
	callout_lock_barrier(lk_ptr(t));
	clt_destroy(t);
	return NULL;
}

#define	T(name, expr)							      \
static const char *							      \
test_##name(void)							      \
{									      \
									      \
	return expr;							      \
}

T(fire_mtx, fire(false, false))
T(fire_mtx_unlocked, fire(false, true))
T(fire_rec, fire(true, false))
T(fire_rec_unlocked, fire(true, true))
T(stop_mtx, taken(false, OP_STOP, 1))
T(stop_rec, taken(true, OP_STOP, 1))
T(stop_rec_recursed, taken(true, OP_STOP, 2))
T(schedule_mtx, taken(false, OP_SCHEDULE, 1))
T(schedule_rec, taken(true, OP_SCHEDULE, 1))
T(schedule_rec_recursed, taken(true, OP_SCHEDULE, 2))
T(halt_mtx, taken(false, OP_HALT, 1))
T(halt_rec, taken(true, OP_HALT, 1))
T(stress_mtx, stress(false, false))
T(stress_mtx_unlocked, stress(false, true))
T(stress_rec, stress(true, false))
T(stress_rec_unlocked, stress(true, true))
T(destroy_mtx, destroy(false))
T(destroy_rec, destroy(true))
T(halt_stopped, halt_stopped())
T(barrier_mtx, barrier(false))
T(barrier_rec, barrier(true))

#define	E(name)	{ #name, test_##name }
const struct callout_lock_test callout_lock_tests[] = {
	E(fire_mtx), E(fire_mtx_unlocked), E(fire_rec), E(fire_rec_unlocked),
	E(stop_mtx), E(stop_rec), E(stop_rec_recursed),
	E(schedule_mtx), E(schedule_rec), E(schedule_rec_recursed),
	E(halt_mtx), E(halt_rec),
	E(stress_mtx), E(stress_mtx_unlocked),
	E(stress_rec), E(stress_rec_unlocked),
	E(destroy_mtx), E(destroy_rec), E(halt_stopped),
	E(barrier_mtx), E(barrier_rec),
	{ NULL, NULL },
};
__CTASSERT(__arraycount(callout_lock_tests) == CALLOUT_LOCK_NTESTS + 1);

const char *
callout_lock_test_run(const char *name)
{
	const struct callout_lock_test *t;

	for (t = callout_lock_tests; t->name != NULL; t++) {
		if (strcmp(t->name, name) == 0)
			return t->fn();
	}
	return "no such test";
}

void
rumptest_callout_lock(const char *name)
{
	const char *msg;

	msg = callout_lock_test_run(name);
	if (msg != NULL)
		panic("callout test %s: %s", name, msg);
}
