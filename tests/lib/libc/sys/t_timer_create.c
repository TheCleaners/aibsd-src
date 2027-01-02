/*	$NetBSD: t_timer_create.c,v 1.11 2026/02/07 01:47:23 riastradh Exp $ */

/*-
 * Copyright (c) 2010 The NetBSD Foundation, Inc.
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

#include <sys/time.h>

#include <atf-c.h>
#include <errno.h>
#include <stdio.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define	TIME_MAX	__type_max(time_t)

static timer_t t;
static sig_atomic_t expired;

enum mode {
	PAST,
	EXPIRE,
	NOEXPIRE,
};

static void
timer_signal_handler(int signo, siginfo_t *si, void *osi __unused)
{
	const int errno_save = errno;
	timer_t *tp;

	tp = si->si_value.sival_ptr;

	if (*tp == t && signo == SIGALRM)
		expired = 1;

	(void)fprintf(stderr, "%s: %s\n", __func__, strsignal(signo));
	errno = errno_save;
}

static void
timer_signal_create(clockid_t cid, enum mode mode, int flags)
{
	struct itimerspec tim, rtim, otim;
	struct timespec t0, t1, dt;
	struct sigaction act;
	struct sigevent evt;
	sigset_t set;

	t = 0;
	expired = 0;

	(void)memset(&evt, 0, sizeof(struct sigevent));
	(void)memset(&act, 0, sizeof(struct sigaction));
	(void)memset(&tim, 0, sizeof(struct itimerspec));

	/*
	 * Set handler.
	 */
	act.sa_flags = SA_SIGINFO;
	act.sa_sigaction = timer_signal_handler;

	ATF_REQUIRE(sigemptyset(&set) == 0);
	ATF_REQUIRE(sigemptyset(&act.sa_mask) == 0);

	/*
	 * Block SIGALRM while configuring the timer.
	 */
	ATF_REQUIRE(sigaction(SIGALRM, &act, NULL) == 0);
	ATF_REQUIRE(sigaddset(&set, SIGALRM) == 0);
	ATF_REQUIRE(sigprocmask(SIG_SETMASK, &set, NULL) == 0);

	/*
	 * Create the timer (SIGEV_SIGNAL).
	 */
	evt.sigev_signo = SIGALRM;
	evt.sigev_value.sival_ptr = &t;
	evt.sigev_notify = SIGEV_SIGNAL;

	ATF_REQUIRE(timer_create(cid, &evt, &t) == 0);

	/*
	 * Configure the timer for -1, 1, or 5 sec from now, depending
	 * on whether we want it to have fired, to fire within 2sec, or
	 * to not fire within 2sec.
	 */
	switch (mode) {
	case PAST:
		ATF_REQUIRE(flags & TIMER_ABSTIME);
		tim.it_value.tv_sec = -1;
		break;
	case EXPIRE:
		tim.it_value.tv_sec = 1;
		break;
	case NOEXPIRE:
		tim.it_value.tv_sec = 5;
		break;
	}
	tim.it_value.tv_nsec = 0;

	/*
	 * Save the relative time and adjust for absolute time of
	 * requested.
	 */
	rtim = tim;
	RL(clock_gettime(cid, &t0));
	if (flags & TIMER_ABSTIME)
		timespecadd(&t0, &tim.it_value, &tim.it_value);

	fprintf(stderr, "now is %lld sec %d nsec\n",
	    (long long)t0.tv_sec, (int)t0.tv_nsec);
	fprintf(stderr, "expire at %lld sec %d nsec\n",
	    (long long)tim.it_value.tv_sec, (int)tim.it_value.tv_nsec);
	RL(timer_settime(t, flags, &tim, NULL));
	RL(timer_settime(t, flags, &tim, &otim));

	RL(clock_gettime(cid, &t1));
	timespecsub(&t1, &t0, &dt);
	fprintf(stderr, "%lld sec %d nsec elapsed\n",
	    (long long)dt.tv_sec, (int)dt.tv_nsec);

	/*
	 * Check to make sure the time remaining is at most the
	 * relative time we expected -- plus slop of up to 2sec,
	 * because timer_settime rounds the duration up to a multiple
	 * of a tick period, which is at most 1sec (usually more like
	 * 10ms or 1ms, and in the future with high-resolution timers
	 * it'll be more like clock_getres(cid), but we don't have a
	 * way to get this bound right now), and if we ask for a wakeup
	 * (say) 0.9tick at a time 0.8tick before the next tick, the
	 * next tick is too early so we have to wait two ticks.
	 *
	 * The main point of this is to make sure that we're not
	 * getting absolute time by mistake (PR 58917) so the slop of
	 * 2sec is fine.
	 *
	 * Parentheses are required around the argument
	 *
	 *	&(const struct timespec){2, 0}
	 *
	 * to timespecadd because it's a macro and the brilliant C
	 * preprocessor splits arguments at a comma if they're not
	 * parenthesized.
	 */
	if (flags & TIMER_ABSTIME) {
		timespecadd(&rtim.it_value, (&(const struct timespec){2, 0}),
		    &rtim.it_value);
	}
	ATF_CHECK_MSG(timespeccmp(&otim.it_value, &rtim.it_value, <=),
	    "time remaining %lld sec %d nsec,"
	    " expected at most %lld sec %d nsec",
	    (long long)otim.it_value.tv_sec, (int)otim.it_value.tv_nsec,
	    (long long)rtim.it_value.tv_sec, (int)rtim.it_value.tv_nsec);

