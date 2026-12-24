/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A thread that the scheduler takes off its CPU by kernel preemption,
 * while it runs in user mode, must still notice what was posted to it
 * before it runs user code again: here SIGKILL, and a stop.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define	NODE	"kern.sched.kpreempt_pri"
#define	SAVED	"kpreempt_pri"
#define	MAXPROC	256
#define	ROUNDS	5

static pid_t pids[MAXPROC];
static int npids;

/* Preempt always in the kernel, at any priority; remember the old value. */
static void
preempt_always(void)
{
	FILE *f;
	size_t len;
	int old, new = 0;

	len = sizeof(old);
	if (sysctlbyname(NODE, &old, &len, NULL, 0) == -1)
		atf_tc_skip("no " NODE);
	ATF_REQUIRE((f = fopen(SAVED, "w")) != NULL);
	fprintf(f, "%d\n", old);
	ATF_REQUIRE(fclose(f) == 0);
	RL(sysctlbyname(NODE, NULL, NULL, &new, sizeof(new)));
}

static void
restore(void)
{
	FILE *f;
	int old;

	if ((f = fopen(SAVED, "r")) == NULL)
		return;
	if (fscanf(f, "%d", &old) == 1)
		(void)sysctlbyname(NODE, NULL, NULL, &old, sizeof(old));
	fclose(f);
}

/* Twice as many processes as CPUs, that never enter the kernel. */
static void
spin_all(void)
{
	long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
	volatile int forever = 1;
	int i;

	npids = MIN(2 * MAX(ncpu, 1), MAXPROC);
	for (i = 0; i < npids; i++) {
		RL(pids[i] = fork());
		if (pids[i] == 0) {
			alarm(60);
			while (forever)
				continue;
			_exit(0);
		}
	}
	/* Let the scheduler take turns with them. */
	usleep(300000);
}

/* Wait for a report from each, 5 seconds in all; the number missing. */
static int
collect(int options, bool (*want)(int))
{
	struct timespec now, end;
	bool seen[MAXPROC] = { false };
	int i, left = npids, status;

	RL(clock_gettime(CLOCK_MONOTONIC, &end));
	end.tv_sec += 5;
	do {
		for (i = 0; i < npids; i++) {
			if (seen[i] || waitpid(pids[i], &status,
			    options | WNOHANG) != pids[i])
				continue;
			ATF_CHECK_MSG((*want)(status), "status %#x", status);
			seen[i] = true;
			left--;
		}
		usleep(10000);
		RL(clock_gettime(CLOCK_MONOTONIC, &now));
	} while (left > 0 && timespeccmp(&now, &end, <));

	return left;
}

static bool
killed(int status)
{
	return WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL;
}

static bool
stopped(int status)
{
	return WIFSTOPPED(status);
}

static void
signal_all(int sig)
{
	int i;

	for (i = 0; i < npids; i++)
		RL(kill(pids[i], sig));
}

ATF_TC_WITH_CLEANUP(kill);
ATF_TC_HEAD(kill, tc)
{
	atf_tc_set_md_var(tc, "descr", "SIGKILL ends processes in user mode "
	    "that were preempted in the kernel");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(kill, tc)
{
	int i, left;

	preempt_always();
	for (i = 0; i < ROUNDS; i++) {
		spin_all();
		signal_all(SIGKILL);
		left = collect(0, killed);
		restore();
		ATF_REQUIRE_EQ_MSG(left, 0, "round %d: %d of %d processes "
		    "still run 5 s after SIGKILL", i, left, npids);
		preempt_always();
	}
	restore();
}
ATF_TC_CLEANUP(kill, tc)
{
	restore();
}

ATF_TC_WITH_CLEANUP(stop);
ATF_TC_HEAD(stop, tc)
{
	atf_tc_set_md_var(tc, "descr", "SIGSTOP stops processes in user mode "
	    "that were preempted in the kernel");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(stop, tc)
{
	int left;

	preempt_always();
	spin_all();
	signal_all(SIGSTOP);
	left = collect(WUNTRACED, stopped);
	restore();
	signal_all(SIGKILL);
	ATF_CHECK_EQ_MSG(left, 0, "%d of %d processes still run 5 s after "
	    "SIGSTOP", left, npids);
	ATF_CHECK_EQ(collect(0, killed), 0);
}
ATF_TC_CLEANUP(stop, tc)
{
	restore();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, kill);
	ATF_TP_ADD_TC(tp, stop);
	return atf_no_error();
}
