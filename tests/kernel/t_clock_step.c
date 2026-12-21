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
 * Steps of CLOCK_REALTIME against the time services that use it.
 * POSIX clock_settime(): "the new value of the clock shall be used to
 * determine the time of expiration for absolute time services based
 * upon the CLOCK_REALTIME clock", which "shall expire immediately" if
 * the new value is past them, and setting the clock "shall have no
 * effect on threads that are blocked waiting for a relative time
 * service" nor on relative timers.
 *
 * Each test steps the clock and puts it back from CLOCK_MONOTONIC and
 * the offset it read first; the cleanup does the same should the body
 * die between.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	OFFSET_FILE	"realtime-offset"
#define	FAR		3600		/* a deadline this far away */
#define	STEP		7200		/* a step past it */

static struct timespec rt_offset;	/* CLOCK_REALTIME - CLOCK_MONOTONIC */

static void
clock_save(void)
{
	struct timespec rt, mono;
	FILE *f;

	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &mono) == 0);
	ATF_REQUIRE(clock_gettime(CLOCK_REALTIME, &rt) == 0);
	timespecsub(&rt, &mono, &rt_offset);
	ATF_REQUIRE((f = fopen(OFFSET_FILE, "w")) != NULL);
	fprintf(f, "%lld %ld\n", (long long)rt_offset.tv_sec,
	    rt_offset.tv_nsec);
	ATF_REQUIRE(fclose(f) == 0);
}

static int
clock_restore_from(const struct timespec *off)
{
	struct timespec mono, rt;

	if (clock_gettime(CLOCK_MONOTONIC, &mono) != 0)
		return -1;
	timespecadd(&mono, off, &rt);
	return clock_settime(CLOCK_REALTIME, &rt);
}

static void
clock_restore(void)
{

	ATF_REQUIRE_MSG(clock_restore_from(&rt_offset) == 0,
	    "clock_settime: %s", strerror(errno));
}

static void
clock_cleanup(void)
{
	struct timespec off;
	long long sec;
	long nsec;
	FILE *f;

	if ((f = fopen(OFFSET_FILE, "r")) == NULL)
		return;
	if (fscanf(f, "%lld %ld", &sec, &nsec) == 2) {
		off.tv_sec = (time_t)sec;
		off.tv_nsec = nsec;
		(void)clock_restore_from(&off);
	}
	(void)fclose(f);
}

static void
clock_step(time_t sec)
{
	struct timespec ts;

	ATF_REQUIRE(clock_gettime(CLOCK_REALTIME, &ts) == 0);
	ts.tv_sec += sec;
	ATF_REQUIRE_MSG(clock_settime(CLOCK_REALTIME, &ts) == 0,
	    "clock_settime: %s", strerror(errno));
}

static struct timespec
realtime_in(time_t sec)
{
	struct timespec ts;

	ATF_REQUIRE(clock_gettime(CLOCK_REALTIME, &ts) == 0);
	ts.tv_sec += sec;
	return ts;
}

/* Wait up to sec seconds for signo; true if it came. */
static bool
wait_signal(int signo, time_t sec)
{
	struct timespec to = { .tv_sec = sec, .tv_nsec = 0 };
	sigset_t set;
	int rv;

	sigemptyset(&set);
	sigaddset(&set, signo);
	rv = sigtimedwait(&set, NULL, &to);
	if (rv == -1) {
		ATF_REQUIRE_EQ_MSG(errno, EAGAIN, "sigtimedwait: %s",
		    strerror(errno));
		return false;
	}
	ATF_REQUIRE_EQ(rv, signo);
	return true;
}

static void
block_signal(int signo)
{
	sigset_t set;

	sigemptyset(&set);
	sigaddset(&set, signo);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);
}

static timer_t
timer_signal(clockid_t clock, int signo)
{
	struct sigevent ev;
	timer_t t;

	memset(&ev, 0, sizeof(ev));
	ev.sigev_notify = SIGEV_SIGNAL;
	ev.sigev_signo = signo;
	ATF_REQUIRE(timer_create(clock, &ev, &t) == 0);
	return t;
}

/*
 * A child waits for a realtime deadline FAR away, computed before the
 * fork so that a step before the child waits leaves it past.  The
 * clock is stepped past the deadline: the child must be done at once.
 */
