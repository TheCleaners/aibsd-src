/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The registers of a process that has just stopped are those it stopped
 * with, also when the tracer is faster than the switch to another LWP.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>

#include <machine/reg.h>

#include <atf-c.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	STOPS	400

#if defined(PT_GETFPREGS)
static void __dead
child(void)
{
	volatile double sum = 0;

	if (ptrace(PT_TRACE_ME, 0, NULL, 0) == -1)
		_exit(1);
	for (int i = 1; i <= STOPS; i++) {
		/* New contents for a register or two, each time. */
		sum = sum + i * 1.5;
		if (kill(getpid(), SIGSTOP) == -1)
			_exit(2);
	}
	_exit(sum == STOPS * (STOPS + 1.0) * .75 ? 0 : 3);
}
#endif

ATF_TC(fpregs);
ATF_TC_HEAD(fpregs, tc)
{

	atf_tc_set_md_var(tc, "descr", "PT_GETFPREGS at once after a stop "
	    "gives what it gives later");
}
ATF_TC_BODY(fpregs, tc)
{
#if defined(PT_GETFPREGS)
	const struct timespec ms = { .tv_nsec = 1000000 };
	struct fpreg first, later;
	int status, stops = 0, wrong = 0;
	pid_t pid, r;

	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		child();

	for (;;) {
		/* No sleep: a wakeup takes longer than the switch. */
		while ((r = waitpid(pid, &status, WNOHANG)) == 0)
			continue;
		ATF_REQUIRE_EQ(r, pid);
		if (!WIFSTOPPED(status))
			break;
		ATF_REQUIRE_EQ(WSTOPSIG(status), SIGSTOP);
		memset(&first, 0, sizeof(first));
		memset(&later, 0, sizeof(later));
		ATF_REQUIRE_EQ(ptrace(PT_GETFPREGS, pid, &first, 0), 0);
		nanosleep(&ms, NULL);
		ATF_REQUIRE_EQ(ptrace(PT_GETFPREGS, pid, &later, 0), 0);
		if (memcmp(&first, &later, sizeof(first)) != 0)
			wrong++;
		stops++;
		ATF_REQUIRE_EQ(ptrace(PT_CONTINUE, pid, (void *)1, 0), 0);
	}
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "status %#x", status);
	ATF_CHECK_EQ(stops, STOPS);
	ATF_CHECK_EQ_MSG(wrong, 0, "%d of %d stops: other registers later",
	    wrong, stops);
#else
	atf_tc_skip("no PT_GETFPREGS here");
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fpregs);
	return atf_no_error();
}
