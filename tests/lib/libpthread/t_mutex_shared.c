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
 * Process-shared and robust mutexes, and pthread_mutex_clocklock().
 */

#include <sys/cdefs.h>

#include <sys/mman.h>
#include <sys/sched.h>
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
	pthread_mutex_t	mtx[4];
	volatile long	counter;
	volatile int	ready;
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
mutex_init(pthread_mutex_t *m, int pshared, int robust, int type)
{
	pthread_mutexattr_t ma;

	PTHREAD_REQUIRE(pthread_mutexattr_init(&ma));
	PTHREAD_REQUIRE(pthread_mutexattr_setpshared(&ma, pshared));
	PTHREAD_REQUIRE(pthread_mutexattr_setrobust(&ma, robust));
	PTHREAD_REQUIRE(pthread_mutexattr_settype(&ma, type));
	PTHREAD_REQUIRE(pthread_mutex_init(m, &ma));
	PTHREAD_REQUIRE(pthread_mutexattr_destroy(&ma));
}

static void
wait_child(pid_t pid, int expect_status)
{
	int status;

	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	if (expect_status < 0) {
		ATF_REQUIRE(WIFSIGNALED(status));
		ATF_REQUIRE_EQ(WTERMSIG(status), -expect_status);
	} else {
		ATF_REQUIRE(WIFEXITED(status));
		ATF_REQUIRE_EQ(WEXITSTATUS(status), expect_status);
	}
}

static void
wait_ready(struct shared *sh, int value)
{

	while (sh->ready != value)
		usleep(1000);
}