#if 0
	/*
	 * Check to make sure that the amount the time remaining has
	 * gone down is at most the time elapsed.
	 *
	 * XXX Currently the time returned by timer_settime is only
	 * good to the nearest kernel tick (typically 10ms or 1ms), not
	 * to the resolution of the underlying clock -- unlike
	 * clock_gettime.  So we can't set this bound.  Not sure
	 * whether this is a bug or not, hence #if 0 instead of
	 * atf_tc_expect_fail.
	 */
	timespecsub(&t1, &t0, &dt);
	timespecsub(&rtim.it_value, &otim.it_value, &rtim.it_value);
	ATF_CHECK_MSG(timespeccmp(&rtim.it_value, &dt, <=),
	    "time remaining went down by %lld sec %d nsec,"
	    " expected at most %lld sec %d nsec",
	    (long long)rtim.it_value.tv_sec, (int)rtim.it_value.tv_nsec,
	    (long long)dt.tv_sec, (int)dt.tv_nsec);
#endif

	/*
	 * Check to make sure the reload interval is what we set.
	 */
	ATF_CHECK_MSG(timespeccmp(&otim.it_interval, &rtim.it_interval, ==),
	    "interval %lld sec %d nsec,"
	    " expected %lld sec %d nsec",
	    (long long)otim.it_interval.tv_sec, (int)otim.it_interval.tv_nsec,
	    (long long)rtim.it_interval.tv_sec, (int)rtim.it_interval.tv_nsec);

	(void)sigprocmask(SIG_UNBLOCK, &set, NULL);
	switch (mode) {
	case PAST:
		/*
		 * Wait for at least one tick to pass.
		 *
		 * XXX This does not really follow POSIX, which says
		 * `If the specified time has already passed, the
		 * function shall succeed and the expiration
		 * notification shall be made.'
		 * (https://pubs.opengroup.org/onlinepubs/9799919799.2024edition/functions/timer_settime.html),
		 * suggesting that it should be immediate without any
		 * further delay, but other operating systems also
		 * sometimes have a small delay.
		 */
		RL(clock_nanosleep(cid, 0, &(const struct timespec){0, 1},
			NULL));
		ATF_CHECK_MSG(expired, "timer failed to fire immediately");
		break;
	case EXPIRE:
	case NOEXPIRE:
		ATF_CHECK_MSG(!expired, "timer fired too soon");
		(void)sleep(2);
		switch (mode) {
		case PAST:
			__unreachable();
		case EXPIRE:
			ATF_CHECK_MSG(expired,
			    "timer failed to fire immediately");
			break;
		case NOEXPIRE:
			ATF_CHECK_MSG(!expired, "timer fired too soon");
			break;
		}
		break;
	}

	ATF_REQUIRE(timer_delete(t) == 0);
}

ATF_TC(timer_create_err);
ATF_TC_HEAD(timer_create_err, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Check errors from timer_create(2) (PR lib/42434)");
}

