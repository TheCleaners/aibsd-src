/* $NetBSD: t_getitimer.c,v 1.6 2026/02/07 01:47:23 riastradh Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jukka Ruohonen.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include <sys/cdefs.h>
__RCSID("$NetBSD: t_getitimer.c,v 1.6 2026/02/07 01:47:23 riastradh Exp $");

#include <sys/sysctl.h>
#include <sys/time.h>

#include <atf-c.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define	TIME_MAX	__type_max(time_t)

static sig_atomic_t	fired;
static void		sighandler(int);

static void
sighandler(int signo)
{

	if (signo == SIGALRM || signo == SIGVTALRM)
		fired = 1;
}

ATF_TC(getitimer_empty);
ATF_TC_HEAD(getitimer_empty, tc)
{
	atf_tc_set_md_var(tc, "descr", "getitimer(2) before setitimer(2)");
}

ATF_TC_BODY(getitimer_empty, tc)
{
	struct itimerval it;

	/*
	 * Verify that the passed structure remains
	 * empty after calling getitimer(2) but before
	 * actually arming the timer with setitimer(2).
	 */
	(void)memset(&it, 0, sizeof(struct itimerval));

	ATF_REQUIRE(getitimer(ITIMER_REAL, &it) == 0);

	if (it.it_value.tv_sec != 0 || it.it_value.tv_usec != 0)
		goto fail;

	ATF_REQUIRE(getitimer(ITIMER_VIRTUAL, &it) == 0);

	if (it.it_value.tv_sec != 0 || it.it_value.tv_usec != 0)
		goto fail;

	ATF_REQUIRE(getitimer(ITIMER_PROF, &it) == 0);

	if (it.it_value.tv_sec != 0 || it.it_value.tv_usec != 0)
		goto fail;

	return;

fail:
	atf_tc_fail("getitimer(2) modified the timer before it was armed");
}

ATF_TC(getitimer_err);
ATF_TC_HEAD(getitimer_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from getitimer(2)");
}

ATF_TC_BODY(getitimer_err, tc)
{
	struct itimerval it;

	errno = 0;
	ATF_REQUIRE_ERRNO(EINVAL, getitimer(-1, &it) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(EINVAL, getitimer(INT_MAX, &it) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(EFAULT, getitimer(ITIMER_REAL, (void *)-1) == -1);
}

ATF_TC(setitimer_basic);
ATF_TC_HEAD(setitimer_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "A basic test of setitimer(2)");
}

ATF_TC_BODY(setitimer_basic, tc)
{
	struct itimerval it;

	it.it_value.tv_sec = 0;
	it.it_value.tv_usec = 100;

	it.it_interval.tv_sec = 0;
	it.it_interval.tv_usec = 0;

	fired = 0;
	ATF_REQUIRE(signal(SIGALRM, sighandler) != SIG_ERR);
	ATF_REQUIRE(setitimer(ITIMER_REAL, &it, NULL) == 0);

	/*
	 * Although the interaction between
	 * setitimer(2) and sleep(3) can be
	 * unspecified, it is assumed that one
	 * second suspension will be enough for
	 * the timer to fire.
	 */
	(void)sleep(1);

	if (!fired)
		atf_tc_fail("timer did not fire");
}

ATF_TC(setitimer_err);
ATF_TC_HEAD(setitimer_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from setitimer(2)"
	    " (PR standards/44927)");
}

