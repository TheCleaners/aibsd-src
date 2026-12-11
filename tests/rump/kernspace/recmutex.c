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
 * Tests of recmutex(9), run in a rump kernel (t_recmutex) and in the
 * kernel (the recmutex_tester module).  Each test returns NULL, or
 * the place where it failed.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/cprng.h>
#include <sys/intr.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/proc.h>
#include <sys/recmutex.h>
#include <sys/sched.h>

#include "recmutex_tests.h"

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

	kpause("rmtest", false, nticks, NULL);
}

struct rmt {
	recmutex_t	rm;
	kcondvar_t	cv;
	volatile u_int	step;
	volatile u_int	tried;		/* the other's tryenter result + 1 */
	u_int		counter;	/* under rm */
	volatile u_int	errors;
	volatile u_int	running;
	int		loops;
	void		*sih;
};

/* Try the mutex from another LWP and say what happened. */
static void
try_thread(void *arg)
{
	struct rmt *t = arg;
	bool got;

	got = recmutex_tryenter(&t->rm);
	if (got) {
		if (!recmutex_owned(&t->rm) || recmutex_recursed(&t->rm))
			atomic_inc_uint(&t->errors);
		recmutex_exit(&t->rm);
	}
	atomic_store_release(&t->tried, got ? 2 : 1);
	kthread_exit(0);
}

static const char *
try_other(struct rmt *t, bool expect)
{
	struct lwp *l;

	atomic_store_release(&t->tried, 0);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, try_thread, t, &l, "rmtry") == 0);
	(void)kthread_join(l);
	CHECK(atomic_load_acquire(&t->tried) == (expect ? 2u : 1u));
	return NULL;
}

/*
 * The holder enters again; nobody else gets in until it has left as
 * often as it entered.
 */
static const char *
test_basic(void)
{
	struct rmt *t;
	const char *msg;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	recmutex_init(&t->rm, IPL_NONE);
	CHECK(!recmutex_owned(&t->rm));

	recmutex_enter(&t->rm);
	CHECK(recmutex_owned(&t->rm));
	CHECK(!recmutex_recursed(&t->rm));
	recmutex_enter(&t->rm);
	CHECK(recmutex_recursed(&t->rm));
	CHECK(recmutex_tryenter(&t->rm));
	CHECK(t->rm.rm_depth == 3);
	if ((msg = try_other(t, false)) != NULL)
		return msg;

	recmutex_exit(&t->rm);
	recmutex_exit(&t->rm);
	CHECK(recmutex_owned(&t->rm));
	CHECK(!recmutex_recursed(&t->rm));
	if ((msg = try_other(t, false)) != NULL)
		return msg;
	recmutex_exit(&t->rm);
	CHECK(!recmutex_owned(&t->rm));
	if ((msg = try_other(t, true)) != NULL)
		return msg;
	CHECK(t->errors == 0);

	CHECK(recmutex_tryenter(&t->rm));
	CHECK(recmutex_owned(&t->rm));
	recmutex_exit(&t->rm);

	recmutex_destroy(&t->rm);
	kmem_free(t, sizeof(*t));
	return NULL;
}

/*
 * A wait gives the mutex up and takes it back, entered once.
 */
static void
signal_thread(void *arg)
{
	struct rmt *t = arg;

	recmutex_enter(&t->rm);
	recmutex_enter(&t->rm);
	t->step = 1;
	cv_broadcast(&t->cv);
	recmutex_exit(&t->rm);
	recmutex_exit(&t->rm);
	kthread_exit(0);
}

static const char *
test_cv(void)
{
	struct rmt *t;
	struct lwp *l;
	int i;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	recmutex_init(&t->rm, IPL_NONE);
	cv_init(&t->cv, "rmtest");

	recmutex_enter(&t->rm);
	CHECK(recmutex_cv_timedwait(&t->cv, &t->rm, 2) == EWOULDBLOCK);
	CHECK(recmutex_owned(&t->rm) && !recmutex_recursed(&t->rm));

	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, signal_thread, t, &l, "rmsig") == 0);
	for (i = 0; i < 100 && t->step == 0; i++)
		(void)recmutex_cv_timedwait(&t->cv, &t->rm, hz);
	CHECK(t->step == 1);
	CHECK(recmutex_owned(&t->rm) && !recmutex_recursed(&t->rm));
	t->step = 0;
	recmutex_exit(&t->rm);
	(void)kthread_join(l);

	recmutex_enter(&t->rm);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, signal_thread, t, &l, "rmsig") == 0);
	while (t->step == 0)
		recmutex_cv_wait(&t->cv, &t->rm);
	CHECK(recmutex_owned(&t->rm) && !recmutex_recursed(&t->rm));
	recmutex_exit(&t->rm);
	(void)kthread_join(l);

	cv_destroy(&t->cv);
	recmutex_destroy(&t->rm);
	kmem_free(t, sizeof(*t));
	return NULL;
}

/*
 * A sleep on an address gives the mutex up, ends with wakeup() from a
 * thread that does not hold the mutex or with the timeout, and comes
 * back with the mutex entered once.
 */
static void
wakeup_thread(void *arg)
{
	struct rmt *t = arg;

	/* The sleeper has given the mutex up, or we could not enter. */
	recmutex_enter(&t->rm);
	t->step = 1;
	recmutex_exit(&t->rm);
	wakeup(&t->step);
	kthread_exit(0);
}

