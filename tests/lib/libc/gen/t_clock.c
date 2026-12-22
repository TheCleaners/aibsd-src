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
 * clock(): processor time in CLOCKS_PER_SEC units, and (clock_t)-1 with
 * EOVERFLOW once the value no longer fits in clock_t (POSIX.1-2024).
 * getrusage is interposed so the large values need no years of CPU.
 */

#include <sys/time.h>
#include <sys/resource.h>
#include <sys/syscall.h>

#include <atf-c.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fake;			/* use fake_ru */
static int fake_used;			/* clock() came through here */
static struct rusage fake_ru;

int __getrusage50(int, struct rusage *);

/* The kernel entry; libc's getrusage is __getrusage50. */
int
__getrusage50(int who, struct rusage *ru)
{
	if (!fake)
		return syscall(SYS___getrusage50, who, ru);
	fake_used = 1;
	*ru = fake_ru;
	return 0;
}

static clock_t
clock_at(time_t usec_s, suseconds_t usec, time_t sys_s, suseconds_t sys)
{
	memset(&fake_ru, 0, sizeof(fake_ru));
	fake_ru.ru_utime.tv_sec = usec_s;
	fake_ru.ru_utime.tv_usec = usec;
	fake_ru.ru_stime.tv_sec = sys_s;
	fake_ru.ru_stime.tv_usec = sys;
	fake = 1;
	fake_used = 0;
	errno = 0;
	return clock();
}

ATF_TC_WITHOUT_HEAD(units);
ATF_TC_BODY(units, tc)
{
	const uint64_t hz = CLOCKS_PER_SEC;

	ATF_CHECK_EQ(clock_at(0, 0, 0, 0), 0);
	ATF_REQUIRE_MSG(fake_used, "getrusage interposition did not work");
	ATF_CHECK_EQ(clock_at(1, 0, 0, 0), hz);
	ATF_CHECK_EQ(clock_at(1, 0, 2, 0), 3 * hz);
	ATF_CHECK_EQ(clock_at(0, 600000, 0, 600000), 12 * hz / 10);
	ATF_CHECK_EQ(clock_at(1000, 0, 0, 0), 1000 * hz);
}

ATF_TC_WITHOUT_HEAD(overflow);
ATF_TC_BODY(overflow, tc)
{
	const uint64_t hz = CLOCKS_PER_SEC;
	const uint64_t max = (uint64_t)(clock_t)-1 - 1;	/* largest result */
	clock_t c;
	time_t s;

	if ((clock_t)-1 < 0)
		atf_tc_skip("signed clock_t");

	/* the last whole second that fits */
	s = (time_t)(max / hz);
	c = clock_at(s, 0, 0, 0);
	ATF_REQUIRE(fake_used);
	ATF_CHECK_EQ(c, (clock_t)(s * hz));
	ATF_CHECK_EQ(errno, 0);

	/* one second more is too much, split over user and system time */
	c = clock_at(s / 2 + 1, 0, s - s / 2, 0);
	ATF_CHECK_EQ(c, (clock_t)-1);
	ATF_CHECK_EQ(errno, EOVERFLOW);

	/* far beyond: no wraparound to a small value */
	c = clock_at((time_t)1 << 40, 0, 0, 0);
	ATF_CHECK_EQ(c, (clock_t)-1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
}

ATF_TC_WITHOUT_HEAD(real);
ATF_TC_BODY(real, tc)
{
	volatile unsigned long n __unused = 0;
	clock_t a, b;

	fake = 0;
	a = clock();
	ATF_REQUIRE(a != (clock_t)-1);
	while ((b = clock()) - a < CLOCKS_PER_SEC / 10)
		n++;
	ATF_CHECK(b > a);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, units);
	ATF_TP_ADD_TC(tp, overflow);
	ATF_TP_ADD_TC(tp, real);
	return atf_no_error();
}