ATF_TC_BODY(setitimer_err, tc)
{
	struct itimerval it = { 0 }, ot;

	errno = 0;
	ATF_REQUIRE_ERRNO(EINVAL, setitimer(-1, &it, &ot) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(EINVAL, setitimer(INT_MAX, &it, &ot) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(EFAULT, setitimer(ITIMER_REAL,(void*)-1, &ot) == -1);
}

ATF_TC(setitimer_old);
ATF_TC_HEAD(setitimer_old, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test old values from setitimer(2)");
}

ATF_TC_BODY(setitimer_old, tc)
{
	struct itimerval it, ot;

	/*
	 * Make two calls; the second one should store the old
	 * timer value which should be the same as that set in
	 * the first call, or slightly less due to time passing
	 * between the two calls.
	 */
	it.it_value.tv_sec = 4;
	it.it_value.tv_usec = 999999;

	it.it_interval.tv_sec = 0;
	it.it_interval.tv_usec = 0;

	ATF_REQUIRE(setitimer(ITIMER_REAL, &it, &ot) == 0);

	it.it_value.tv_sec = 2;
	it.it_value.tv_usec = 1;

	it.it_interval.tv_sec = 0;
	it.it_interval.tv_usec = 0;

	ATF_REQUIRE(setitimer(ITIMER_REAL, &it, &ot) == 0);

	/* Check seconds only as microseconds may have decremented */
	if (ot.it_value.tv_sec != 4)
		atf_tc_fail("setitimer(2) did not store old values");
}

ATF_TC(setitimer_invalidtime);
ATF_TC_HEAD(setitimer_invalidtime, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test invalid values in setitimer(2)");
}

ATF_TC_BODY(setitimer_invalidtime, tc)
{
	const struct itimerval it[] = {
		[0] = { .it_value = {-1, 0} },
		[1] = { .it_value = {0, -1} },
		[2] = { .it_value = {0, 1000001} },
		[3] = { .it_value = {1, 0}, .it_interval = {-1, 0} },
		[4] = { .it_value = {1, 0}, .it_interval = {0, -1} },
		[5] = { .it_value = {1, 0}, .it_interval = {0, 1000001} },
		[6] = { .it_value = {TIME_MAX - 1, 0}, .it_interval = {0, 0} },
		[7] = { .it_value = {TIME_MAX, 0}, .it_interval = {0, 0} },
	};
	sigset_t sigs, mask;
	unsigned i;

	RL(sigemptyset(&sigs));
	RL(sigaddset(&sigs, SIGALRM));
	RL(sigprocmask(SIG_BLOCK, &sigs, &mask));

	for (i = 0; i < __arraycount(it); i++) {
		fprintf(stderr, "case %u\n", i);
		ATF_CHECK_ERRNO(EINVAL,
		    setitimer(ITIMER_REAL, &it[i], NULL) == -1);
	}

	/* Wait up to 2sec to make sure no timer got set anyway. */
	ATF_CHECK_ERRNO(EAGAIN,
	    sigtimedwait(&sigs, NULL, &(const struct timespec){2, 0}) == -1);
	RL(sigprocmask(SIG_SETMASK, &mask, NULL));
}

/*
 * Run a relative timer many times with SIGALRM blocked and wait for it
 * with sigwait: it must never be due before its value after the call
 * that set it.  arm(ns) sets the timer; clk is the clock it runs on.
 */
static void
check_never_early(void (*arm)(long), clockid_t clk)
{
	struct timespec before, after, delta, want;
	sigset_t set;
	int i, sig;

	sigemptyset(&set);
	sigaddset(&set, SIGALRM);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);
	for (i = 0; i < 200; i++) {
		want.tv_sec = 0;
		want.tv_nsec = 1000000 + (i % 7) * 700000;
		ATF_REQUIRE(clock_gettime(clk, &before) == 0);
		(*arm)(want.tv_nsec);
		ATF_REQUIRE(sigwait(&set, &sig) == 0);
		ATF_REQUIRE(clock_gettime(clk, &after) == 0);
		timespecsub(&after, &before, &delta);
		ATF_REQUIRE_MSG(timespeccmp(&delta, &want, >=),
		    "iteration %d: %ld ns timer expired after %jd.%09ld s",
		    i, want.tv_nsec, (intmax_t)delta.tv_sec, delta.tv_nsec);
	}
}

static void
arm_itimer_real(long ns)
{
	struct itimerval itv;

	memset(&itv, 0, sizeof(itv));
	itv.it_value.tv_usec = ns / 1000;
	ATF_REQUIRE(setitimer(ITIMER_REAL, &itv, NULL) == 0);
}

ATF_TC(setitimer_never_early);
ATF_TC_HEAD(setitimer_never_early, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "ITIMER_REAL timers never expire before their value");
}
ATF_TC_BODY(setitimer_never_early, tc)
{
	check_never_early(arm_itimer_real, CLOCK_REALTIME);
}

/*
 * CPU-time timers are charged a tick at a time; an interval shorter
 * than a tick expires several times in one.  The timer keeps running
 * with a sane value, and timer_getoverrun counts the further
 * expirations.
 */
static volatile sig_atomic_t cpu_fired;

static void
cpu_handler(int sig)
{
	cpu_fired++;
}

static void
burn_cpu(double seconds)
{
	struct timespec t0, t;
	volatile unsigned long x __unused = 0;

	ATF_REQUIRE(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t0) == 0);
	do {
		for (int i = 0; i < 100000; i++)
			x += i;
		ATF_REQUIRE(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t) == 0);
	} while ((t.tv_sec - t0.tv_sec) + (t.tv_nsec - t0.tv_nsec) / 1e9 <
	    seconds);
}