ATF_TC_BODY(timer_create_err, tc)
{
	struct sigevent ev;

	(void)memset(&ev, 0, sizeof(struct sigevent));

	errno = 0;
	ev.sigev_signo = -1;
	ev.sigev_notify = SIGEV_SIGNAL;

	ATF_REQUIRE_ERRNO(EINVAL, timer_create(CLOCK_REALTIME, &ev, &t) == -1);

	errno = 0;
	ev.sigev_signo = SIGUSR1;
	ev.sigev_notify = SIGEV_THREAD + 100;

	ATF_REQUIRE_ERRNO(EINVAL, timer_create(CLOCK_REALTIME, &ev, &t) == -1);
}

ATF_TC(timer_create_real);
ATF_TC_HEAD(timer_create_real, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_REALTIME and sigevent(3), "
	    "SIGEV_SIGNAL");
}

ATF_TC_BODY(timer_create_real, tc)
{
	timer_signal_create(CLOCK_REALTIME, NOEXPIRE, 0);
}

ATF_TC(timer_create_real_abs);
ATF_TC_HEAD(timer_create_real_abs, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_REALTIME and sigevent(3), "
	    "SIGEV_SIGNAL, using absolute time");
}

ATF_TC_BODY(timer_create_real_abs, tc)
{
	timer_signal_create(CLOCK_REALTIME, NOEXPIRE, TIMER_ABSTIME);
}

ATF_TC(timer_create_mono);
ATF_TC_HEAD(timer_create_mono, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_MONOTONIC and sigevent(3), "
	    "SIGEV_SIGNAL");
}

ATF_TC_BODY(timer_create_mono, tc)
{
	timer_signal_create(CLOCK_MONOTONIC, NOEXPIRE, 0);
}

ATF_TC(timer_create_mono_abs);
ATF_TC_HEAD(timer_create_mono_abs, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_MONOTONIC and sigevent(3), "
	    "SIGEV_SIGNAL, using absolute time");
}

ATF_TC_BODY(timer_create_mono_abs, tc)
{
	timer_signal_create(CLOCK_MONOTONIC, NOEXPIRE, TIMER_ABSTIME);
}

ATF_TC(timer_create_real_expire);
ATF_TC_HEAD(timer_create_real_expire, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_REALTIME and sigevent(3), "
	    "SIGEV_SIGNAL, with expiration");
}

ATF_TC_BODY(timer_create_real_expire, tc)
{
	timer_signal_create(CLOCK_REALTIME, EXPIRE, 0);
}

ATF_TC(timer_create_real_expire_abs);
ATF_TC_HEAD(timer_create_real_expire_abs, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_REALTIME and sigevent(3), "
	    "SIGEV_SIGNAL, with expiration, using absolute time");
}

ATF_TC_BODY(timer_create_real_expire_abs, tc)
{
	timer_signal_create(CLOCK_REALTIME, EXPIRE, TIMER_ABSTIME);
}

ATF_TC(timer_create_mono_expire);
ATF_TC_HEAD(timer_create_mono_expire, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_MONOTONIC and sigevent(3), "
	    "SIGEV_SIGNAL, with expiration");
}

ATF_TC_BODY(timer_create_mono_expire, tc)
{
	timer_signal_create(CLOCK_MONOTONIC, EXPIRE, 0);
}

ATF_TC(timer_create_mono_expire_abs);
ATF_TC_HEAD(timer_create_mono_expire_abs, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_MONOTONIC and sigevent(3), "
	    "SIGEV_SIGNAL, with expiration, using absolute time");
}

ATF_TC_BODY(timer_create_mono_expire_abs, tc)
{
	timer_signal_create(CLOCK_MONOTONIC, EXPIRE, TIMER_ABSTIME);
}

ATF_TC(timer_create_real_past_abs);
ATF_TC_HEAD(timer_create_real_past_abs, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_REALTIME and sigevent(3), "
	    "SIGEV_SIGNAL, with expiration passed before timer_settime(2),"
	    " using absolute time");
}

ATF_TC_BODY(timer_create_real_past_abs, tc)
{
	timer_signal_create(CLOCK_REALTIME, PAST, TIMER_ABSTIME);
}

ATF_TC(timer_create_mono_past_abs);
ATF_TC_HEAD(timer_create_mono_past_abs, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks timer_create(2) with CLOCK_MONOTONIC and sigevent(3), "
	    "SIGEV_SIGNAL, with expiration passed before timer_settime(2),"
	    " using absolute time");
}

