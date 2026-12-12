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
 * Threads created with explicit scheduling attributes start.
 *
 * pthread_create() makes such a thread's LWP suspended, sets its
 * scheduling parameters, then continues it.  The new LWP runs at once
 * and suspends itself on its way to user space; the continue must
 * reach it whether it comes before or after that, or the thread never
 * runs and joining it waits forever.  Several creators at once make the
 * two meet often.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_common.h"

#define	CREATORS	8
#define	SECONDS		20

static volatile int stuck;
static struct timespec until;

static void *
child(void *arg)
{

	sem_post(arg);
	return arg;
}

static void *
creator(void *arg __unused)
{
	pthread_attr_t attr;
	struct sched_param sp;
	struct timespec now, limit;
	pthread_t t;
	sem_t started;
	void *ret;
	long n = 0;
	int error;

	ATF_REQUIRE(sem_init(&started, 0, 0) == 0);
	PTHREAD_REQUIRE(pthread_attr_init(&attr));
	PTHREAD_REQUIRE(pthread_attr_setinheritsched(&attr,
	    PTHREAD_EXPLICIT_SCHED));
	PTHREAD_REQUIRE(pthread_attr_setschedpolicy(&attr, SCHED_OTHER));
	memset(&sp, 0, sizeof(sp));
	PTHREAD_REQUIRE(pthread_attr_setschedparam(&attr, &sp));

	for (;;) {
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (timespeccmp(&now, &until, >) || stuck)
			break;
		PTHREAD_REQUIRE(pthread_create(&t, &attr, child, &started));
		clock_gettime(CLOCK_REALTIME, &limit);	/* sem_timedwait's */
		limit.tv_sec += 10;
		while ((error = sem_timedwait(&started, &limit)) == -1 &&
		    errno == EINTR)
			continue;
		if (error == -1) {
			ATF_REQUIRE_EQ(errno, ETIMEDOUT);
			stuck = 1;	/* it never ran: no join */
			break;
		}
		PTHREAD_REQUIRE(pthread_join(t, &ret));
		ATF_REQUIRE(ret == &started);
		n++;
	}
	PTHREAD_REQUIRE(pthread_attr_destroy(&attr));
	if (!stuck)
		ATF_REQUIRE(sem_destroy(&started) == 0);
	return (void *)n;
}

ATF_TC(explicit_sched_starts);
ATF_TC_HEAD(explicit_sched_starts, tc)
{
	atf_tc_set_md_var(tc, "descr", "Threads created with explicit "
	    "scheduling attributes start, also when created in quick "
	    "succession from several threads");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(explicit_sched_starts, tc)
{
	pthread_t c[CREATORS];
	long total = 0;
	void *n;
	int i;

	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += SECONDS;
	for (i = 0; i < CREATORS; i++)
		PTHREAD_REQUIRE(pthread_create(&c[i], NULL, creator, NULL));
	for (i = 0; i < CREATORS; i++) {
		PTHREAD_REQUIRE(pthread_join(c[i], &n));
		total += (long)n;
	}
	printf("%ld threads created and joined\n", total);
	if (stuck)
		atf_tc_fail("a thread created with explicit scheduling "
		    "never started (after %ld)", total);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, explicit_sched_starts);
	return atf_no_error();
}
