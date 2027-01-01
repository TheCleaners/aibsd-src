/* $NetBSD: t_sigtimedwait.c,v 1.5 2025/12/19 04:41:02 riastradh Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__RCSID("$NetBSD: t_sigtimedwait.c,v 1.5 2025/12/19 04:41:02 riastradh Exp $");

#include <sys/time.h>

#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

static void
on_alarm(int signo)
{
	const char msg[] = "SIGALRM delivered\n";

	(void)write(STDERR_FILENO, msg, strlen(msg));
}

ATF_TC(sigtimedwait_all0timeout);

ATF_TC_HEAD(sigtimedwait_all0timeout, tc)
{
	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Test for PR kern/47625: sigtimedwait"
	    " with a timeout value of all zero should return imediately");
}

ATF_TC_BODY(sigtimedwait_all0timeout, tc)
{
	sigset_t block;
	struct timespec ts, before, after, len;
	siginfo_t info;
	int signo, error;

	RL(sigemptyset(&block));
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	RL(clock_gettime(CLOCK_MONOTONIC, &before));
	signo = sigtimedwait(&block, &info, &ts);
	error = errno;
	RL(clock_gettime(CLOCK_MONOTONIC, &after));
	ATF_REQUIRE_MSG(signo == -1, "signo=%d, expected -1/EAGAIN=%d",
	    signo, EAGAIN);
	errno = error;
	ATF_REQUIRE_MSG(errno == EAGAIN, "errno=%d (%s), expected EAGAIN=%d",
	    error, strerror(error), EAGAIN);
	timespecsub(&after, &before, &len);
	ATF_REQUIRE(len.tv_sec < 1);
}

ATF_TC(sigtimedwait_NULL_timeout);

ATF_TC_HEAD(sigtimedwait_NULL_timeout, tc)
{
	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Test sigtimedwait() without timeout");
}

ATF_TC_BODY(sigtimedwait_NULL_timeout, tc)
{
	sigset_t sig;
	siginfo_t info;
	struct itimerval it;
	int signo;

	/* arrange for a SIGALRM signal in a few seconds */
	memset(&it, 0, sizeof it);
	it.it_value.tv_sec = 5;
	RL(setitimer(ITIMER_REAL, &it, NULL));

	/* wait without timeout */
	RL(sigemptyset(&sig));
	RL(sigaddset(&sig, SIGALRM));
	RL(signo = sigtimedwait(&sig, &info, NULL));
	ATF_REQUIRE_MSG(signo == SIGALRM, "signo=%d, expected SIGALRM=%d",
	    signo, SIGALRM);
}

ATF_TC(sigtimedwait_small_timeout);

ATF_TC_HEAD(sigtimedwait_small_timeout, tc)
{
	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Test sigtimedwait with a small "
	    "timeout");
}

ATF_TC_BODY(sigtimedwait_small_timeout, tc)
{
	sigset_t block;
	struct timespec ts;
	siginfo_t info;
	int signo, error;

	RL(sigemptyset(&block));
	ts.tv_sec = 5;
	ts.tv_nsec = 0;
	signo = sigtimedwait(&block, &info, &ts);
	ATF_REQUIRE_MSG(signo == -1, "signo=%d, expected -1/EAGAIN=%d",
	    signo, EAGAIN);
	error = errno;
	ATF_REQUIRE_MSG(errno == EAGAIN, "errno=%d (%s), expected EAGAIN=%d",
	    error, strerror(error), EAGAIN);
}

ATF_TC(sigtimedwait_small_timeout_alarm);

ATF_TC_HEAD(sigtimedwait_small_timeout_alarm, tc)
{
	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Test sigtimedwait with a small "
	    "timeout");
}

ATF_TC_BODY(sigtimedwait_small_timeout_alarm, tc)
{
	sigset_t block;
	struct sigaction sa = {.sa_handler = &on_alarm}; /* no SA_RESTART */
	struct timespec ts;
	siginfo_t info;
	int signo;

	RL(sigaction(SIGALRM, &sa, NULL));

	RL(sigemptyset(&block));
	ts.tv_sec = 5;
	ts.tv_nsec = 0;
	RL(sigaddset(&block, SIGALRM));
	RL(sigprocmask(SIG_BLOCK, &block, NULL));
	REQUIRE_LIBC(alarm(1), (unsigned)-1);
	RL(signo = sigtimedwait(&block, &info, &ts));
	ATF_REQUIRE_MSG(signo == SIGALRM, "signo=%d, expected SIGALRM=%d",
	    signo, SIGALRM);
}