ATF_TC(attributes);
ATF_TC_HEAD(attributes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pshared and robust mutex attributes are kept and checked");
}
ATF_TC_BODY(attributes, tc)
{
	pthread_mutexattr_t ma;
	int v;

	PTHREAD_REQUIRE(pthread_mutexattr_init(&ma));
	PTHREAD_REQUIRE(pthread_mutexattr_getpshared(&ma, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_PRIVATE);
	PTHREAD_REQUIRE(pthread_mutexattr_getrobust(&ma, &v));
	ATF_CHECK_EQ(v, PTHREAD_MUTEX_STALLED);

	PTHREAD_REQUIRE(pthread_mutexattr_setpshared(&ma,
	    PTHREAD_PROCESS_SHARED));
	PTHREAD_REQUIRE(pthread_mutexattr_setrobust(&ma,
	    PTHREAD_MUTEX_ROBUST));
	PTHREAD_REQUIRE(pthread_mutexattr_getpshared(&ma, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_SHARED);
	PTHREAD_REQUIRE(pthread_mutexattr_getrobust(&ma, &v));
	ATF_CHECK_EQ(v, PTHREAD_MUTEX_ROBUST);
	/* The other attributes are untouched. */
	PTHREAD_REQUIRE(pthread_mutexattr_gettype(&ma, &v));
	ATF_CHECK_EQ(v, PTHREAD_MUTEX_DEFAULT);

	ATF_CHECK_EQ(pthread_mutexattr_setpshared(&ma, 2), EINVAL);
	ATF_CHECK_EQ(pthread_mutexattr_setrobust(&ma, 2), EINVAL);
	PTHREAD_REQUIRE(pthread_mutexattr_destroy(&ma));
}

ATF_TC(pshared_exclusion);
ATF_TC_HEAD(pshared_exclusion, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A process-shared mutex excludes threads of several processes");
}
ATF_TC_BODY(pshared_exclusion, tc)
{
	enum { NPROC = 8, NITER = 50000 };
	struct shared *sh = shared_alloc();
	pid_t pid[NPROC];
	int i;

	mutex_init(&sh->mtx[0], PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED,
	    PTHREAD_MUTEX_NORMAL);
	for (i = 0; i < NPROC; i++) {
		pid[i] = fork();
		ATF_REQUIRE(pid[i] != -1);
		if (pid[i] == 0) {
			int j;

			for (j = 0; j < NITER; j++) {
				if (pthread_mutex_lock(&sh->mtx[0]) != 0)
					_exit(1);
				sh->counter++;
				if (pthread_mutex_unlock(&sh->mtx[0]) != 0)
					_exit(2);
			}
			_exit(0);
		}
	}
	for (i = 0; i < NPROC; i++)
		wait_child(pid[i], 0);
	ATF_CHECK_EQ(sh->counter, (long)NPROC * NITER);
	PTHREAD_REQUIRE(pthread_mutex_destroy(&sh->mtx[0]));
}

static struct shared *threads_sh;

static void *
increment(void *arg)
{
	int n = *(int *)arg, j;

	for (j = 0; j < n; j++) {
		PTHREAD_REQUIRE(pthread_mutex_lock(&threads_sh->mtx[0]));
		threads_sh->counter++;
		PTHREAD_REQUIRE(pthread_mutex_unlock(&threads_sh->mtx[0]));
	}
	return NULL;
}

ATF_TC(pshared_threads);
ATF_TC_HEAD(pshared_threads, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A process-shared mutex excludes threads of two processes, "
	    "with several threads in each");
}
ATF_TC_BODY(pshared_threads, tc)
{
	enum { NTHREAD = 4 };
	int n = 20000;
	pthread_t t[NTHREAD];
	pid_t pid;
	int i;

	threads_sh = shared_alloc();
	mutex_init(&threads_sh->mtx[0], PTHREAD_PROCESS_SHARED,
	    PTHREAD_MUTEX_STALLED, PTHREAD_MUTEX_NORMAL);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	for (i = 0; i < NTHREAD; i++)
		PTHREAD_REQUIRE(pthread_create(&t[i], NULL, increment, &n));
	for (i = 0; i < NTHREAD; i++)
		PTHREAD_REQUIRE(pthread_join(t[i], NULL));
	if (pid == 0)
		_exit(0);
	wait_child(pid, 0);
	ATF_CHECK_EQ(threads_sh->counter, 2L * NTHREAD * n);
}

ATF_TC(pshared_types);
ATF_TC_HEAD(pshared_types, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Error-checking and recursive process-shared mutexes, "
	    "and unlocking by another process");
}
ATF_TC_BODY(pshared_types, tc)
{
	struct shared *sh = shared_alloc();
	pid_t pid;

	mutex_init(&sh->mtx[0], PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED,
	    PTHREAD_MUTEX_ERRORCHECK);
	mutex_init(&sh->mtx[1], PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED,
	    PTHREAD_MUTEX_RECURSIVE);

	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx[0]));
	ATF_CHECK_EQ(pthread_mutex_lock(&sh->mtx[0]), EDEADLK);
	ATF_CHECK_EQ(pthread_mutex_trylock(&sh->mtx[0]), EBUSY);

	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx[1]));
	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx[1]));
	PTHREAD_REQUIRE(pthread_mutex_trylock(&sh->mtx[1]));

	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		/* Held by the parent: busy, and not ours to unlock. */
		if (pthread_mutex_trylock(&sh->mtx[0]) != EBUSY)
			_exit(1);
		if (pthread_mutex_unlock(&sh->mtx[0]) != EPERM)
			_exit(2);
		if (pthread_mutex_trylock(&sh->mtx[1]) != EBUSY)
			_exit(3);
		if (pthread_mutex_unlock(&sh->mtx[1]) != EPERM)
			_exit(4);
		_exit(0);
	}
	wait_child(pid, 0);

	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[0]));
	ATF_CHECK_EQ(pthread_mutex_unlock(&sh->mtx[0]), EPERM);
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[1]));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[1]));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[1]));
	ATF_CHECK_EQ(pthread_mutex_unlock(&sh->mtx[1]), EPERM);

	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		/* Released: the child can now take both. */
		if (pthread_mutex_trylock(&sh->mtx[0]) != 0)
			_exit(1);
		if (pthread_mutex_trylock(&sh->mtx[1]) != 0)
			_exit(2);
		_exit(0);
	}
	wait_child(pid, 0);
}