static void
check_short_cpu_interval(int which, int sig)
{
	struct itimerval itv, cur;

	cpu_fired = 0;
	ATF_REQUIRE(signal(sig, cpu_handler) != SIG_ERR);
	memset(&itv, 0, sizeof(itv));
	itv.it_value.tv_usec = 1;
	itv.it_interval.tv_usec = 1;
	ATF_REQUIRE(setitimer(which, &itv, NULL) == 0);
	burn_cpu(0.3);
	ATF_REQUIRE(getitimer(which, &cur) == 0);
	memset(&itv, 0, sizeof(itv));
	ATF_REQUIRE(setitimer(which, &itv, NULL) == 0);

	ATF_CHECK_MSG(cpu_fired > 0, "no signal");
	ATF_CHECK_MSG(cur.it_value.tv_sec >= 0 &&
	    cur.it_value.tv_usec >= 0 && cur.it_value.tv_usec < 1000000,
	    "value %jd.%06ld", (intmax_t)cur.it_value.tv_sec,
	    (long)cur.it_value.tv_usec);
}

ATF_TC(setitimer_prof_short_interval);
ATF_TC_HEAD(setitimer_prof_short_interval, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "ITIMER_PROF with an interval shorter than a clock tick");
}
ATF_TC_BODY(setitimer_prof_short_interval, tc)
{
	check_short_cpu_interval(ITIMER_PROF, SIGPROF);
}

ATF_TC(setitimer_virtual_short_interval);
ATF_TC_HEAD(setitimer_virtual_short_interval, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "ITIMER_VIRTUAL with an interval shorter than a clock tick");
}
ATF_TC_BODY(setitimer_virtual_short_interval, tc)
{
	check_short_cpu_interval(ITIMER_VIRTUAL, SIGVTALRM);
}

ATF_TC(timer_virtual_short_interval_overruns);
ATF_TC_HEAD(timer_virtual_short_interval_overruns, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A CLOCK_VIRTUAL timer whose interval is shorter than a clock "
	    "tick counts the expirations within a tick as overruns");
}
ATF_TC_BODY(timer_virtual_short_interval_overruns, tc)
{
	struct sigevent ev;
	struct itimerspec its;
	struct clockinfo ci;
	size_t len = sizeof(ci);
	const int mib[] = { CTL_KERN, KERN_CLOCKRATE };
	sigset_t set;
	timer_t t;
	int sig, over;

	ATF_REQUIRE(sysctl(mib, __arraycount(mib), &ci, &len, NULL, 0) == 0);

	sigemptyset(&set);
	sigaddset(&set, SIGVTALRM);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);
	memset(&ev, 0, sizeof(ev));
	ev.sigev_notify = SIGEV_SIGNAL;
	ev.sigev_signo = SIGVTALRM;
	ATF_REQUIRE(timer_create(CLOCK_VIRTUAL, &ev, &t) == 0);
	memset(&its, 0, sizeof(its));
	its.it_value.tv_nsec = 1000;
	its.it_interval.tv_nsec = 1000;
	ATF_REQUIRE(timer_settime(t, 0, &its, NULL) == 0);
	burn_cpu(10.0 / ci.hz);
	ATF_REQUIRE(sigwait(&set, &sig) == 0);
	over = timer_getoverrun(t);
	ATF_REQUIRE(timer_delete(t) == 0);

	/*
	 * Ten ticks of CPU time at an interval of a few microseconds are
	 * thousands of expirations: timer_getoverrun reports its maximum,
	 * DELAYTIMER_MAX.  Counting one per tick would give about ten.
	 */
	ATF_CHECK_EQ_MSG(over, DELAYTIMER_MAX, "%d overruns", over);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, getitimer_empty);
	ATF_TP_ADD_TC(tp, getitimer_err);
	ATF_TP_ADD_TC(tp, setitimer_basic);
	ATF_TP_ADD_TC(tp, setitimer_err);
	ATF_TP_ADD_TC(tp, setitimer_old);
	ATF_TP_ADD_TC(tp, setitimer_invalidtime);
	ATF_TP_ADD_TC(tp, setitimer_never_early);
	ATF_TP_ADD_TC(tp, setitimer_prof_short_interval);
	ATF_TP_ADD_TC(tp, setitimer_virtual_short_interval);
	ATF_TP_ADD_TC(tp, timer_virtual_short_interval_overruns);

	return atf_no_error();
}