ATF_TC(sigtimedwait_small_timeout_other_sig);

ATF_TC_HEAD(sigtimedwait_small_timeout_other_sig, tc)
{
	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Test sigtimedwait interruption "
	    "by a signal it's not waiting for");
}

ATF_TC_BODY(sigtimedwait_small_timeout_other_sig, tc)
{
	sigset_t sig;
	struct sigaction sa = {.sa_handler = &on_alarm}; /* no SA_RESTART */
	struct timespec ts;
	siginfo_t info;
	int signo, error;

	RL(sigaction(SIGALRM, &sa, NULL));

	RL(sigemptyset(&sig));
	ts.tv_sec = 5;
	ts.tv_nsec = 0;
	RL(sigaddset(&sig, SIGUSR1));
	RL(sigprocmask(SIG_BLOCK, &sig, NULL));
	REQUIRE_LIBC(alarm(1), (unsigned)-1);
	/*
	 * This returns 0 sometimes, when it should return -1/EINTR
	 * because some signal unblocked was delivered.
	 */
	signo = sigtimedwait(&sig, &info, &ts);
	ATF_REQUIRE_MSG(signo == -1, "signo=%d, expected -1/EINTR=%d",
	    signo, EINTR);
	error = errno;
	ATF_REQUIRE_MSG(errno == EINTR, "errno=%d (%s), expected EINTR=%d",
	    error, strerror(error), EINTR);
}

ATF_TC(sigwaitinfo_other_sig);

ATF_TC_HEAD(sigwaitinfo_other_sig, tc)
{
	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Test sigwaitinfo interruption "
	    "by a signal it's not waiting for");
}

ATF_TC_BODY(sigwaitinfo_other_sig, tc)
{
	sigset_t sig;
	struct sigaction sa = {.sa_handler = &on_alarm}; /* no SA_RESTART */
	siginfo_t info;
	int signo, error;

	RL(sigaction(SIGALRM, &sa, NULL));

	RL(sigemptyset(&sig));
	RL(sigaddset(&sig, SIGUSR1));
	RL(sigprocmask(SIG_BLOCK, &sig, NULL));
	REQUIRE_LIBC(alarm(1), (unsigned)-1);
	signo = sigwaitinfo(&sig, &info);
	ATF_REQUIRE_MSG(signo == -1, "signo=%d, expected -1/EINTR=%d",
	    signo, EINTR);
	error = errno;
	ATF_REQUIRE_MSG(errno == EINTR, "errno=%d (%s), expected EINTR=%d",
	    error, strerror(error), EINTR);
}

ATF_TC_WITHOUT_HEAD(sigtimedwait_negative_timeout);
ATF_TC_BODY(sigtimedwait_negative_timeout, tc)
{
	struct timespec ts = { .tv_sec = -1, .tv_nsec = 0 };
	sigset_t set;
	siginfo_t si;

	/* A time already past is a poll: the pending signal, else EAGAIN. */
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);
	errno = 0;
	ATF_CHECK_EQ(sigtimedwait(&set, &si, &ts), -1);
	ATF_CHECK_EQ_MSG(errno, EAGAIN, "errno %d", errno);
	ATF_REQUIRE(kill(getpid(), SIGUSR1) == 0);
	ATF_CHECK_EQ(sigtimedwait(&set, &si, &ts), SIGUSR1);
	ATF_CHECK_EQ(si.si_signo, SIGUSR1);
}

static void
block(int signo, sigset_t *set)
{

	sigemptyset(set);
	sigaddset(set, signo);
	RL(sigprocmask(SIG_BLOCK, set, NULL));
}

static bool
pending(int signo)
{
	sigset_t set;

	RL(sigpending(&set));
	return sigismember(&set, signo) == 1;
}