ATF_TC(pshared_wakeup);
ATF_TC_HEAD(pshared_wakeup, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A process sleeping on a shared mutex is woken by the unlock "
	    "in another process");
}
ATF_TC_BODY(pshared_wakeup, tc)
{
	struct shared *sh = shared_alloc();
	pid_t pid;

	mutex_init(&sh->mtx[0], PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED,
	    PTHREAD_MUTEX_NORMAL);
	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx[0]));
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		sh->ready = 1;
		if (pthread_mutex_lock(&sh->mtx[0]) != 0)
			_exit(1);
		sh->counter = 1;
		(void)pthread_mutex_unlock(&sh->mtx[0]);
		_exit(0);
	}
	wait_ready(sh, 1);
	usleep(100000);		/* let the child go to sleep */
	ATF_CHECK_EQ(sh->counter, 0);
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[0]));
	wait_child(pid, 0);
	ATF_CHECK_EQ(sh->counter, 1);
}

/*
 * Robust mutexes: the owner goes away in various ways while holding
 * them.
 */
enum death { DIE_EXIT, DIE_KILL, DIE_EXEC, DIE_THREAD_EXIT };

static void
robust_owner(struct shared *sh, int n, enum death how)
{
	int i;

	for (i = 0; i < n; i++)
		if (pthread_mutex_lock(&sh->mtx[i]) != 0)
			_exit(10 + i);
	switch (how) {
	case DIE_EXIT:
		_exit(0);
	case DIE_KILL:
		sh->ready = 1;
		for (;;)
			pause();
	case DIE_EXEC:
		execl("/bin/sh", "sh", "-c", "exit 0", (char *)NULL);
		_exit(20);
	default:
		_exit(21);
	}
}

static void
robust_recover(struct shared *sh, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		ATF_CHECK_EQ_MSG(pthread_mutex_lock(&sh->mtx[i]), EOWNERDEAD,
		    "mutex %d", i);
		PTHREAD_REQUIRE(pthread_mutex_consistent(&sh->mtx[i]));
		PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[i]));
		/* Consistent again: an ordinary lock. */
		PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx[i]));
		PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[i]));
	}
}

static void
robust_death(enum death how)
{
	struct shared *sh = shared_alloc();
	pid_t pid;
	int i;

	for (i = 0; i < 4; i++)
		mutex_init(&sh->mtx[i], PTHREAD_PROCESS_SHARED,
		    PTHREAD_MUTEX_ROBUST, PTHREAD_MUTEX_NORMAL);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		robust_owner(sh, 4, how);
	if (how == DIE_KILL) {
		wait_ready(sh, 1);
		ATF_REQUIRE(kill(pid, SIGKILL) == 0);
		wait_child(pid, -SIGKILL);
	} else {
		wait_child(pid, 0);
	}
	robust_recover(sh, 4);
}

ATF_TC(robust_exit);
ATF_TC_HEAD(robust_exit, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Robust mutexes held by a process that exits");
}
ATF_TC_BODY(robust_exit, tc)
{

	robust_death(DIE_EXIT);
}

ATF_TC(robust_kill);
ATF_TC_HEAD(robust_kill, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Robust mutexes held by a process that is killed");
}
ATF_TC_BODY(robust_kill, tc)
{

	robust_death(DIE_KILL);
}

ATF_TC(robust_exec);
ATF_TC_HEAD(robust_exec, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Robust mutexes held by a process that execs");
}
ATF_TC_BODY(robust_exec, tc)
{

	robust_death(DIE_EXEC);
}

