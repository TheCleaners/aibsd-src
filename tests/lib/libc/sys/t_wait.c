/* $NetBSD: t_wait.c,v 1.10 2021/07/17 14:03:35 martin Exp $ */

/*-
 * Copyright (c) 2016 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Christos Zoulas.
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
__RCSID("$NetBSD: t_wait.c,v 1.10 2021/07/17 14:03:35 martin Exp $");

#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/resource.h>

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <atf-c.h>

ATF_TC(wait6_invalid);
ATF_TC_HEAD(wait6_invalid, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that wait6(2) returns EINVAL with 0 options");
}

ATF_TC_BODY(wait6_invalid, tc)
{
	siginfo_t si;
	struct wrusage wru;
	int st;
	ATF_REQUIRE(wait6(P_ALL, 0, &st, 0, &wru, &si) == -1
	    && errno == EINVAL);
}

ATF_TC_WITHOUT_HEAD(waitid_bad_idtype);
ATF_TC_BODY(waitid_bad_idtype, tc)
{
	static const idtype_t bad[] = {
		P_LWPID, P_PPID, P_CID, P_TASKID, P_CPUID, P_PSETID,
		(idtype_t)1234,
	};
	siginfo_t si;
	size_t i;
	pid_t pid;

	/* A child to wait for, so ECHILD cannot stand in for EINVAL. */
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		pause();
		_exit(0);
	}
	for (i = 0; i < __arraycount(bad); i++) {
		errno = 0;
		ATF_CHECK_EQ_MSG(waitid(bad[i], 0, &si, WEXITED | WNOHANG),
		    -1, "idtype %d", (int)bad[i]);
		ATF_CHECK_EQ_MSG(errno, EINVAL, "idtype %d: errno %d",
		    (int)bad[i], errno);
	}
	ATF_REQUIRE(kill(pid, SIGKILL) == 0);
	ATF_REQUIRE(waitid(P_PID, pid, &si, WEXITED) == 0);
}

ATF_TC(wait6_exited);
ATF_TC_HEAD(wait6_exited, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that wait6(2) handled exiting process and code");
}

ATF_TC_BODY(wait6_exited, tc)
{
	siginfo_t si;
	struct wrusage wru;
	int st;
	pid_t pid;

	switch (pid = fork()) {
	case 0:
		exit(0x5a5a5a5a);
		/*NOTREACHED*/
	case -1:
		ATF_REQUIRE(pid > 0);
		__unreachable();
	default:
		ATF_REQUIRE(wait6(P_PID, pid, &st, WEXITED, &wru, &si) == pid);
		ATF_REQUIRE(WIFEXITED(st) && WEXITSTATUS(st) == 0x5a);
		ATF_REQUIRE(si.si_status == 0x5a5a5a5a);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_EXITED);
		printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
		    (uintmax_t)si.si_utime);
		break;
	}
}

ATF_TC(wait6_terminated);
ATF_TC_HEAD(wait6_terminated, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that wait6(2) handled terminated process and code");
}

ATF_TC_BODY(wait6_terminated, tc)
{
	siginfo_t si;
	struct wrusage wru;
	int st;
	pid_t pid;

	switch (pid = fork()) {
	case 0:
		sleep(100);
		/*FALLTHROUGH*/
	case -1:
		ATF_REQUIRE(pid > 0);
		__unreachable();
	default:
		ATF_REQUIRE(kill(pid, SIGTERM) == 0);
		ATF_REQUIRE(wait6(P_PID, pid, &st, WEXITED, &wru, &si) == pid);
		ATF_REQUIRE(WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM);
		ATF_REQUIRE(si.si_status == SIGTERM);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_KILLED);
		printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
		    (uintmax_t)si.si_utime);
		break;
	}
}

ATF_TC(wait6_coredumped);
ATF_TC_HEAD(wait6_coredumped, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that wait6(2) handled coredumped process and code");
}

ATF_TC_BODY(wait6_coredumped, tc)
{
	siginfo_t si;
	struct wrusage wru;
	int st;
	pid_t pid;
	static const struct rlimit rl = { RLIM_INFINITY, RLIM_INFINITY };

	switch (pid = fork()) {
	case 0:
		ATF_REQUIRE(setrlimit(RLIMIT_CORE, &rl) == 0);
		*(char *)8 = 0;
		/*FALLTHROUGH*/
	case -1:
		ATF_REQUIRE(pid > 0);
		__unreachable();
	default:
		ATF_REQUIRE(wait6(P_PID, pid, &st, WEXITED, &wru, &si) == pid);
		ATF_REQUIRE(WIFSIGNALED(st) && WTERMSIG(st) == SIGSEGV
		    && WCOREDUMP(st));
		ATF_REQUIRE(si.si_status == SIGSEGV);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_DUMPED);
		printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
		    (uintmax_t)si.si_utime);
		break;
	}
}