static void
step_ends_wait(void (*waiter)(const struct timespec *))
{
	struct timespec deadline;
	int status, i;
	pid_t pid, rv;

	clock_save();
	deadline = realtime_in(FAR);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		alarm(STEP / 2);
		(*waiter)(&deadline);
		_exit(0);
	}
	sleep(1);
	clock_step(STEP);
	for (i = 0, rv = 0; i < 50 && rv == 0; i++) {
		usleep(100000);
		rv = waitpid(pid, &status, WNOHANG);
	}
	clock_restore();
	if (rv == 0) {
		(void)kill(pid, SIGKILL);
		(void)waitpid(pid, &status, 0);
		atf_tc_fail("the wait did not end when the clock passed "
		    "its deadline");
	}
	ATF_REQUIRE_EQ(rv, pid);
	ATF_REQUIRE_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "waiter status %#x", status);
}

#define	CLOCK_TC(name, descr)						\
ATF_TC_WITH_CLEANUP(name);						\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
	atf_tc_set_md_var(tc, "require.user", "root");			\
	atf_tc_set_md_var(tc, "is.exclusive", "true");			\
	atf_tc_set_md_var(tc, "timeout", "60");				\
}									\
ATF_TC_CLEANUP(name, tc)						\
{									\
	clock_cleanup();						\
}

CLOCK_TC(timer_abs_forward,
    "An absolute CLOCK_REALTIME timer expires at once when the clock "
    "is stepped past it")
ATF_TC_BODY(timer_abs_forward, tc)
{
	struct itimerspec its = { .it_interval = { 0, 0 } };
	bool fired;
	timer_t t;

	block_signal(SIGUSR1);
	t = timer_signal(CLOCK_REALTIME, SIGUSR1);
	clock_save();
	its.it_value = realtime_in(FAR);
	ATF_REQUIRE(timer_settime(t, TIMER_ABSTIME, &its, NULL) == 0);
	clock_step(STEP);
	fired = wait_signal(SIGUSR1, 5);
	clock_restore();
	ATF_CHECK_MSG(fired, "the timer did not expire when the clock "
	    "passed its time");
	ATF_REQUIRE(timer_delete(t) == 0);
}

CLOCK_TC(timer_abs_backward,
    "An absolute CLOCK_REALTIME timer does not expire before the clock "
    "reads its time when the clock is stepped back")
ATF_TC_BODY(timer_abs_backward, tc)
{
	struct itimerspec its = { .it_interval = { 0, 0 } }, left;
	bool fired;
	timer_t t;

	block_signal(SIGUSR1);
	t = timer_signal(CLOCK_REALTIME, SIGUSR1);
	clock_save();
	its.it_value = realtime_in(2);
	ATF_REQUIRE(timer_settime(t, TIMER_ABSTIME, &its, NULL) == 0);
	clock_step(-FAR);
	fired = wait_signal(SIGUSR1, 4);
	ATF_REQUIRE(timer_gettime(t, &left) == 0);
	clock_restore();
	ATF_CHECK_MSG(!fired, "the timer expired before the clock read "
	    "its time");
	ATF_CHECK_MSG(left.it_value.tv_sec > FAR - 60,
	    "%lld s left", (long long)left.it_value.tv_sec);
	ATF_REQUIRE(timer_delete(t) == 0);
}

CLOCK_TC(timer_rel_backward,
    "A relative periodic CLOCK_REALTIME timer keeps its period when "
    "the clock is stepped back")
ATF_TC_BODY(timer_rel_backward, tc)
{
	struct itimerspec its = {
		.it_value = { 1, 0 },
		.it_interval = { 1, 0 },
	};
	bool fired;
	timer_t t;

	block_signal(SIGUSR1);
	t = timer_signal(CLOCK_REALTIME, SIGUSR1);
	clock_save();
	ATF_REQUIRE(timer_settime(t, 0, &its, NULL) == 0);
	ATF_REQUIRE(wait_signal(SIGUSR1, 3));
	clock_step(-FAR);
	/* The expiry armed before the step, then the first reload. */
	fired = wait_signal(SIGUSR1, 3) && wait_signal(SIGUSR1, 3);
	clock_restore();
	ATF_CHECK_MSG(fired, "the period was stretched by the step");
	ATF_REQUIRE(timer_delete(t) == 0);
}

CLOCK_TC(itimer_real_backward,
    "ITIMER_REAL keeps its period when the clock is stepped back")
ATF_TC_BODY(itimer_real_backward, tc)
{
	struct itimerval itv = {
		.it_value = { 1, 0 },
		.it_interval = { 1, 0 },
	}, off = { .it_value = { 0, 0 } };
	bool fired;

	block_signal(SIGALRM);
	clock_save();
	ATF_REQUIRE(setitimer(ITIMER_REAL, &itv, NULL) == 0);
	ATF_REQUIRE(wait_signal(SIGALRM, 3));
	clock_step(-FAR);
	/* The expiry armed before the step, then the first reload. */
	fired = wait_signal(SIGALRM, 3) && wait_signal(SIGALRM, 3);
	clock_restore();
	ATF_REQUIRE(setitimer(ITIMER_REAL, &off, NULL) == 0);
	ATF_CHECK_MSG(fired, "the period was stretched by the step");
}

