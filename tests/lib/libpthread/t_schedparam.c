/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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

/*
 * Thread priority scheduling (TPS): parameters round-trip, the scope is
 * the system's, explicit and inherited scheduling take effect, an
 * explicit policy the caller may not set fails pthread_create, a
 * higher FIFO thread preempts its creator on one CPU, and a thread that
 * lowers its priority lets the one go first that is higher now.
 */

#include <sys/cdefs.h>

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_common.h"

static void *
report(void *arg)
{
	int *out = arg;
	struct sched_param sp;

	PTHREAD_REQUIRE(pthread_getschedparam(pthread_self(), &out[0], &sp));
	out[1] = sp.sched_priority;
	return NULL;
}

ATF_TC(roundtrip);
ATF_TC_HEAD(roundtrip, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_getschedparam output is accepted by pthread_setschedparam "
	    "and lies in the policy's priority range");
}
ATF_TC_BODY(roundtrip, tc)
{
	struct sched_param sp;
	int policy, min, max;

	PTHREAD_REQUIRE(pthread_getschedparam(pthread_self(), &policy, &sp));
	ATF_REQUIRE_EQ(policy, SCHED_OTHER);
	min = sched_get_priority_min(policy);
	max = sched_get_priority_max(policy);
	ATF_CHECK_MSG(sp.sched_priority >= min && sp.sched_priority <= max,
	    "priority %d outside [%d, %d]", sp.sched_priority, min, max);
	PTHREAD_REQUIRE(pthread_setschedparam(pthread_self(), policy, &sp));
	PTHREAD_REQUIRE(pthread_setschedprio(pthread_self(),
	    sp.sched_priority));
}

ATF_TC(scope);
ATF_TC_HEAD(scope, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "threads have system contention scope only");
}
ATF_TC_BODY(scope, tc)
{
	pthread_attr_t attr;
	int scope;

	PTHREAD_REQUIRE(pthread_attr_init(&attr));
	PTHREAD_REQUIRE(pthread_attr_getscope(&attr, &scope));
	ATF_CHECK_EQ(scope, PTHREAD_SCOPE_SYSTEM);
	ATF_CHECK_EQ(pthread_attr_setscope(&attr, PTHREAD_SCOPE_PROCESS),
	    ENOTSUP);
	PTHREAD_REQUIRE(pthread_attr_setscope(&attr, PTHREAD_SCOPE_SYSTEM));
	PTHREAD_REQUIRE(pthread_attr_destroy(&attr));
}

ATF_TC(explicit_and_inherit);
ATF_TC_HEAD(explicit_and_inherit, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "explicit scheduling sets the attribute's policy; the default "
	    "inherits the creator's");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(explicit_and_inherit, tc)
{
	pthread_attr_t attr;
	struct sched_param sp;
	pthread_t t;
	int out[2], lo;

	lo = sched_get_priority_min(SCHED_FIFO);

	/* explicit: SCHED_RR at lo + 2 from a SCHED_OTHER creator */
	PTHREAD_REQUIRE(pthread_attr_init(&attr));
	PTHREAD_REQUIRE(pthread_attr_setinheritsched(&attr,
	    PTHREAD_EXPLICIT_SCHED));
	PTHREAD_REQUIRE(pthread_attr_setschedpolicy(&attr, SCHED_RR));
	sp.sched_priority = lo + 2;
	PTHREAD_REQUIRE(pthread_attr_setschedparam(&attr, &sp));
	PTHREAD_REQUIRE(pthread_create(&t, &attr, report, out));
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_EQ(out[0], SCHED_RR);
	ATF_CHECK_EQ(out[1], lo + 2);

	/* inherited: the creator is SCHED_FIFO at lo + 1 */
	sp.sched_priority = lo + 1;
	PTHREAD_REQUIRE(pthread_setschedparam(pthread_self(), SCHED_FIFO,
	    &sp));
	PTHREAD_REQUIRE(pthread_create(&t, NULL, report, out));
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_EQ(out[0], SCHED_FIFO);
	ATF_CHECK_EQ(out[1], lo + 1);

	/* explicit SCHED_OTHER (priority 0) from the FIFO creator */
	PTHREAD_REQUIRE(pthread_attr_setschedpolicy(&attr, SCHED_OTHER));
	sp.sched_priority = 0;
	PTHREAD_REQUIRE(pthread_attr_setschedparam(&attr, &sp));
	PTHREAD_REQUIRE(pthread_create(&t, &attr, report, out));
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_EQ(out[0], SCHED_OTHER);
	ATF_CHECK_EQ(out[1], 0);
	PTHREAD_REQUIRE(pthread_attr_destroy(&attr));
}