ATF_TC(wait6_stop_and_go);
ATF_TC_HEAD(wait6_stop_and_go, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that wait6(2) handled stopped/continued process and code");
}

ATF_TC_BODY(wait6_stop_and_go, tc)
{
	siginfo_t si;
	struct wrusage wru;
	int st;
	pid_t pid;
	static const struct rlimit rl = { 0, 0 };

	ATF_REQUIRE(setrlimit(RLIMIT_CORE, &rl) == 0);
	switch (pid = fork()) {
	case 0:
		sleep(100);
		/*FALLTHROUGH*/
	case -1:
		ATF_REQUIRE(pid > 0);
		__unreachable();
	default:
		ATF_REQUIRE(kill(pid, SIGSTOP) == 0);
		ATF_REQUIRE(wait6(P_PID, pid, &st, WSTOPPED, &wru, &si) == pid);
		ATF_REQUIRE(!WIFEXITED(st));
		ATF_REQUIRE(!WIFSIGNALED(st));
		ATF_REQUIRE(WIFSTOPPED(st) && WSTOPSIG(st) == SIGSTOP);
		ATF_REQUIRE(!WIFCONTINUED(st));
		ATF_REQUIRE(si.si_status == SIGSTOP);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_STOPPED);
		printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
		    (uintmax_t)si.si_utime);

		ATF_REQUIRE(kill(pid, SIGCONT) == 0);
		ATF_REQUIRE(wait6(P_PID, pid, &st, WCONTINUED, &wru, &si) == pid);
		ATF_REQUIRE(!WIFEXITED(st));
		ATF_REQUIRE(!WIFSIGNALED(st));
		ATF_REQUIRE(WIFCONTINUED(st));
		ATF_REQUIRE(!WIFSTOPPED(st));
		ATF_REQUIRE(si.si_status == SIGCONT);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_CONTINUED);
		printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
		    (uintmax_t)si.si_utime);

		ATF_REQUIRE(kill(pid, SIGQUIT) == 0);
		ATF_REQUIRE(wait6(P_PID, pid, &st, WEXITED, &wru, &si) == pid);
		ATF_REQUIRE(!WIFEXITED(st));
		ATF_REQUIRE(WIFSIGNALED(st) && WTERMSIG(st) == SIGQUIT);
		ATF_REQUIRE(!WIFSTOPPED(st));
		ATF_REQUIRE(!WIFCONTINUED(st));
		ATF_REQUIRE(si.si_status == SIGQUIT);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_KILLED);
		printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
		    (uintmax_t)si.si_utime);
		break;
	}
}

ATF_TC(wait6_stopgo_loop);
ATF_TC_HEAD(wait6_stopgo_loop, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that wait6(2) handled stopped/continued process loop");
}