ATF_TC_BODY(timer_create_mono_past_abs, tc)
{
	timer_signal_create(CLOCK_MONOTONIC, PAST, TIMER_ABSTIME);
}

ATF_TC(timer_getoverrun_taken);
ATF_TC_HEAD(timer_getoverrun_taken, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "timer_getoverrun(2) counts for the signal that was accepted");
}

ATF_TC_BODY(timer_getoverrun_taken, tc)
{
	const struct timespec zero = { 0, 0 };
	struct itimerspec its = {
		.it_value = { 0, 10 * 1000 * 1000 },
		.it_interval = { 0, 10 * 1000 * 1000 },
	};
	struct sigevent evt;
	siginfo_t si;
	sigset_t set;
	timer_t tmr;

	ATF_REQUIRE(sigemptyset(&set) == 0);
	ATF_REQUIRE(sigaddset(&set, SIGRTMIN) == 0);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);

	(void)memset(&evt, 0, sizeof(evt));
	evt.sigev_notify = SIGEV_SIGNAL;
	evt.sigev_signo = SIGRTMIN;
	RL(timer_create(CLOCK_MONOTONIC, &evt, &tmr));
	RL(timer_settime(tmr, 0, &its, NULL));
	(void)sleep(1);

	/*
	 * A hundred expirations and one signal: the rest are overruns,
	 * more of them than the 32 that POSIX asks for at least.
	 */
	ATF_REQUIRE_EQ(sigtimedwait(&set, &si, &zero), SIGRTMIN);
	ATF_CHECK_EQ(si.si_code, SI_TIMER);
	ATF_CHECK_MSG(timer_getoverrun(tmr) >= 40, "%d overruns",
	    timer_getoverrun(tmr));
	ATF_CHECK_ERRNO(EAGAIN, sigtimedwait(&set, &si, &zero) == -1);
	RL(timer_delete(tmr));
}

ATF_TC(timer_same_signal);
ATF_TC_HEAD(timer_same_signal, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Timers sharing a realtime signal each have their own pending");
}

ATF_TC_BODY(timer_same_signal, tc)
{
	const struct itimerspec its = { .it_value = { 0, 10 * 1000 * 1000 } };
	const struct timespec zero = { 0, 0 };
	struct sigevent evt;
	siginfo_t si;
	sigset_t set;
	timer_t tmr[2];
	union sigval v;
	int i, seen = 0;

	ATF_REQUIRE(sigemptyset(&set) == 0);
	ATF_REQUIRE(sigaddset(&set, SIGRTMIN) == 0);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);

	/* Somebody else's signal of that number is already pending. */
	v.sival_int = 4;
	RL(sigqueue(getpid(), SIGRTMIN, v));

	(void)memset(&evt, 0, sizeof(evt));
	evt.sigev_notify = SIGEV_SIGNAL;
	evt.sigev_signo = SIGRTMIN;
	for (i = 0; i < 2; i++) {
		evt.sigev_value.sival_int = i + 1;
		RL(timer_create(CLOCK_MONOTONIC, &evt, &tmr[i]));
		RL(timer_settime(tmr[i], 0, &its, NULL));
	}
	(void)usleep(100 * 1000);

	while (sigtimedwait(&set, &si, &zero) == SIGRTMIN) {
		ATF_REQUIRE((seen & si.si_value.sival_int) == 0);
		seen |= si.si_value.sival_int;
	}
	ATF_CHECK_EQ_MSG(seen, 4 | 2 | 1, "seen %#x", seen);
	for (i = 0; i < 2; i++)
		RL(timer_delete(tmr[i]));
}

ATF_TC(timer_invalidtime);
ATF_TC_HEAD(timer_invalidtime, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Verify timer_settime(2) rejects invalid times");
}

