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
 * Process-shared condition variables, pthread_cond_clockwait(), and
 * condition waits on robust mutexes.
 */

#include <sys/cdefs.h>

#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_common.h"

/* State shared between the processes of a test. */
struct shared {
	pthread_mutex_t	mtx;
	pthread_cond_t	cv;
	volatile int	turn;
	volatile int	waiting;
	volatile int	go;
	volatile int	woken;
};

static struct shared *
shared_alloc(void)
{
	struct shared *sh;

	sh = mmap(NULL, sizeof(*sh), PROT_READ | PROT_WRITE,
	    MAP_SHARED | MAP_ANON, -1, 0);
	ATF_REQUIRE(sh != MAP_FAILED);
	return sh;
}

static void
mutex_init(pthread_mutex_t *m, int pshared, int robust)
{
	pthread_mutexattr_t ma;

	PTHREAD_REQUIRE(pthread_mutexattr_init(&ma));
	PTHREAD_REQUIRE(pthread_mutexattr_setpshared(&ma, pshared));
	PTHREAD_REQUIRE(pthread_mutexattr_setrobust(&ma, robust));
	PTHREAD_REQUIRE(pthread_mutex_init(m, &ma));
	PTHREAD_REQUIRE(pthread_mutexattr_destroy(&ma));
}

static void
cond_init(pthread_cond_t *cv, int pshared, clockid_t clock)
{
	pthread_condattr_t ca;

	PTHREAD_REQUIRE(pthread_condattr_init(&ca));
	PTHREAD_REQUIRE(pthread_condattr_setpshared(&ca, pshared));
	PTHREAD_REQUIRE(pthread_condattr_setclock(&ca, clock));
	PTHREAD_REQUIRE(pthread_cond_init(cv, &ca));
	PTHREAD_REQUIRE(pthread_condattr_destroy(&ca));
}

static void
wait_child(pid_t pid)
{
	int status;

	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_REQUIRE_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "child status 0x%x", status);
}

static struct timespec
deadline_in(clockid_t clock, long ms)
{
	struct timespec ts;

	ATF_REQUIRE(clock_gettime(clock, &ts) == 0);
	ts.tv_sec += ms / 1000;
	ts.tv_nsec += (ms % 1000) * 1000000L;
	if (ts.tv_nsec >= 1000000000L) {
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000L;
	}
	return ts;
}