static const char *
test_sleep(void)
{
	struct rmt *t;
	struct lwp *l;
	int i;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	recmutex_init(&t->rm, IPL_NONE);

	recmutex_enter(&t->rm);
	CHECK(recmutex_sleep(&t->rm, &t->step, false, "rmtest", 2) ==
	    EWOULDBLOCK);
	CHECK(recmutex_owned(&t->rm) && !recmutex_recursed(&t->rm));

	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, wakeup_thread, t, &l, "rmwake") == 0);
	/* The wakeup comes without the mutex: a bounded sleep, again. */
	for (i = 0; i < 100 && t->step == 0; i++)
		(void)recmutex_sleep(&t->rm, &t->step, true, "rmtest", hz);
	CHECK(t->step == 1);
	CHECK(recmutex_owned(&t->rm) && !recmutex_recursed(&t->rm));
	recmutex_enter(&t->rm);
	CHECK(recmutex_recursed(&t->rm));
	recmutex_exit(&t->rm);
	recmutex_exit(&t->rm);
	(void)kthread_join(l);

	recmutex_destroy(&t->rm);
	kmem_free(t, sizeof(*t));
	return NULL;
}

/*
 * A soft interrupt waits for a thread that holds the mutex, and
 * enters it more than once itself.
 */
static void
rm_softint(void *arg)
{
	struct rmt *t = arg;

	recmutex_enter(&t->rm);
	recmutex_enter(&t->rm);
	if (!recmutex_recursed(&t->rm))
		atomic_inc_uint(&t->errors);
	t->counter++;
	recmutex_exit(&t->rm);
	recmutex_exit(&t->rm);
}

static const char *
test_softint(void)
{
	struct rmt *t;
	int i;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	recmutex_init(&t->rm, IPL_SOFTNET);
	t->sih = softint_establish(SOFTINT_NET | SOFTINT_MPSAFE, rm_softint,
	    t);
	CHECK(t->sih != NULL);

	recmutex_enter(&t->rm);
	recmutex_enter(&t->rm);
	kpreempt_disable();
	softint_schedule(t->sih);
	kpreempt_enable();
	nap(5);
	CHECK(t->counter == 0);
	recmutex_exit(&t->rm);
	nap(2);
	CHECK(t->counter == 0);
	recmutex_exit(&t->rm);
	for (i = 0; i < 10 * hz; i++) {
		recmutex_enter(&t->rm);
		if (t->counter != 0) {
			recmutex_exit(&t->rm);
			break;
		}
		recmutex_exit(&t->rm);
		nap(1);
	}
	CHECK(t->counter == 1);
	CHECK(t->errors == 0);

	softint_disestablish(t->sih);
	recmutex_destroy(&t->rm);
	kmem_free(t, sizeof(*t));
	return NULL;
}

/*
 * Stress: threads enter to a random depth, by enter and tryenter, and
 * change a counter in two steps that only an exclusive holder can
 * make without being seen.
 */
static void
rm_stress_thread(void *arg)
{
	struct rmt *t = arg;
	u_int r, depth, d, seen;
	int i;

	for (i = 0; i < t->loops; i++) {
		r = cprng_fast32();
		depth = 1 + r % 3;
		if ((r >> 8) & 1) {
			while (!recmutex_tryenter(&t->rm))
				yield();
		} else
			recmutex_enter(&t->rm);
		for (d = 1; d < depth; d++) {
			if ((r >> (9 + d)) & 1)
				recmutex_enter(&t->rm);
			else if (!recmutex_tryenter(&t->rm))
				atomic_inc_uint(&t->errors);
		}
		if (t->rm.rm_depth != depth || !recmutex_owned(&t->rm))
			atomic_inc_uint(&t->errors);
		seen = t->counter;
		t->counter = seen + 1000;
		if ((r >> 16) % 8 == 0)
			yield();
		if (t->counter != seen + 1000)
			atomic_inc_uint(&t->errors);
		t->counter = seen + 1;
		for (d = 0; d < depth; d++)
			recmutex_exit(&t->rm);
		if (recmutex_owned(&t->rm))
			atomic_inc_uint(&t->errors);
		if ((i & 255) == 0)
			nap(1);
	}
	atomic_dec_uint(&t->running);
	kthread_exit(0);
}

static const char *
test_stress(void)
{
	struct rmt *t;
	int i, nthreads = 8;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	recmutex_init(&t->rm, IPL_NONE);
	t->loops = 20000;
	t->running = nthreads;
	for (i = 0; i < nthreads; i++)
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    rm_stress_thread, t, NULL, "rmstress%d", i) == 0);
	for (i = 0; i < 300 * hz && atomic_load_relaxed(&t->running) != 0; i++)
		nap(1);
	CHECK(t->running == 0);
	CHECK(t->errors == 0);
	CHECK(t->counter == (u_int)(nthreads * t->loops));
	recmutex_destroy(&t->rm);
	kmem_free(t, sizeof(*t));
	return NULL;
}

const struct recmutex_test recmutex_tests[] = {
	{ "basic",	test_basic },
	{ "sleep",	test_sleep },
	{ "cv",		test_cv },
	{ "softint",	test_softint },
	{ "stress",	test_stress },
	{ NULL,		NULL },
};

const char *
recmutex_test_run(const char *name)
{
	const struct recmutex_test *t;

	for (t = recmutex_tests; t->name != NULL; t++) {
		if (strcmp(t->name, name) == 0)
			return t->fn();
	}
	return "no such test";
}

void
rumptest_recmutex(const char *name)
{
	const char *msg;

	msg = recmutex_test_run(name);
	if (msg != NULL)
		panic("recmutex test %s: %s", name, msg);
}