ATF_TC(robust_waiter);
ATF_TC_HEAD(robust_waiter, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A process sleeping on a robust mutex is woken with EOWNERDEAD "
	    "when the owner dies");
}
ATF_TC_BODY(robust_waiter, tc)
{
	struct shared *sh = shared_alloc();
	pid_t owner, waiter;

	mutex_init(&sh->mtx[0], PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_ROBUST,
	    PTHREAD_MUTEX_NORMAL);
	owner = fork();
	ATF_REQUIRE(owner != -1);
	if (owner == 0)
		robust_owner(sh, 1, DIE_KILL);
	wait_ready(sh, 1);

	waiter = fork();
	ATF_REQUIRE(waiter != -1);
	if (waiter == 0) {
		sh->ready = 2;
		if (pthread_mutex_lock(&sh->mtx[0]) != EOWNERDEAD)
			_exit(1);
		if (pthread_mutex_consistent(&sh->mtx[0]) != 0)
			_exit(2);
		if (pthread_mutex_unlock(&sh->mtx[0]) != 0)
			_exit(3);
		_exit(0);
	}
	wait_ready(sh, 2);
	usleep(100000);		/* let the waiter go to sleep */
	ATF_REQUIRE(kill(owner, SIGKILL) == 0);
	wait_child(owner, -SIGKILL);
	wait_child(waiter, 0);
	PTHREAD_REQUIRE(pthread_mutex_lock(&sh->mtx[0]));
}

static void *
lock_and_exit(void *arg)
{

	PTHREAD_REQUIRE(pthread_mutex_lock(arg));
	return NULL;
}

ATF_TC(robust_thread_exit);
ATF_TC_HEAD(robust_thread_exit, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A process-private robust mutex held by a thread that exits");
}
ATF_TC_BODY(robust_thread_exit, tc)
{
	pthread_mutex_t m;
	pthread_t t;

	mutex_init(&m, PTHREAD_PROCESS_PRIVATE, PTHREAD_MUTEX_ROBUST,
	    PTHREAD_MUTEX_NORMAL);
	PTHREAD_REQUIRE(pthread_create(&t, NULL, lock_and_exit, &m));
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_CHECK_EQ(pthread_mutex_lock(&m), EOWNERDEAD);
	PTHREAD_REQUIRE(pthread_mutex_consistent(&m));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&m));
	PTHREAD_REQUIRE(pthread_mutex_destroy(&m));
}

ATF_TC(robust_notrecoverable);
ATF_TC_HEAD(robust_notrecoverable, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A robust mutex unlocked while inconsistent can no longer be "
	    "locked");
}
ATF_TC_BODY(robust_notrecoverable, tc)
{
	struct shared *sh = shared_alloc();
	pid_t pid;

	mutex_init(&sh->mtx[0], PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_ROBUST,
	    PTHREAD_MUTEX_NORMAL);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		robust_owner(sh, 1, DIE_EXIT);
	wait_child(pid, 0);

	ATF_REQUIRE_EQ(pthread_mutex_lock(&sh->mtx[0]), EOWNERDEAD);
	PTHREAD_REQUIRE(pthread_mutex_unlock(&sh->mtx[0]));
	ATF_CHECK_EQ(pthread_mutex_lock(&sh->mtx[0]), ENOTRECOVERABLE);
	ATF_CHECK_EQ(pthread_mutex_trylock(&sh->mtx[0]), ENOTRECOVERABLE);
	PTHREAD_REQUIRE(pthread_mutex_destroy(&sh->mtx[0]));
}

ATF_TC(robust_consistent_errors);
ATF_TC_HEAD(robust_consistent_errors, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_mutex_consistent() refuses mutexes that are not robust, "
	    "not held, or not inconsistent");
}
ATF_TC_BODY(robust_consistent_errors, tc)
{
	pthread_mutex_t plain, robust;

	PTHREAD_REQUIRE(pthread_mutex_init(&plain, NULL));
	mutex_init(&robust, PTHREAD_PROCESS_PRIVATE, PTHREAD_MUTEX_ROBUST,
	    PTHREAD_MUTEX_NORMAL);

	PTHREAD_REQUIRE(pthread_mutex_lock(&plain));
	ATF_CHECK_EQ(pthread_mutex_consistent(&plain), EINVAL);
	PTHREAD_REQUIRE(pthread_mutex_unlock(&plain));

	ATF_CHECK_EQ(pthread_mutex_consistent(&robust), EINVAL);
	PTHREAD_REQUIRE(pthread_mutex_lock(&robust));
	ATF_CHECK_EQ(pthread_mutex_consistent(&robust), EINVAL);
	ATF_CHECK_EQ(pthread_mutex_lock(&robust), EDEADLK);
	PTHREAD_REQUIRE(pthread_mutex_unlock(&robust));
}

