/*-
 * Copyright (c) 2025 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Nia Alarie.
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

#include <atf-c.h>

#include <limits.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

ATF_TC(timespec_getres);
ATF_TC_HEAD(timespec_getres, tc)
{
	atf_tc_set_md_var(tc, "descr", "Resolution tests for timespec_getres");
}

ATF_TC_BODY(timespec_getres, tc)
{
	struct timespec ts, ts2;

	ATF_REQUIRE_EQ(timespec_getres(&ts, TIME_MONOTONIC), TIME_MONOTONIC);
	ATF_REQUIRE_EQ(clock_getres(CLOCK_MONOTONIC, &ts2), 0);

	ATF_REQUIRE_EQ(ts.tv_sec, ts2.tv_sec);
	ATF_REQUIRE_EQ(ts.tv_nsec, ts2.tv_nsec);

	ATF_REQUIRE_EQ(timespec_getres(&ts, TIME_UTC), TIME_UTC);
	ATF_REQUIRE_EQ(clock_getres(CLOCK_REALTIME, &ts2), 0);

	ATF_REQUIRE_EQ(ts.tv_sec, ts2.tv_sec);
	ATF_REQUIRE_EQ(ts.tv_nsec, ts2.tv_nsec);

	/* now an invalid value */
	ATF_REQUIRE_EQ(timespec_getres(&ts, INT_MAX), 0);
}

ATF_TC(timespec_get);
ATF_TC_HEAD(timespec_get, tc)
{
	atf_tc_set_md_var(tc, "descr", "Basic tests for timespec_get");
}

ATF_TC_BODY(timespec_get, tc)
{
	struct timespec ts, ts2;

	ATF_REQUIRE_EQ(timespec_get(&ts, TIME_UTC), TIME_UTC);
	ATF_REQUIRE_EQ(clock_gettime(CLOCK_REALTIME, &ts2), 0);

	/*
	 * basically test that these clocks (which should be the same source)
	 * aren't too wildly apart...
	 */

	if (ts2.tv_sec >= ts.tv_sec) {
		ATF_REQUIRE((ts2.tv_sec - ts.tv_sec) < 86400);
	} else {
		ATF_REQUIRE((ts.tv_sec - ts2.tv_sec) < 86400);
	}

	/* now an invalid value */
	ATF_REQUIRE_EQ(timespec_get(&ts, INT_MAX), 0);
}

ATF_TC(timespec_get_monotonic);
ATF_TC_HEAD(timespec_get_monotonic, tc)
{
	atf_tc_set_md_var(tc, "descr", "Monotonic tests for timespec_getres");
}

ATF_TC_BODY(timespec_get_monotonic, tc)
{
	struct timespec ts, ts2;

	ATF_REQUIRE_EQ(timespec_get(&ts, TIME_MONOTONIC), TIME_MONOTONIC);
	ATF_REQUIRE_EQ(clock_gettime(CLOCK_MONOTONIC, &ts2), 0);

	/*
	 * basically test that these clocks (which should be the same source)
	 * aren't too wildly apart...
	 */

	ATF_REQUIRE(ts2.tv_sec >= ts.tv_sec);
	ATF_REQUIRE((ts2.tv_sec - ts.tv_sec) < 86400);

	/* test that it's actually monotonic */
	ATF_REQUIRE_EQ(timespec_get(&ts2, TIME_MONOTONIC), TIME_MONOTONIC);
	ATF_REQUIRE(ts2.tv_sec >= ts.tv_sec);
}

static double
ts2d(const struct timespec *ts)
{
	return (double)ts->tv_sec + (double)ts->tv_nsec / 1e9;
}

/*
 * Keep the processor busy until the clock `base' has moved on by 0.15 s.
 * On a crowded machine that can take a while; 10 s is too long.  A clock
 * that counts one busy thread cannot be faster than real time.
 */
static void
check_busy(int base, const char *what)
{
	struct timespec a, b, ra, rb;
	double grown, real;

	ATF_REQUIRE_EQ(timespec_get(&ra, TIME_MONOTONIC), TIME_MONOTONIC);
	ATF_REQUIRE_EQ(timespec_get(&a, base), base);
	do {
		ATF_REQUIRE_EQ(timespec_get(&b, base), base);
		ATF_REQUIRE_EQ(timespec_get(&rb, TIME_MONOTONIC),
		    TIME_MONOTONIC);
		grown = ts2d(&b) - ts2d(&a);
		real = ts2d(&rb) - ts2d(&ra);
	} while (grown < 0.15 && real < 10);
	ATF_CHECK_MSG(grown >= 0.15 && grown < real + 0.05,
	    "%s: %.3f s in %.3f s", what, grown, real);
}

