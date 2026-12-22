/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * _lwp_park(2) and _lwp_unpark(2) between LWPs that share memory but
 * not the process: a child made by vfork(2) and the threads of its
 * parent.  The dynamic linker depends on it, when the child calls a
 * function for the first time.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <lwp.h>
#include <pthread.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

static volatile lwpid_t sleeper;
static volatile int park_error = -1;
static volatile int unpark_error = -1;

/* Wait to be woken, for ten seconds at most. */
static void
park(void)
{
	struct timespec ts = { .tv_sec = 10 };

	park_error = _lwp_park(CLOCK_MONOTONIC, 0, &ts, 0, NULL, NULL) == 0 ?
	    0 : errno;
}

static void
unpark(void)
{
	const struct timespec ms = { .tv_nsec = 1000000 };

	while (sleeper == 0)
		nanosleep(&ms, NULL);
	/* Most likely asleep by then; a wakeup before it counts too. */
	for (int i = 0; i < 50; i++)
		nanosleep(&ms, NULL);
	unpark_error = _lwp_unpark(sleeper, NULL) == 0 ? 0 : errno;
}

static void *
park_thread(void *arg)
{

	sleeper = _lwp_self();
	park();
	return NULL;
}

static void *
unpark_thread(void *arg)
{

	unpark();
	return NULL;
}

static void
check(pid_t pid)
{
	int status;

	RL(waitpid(pid, &status, 0));
	ATF_CHECK_EQ_MSG(status, 0, "status 0x%x", status);
	ATF_CHECK_EQ_MSG(unpark_error, 0, "_lwp_unpark: %s",
	    strerror(unpark_error));
	ATF_CHECK_MSG(park_error != -1 && park_error != ETIMEDOUT,
	    "_lwp_park: %s", strerror(park_error));
}

ATF_TC(vfork_child_parks);
ATF_TC_HEAD(vfork_child_parks, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a thread wakes the vfork child of its process");
}
ATF_TC_BODY(vfork_child_parks, tc)
{
	pthread_t t;
	pid_t pid;

	RZ(pthread_create(&t, NULL, unpark_thread, NULL));
	RL(pid = vfork());
	if (pid == 0) {
		sleeper = _lwp_self();
		park();
		_exit(0);
	}
	RZ(pthread_join(t, NULL));
	check(pid);
}

ATF_TC(vfork_child_unparks);
ATF_TC_HEAD(vfork_child_unparks, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a vfork child wakes a thread of its parent");
}
ATF_TC_BODY(vfork_child_unparks, tc)
{
	pthread_t t;
	pid_t pid;

	RZ(pthread_create(&t, NULL, park_thread, NULL));
	RL(pid = vfork());
	if (pid == 0) {
		unpark();
		_exit(0);
	}
	RZ(pthread_join(t, NULL));
	check(pid);
}

static void *
pause_thread(void *arg)
{

	sleeper = _lwp_self();
	for (;;)
		pause();
	return NULL;
}

ATF_TC(other_process);
ATF_TC_HEAD(other_process, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "no LWP is found in a process with memory of its own");
}
ATF_TC_BODY(other_process, tc)
{
	pthread_t t;
	pid_t pid;
	int status;

	RZ(pthread_create(&t, NULL, pause_thread, NULL));
	while (sleeper == 0)
		usleep(1000);
	RL(pid = fork());
	if (pid == 0) {
		if (_lwp_unpark(sleeper, NULL) != -1)
			_exit(1);
		_exit(errno == ESRCH ? 0 : 2);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_EQ_MSG(status, 0, "status 0x%x", status);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, vfork_child_parks);
	ATF_TP_ADD_TC(tp, vfork_child_unparks);
	ATF_TP_ADD_TC(tp, other_process);
	return atf_no_error();
}