static void *
never(void *arg)
{

	atomic_store((atomic_int *)arg, 1);
	return NULL;
}

ATF_TC(explicit_eperm);
ATF_TC_HEAD(explicit_eperm, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_create fails with EPERM when the explicit policy "
	    "may not be set, and the thread never runs its routine");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(explicit_eperm, tc)
{
	pthread_attr_t attr;
	struct sched_param sp;
	pthread_t t;
	atomic_int ran = 0;
	int error;

	if (geteuid() == 0)
		atf_tc_skip("root may set any policy");
	PTHREAD_REQUIRE(pthread_attr_init(&attr));
	PTHREAD_REQUIRE(pthread_attr_setinheritsched(&attr,
	    PTHREAD_EXPLICIT_SCHED));
	PTHREAD_REQUIRE(pthread_attr_setschedpolicy(&attr, SCHED_FIFO));
	sp.sched_priority = sched_get_priority_min(SCHED_FIFO);
	PTHREAD_REQUIRE(pthread_attr_setschedparam(&attr, &sp));
	error = pthread_create(&t, &attr, never, &ran);
	ATF_CHECK_EQ_MSG(error, EPERM, "pthread_create: %s", strerror(error));
	if (error == 0)
		PTHREAD_REQUIRE(pthread_join(t, NULL));
	usleep(100000);		/* a leaked thread would run now */
	ATF_CHECK_EQ(atomic_load(&ran), 0);
	PTHREAD_REQUIRE(pthread_attr_destroy(&attr));
}

static atomic_int preempted;

static void *
higher(void *arg)
{

	atomic_store(&preempted, 1);
	return NULL;
}

ATF_TC(fifo_preempts);
ATF_TC_HEAD(fifo_preempts, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "on one CPU, a new SCHED_FIFO thread of higher priority runs "
	    "before its creator continues");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(fifo_preempts, tc)
{
	pthread_attr_t attr;
	struct sched_param sp;
	cpuset_t *cs;
	pthread_t t;
	int lo, seen;

	cs = cpuset_create();
	ATF_REQUIRE(cs != NULL);
	cpuset_zero(cs);
	ATF_REQUIRE(cpuset_set(0, cs) == 0);
	PTHREAD_REQUIRE(pthread_setaffinity_np(pthread_self(),
	    cpuset_size(cs), cs));	/* inherited by the new thread */
	cpuset_destroy(cs);

	lo = sched_get_priority_min(SCHED_FIFO);
	sp.sched_priority = lo;
	PTHREAD_REQUIRE(pthread_setschedparam(pthread_self(), SCHED_FIFO,
	    &sp));

	PTHREAD_REQUIRE(pthread_attr_init(&attr));
	PTHREAD_REQUIRE(pthread_attr_setinheritsched(&attr,
	    PTHREAD_EXPLICIT_SCHED));
	PTHREAD_REQUIRE(pthread_attr_setschedpolicy(&attr, SCHED_FIFO));
	sp.sched_priority = lo + 1;
	PTHREAD_REQUIRE(pthread_attr_setschedparam(&attr, &sp));
	PTHREAD_REQUIRE(pthread_create(&t, &attr, higher, NULL));
	seen = atomic_load(&preempted);	/* first thing after create */
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_MSG(seen == 1, "the higher FIFO thread had not run yet");
	PTHREAD_REQUIRE(pthread_attr_destroy(&attr));
}