ATF_TC(attributes);
ATF_TC_HEAD(attributes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "condition variable attributes: process-shared and clock");
}
ATF_TC_BODY(attributes, tc)
{
	pthread_condattr_t ca;
	clockid_t clock;
	int v;

	PTHREAD_REQUIRE(pthread_condattr_init(&ca));
	PTHREAD_REQUIRE(pthread_condattr_getpshared(&ca, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_PRIVATE);
	PTHREAD_REQUIRE(pthread_condattr_setpshared(&ca,
	    PTHREAD_PROCESS_SHARED));
	PTHREAD_REQUIRE(pthread_condattr_setclock(&ca, CLOCK_MONOTONIC));
	PTHREAD_REQUIRE(pthread_condattr_getpshared(&ca, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_SHARED);
	PTHREAD_REQUIRE(pthread_condattr_getclock(&ca, &clock));
	ATF_CHECK_EQ(clock, CLOCK_MONOTONIC);
	PTHREAD_REQUIRE(pthread_condattr_setclock(&ca, CLOCK_REALTIME));
	PTHREAD_REQUIRE(pthread_condattr_getpshared(&ca, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_SHARED);
	ATF_CHECK_EQ(pthread_condattr_setpshared(&ca, 7), EINVAL);
	PTHREAD_REQUIRE(pthread_condattr_setpshared(&ca,
	    PTHREAD_PROCESS_PRIVATE));
	PTHREAD_REQUIRE(pthread_condattr_getpshared(&ca, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_PRIVATE);
	PTHREAD_REQUIRE(pthread_condattr_getclock(&ca, &clock));
	ATF_CHECK_EQ(clock, CLOCK_REALTIME);
	PTHREAD_REQUIRE(pthread_condattr_destroy(&ca));
}

/*
 * Two processes take turns 20000 times; each turn is a wait and a
 * signal across the processes.
 */
ATF_TC(pshared_pingpong);
ATF_TC_HEAD(pshared_pingpong, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "signal and wait between two processes");
	atf_tc_set_md_var(tc, "timeout", "120");
}

static void
pingpong(struct shared *sh, int me, int rounds)
{
	int i;

	for (i = 0; i < rounds; i++) {
		PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx));
		while (sh->turn != me)
			PTHREAD_REQUIRE(pthread_cond_wait(&sh->cv, &sh->mtx));
		sh->turn = !me;
		PTHREAD_REQUIRE(pthread_cond_signal(&sh->cv));
		PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
	}
}

ATF_TC_BODY(pshared_pingpong, tc)
{
	enum { ROUNDS = 20000 };
	struct shared *sh = shared_alloc();
	pid_t pid;

	mutex_init(&sh->mtx, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	cond_init(&sh->cv, PTHREAD_PROCESS_SHARED, CLOCK_REALTIME);
	sh->turn = 0;

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		pingpong(sh, 1, ROUNDS);
		_exit(0);
	}
	pingpong(sh, 0, ROUNDS);
	wait_child(pid);
	ATF_CHECK_EQ(sh->turn, 0);
	PTHREAD_REQUIRE(pthread_cond_destroy(&sh->cv));
	PTHREAD_REQUIRE(pthread_mutex_destroy(&sh->mtx));
}

/* A broadcast wakes waiters in several processes. */
ATF_TC(pshared_broadcast);
ATF_TC_HEAD(pshared_broadcast, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "broadcast wakes waiters in every process");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(pshared_broadcast, tc)
{
	enum { NPROC = 6 };
	struct shared *sh = shared_alloc();
	pid_t pid[NPROC];
	int i;

	mutex_init(&sh->mtx, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	cond_init(&sh->cv, PTHREAD_PROCESS_SHARED, CLOCK_MONOTONIC);
	sh->waiting = 0;
	sh->go = 0;
	sh->woken = 0;

	for (i = 0; i < NPROC; i++) {
		ATF_REQUIRE((pid[i] = fork()) != -1);
		if (pid[i] == 0) {
			PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx));
			sh->waiting++;
			while (!sh->go)
				PTHREAD_REQUIRE(pthread_cond_wait(&sh->cv,
				    &sh->mtx));
			sh->woken++;
			PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
			_exit(0);
		}
	}
	for (;;) {
		PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx));
		if (sh->waiting == NPROC)
			break;
		PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
		usleep(1000);
	}
	sh->go = 1;
	PTHREAD_REQUIRE(pthread_cond_broadcast(&sh->cv));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
	for (i = 0; i < NPROC; i++)
		wait_child(pid[i]);
	ATF_CHECK_EQ(sh->woken, NPROC);
	PTHREAD_REQUIRE(pthread_cond_destroy(&sh->cv));
}

/*
 * pthread_cond_clockwait() and pthread_cond_timedwait() time out on the
 * clock they are given, on both representations.
 */
static void
times_out(int pshared)
{
	static const clockid_t clocks[] = { CLOCK_REALTIME, CLOCK_MONOTONIC };
	pthread_mutex_t m;
	pthread_cond_t cv;
	struct timespec dl, now;
	size_t i;

	mutex_init(&m, pshared, PTHREAD_MUTEX_STALLED);
	for (i = 0; i < __arraycount(clocks); i++) {
		/* The attribute's clock, through timedwait. */
		cond_init(&cv, pshared, clocks[i]);
		PTHREAD_REQUIRE(pthread_mutex_lock(&m));
		dl = deadline_in(clocks[i], 150);
		ATF_CHECK_EQ(pthread_cond_timedwait(&cv, &m, &dl), ETIMEDOUT);
		ATF_REQUIRE(clock_gettime(clocks[i], &now) == 0);
		ATF_CHECK_MSG(timespeccmp(&now, &dl, >=),
		    "timedwait woke before the deadline");
		ATF_CHECK(pthread_mutex_held_np(&m));

		/* Each clock, through clockwait, whatever the attribute. */
		dl = deadline_in(clocks[!i], 150);
		ATF_CHECK_EQ(pthread_cond_clockwait(&cv, &m, clocks[!i], &dl),
		    ETIMEDOUT);
		ATF_REQUIRE(clock_gettime(clocks[!i], &now) == 0);
		ATF_CHECK_MSG(timespeccmp(&now, &dl, >=),
		    "clockwait woke before the deadline");
		ATF_CHECK_EQ(pthread_cond_clockwait(&cv, &m,
		    CLOCK_PROCESS_CPUTIME_ID, &dl), EINVAL);
		PTHREAD_REQUIRE(pthread_mutex_unlock(&m));
		PTHREAD_REQUIRE(pthread_cond_destroy(&cv));
	}
	PTHREAD_REQUIRE(pthread_mutex_destroy(&m));
}

ATF_TC(clockwait_private);
ATF_TC_HEAD(clockwait_private, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_cond_clockwait() on a process-private condition variable");
}
ATF_TC_BODY(clockwait_private, tc)
{

	times_out(PTHREAD_PROCESS_PRIVATE);
}