/* A blocked signal that is ignored, by default or by choice, is kept. */
static void
check_blocked_ignored(int signo, void (*handler)(int))
{
	const struct timespec zero = { 0, 0 };
	sigset_t set;
	siginfo_t si;

	REQUIRE_LIBC(signal(signo, handler), SIG_ERR);
	block(signo, &set);
	RL(kill(getpid(), signo));
	ATF_CHECK_MSG(pending(signo), "signal %d", signo);
	ATF_CHECK_EQ_MSG(sigtimedwait(&set, &si, &zero), signo,
	    "signal %d", signo);
	ATF_CHECK_EQ(si.si_signo, signo);
	ATF_CHECK(!pending(signo));

	/* A signal for one thread too. */
	RL(raise(signo));
	ATF_CHECK_EQ_MSG(sigtimedwait(&set, &si, &zero), signo,
	    "signal %d", signo);
}

ATF_TC_WITHOUT_HEAD(sigtimedwait_blocked_ignored);
ATF_TC_BODY(sigtimedwait_blocked_ignored, tc)
{

	check_blocked_ignored(SIGCHLD, SIG_DFL);
	check_blocked_ignored(SIGWINCH, SIG_DFL);
	check_blocked_ignored(SIGCONT, SIG_DFL);
	check_blocked_ignored(SIGUSR1, SIG_IGN);
}

/*
 * Making a stop signal discards a SIGCONT that is pending, and the reverse,
 * whether either is for the process or for one of its threads.
 */
static void
check_discards(int waiting, bool towaiting, int next, bool tonext)
{
	sigset_t set;

	REQUIRE_LIBC(signal(waiting, SIG_DFL), SIG_ERR);
	REQUIRE_LIBC(signal(next, SIG_DFL), SIG_ERR);
	block(waiting, &set);
	block(next, &set);
	RL(towaiting ? raise(waiting) : kill(getpid(), waiting));
	ATF_REQUIRE(pending(waiting));
	RL(tonext ? raise(next) : kill(getpid(), next));
	ATF_CHECK_MSG(!pending(waiting), "signal %d for a %s, then %d for a %s",
	    waiting, towaiting ? "thread" : "process",
	    next, tonext ? "thread" : "process");
	ATF_CHECK(pending(next));

	/* Drop it again without being stopped. */
	REQUIRE_LIBC(signal(next, SIG_IGN), SIG_ERR);
	ATF_CHECK(!pending(next));
}

ATF_TC_WITHOUT_HEAD(sigtimedwait_stop_and_continue);
ATF_TC_BODY(sigtimedwait_stop_and_continue, tc)
{

	for (int i = 0; i < 4; i++) {
		check_discards(SIGCONT, (i & 1) != 0, SIGTSTP, (i & 2) != 0);
		check_discards(SIGTSTP, (i & 1) != 0, SIGCONT, (i & 2) != 0);
	}
}

ATF_TC_WITHOUT_HEAD(sigtimedwait_ignored_dropped);
ATF_TC_BODY(sigtimedwait_ignored_dropped, tc)
{
	const struct timespec nap = { 0, 50000000 };
	sigset_t none, set;

	/* Unblocked: gone at once, and unblocking a kept one drops it. */
	block(SIGCHLD, &set);
	RL(kill(getpid(), SIGCHLD));
	RL(sigprocmask(SIG_UNBLOCK, &set, NULL));
	RL(nanosleep(&nap, NULL));
	RL(sigprocmask(SIG_BLOCK, &set, NULL));
	ATF_CHECK(!pending(SIGCHLD));

	/*
	 * A mask that sigsuspend() puts on for a while delivers them too,
	 * and does not end the wait: only the alarm does.
	 */
	RL(kill(getpid(), SIGCHLD));
	REQUIRE_LIBC(signal(SIGALRM, on_alarm), SIG_ERR);
	RL(sigemptyset(&none));
	(void)alarm(1);
	ATF_CHECK_EQ(sigsuspend(&none), -1);
	ATF_CHECK_MSG(alarm(0) == 0, "woken before the alarm");
	ATF_CHECK(!pending(SIGCHLD));

	/* Setting the action to ignore it drops a pending one. */
	REQUIRE_LIBC(signal(SIGUSR1, SIG_DFL), SIG_ERR);
	block(SIGUSR1, &set);
	RL(kill(getpid(), SIGUSR1));
	ATF_CHECK(pending(SIGUSR1));
	REQUIRE_LIBC(signal(SIGUSR1, SIG_IGN), SIG_ERR);
	ATF_CHECK(!pending(SIGUSR1));

	RL(kill(getpid(), SIGCHLD));
	ATF_CHECK(pending(SIGCHLD));
	REQUIRE_LIBC(signal(SIGCHLD, SIG_DFL), SIG_ERR);
	ATF_CHECK(!pending(SIGCHLD));
}