ATF_TC_BODY(wait6_stopgo_loop, tc)
{
	siginfo_t si;
	struct wrusage wru;
	int st;
	pid_t pid;
	static const struct rlimit rl = { 0, 0 };
	size_t N = 100;

	ATF_REQUIRE(setrlimit(RLIMIT_CORE, &rl) == 0);
	switch (pid = fork()) {
	case 0:
		sleep(100);
		/*FALLTHROUGH*/
	case -1:
		ATF_REQUIRE(pid > 0);
		__unreachable();
	}

	printf("Before loop of SIGSTOP/SIGCONT sequence %zu times\n", N);
	while (N --> 0) {
		ATF_REQUIRE(kill(pid, SIGSTOP) == 0);
		ATF_REQUIRE(wait6(P_PID, pid, &st, WSTOPPED, &wru, &si) == pid);
		ATF_REQUIRE(!WIFEXITED(st));
		ATF_REQUIRE(!WIFSIGNALED(st));
		ATF_REQUIRE(WIFSTOPPED(st) && WSTOPSIG(st) == SIGSTOP);
		ATF_REQUIRE(!WIFCONTINUED(st));
		ATF_REQUIRE(si.si_status == SIGSTOP);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_STOPPED);

		ATF_REQUIRE(kill(pid, SIGCONT) == 0);
		ATF_REQUIRE(wait6(P_PID, pid, &st, WCONTINUED, &wru, &si) == pid);
		ATF_REQUIRE(!WIFEXITED(st));
		ATF_REQUIRE(!WIFSIGNALED(st));
		ATF_REQUIRE(WIFCONTINUED(st));
		ATF_REQUIRE(!WIFSTOPPED(st));
		ATF_REQUIRE(si.si_status == SIGCONT);
		ATF_REQUIRE(si.si_pid == pid);
		ATF_REQUIRE(si.si_uid == getuid());
		ATF_REQUIRE(si.si_code == CLD_CONTINUED);
	}
	ATF_REQUIRE(kill(pid, SIGQUIT) == 0);
	ATF_REQUIRE(wait6(P_PID, pid, &st, WEXITED, &wru, &si) == pid);
	ATF_REQUIRE(!WIFEXITED(st));
	ATF_REQUIRE(WIFSIGNALED(st) && WTERMSIG(st) == SIGQUIT);
	ATF_REQUIRE(!WIFSTOPPED(st));
	ATF_REQUIRE(!WIFCONTINUED(st));
	ATF_REQUIRE(si.si_status == SIGQUIT);
	ATF_REQUIRE(si.si_pid == pid);
	ATF_REQUIRE(si.si_uid == getuid());
	ATF_REQUIRE(si.si_code == CLD_KILLED);
	printf("user: %ju system: %ju\n", (uintmax_t)si.si_utime,
	    (uintmax_t)si.si_utime);
}

/*
 * POSIX waitid(): P_PGID waits for "any child with a process group ID
 * equal to (pid_t)id", P_PID for "the child with a process ID equal
 * to (pid_t)id".  An id of 0 names no group and no process; only
 * waitpid() and wait4() take pid 0 as the caller's own group.
 */
ATF_TC(waitid_id_zero);
ATF_TC_HEAD(waitid_id_zero, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "waitid with P_PGID or P_PID and id 0 matches no child");
}

ATF_TC_BODY(waitid_id_zero, tc)
{
	siginfo_t si;
	pid_t pid;
	int st;

	/* A child in the caller's own group, which exits. */
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		_exit(7);

	errno = 0;
	ATF_CHECK_MSG(waitid(P_PGID, 0, &si, WEXITED | WNOWAIT) == -1 &&
	    errno == ECHILD, "waitid(P_PGID, 0): errno %d, expected ECHILD",
	    errno);
	errno = 0;
	ATF_CHECK_MSG(waitid(P_PID, 0, &si, WEXITED | WNOWAIT) == -1 &&
	    errno == ECHILD, "waitid(P_PID, 0): errno %d, expected ECHILD",
	    errno);

	/* waitpid(0) still means the caller's group. */
	ATF_REQUIRE(waitpid(0, &st, 0) == pid);
	ATF_CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 7);
}

ATF_TC(wait_exit_order);
ATF_TC_HEAD(wait_exit_order, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test that wait(2) collects children "
	    "in the order in which they exited");
}

ATF_TC_BODY(wait_exit_order, tc)
{
	enum { N = 6 };
	/* the order in which they exit, by number of birth; 3 lives on */
	static const int order[N - 1] = { 2, 5, 0, 4, 1 };
	int fd[N][2], i, k, st;
	pid_t pid[N], w;
	siginfo_t si;

	for (i = 0; i < N; i++) {
		ATF_REQUIRE_EQ(pipe(fd[i]), 0);
		ATF_REQUIRE((pid[i] = fork()) != -1);
		if (pid[i] == 0) {
			char c;

			for (k = 0; k <= i; k++)
				close(fd[k][1]);
			(void)read(fd[i][0], &c, 1);
			_exit(i);
		}
	}
	for (k = 0; k < N - 1; k++) {
		i = order[k];
		close(fd[i][1]);
		/* It is dead, but not collected. */
		ATF_REQUIRE_EQ(waitid(P_PID, pid[i], &si, WEXITED | WNOWAIT),
		    0);
	}
	for (k = 0; k < N - 1; k++) {
		i = order[k];
		ATF_REQUIRE((w = wait(&st)) != -1);
		ATF_CHECK_EQ_MSG(w, pid[i], "place %d: child %d, not %d", k,
		    WEXITSTATUS(st), i);
	}
	ATF_CHECK_EQ(waitpid(-1, &st, WNOHANG), 0);
	close(fd[3][1]);
	ATF_CHECK_EQ(wait(&st), pid[3]);
}