ATF_TC(clockwait_shared);
ATF_TC_HEAD(clockwait_shared, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_cond_clockwait() on a process-shared condition variable");
}
ATF_TC_BODY(clockwait_shared, tc)
{

	times_out(PTHREAD_PROCESS_SHARED);
}

/* A wait ended by a signal before the deadline returns 0. */
struct signaller {
	pthread_mutex_t	*m;
	pthread_cond_t	*cv;
	volatile int	*flag;
};

static void *
signal_soon(void *arg)
{
	struct signaller *s = arg;

	usleep(100000);
	PTHREAD_REQUIRE(pthread_mutex_lock(s->m));
	*s->flag = 1;
	PTHREAD_REQUIRE(pthread_cond_signal(s->cv));
	PTHREAD_REQUIRE(pthread_mutex_unlock(s->m));
	return NULL;
}

ATF_TC(clockwait_signalled);
ATF_TC_HEAD(clockwait_signalled, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_cond_clockwait() returns 0 when signalled in time");
}
ATF_TC_BODY(clockwait_signalled, tc)
{
	static const int pshared[] = {
		PTHREAD_PROCESS_PRIVATE, PTHREAD_PROCESS_SHARED
	};
	pthread_mutex_t m;
	pthread_cond_t cv;
	struct signaller s;
	struct timespec dl;
	volatile int flag;
	pthread_t t;
	size_t i;
	int error;

	for (i = 0; i < __arraycount(pshared); i++) {
		mutex_init(&m, pshared[i], PTHREAD_MUTEX_STALLED);
		cond_init(&cv, pshared[i], CLOCK_REALTIME);
		flag = 0;
		s.m = &m;
		s.cv = &cv;
		s.flag = &flag;
		PTHREAD_REQUIRE(pthread_mutex_lock(&m));
		PTHREAD_REQUIRE(pthread_create(&t, NULL, signal_soon, &s));
		dl = deadline_in(CLOCK_MONOTONIC, 10000);
		error = 0;
		while (!flag && error == 0)
			error = pthread_cond_clockwait(&cv, &m,
			    CLOCK_MONOTONIC, &dl);
		ATF_CHECK_EQ_MSG(error, 0, "pshared %d: %d", pshared[i],
		    error);
		ATF_CHECK(flag);
		PTHREAD_REQUIRE(pthread_mutex_unlock(&m));
		PTHREAD_REQUIRE(pthread_join(t, NULL));
		PTHREAD_REQUIRE(pthread_cond_destroy(&cv));
		PTHREAD_REQUIRE(pthread_mutex_destroy(&m));
	}
}

/*
 * The mutex's owner dies while this process waits on the condition: the
 * wait returns EOWNERDEAD, with the mutex held and inconsistent.
 */
ATF_TC(robust_owner_died_process);
ATF_TC_HEAD(robust_owner_died_process, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a condition wait returns EOWNERDEAD when the mutex's owner "
	    "process died");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(robust_owner_died_process, tc)
{
	struct shared *sh = shared_alloc();
	pid_t pid;
	int error;

	mutex_init(&sh->mtx, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_ROBUST);
	cond_init(&sh->cv, PTHREAD_PROCESS_SHARED, CLOCK_REALTIME);
	sh->go = 0;
	sh->waiting = 0;

	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx));
	sh->waiting = 1;
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		/* Take the mutex once the parent waits, signal, die. */
		if (pthread_mutex_lock(&sh->mtx) != 0)
			_exit(1);
		sh->go = 1;
		(void)pthread_cond_signal(&sh->cv);
		_exit(0);
	}
	error = 0;
	while (!sh->go && error == 0)
		error = pthread_cond_wait(&sh->cv, &sh->mtx);
	wait_child(pid);
	/* The child held the mutex until it died, so the relock saw it. */
	ATF_CHECK_EQ_MSG(error, EOWNERDEAD, "wait returned %d", error);
	ATF_CHECK(pthread_mutex_held_np(&sh->mtx));
	PTHREAD_REQUIRE(pthread_mutex_consistent(&sh->mtx));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
}

/* The same with threads and process-private objects. */
static pthread_mutex_t td_mtx;
static pthread_cond_t td_cv;
static volatile int td_go;

static void *
take_and_exit(void *arg)
{

	PTHREAD_REQUIRE(pthread_mutex_lock(&td_mtx));
	td_go = 1;
	PTHREAD_REQUIRE(pthread_cond_signal(&td_cv));
	return NULL;		/* still holding the mutex */
}