/* A blocked SIGCONT continues a stopped process, and is still there. */
ATF_TC(sigtimedwait_continued);
ATF_TC_HEAD(sigtimedwait_continued, tc)
{

	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(sigtimedwait_continued, tc)
{
	const struct timespec zero = { 0, 0 };
	sigset_t set;
	siginfo_t si;
	pid_t pid;
	int status;

	block(SIGCONT, &set);
	RL(pid = fork());
	if (pid == 0) {
		(void)raise(SIGSTOP);
		if (!pending(SIGCONT))
			_exit(1);
		if (sigtimedwait(&set, &si, &zero) != SIGCONT)
			_exit(2);
		_exit(0);
	}
	RL(waitpid(pid, &status, WUNTRACED));
	ATF_REQUIRE(WIFSTOPPED(status));
	RL(kill(pid, SIGCONT));
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "status %#x", status);
}

/*
 * A process group with no parent to continue it drops the terminal's stop
 * signals, but not while they are blocked.
 */
ATF_TC_WITHOUT_HEAD(sigtimedwait_orphaned_stop);
ATF_TC_BODY(sigtimedwait_orphaned_stop, tc)
{
	const struct timespec zero = { 0, 0 };
	sigset_t set;
	siginfo_t si;
	pid_t pid;
	int status;

	block(SIGTSTP, &set);
	RL(pid = fork());
	if (pid == 0) {
		if (setsid() == -1)
			_exit(1);
		(void)raise(SIGTSTP);
		if (!pending(SIGTSTP))
			_exit(2);
		if (sigtimedwait(&set, &si, &zero) != SIGTSTP)
			_exit(3);
		/* Delivered, it neither stops the process nor stays. */
		(void)raise(SIGTSTP);
		if (sigprocmask(SIG_UNBLOCK, &set, NULL) == -1 ||
		    sigprocmask(SIG_BLOCK, &set, NULL) == -1)
			_exit(4);
		_exit(pending(SIGTSTP) ? 5 : 0);
	}
	RL(waitpid(pid, &status, WUNTRACED));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "status %#x", status);
	if (WIFSTOPPED(status)) {
		/* It has left the group that the test runner cleans up. */
		RL(kill(pid, SIGKILL));
		RL(waitpid(pid, &status, 0));
	}
}

/* A wait that has begun is woken, as by a child that exits. */
ATF_TC(sigtimedwait_ignored_wakes);
ATF_TC_HEAD(sigtimedwait_ignored_wakes, tc)
{

	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(sigtimedwait_ignored_wakes, tc)
{
	const struct timespec nap = { 0, 200000000 };
	const struct timespec ts = { 10, 0 };
	sigset_t set;
	siginfo_t si;
	pid_t pid;
	int status;

	block(SIGCHLD, &set);
	RL(pid = fork());
	if (pid == 0) {
		(void)nanosleep(&nap, NULL);
		_exit(7);
	}
	ATF_CHECK_EQ(sigtimedwait(&set, &si, &ts), SIGCHLD);
	ATF_CHECK_EQ(si.si_pid, pid);
	RL(waitpid(pid, &status, 0));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, sigtimedwait_all0timeout);
	ATF_TP_ADD_TC(tp, sigtimedwait_negative_timeout);
	ATF_TP_ADD_TC(tp, sigtimedwait_NULL_timeout);
	ATF_TP_ADD_TC(tp, sigtimedwait_small_timeout);
	ATF_TP_ADD_TC(tp, sigtimedwait_small_timeout_alarm);
	ATF_TP_ADD_TC(tp, sigtimedwait_small_timeout_other_sig);
	ATF_TP_ADD_TC(tp, sigwaitinfo_other_sig);
	ATF_TP_ADD_TC(tp, sigtimedwait_blocked_ignored);
	ATF_TP_ADD_TC(tp, sigtimedwait_ignored_dropped);
	ATF_TP_ADD_TC(tp, sigtimedwait_stop_and_continue);
	ATF_TP_ADD_TC(tp, sigtimedwait_ignored_wakes);
	ATF_TP_ADD_TC(tp, sigtimedwait_continued);
	ATF_TP_ADD_TC(tp, sigtimedwait_orphaned_stop);

	return atf_no_error();
}