/*
 * pthread_mutex_clocklock() on both clocks, on both representations.
 */
static void
clocklock_times_out(pthread_mutex_t *m, clockid_t clock)
{
	struct timespec start, deadline, end;

	ATF_REQUIRE(clock_gettime(clock, &start) == 0);
	deadline = start;
	deadline.tv_nsec += 200 * 1000 * 1000;
	if (deadline.tv_nsec >= 1000000000L) {
		deadline.tv_sec++;
		deadline.tv_nsec -= 1000000000L;
	}
	ATF_CHECK_EQ(pthread_mutex_clocklock(m, clock, &deadline), ETIMEDOUT);
	ATF_REQUIRE(clock_gettime(clock, &end) == 0);
	ATF_CHECK_MSG(timespeccmp(&end, &deadline, >=),
	    "woke before the deadline");
}

struct holder {
	pthread_mutex_t	*m;
	volatile int	held;
	volatile int	release;
};

static void *
hold(void *arg)
{
	struct holder *h = arg;

	PTHREAD_REQUIRE(pthread_mutex_lock(h->m));
	h->held = 1;
	while (!h->release)
		usleep(1000);
	PTHREAD_REQUIRE(pthread_mutex_unlock(h->m));
	return NULL;
}

static void
clocklock_case(int pshared, int robust)
{
	static const clockid_t clocks[] = { CLOCK_REALTIME, CLOCK_MONOTONIC };
	pthread_mutex_t m;
	struct holder h;
	struct timespec ts;
	pthread_t t;
	size_t i;

	mutex_init(&m, pshared, robust, PTHREAD_MUTEX_NORMAL);
	h.m = &m;
	h.held = 0;
	h.release = 0;
	PTHREAD_REQUIRE(pthread_create(&t, NULL, hold, &h));
	while (!h.held)
		usleep(1000);
	for (i = 0; i < __arraycount(clocks); i++)
		clocklock_times_out(&m, clocks[i]);
	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
	ATF_CHECK_EQ(pthread_mutex_clocklock(&m, CLOCK_PROCESS_CPUTIME_ID,
	    &ts), EINVAL);
	h.release = 1;
	PTHREAD_REQUIRE(pthread_join(t, NULL));

	/* Free: taken at once, whatever the deadline. */
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	PTHREAD_REQUIRE(pthread_mutex_clocklock(&m, CLOCK_MONOTONIC, &ts));
	PTHREAD_REQUIRE(pthread_mutex_unlock(&m));
	PTHREAD_REQUIRE(pthread_mutex_destroy(&m));
}

ATF_TC(clocklock_private);
ATF_TC_HEAD(clocklock_private, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_mutex_clocklock() on a process-private mutex");
}
ATF_TC_BODY(clocklock_private, tc)
{

	clocklock_case(PTHREAD_PROCESS_PRIVATE, PTHREAD_MUTEX_STALLED);
}

ATF_TC(clocklock_shared);
ATF_TC_HEAD(clocklock_shared, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_mutex_clocklock() on process-shared and robust mutexes");
}
ATF_TC_BODY(clocklock_shared, tc)
{

	clocklock_case(PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_STALLED);
	clocklock_case(PTHREAD_PROCESS_SHARED, PTHREAD_MUTEX_ROBUST);
	clocklock_case(PTHREAD_PROCESS_PRIVATE, PTHREAD_MUTEX_ROBUST);
}

/*
 * A robust mutex with the priority protect protocol
 * (_POSIX_THREAD_ROBUST_PRIO_PROTECT): the holder runs at the ceiling,
 * and the thread that inherits the lock from a dead owner with
 * EOWNERDEAD does too, until it unlocks.
 */