ATF_TC_BODY(timer_invalidtime, tc)
{
	const struct itimerspec einval_its[] = {
		[0] = { .it_value = {0, -1} },
		[1] = { .it_value = {0, 1000000001} },
		[2] = { .it_value = {1, 0}, .it_interval = {-1, 0} },
		[3] = { .it_value = {1, 0}, .it_interval = {0, -1} },
		[4] = { .it_value = {1, 0}, .it_interval = {0, 1000000001} },
		[5] = { .it_value = {TIME_MAX - 1, 0}, .it_interval = {0, 0} },
		[6] = { .it_value = {TIME_MAX, 0}, .it_interval = {0, 0} },
	};
	struct timespec now;
	sigset_t sigs, mask;
	unsigned i;

	RL(sigemptyset(&sigs));
	RL(sigaddset(&sigs, SIGALRM));
	RL(sigprocmask(SIG_BLOCK, &sigs, &mask));

	RL(clock_gettime(CLOCK_MONOTONIC, &now));

	RL(timer_create(CLOCK_MONOTONIC, NULL, &t));

	for (i = 0; i < __arraycount(einval_its); i++) {
		struct itimerspec its;

		fprintf(stderr, "case %u\n", i);

		ATF_CHECK_ERRNO(EINVAL,
		    timer_settime(t, 0, &einval_its[i], NULL) == -1);

		/*
		 * The same with an absolute time near now.  Only the
		 * relative forms near TIME_MAX overflow; as absolute times
		 * they are merely far off, and valid.
		 */
		if (einval_its[i].it_value.tv_sec > TIME_MAX - now.tv_sec)
			continue;
		its.it_value = einval_its[i].it_value;
		its.it_value.tv_sec += now.tv_sec;
		its.it_interval = einval_its[i].it_interval;
		ATF_CHECK_ERRNO(EINVAL,
		    timer_settime(t, TIMER_ABSTIME, &its, NULL) == -1);
	}

	/* Wait up to 2sec to make sure no timer got set anyway. */
	ATF_CHECK_ERRNO(EAGAIN,
	    sigtimedwait(&sigs, NULL, &(const struct timespec){2, 0}) == -1);
	RL(sigprocmask(SIG_SETMASK, &mask, NULL));

	RL(timer_delete(t));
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

static timer_t early_timer;

static void
arm_posix_timer(long ns)
{
	struct itimerspec its;

	memset(&its, 0, sizeof(its));
	its.it_value.tv_nsec = ns;
	ATF_REQUIRE(timer_settime(early_timer, 0, &its, NULL) == 0);
}

static void
timer_never_early(clockid_t clk)
{
	struct sigevent ev;

	memset(&ev, 0, sizeof(ev));
	ev.sigev_notify = SIGEV_SIGNAL;
	ev.sigev_signo = SIGALRM;
	ATF_REQUIRE(timer_create(clk, &ev, &early_timer) == 0);
	check_never_early(arm_posix_timer, clk);
	ATF_REQUIRE(timer_delete(early_timer) == 0);
}

ATF_TC(timer_create_mono_never_early);
ATF_TC_HEAD(timer_create_mono_never_early, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "relative CLOCK_MONOTONIC timers never expire before their value");
}
ATF_TC_BODY(timer_create_mono_never_early, tc)
{
	timer_never_early(CLOCK_MONOTONIC);
}

ATF_TC(timer_create_real_never_early);
ATF_TC_HEAD(timer_create_real_never_early, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "relative CLOCK_REALTIME timers never expire before their value");
}
ATF_TC_BODY(timer_create_real_never_early, tc)
{
	timer_never_early(CLOCK_REALTIME);
}

ATF_TC(timer_disarm_past);
ATF_TC_HEAD(timer_disarm_past, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "POSIX timer_settime: a zero it_value disarms whatever the "
	    "interval holds; an it_value already past expires at once");
}
ATF_TC_BODY(timer_disarm_past, tc)
{
	const struct itimerspec disarm = {
		.it_value = {0, 0}, .it_interval = {0, -1},
	};
	const struct itimerspec past = { .it_value = {-1, 0} };
	struct timespec wait = { 5, 0 };
	struct itimerspec its;
	sigset_t sigs;
	timer_t tt;

	RL(sigemptyset(&sigs));
	RL(sigaddset(&sigs, SIGALRM));
	RL(sigprocmask(SIG_BLOCK, &sigs, NULL));
	RL(timer_create(CLOCK_MONOTONIC, NULL, &tt));

	/* EINVAL only "if it_value ... did not specify zero". */
	ATF_CHECK_MSG(timer_settime(tt, 0, &disarm, NULL) == 0,
	    "disarm with a bad interval: %s", strerror(errno));
	RL(timer_gettime(tt, &its));
	ATF_CHECK(its.it_value.tv_sec == 0 && its.it_value.tv_nsec == 0);

	ATF_CHECK_MSG(timer_settime(tt, 0, &past, NULL) == 0,
	    "relative it_value of -1 s: %s", strerror(errno));
	ATF_CHECK_EQ_MSG(sigtimedwait(&sigs, NULL, &wait), SIGALRM,
	    "a timer set in the past did not expire: %s", strerror(errno));
	RL(timer_delete(tt));
}