ATF_TC(robust_owner_died_thread);
ATF_TC_HEAD(robust_owner_died_thread, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a condition wait returns EOWNERDEAD when the mutex's owner "
	    "thread exited");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(robust_owner_died_thread, tc)
{
	pthread_t t;
	int error;

	mutex_init(&td_mtx, PTHREAD_PROCESS_PRIVATE, PTHREAD_MUTEX_ROBUST);
	cond_init(&td_cv, PTHREAD_PROCESS_PRIVATE, CLOCK_REALTIME);
	td_go = 0;
	PTHREAD_REQUIRE(pthread_mutex_lock(&td_mtx));
	PTHREAD_REQUIRE(pthread_create(&t, NULL, take_and_exit, NULL));
	error = 0;
	while (!td_go && error == 0)
		error = pthread_cond_wait(&td_cv, &td_mtx);
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_EQ_MSG(error, EOWNERDEAD, "wait returned %d", error);
	ATF_CHECK(pthread_mutex_held_np(&td_mtx));
	PTHREAD_REQUIRE(pthread_mutex_consistent(&td_mtx));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&td_mtx));
}

/*
 * A thread cancelled while waiting on a process-shared condition runs
 * its cleanup handlers with the mutex held.
 */
static pthread_mutex_t cn_mtx;
static pthread_cond_t cn_cv;
static volatile int cn_waiting, cn_held_in_cleanup;

static void
cn_cleanup(void *arg)
{

	cn_held_in_cleanup = pthread_mutex_held_np(&cn_mtx);
	PTHREAD_REQUIRE(pthread_mutex_unlock(&cn_mtx));
}

static void *
cn_waiter(void *arg)
{

	PTHREAD_REQUIRE(pthread_mutex_lock(&cn_mtx));
	pthread_cleanup_push(cn_cleanup, NULL);
	cn_waiting = 1;
	for (;;)
		(void)pthread_cond_wait(&cn_cv, &cn_mtx);
	pthread_cleanup_pop(0);
	return NULL;
}

ATF_TC(pshared_cancel);
ATF_TC_HEAD(pshared_cancel, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "cancelling a wait on a process-shared condition relocks the "
	    "mutex first");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(pshared_cancel, tc)
{
	pthread_t t;
	void *ret;

	mutex_init(&cn_mtx, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	cond_init(&cn_cv, PTHREAD_PROCESS_SHARED, CLOCK_REALTIME);
	cn_waiting = 0;
	cn_held_in_cleanup = 0;
	PTHREAD_REQUIRE(pthread_create(&t, NULL, cn_waiter, NULL));
	while (!cn_waiting)
		usleep(1000);
	usleep(100000);		/* let it go to sleep */
	PTHREAD_REQUIRE(pthread_cancel(t));
	PTHREAD_REQUIRE(pthread_join(t, &ret));
	ATF_CHECK_EQ(ret, PTHREAD_CANCELED);
	ATF_CHECK(cn_held_in_cleanup);
	PTHREAD_REQUIRE(pthread_cond_destroy(&cn_cv));
	PTHREAD_REQUIRE(pthread_mutex_destroy(&cn_mtx));
}

/*
 * The example of pthread_cond_destroy in POSIX: a broadcast to all who
 * wait, the mutex unlocked, and the condition variable destroyed and
 * its memory given back at once.
 */
enum { BD_THREADS = 4, BD_ROUNDS = 2000 };

static struct {
	pthread_mutex_t	mtx;
	pthread_cond_t	*cv;
	int		waiting;
	int		gone;
} bd;

static void *
bd_wait(void *arg)
{

	PTHREAD_REQUIRE(pthread_mutex_lock(&bd.mtx));
	bd.waiting++;
	while (!bd.gone)
		PTHREAD_REQUIRE(pthread_cond_wait(bd.cv, &bd.mtx));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&bd.mtx));
	return NULL;
}