static void
wait_nanosleep(const struct timespec *deadline)
{

	while (clock_nanosleep(CLOCK_REALTIME, TIMER_ABSTIME, deadline,
	    NULL) == EINTR)
		continue;
}

CLOCK_TC(nanosleep_abs_forward,
    "clock_nanosleep(TIMER_ABSTIME) on CLOCK_REALTIME returns when the "
    "clock is stepped past its time")
ATF_TC_BODY(nanosleep_abs_forward, tc)
{

	step_ends_wait(wait_nanosleep);
}

static void
wait_sem(const struct timespec *deadline)
{
	sem_t s;

	if (sem_init(&s, 0, 0) != 0)
		_exit(2);
	if (sem_timedwait(&s, deadline) != -1 || errno != ETIMEDOUT)
		_exit(3);
}

CLOCK_TC(sem_timedwait_forward,
    "sem_timedwait() times out when the clock is stepped past its time")
ATF_TC_BODY(sem_timedwait_forward, tc)
{

	step_ends_wait(wait_sem);
}

static void
wait_mq(const struct timespec *deadline)
{
	struct mq_attr attr = { .mq_maxmsg = 1, .mq_msgsize = 8 };
	char name[64], buf[8];
	mqd_t mq;

	snprintf(name, sizeof(name), "/t_clock_step.%d", (int)getpid());
	mq = mq_open(name, O_RDWR | O_CREAT | O_EXCL, 0600, &attr);
	if (mq == (mqd_t)-1)
		_exit(2);
	(void)mq_unlink(name);
	if (mq_timedreceive(mq, buf, sizeof(buf), NULL, deadline) != -1 ||
	    errno != ETIMEDOUT)
		_exit(3);
}

CLOCK_TC(mq_timedreceive_forward,
    "mq_timedreceive() times out when the clock is stepped past its time")
ATF_TC_BODY(mq_timedreceive_forward, tc)
{

	step_ends_wait(wait_mq);
}

static void
wait_cond(const struct timespec *deadline)
{
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	pthread_cond_t c = PTHREAD_COND_INITIALIZER;
	int error;

	pthread_mutex_lock(&m);
	do {
		error = pthread_cond_timedwait(&c, &m, deadline);
	} while (error == 0);
	if (error != ETIMEDOUT)
		_exit(3);
}

CLOCK_TC(cond_timedwait_forward,
    "pthread_cond_timedwait() on CLOCK_REALTIME times out when the clock "
    "is stepped past its time")
ATF_TC_BODY(cond_timedwait_forward, tc)
{

	step_ends_wait(wait_cond);
}

CLOCK_TC(kevent_abstime_forward,
    "An EVFILT_TIMER with NOTE_ABSTIME fires when the clock is stepped "
    "past its time")
ATF_TC_BODY(kevent_abstime_forward, tc)
{
	struct timespec to = { .tv_sec = 5, .tv_nsec = 0 };
	struct kevent kev;
	int kq, n;

	ATF_REQUIRE((kq = kqueue()) != -1);
	clock_save();
	EV_SET(&kev, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT,
	    NOTE_ABSTIME | NOTE_SECONDS, realtime_in(FAR).tv_sec, 0);
	ATF_REQUIRE(kevent(kq, &kev, 1, NULL, 0, NULL) == 0);
	clock_step(STEP);
	n = kevent(kq, NULL, 0, &kev, 1, &to);
	clock_restore();
	ATF_REQUIRE(n != -1);
	ATF_CHECK_MSG(n == 1, "the timer did not fire when the clock passed "
	    "its time");
	ATF_REQUIRE(close(kq) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, timer_abs_forward);
	ATF_TP_ADD_TC(tp, timer_abs_backward);
	ATF_TP_ADD_TC(tp, timer_rel_backward);
	ATF_TP_ADD_TC(tp, itimer_real_backward);
	ATF_TP_ADD_TC(tp, nanosleep_abs_forward);
	ATF_TP_ADD_TC(tp, sem_timedwait_forward);
	ATF_TP_ADD_TC(tp, mq_timedreceive_forward);
	ATF_TP_ADD_TC(tp, cond_timedwait_forward);
	ATF_TP_ADD_TC(tp, kevent_abstime_forward);

	return atf_no_error();
}