static int rpp_ceiling;

static void *
rpp_lock_and_exit(void *arg)
{
	int prio;

	errno = 0;
	ATF_CHECK_EQ(_sched_protect(-2), -1);
	ATF_CHECK_EQ(errno, ENOENT);
	PTHREAD_REQUIRE(pthread_mutex_lock(arg));
	prio = _sched_protect(-2);
	ATF_CHECK_EQ_MSG(prio, rpp_ceiling, "holder at %d, not %d", prio,
	    rpp_ceiling);
	return NULL;		/* exits holding the mutex */
}

static void
rpp_case(pthread_mutex_t *m, int pshared)
{
	pthread_mutexattr_t ma;
	pthread_t t;

	PTHREAD_REQUIRE(pthread_mutexattr_init(&ma));
	PTHREAD_REQUIRE(pthread_mutexattr_setpshared(&ma, pshared));
	PTHREAD_REQUIRE(pthread_mutexattr_setrobust(&ma,
	    PTHREAD_MUTEX_ROBUST));
	PTHREAD_REQUIRE(pthread_mutexattr_setprotocol(&ma,
	    PTHREAD_PRIO_PROTECT));
	PTHREAD_REQUIRE(pthread_mutexattr_setprioceiling(&ma, rpp_ceiling));
	PTHREAD_REQUIRE(pthread_mutex_init(m, &ma));
	PTHREAD_REQUIRE(pthread_mutexattr_destroy(&ma));

	PTHREAD_REQUIRE(pthread_create(&t, NULL, rpp_lock_and_exit, m));
	PTHREAD_REQUIRE(pthread_join(t, NULL));
	ATF_REQUIRE_EQ(pthread_mutex_lock(m), EOWNERDEAD);
	ATF_CHECK_EQ(_sched_protect(-2), rpp_ceiling);
	PTHREAD_REQUIRE(pthread_mutex_consistent(m));
	PTHREAD_REQUIRE(pthread_mutex_unlock(m));
	errno = 0;
	ATF_CHECK_EQ(_sched_protect(-2), -1);
	ATF_CHECK_EQ(errno, ENOENT);
	PTHREAD_REQUIRE(pthread_mutex_destroy(m));
}

ATF_TC(robust_prio_protect);
ATF_TC_HEAD(robust_prio_protect, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "robust mutexes with the priority protect protocol");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(robust_prio_protect, tc)
{
	struct sched_param param;
	struct shared *sh = shared_alloc();
	pthread_mutex_t m;

	param.sched_priority = sched_get_priority_min(SCHED_FIFO);
	rpp_ceiling = sched_get_priority_max(SCHED_FIFO);
	ATF_REQUIRE(sched_setscheduler(getpid(), SCHED_FIFO, &param) != -1);

	rpp_case(&m, PTHREAD_PROCESS_PRIVATE);
	rpp_case(&sh->mtx[0], PTHREAD_PROCESS_SHARED);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, attributes);
	ATF_TP_ADD_TC(tp, pshared_exclusion);
	ATF_TP_ADD_TC(tp, pshared_threads);
	ATF_TP_ADD_TC(tp, pshared_types);
	ATF_TP_ADD_TC(tp, pshared_wakeup);
	ATF_TP_ADD_TC(tp, robust_exit);
	ATF_TP_ADD_TC(tp, robust_kill);
	ATF_TP_ADD_TC(tp, robust_exec);
	ATF_TP_ADD_TC(tp, robust_waiter);
	ATF_TP_ADD_TC(tp, robust_thread_exit);
	ATF_TP_ADD_TC(tp, robust_notrecoverable);
	ATF_TP_ADD_TC(tp, robust_consistent_errors);
	ATF_TP_ADD_TC(tp, clocklock_private);
	ATF_TP_ADD_TC(tp, clocklock_shared);
	ATF_TP_ADD_TC(tp, robust_prio_protect);

	return atf_no_error();
}