/*
 * XSH 2.8.4: the thread at the head of the highest priority thread list
 * that is not empty runs.  In the tests below that is the other thread
 * as soon as this one, on the same CPU, has the lower priority; with
 * SCHED_FIFO nothing but the change of priority can make it run.
 */
static atomic_int waiting, ran;
static int pipefd[2];

static void
bind_to_cpu0(void)
{
	cpuset_t *cs;

	cs = cpuset_create();
	ATF_REQUIRE(cs != NULL);
	cpuset_zero(cs);
	ATF_REQUIRE(cpuset_set(0, cs) == 0);
	PTHREAD_REQUIRE(pthread_setaffinity_np(pthread_self(),
	    cpuset_size(cs), cs));	/* inherited by new threads */
	cpuset_destroy(cs);
}

static void
set_policy(int policy, int pri)
{
	struct sched_param sp = { .sched_priority = pri };

	PTHREAD_REQUIRE(pthread_setschedparam(pthread_self(), policy, &sp));
}

static void
create_fifo(pthread_t *t, int pri, void *(*func)(void *))
{
	struct sched_param sp = { .sched_priority = pri };
	pthread_attr_t attr;

	PTHREAD_REQUIRE(pthread_attr_init(&attr));
	PTHREAD_REQUIRE(pthread_attr_setinheritsched(&attr,
	    PTHREAD_EXPLICIT_SCHED));
	PTHREAD_REQUIRE(pthread_attr_setschedpolicy(&attr, SCHED_FIFO));
	PTHREAD_REQUIRE(pthread_attr_setschedparam(&attr, &sp));
	PTHREAD_REQUIRE(pthread_create(t, &attr, func, NULL));
	PTHREAD_REQUIRE(pthread_attr_destroy(&attr));
}

static void *
note_ran(void *arg)
{

	atomic_store(&ran, 1);
	return NULL;
}

static void *
read_and_note(void *arg)
{
	char c;

	atomic_store(&waiting, 1);
	if (read(pipefd[0], &c, 1) == 1)
		atomic_store(&ran, 1);
	return NULL;
}

/*
 * Raise the priority to lo + 3 with "raise", let a thread at lo + 2 wait
 * for the CPU, and drop below it with "lower": it has to run before that
 * returns.  If it ran before, this thread has slept in the meantime.
 */
static void
check_lowered(void (*raise)(int), void (*lower)(int))
{
	const int lo = sched_get_priority_min(SCHED_FIFO);
	int early, i, seen;
	pthread_t t;

	bind_to_cpu0();
	for (i = 0; i < 10; i++) {
		atomic_store(&ran, 0);
		(*raise)(lo);
		create_fifo(&t, lo + 2, note_ran);
		early = atomic_load(&ran);
		(*lower)(lo);
		seen = atomic_load(&ran);
		PTHREAD_REQUIRE(pthread_join(t, NULL));
		if (early)
			continue;
		ATF_CHECK_MSG(seen == 1,
		    "the higher FIFO thread had not run yet");
		return;
	}
	atf_tc_fail("a FIFO thread ran before one of higher priority");
}

static void
raise_fifo(int lo)
{

	set_policy(SCHED_FIFO, lo + 3);
	ATF_REQUIRE_EQ(usleep(20000), 0);	/* go on the CPU anew */
}

static void
lower_fifo(int lo)
{

	set_policy(SCHED_FIFO, lo + 1);
}

static void
lower_other(int lo)
{

	set_policy(SCHED_OTHER, 0);
}

static pthread_mutex_t ceiling;