ATF_TC(pshared_broadcast_destroy);
ATF_TC_HEAD(pshared_broadcast_destroy, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a shared condition variable is destroyed and unmapped right "
	    "after a broadcast");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(pshared_broadcast_destroy, tc)
{
	pthread_t t[BD_THREADS];
	int i, n, waiting;

	mutex_init(&bd.mtx, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	for (n = 0; n < BD_ROUNDS; n++) {
		bd.waiting = bd.gone = 0;
		bd.cv = mmap(NULL, sizeof(*bd.cv), PROT_READ | PROT_WRITE,
		    MAP_SHARED | MAP_ANON, -1, 0);
		ATF_REQUIRE(bd.cv != MAP_FAILED);
		cond_init(bd.cv, PTHREAD_PROCESS_SHARED, CLOCK_MONOTONIC);
		for (i = 0; i < BD_THREADS; i++)
			PTHREAD_REQUIRE(pthread_create(&t[i], NULL, bd_wait,
			    NULL));
		do {
			sched_yield();
			PTHREAD_REQUIRE(pthread_mutex_lock(&bd.mtx));
			if ((waiting = bd.waiting) == BD_THREADS) {
				bd.gone = 1;
				PTHREAD_REQUIRE(pthread_cond_broadcast(bd.cv));
			}
			PTHREAD_REQUIRE(pthread_mutex_unlock(&bd.mtx));
		} while (waiting != BD_THREADS);
		PTHREAD_REQUIRE(pthread_cond_destroy(bd.cv));
		ATF_REQUIRE(munmap(bd.cv, sizeof(*bd.cv)) == 0);
		for (i = 0; i < BD_THREADS; i++)
			PTHREAD_REQUIRE(pthread_join(t[i], NULL));
	}
	PTHREAD_REQUIRE(pthread_mutex_destroy(&bd.mtx));
}

/*
 * A process that dies while its thread waits can't count itself out.
 * Nobody is blocked then, but whether that is an error or not, destroy
 * has to return, and the condition variable to work until it succeeds.
 */
ATF_TC(pshared_dead_waiter);
ATF_TC_HEAD(pshared_dead_waiter, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "destroying a shared condition variable returns after a waiting "
	    "process was killed");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(pshared_dead_waiter, tc)
{
	struct shared *sh = shared_alloc();
	struct timespec ts;
	int error, status;
	pid_t pid;

	mutex_init(&sh->mtx, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	cond_init(&sh->cv, PTHREAD_PROCESS_SHARED, CLOCK_MONOTONIC);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		(void)pthread_mutex_lock(&sh->mtx);
		sh->waiting = 1;
		for (;;)
			(void)pthread_cond_wait(&sh->cv, &sh->mtx);
	}
	while (!sh->waiting)
		usleep(1000);
	/* The mutex is free once it waits. */
	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
	ATF_REQUIRE(kill(pid, SIGKILL) == 0);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);

	error = pthread_cond_destroy(&sh->cv);
	ATF_CHECK_MSG(error == 0 || error == EBUSY, "destroy: %d", error);
	if (error == EBUSY) {
		PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx));
		ts = deadline_in(CLOCK_MONOTONIC, 50);
		ATF_CHECK_EQ(pthread_cond_timedwait(&sh->cv, &sh->mtx, &ts),
		    ETIMEDOUT);
		PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx));
	}
}

ATF_TC(pshared_invalid_time);
ATF_TC_HEAD(pshared_invalid_time, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "waits with nanoseconds out of range fail with EINVAL");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(pshared_invalid_time, tc)
{
	static const long bad[] = { -1, 1000000000L };
	pthread_mutex_t m;
	pthread_cond_t cv;
	struct timespec ts;
	size_t i;

	mutex_init(&m, PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	cond_init(&cv, PTHREAD_PROCESS_SHARED, CLOCK_REALTIME);
	PTHREAD_REQUIRE(pthread_mutex_lock(&m));
	for (i = 0; i < __arraycount(bad); i++) {
		ts = deadline_in(CLOCK_REALTIME, 1000);
		ts.tv_nsec = bad[i];
		ATF_CHECK_EQ(pthread_cond_timedwait(&cv, &m, &ts), EINVAL);
		ATF_CHECK(pthread_mutex_held_np(&m));
	}
	PTHREAD_REQUIRE(pthread_mutex_unlock(&m));
	PTHREAD_REQUIRE(pthread_cond_destroy(&cv));
	PTHREAD_REQUIRE(pthread_mutex_destroy(&m));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, attributes);
	ATF_TP_ADD_TC(tp, pshared_pingpong);
	ATF_TP_ADD_TC(tp, pshared_broadcast);
	ATF_TP_ADD_TC(tp, clockwait_private);
	ATF_TP_ADD_TC(tp, clockwait_shared);
	ATF_TP_ADD_TC(tp, clockwait_signalled);
	ATF_TP_ADD_TC(tp, robust_owner_died_process);
	ATF_TP_ADD_TC(tp, robust_owner_died_thread);
	ATF_TP_ADD_TC(tp, pshared_cancel);
	ATF_TP_ADD_TC(tp, pshared_broadcast_destroy);
	ATF_TP_ADD_TC(tp, pshared_dead_waiter);
	ATF_TP_ADD_TC(tp, pshared_invalid_time);

	return atf_no_error();
}