/* C23 7.29.2.6: TIME_ACTIVE counts the process's processor time. */
ATF_TC_WITHOUT_HEAD(timespec_get_active);
ATF_TC_BODY(timespec_get_active, tc)
{
	struct timespec a, b, r;

	ATF_CHECK(TIME_ACTIVE != TIME_UTC && TIME_ACTIVE != TIME_MONOTONIC);
	ATF_REQUIRE_EQ(timespec_getres(&r, TIME_ACTIVE), TIME_ACTIVE);
	ATF_CHECK(r.tv_sec > 0 || r.tv_nsec > 0);

	/* busy: grows */
	check_busy(TIME_ACTIVE, "busy process");

	/* asleep: barely grows */
	ATF_REQUIRE_EQ(timespec_get(&a, TIME_ACTIVE), TIME_ACTIVE);
	usleep(500000);
	ATF_REQUIRE_EQ(timespec_get(&b, TIME_ACTIVE), TIME_ACTIVE);
	ATF_CHECK_MSG(ts2d(&b) - ts2d(&a) < 0.1, "asleep 0.5 s: %.3f s",
	    ts2d(&b) - ts2d(&a));
}

static volatile int stop;

static void *
burner(void *arg __unused)
{
	while (!stop)
		continue;
	return NULL;
}

/*
 * TIME_THREAD_ACTIVE counts the calling thread only: another thread
 * burning processor time shows in TIME_ACTIVE, not here.
 */
ATF_TC_WITHOUT_HEAD(timespec_get_thread_active);
ATF_TC_BODY(timespec_get_thread_active, tc)
{
	struct timespec pa, pb, ta, tb, r;
	pthread_t t;
	int i;

	ATF_CHECK(TIME_THREAD_ACTIVE != TIME_UTC &&
	    TIME_THREAD_ACTIVE != TIME_MONOTONIC &&
	    TIME_THREAD_ACTIVE != TIME_ACTIVE);
	ATF_REQUIRE_EQ(timespec_getres(&r, TIME_THREAD_ACTIVE),
	    TIME_THREAD_ACTIVE);

	ATF_REQUIRE_EQ(timespec_get(&pa, TIME_ACTIVE), TIME_ACTIVE);
	ATF_REQUIRE_EQ(timespec_get(&ta, TIME_THREAD_ACTIVE),
	    TIME_THREAD_ACTIVE);
	ATF_REQUIRE(pthread_create(&t, NULL, burner, NULL) == 0);
	i = 0;
	do {
		usleep(100000);
		ATF_REQUIRE_EQ(timespec_get(&pb, TIME_ACTIVE), TIME_ACTIVE);
	} while (ts2d(&pb) - ts2d(&pa) <= 0.2 && ++i < 100);
	stop = 1;
	ATF_REQUIRE(pthread_join(t, NULL) == 0);
	ATF_REQUIRE_EQ(timespec_get(&tb, TIME_THREAD_ACTIVE),
	    TIME_THREAD_ACTIVE);
	ATF_REQUIRE_EQ(timespec_get(&pb, TIME_ACTIVE), TIME_ACTIVE);

	ATF_CHECK_MSG(ts2d(&pb) - ts2d(&pa) > 0.2, "process: %.3f s",
	    ts2d(&pb) - ts2d(&pa));
	ATF_CHECK_MSG(ts2d(&tb) - ts2d(&ta) < 0.1, "this thread: %.3f s",
	    ts2d(&tb) - ts2d(&ta));

	/* and it does count this thread's own work */
	check_busy(TIME_THREAD_ACTIVE, "busy thread");
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, timespec_getres);
	ATF_TP_ADD_TC(tp, timespec_get);
	ATF_TP_ADD_TC(tp, timespec_get_monotonic);

	ATF_TP_ADD_TC(tp, timespec_get_active);
	ATF_TP_ADD_TC(tp, timespec_get_thread_active);

	return atf_no_error();
}