static void
raise_ceiling(int lo)
{

	set_policy(SCHED_FIFO, lo + 1);
	PTHREAD_REQUIRE(pthread_mutex_lock(&ceiling));
	ATF_REQUIRE_EQ(usleep(20000), 0);	/* as above */
}

static void
lower_ceiling(int lo)
{

	PTHREAD_REQUIRE(pthread_mutex_unlock(&ceiling));
}

ATF_TC(fifo_lowered);
ATF_TC_HEAD(fifo_lowered, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a SCHED_FIFO thread that lowers its priority below that of a "
	    "thread waiting for the CPU does not run on before it");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(fifo_lowered, tc)
{

	check_lowered(raise_fifo, lower_fifo);
}

ATF_TC(fifo_to_other);
ATF_TC_HEAD(fifo_to_other, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a SCHED_FIFO thread that becomes SCHED_OTHER does not run on "
	    "before a SCHED_FIFO thread waiting for the CPU");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(fifo_to_other, tc)
{

	check_lowered(raise_fifo, lower_other);
}

ATF_TC(fifo_lowered_wakeup);
ATF_TC_HEAD(fifo_lowered_wakeup, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a SCHED_FIFO thread that has lowered its priority is preempted "
	    "by one it wakes up that is higher now");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(fifo_lowered_wakeup, tc)
{
	const int lo = sched_get_priority_min(SCHED_FIFO);
	pthread_t t;
	int seen;

	ATF_REQUIRE_EQ(pipe(pipefd), 0);
	bind_to_cpu0();
	set_policy(SCHED_FIFO, lo + 3);
	create_fifo(&t, lo + 2, read_and_note);
	do {
		ATF_REQUIRE_EQ(usleep(20000), 0);
	} while (atomic_load(&waiting) == 0);
	ATF_REQUIRE_EQ(usleep(20000), 0);	/* until it is in read */
	set_policy(SCHED_FIFO, lo + 1);
	ATF_REQUIRE_EQ(atomic_load(&ran), 0);
	ATF_REQUIRE_EQ(write(pipefd[1], "", 1), 1);
	seen = atomic_load(&ran);
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_MSG(seen == 1, "the higher FIFO thread had not run yet");
}

ATF_TC(ceiling_unlock);
ATF_TC_HEAD(ceiling_unlock, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a SCHED_FIFO thread that unlocks a PTHREAD_PRIO_PROTECT mutex "
	    "does not run on before a thread waiting for the CPU that is "
	    "above its own priority");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(ceiling_unlock, tc)
{
	const int lo = sched_get_priority_min(SCHED_FIFO);
	pthread_mutexattr_t ma;

	PTHREAD_REQUIRE(pthread_mutexattr_init(&ma));
	PTHREAD_REQUIRE(pthread_mutexattr_setprotocol(&ma,
	    PTHREAD_PRIO_PROTECT));
	PTHREAD_REQUIRE(pthread_mutexattr_setprioceiling(&ma, lo + 3));
	PTHREAD_REQUIRE(pthread_mutex_init(&ceiling, &ma));
	PTHREAD_REQUIRE(pthread_mutexattr_destroy(&ma));

	check_lowered(raise_ceiling, lower_ceiling);

	PTHREAD_REQUIRE(pthread_mutex_destroy(&ceiling));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, roundtrip);
	ATF_TP_ADD_TC(tp, scope);
	ATF_TP_ADD_TC(tp, explicit_and_inherit);
	ATF_TP_ADD_TC(tp, explicit_eperm);
	ATF_TP_ADD_TC(tp, fifo_preempts);
	ATF_TP_ADD_TC(tp, fifo_lowered);
	ATF_TP_ADD_TC(tp, fifo_to_other);
	ATF_TP_ADD_TC(tp, fifo_lowered_wakeup);
	ATF_TP_ADD_TC(tp, ceiling_unlock);
	return atf_no_error();
}