/*
 * An armed timer never reads as disarmed: timer_gettime() reports the
 * time to the next expiry, and a periodic timer stays armed between an
 * expiry and its handling.  getitimer() rounds the time left up for
 * the same reason.
 */
ATF_TC(timer_gettime_armed);
ATF_TC_HEAD(timer_gettime_armed, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An armed periodic timer never reads it_value {0, 0}");
	atf_tc_set_md_var(tc, "timeout", "30");
}

ATF_TC_BODY(timer_gettime_armed, tc)
{
	struct itimerspec its, cur;
	struct itimerval itv, icur;
	struct sigevent ev;
	struct timespec t0, now;
	timer_t tm;
	long reads = 0, zeros = 0, izeros = 0;

	memset(&ev, 0, sizeof(ev));
	ev.sigev_notify = SIGEV_NONE;
	ATF_REQUIRE(timer_create(CLOCK_MONOTONIC, &ev, &tm) == 0);
	its.it_value.tv_sec = 0;
	its.it_value.tv_nsec = 1000000;
	its.it_interval = its.it_value;
	ATF_REQUIRE(timer_settime(tm, 0, &its, NULL) == 0);

	ATF_REQUIRE(signal(SIGALRM, SIG_IGN) != SIG_ERR);
	itv.it_value.tv_sec = 0;
	itv.it_value.tv_usec = 1000;
	itv.it_interval = itv.it_value;
	ATF_REQUIRE(setitimer(ITIMER_REAL, &itv, NULL) == 0);

	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &t0) == 0);
	do {
		ATF_REQUIRE(timer_gettime(tm, &cur) == 0);
		if (cur.it_value.tv_sec == 0 && cur.it_value.tv_nsec == 0)
			zeros++;
		ATF_REQUIRE(getitimer(ITIMER_REAL, &icur) == 0);
		if (icur.it_value.tv_sec == 0 && icur.it_value.tv_usec == 0)
			izeros++;
		reads++;
		ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
	} while (now.tv_sec - t0.tv_sec < 2);

	itv.it_value.tv_usec = 0;
	itv.it_interval.tv_usec = 0;
	(void)setitimer(ITIMER_REAL, &itv, NULL);
	(void)timer_delete(tm);
	ATF_CHECK_EQ_MSG(zeros, 0, "timer_gettime read {0, 0} %ld of %ld "
	    "times", zeros, reads);
	ATF_CHECK_EQ_MSG(izeros, 0, "getitimer read {0, 0} %ld of %ld "
	    "times", izeros, reads);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, timer_create_err);
	ATF_TP_ADD_TC(tp, timer_create_real);
	ATF_TP_ADD_TC(tp, timer_create_real_abs);
	ATF_TP_ADD_TC(tp, timer_create_mono);
	ATF_TP_ADD_TC(tp, timer_create_mono_abs);
	ATF_TP_ADD_TC(tp, timer_create_real_expire);
	ATF_TP_ADD_TC(tp, timer_create_real_expire_abs);
	ATF_TP_ADD_TC(tp, timer_create_mono_expire);
	ATF_TP_ADD_TC(tp, timer_create_mono_expire_abs);
	ATF_TP_ADD_TC(tp, timer_create_real_past_abs);
	ATF_TP_ADD_TC(tp, timer_create_mono_past_abs);
	ATF_TP_ADD_TC(tp, timer_getoverrun_taken);
	ATF_TP_ADD_TC(tp, timer_same_signal);
	ATF_TP_ADD_TC(tp, timer_invalidtime);
	ATF_TP_ADD_TC(tp, timer_create_mono_never_early);
	ATF_TP_ADD_TC(tp, timer_create_real_never_early);

	ATF_TP_ADD_TC(tp, timer_disarm_past);
	ATF_TP_ADD_TC(tp, timer_gettime_armed);
	return atf_no_error();
}