/* A child that does nothing until it is killed */
static pid_t
fork_idle(void)
{
	pid_t pid;

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0)
		for (;;)
			pause();
	return pid;
}

static void
kill_idle(pid_t pid)
{
	int st;

	ATF_REQUIRE(kill(pid, SIGKILL) == 0);
	ATF_REQUIRE(waitpid(pid, &st, 0) == pid);
	ATF_CHECK(WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
}

/* Stop a child and collect that */
static void
stop_idle(pid_t pid)
{
	int st;

	ATF_REQUIRE(kill(pid, SIGSTOP) == 0);
	ATF_REQUIRE(waitpid(pid, &st, WUNTRACED) == pid);
	ATF_REQUIRE(WIFSTOPPED(st) && WSTOPSIG(st) == SIGSTOP);
}

ATF_TC(wait6_continued_second);
ATF_TC_HEAD(wait6_continued_second, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test that wait6(2) reports a "
	    "continued child when an older one runs");
}

ATF_TC_BODY(wait6_continued_second, tc)
{
	pid_t older, pid;
	int st;

	older = fork_idle();
	pid = fork_idle();
	stop_idle(pid);
	ATF_REQUIRE(kill(pid, SIGCONT) == 0);

	ATF_CHECK_EQ(wait6(P_ALL, 0, &st, WCONTINUED | WNOHANG, NULL, NULL),
	    pid);
	ATF_CHECK(WIFCONTINUED(st));
	ATF_CHECK_EQ(wait6(P_ALL, 0, &st, WCONTINUED | WNOHANG, NULL, NULL),
	    0);

	kill_idle(pid);
	kill_idle(older);
}

ATF_TC(wait6_stopped_after_continued);
ATF_TC_HEAD(wait6_stopped_after_continued, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test that a stopped child is still "
	    "reported after one that was continued has been");
}

ATF_TC_BODY(wait6_stopped_after_continued, tc)
{
	pid_t older, pid;
	int st;

	older = fork_idle();
	pid = fork_idle();
	stop_idle(older);
	ATF_REQUIRE(kill(older, SIGCONT) == 0);
	ATF_REQUIRE_EQ(wait6(P_PID, older, &st, WCONTINUED, NULL, NULL),
	    older);
	ATF_REQUIRE(WIFCONTINUED(st));

	ATF_REQUIRE(kill(pid, SIGSTOP) == 0);
	ATF_REQUIRE_EQ(wait6(P_PID, pid, &st, WSTOPPED | WNOWAIT, NULL, NULL),
	    pid);
	ATF_CHECK_EQ(waitpid(WAIT_ANY, &st, WUNTRACED | WNOHANG), pid);
	ATF_CHECK(WIFSTOPPED(st));

	kill_idle(pid);
	kill_idle(older);
}

ATF_TC(wait_attached_stopped);
ATF_TC_HEAD(wait_attached_stopped, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test that a stopped child is "
	    "reported again when its parent attaches to it");
}

ATF_TC_BODY(wait_attached_stopped, tc)
{
	pid_t older, pid;
	int st;

	older = fork_idle();
	pid = fork_idle();
	stop_idle(pid);
	ATF_REQUIRE(ptrace(PT_ATTACH, pid, NULL, 0) == 0);

	ATF_CHECK_EQ(waitpid(WAIT_ANY, &st, WNOHANG), pid);
	ATF_CHECK(WIFSTOPPED(st) && WSTOPSIG(st) == SIGSTOP);

	kill_idle(pid);
	kill_idle(older);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, wait6_invalid);
	ATF_TP_ADD_TC(tp, waitid_bad_idtype);
	ATF_TP_ADD_TC(tp, waitid_id_zero);
	ATF_TP_ADD_TC(tp, wait6_exited);
	ATF_TP_ADD_TC(tp, wait6_terminated);
	ATF_TP_ADD_TC(tp, wait6_coredumped);
	ATF_TP_ADD_TC(tp, wait6_stop_and_go);
	ATF_TP_ADD_TC(tp, wait6_stopgo_loop);
	ATF_TP_ADD_TC(tp, wait_exit_order);
	ATF_TP_ADD_TC(tp, wait6_continued_second);
	ATF_TP_ADD_TC(tp, wait6_stopped_after_continued);
	ATF_TP_ADD_TC(tp, wait_attached_stopped);

	return atf_no_error();
}
