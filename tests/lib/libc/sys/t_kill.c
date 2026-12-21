/* $NetBSD: t_kill.c,v 1.2 2024/07/15 06:19:07 riastradh Exp $ */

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
__RCSID("$NetBSD: t_kill.c,v 1.2 2024/07/15 06:19:07 riastradh Exp $");

#include <sys/wait.h>

#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

ATF_TC(kill_basic);
ATF_TC_HEAD(kill_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test that kill(2) works");
}

ATF_TC_BODY(kill_basic, tc)
{
	const int sig[] = { SIGHUP, SIGINT, SIGKILL, SIGTERM };
	pid_t pid;
	size_t i;
	int sta;

	for (i = 0; i < __arraycount(sig); i++) {

		pid = fork();
		ATF_REQUIRE(pid >= 0);

		switch (pid) {

		case 0:
			pause();
			break;

		default:
			ATF_REQUIRE(kill(pid, sig[i]) == 0);
		}

		(void)wait(&sta);

		if (WIFSIGNALED(sta) == 0 || WTERMSIG(sta) != sig[i])
			atf_tc_fail("kill(2) failed to kill child");
	}
}

ATF_TC(kill_err);
ATF_TC_HEAD(kill_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test error conditions of kill(2)");
}

ATF_TC_BODY(kill_err, tc)
{
	int rv, sta;
	pid_t pid;

	pid = fork();
	ATF_REQUIRE(pid >= 0);

	if (pid == 0) {

		errno = 0;
		rv = kill(getpid(), -1);

		if (rv == 0 || errno != EINVAL)
			_exit(EINVAL);

		errno = 0;
		rv = kill(INT_MAX, SIGUSR1);

		if (rv == 0 || errno != ESRCH)
			_exit(ESRCH);

		_exit(EXIT_SUCCESS);
	}

	(void)wait(&sta);

	if (WIFEXITED(sta) == 0 || WEXITSTATUS(sta) != EXIT_SUCCESS) {

		if (WEXITSTATUS(sta) == EINVAL)
			atf_tc_fail("expected EINVAL, but kill(2) succeeded");

		if (WEXITSTATUS(sta) == ESRCH)
			atf_tc_fail("expected ESRCH, but kill(2) succeeded");

		atf_tc_fail("unknown error from kill(2)");
	}
}

ATF_TC(kill_perm);
ATF_TC_HEAD(kill_perm, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test kill(2) permissions");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(kill_perm, tc)
{
	struct passwd *pw;
	pid_t cpid, ppid;
	uid_t cuid = 0;
	uid_t puid = 0;
	int sta;

	/*
	 * Test that kill(2) fails when called
	 * for a PID owned by another user.
	 */
	pw = getpwnam("operator");

	if (pw != NULL)
		cuid = pw->pw_uid;

	pw = getpwnam("nobody");

	if (pw != NULL)
		puid = pw->pw_uid;

	if (cuid == 0 || puid == 0 || cuid == puid)
		atf_tc_fail("getpwnam(3) failed");

	ppid = fork();

	if (ppid < 0)
		_exit(EXIT_FAILURE);

	if (ppid == 0) {

		cpid = fork();

		if (cpid < 0)
			_exit(EXIT_FAILURE);

		if (cpid == 0) {

			if (setuid(cuid) < 0)
				_exit(EXIT_FAILURE);
			else {
				(void)sleep(1);
			}

			_exit(EXIT_SUCCESS);
		}

		/*
		 * Try to kill the child after having
		 * set the real and effective UID.
		 */
		if (setuid(puid) != 0)
			_exit(EXIT_FAILURE);

		errno = 0;

		if (kill(cpid, SIGKILL) == 0)
			_exit(EPERM);

		if (errno != EPERM)
			_exit(EPERM);

		(void)waitpid(cpid, &sta, 0);

		_exit(EXIT_SUCCESS);
	}

	(void)waitpid(ppid, &sta, 0);

	if (WIFEXITED(sta) == 0 || WEXITSTATUS(sta) == EPERM)
		atf_tc_fail("killed a process of another user");

	if (WIFEXITED(sta) == 0 || WEXITSTATUS(sta) != EXIT_SUCCESS)
		atf_tc_fail("unknown error from kill(2)");
}

ATF_TC(kill_pgrp_neg);
ATF_TC_HEAD(kill_pgrp_neg, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test kill(2) with process group, #2");
}

ATF_TC_BODY(kill_pgrp_neg, tc)
{
	const int maxiter = 3;
	pid_t cpid, ppid;
	int i, sta;

	ppid = fork();
	ATF_REQUIRE(ppid >= 0);

	if (ppid == 0) {

		ATF_REQUIRE(setpgid(0, 0) == 0);

		for (i = 0; i < maxiter; i++) {

			cpid = fork();
			ATF_REQUIRE(cpid >= 0);

			if (cpid == 0)
				pause();
		}

		/*
		 * Test the variant of killpg(3); if the process number
		 * is negative but not -1, the signal should be sent to
		 * all processes whose process group ID is equal to the
		 * absolute value of the process number.
		 */
		ATF_REQUIRE(kill(-getpgrp(), SIGKILL) == 0);

		(void)sleep(1);

		_exit(EXIT_SUCCESS);
	}

	(void)waitpid(ppid, &sta, 0);

	if (WIFSIGNALED(sta) == 0 || WTERMSIG(sta) != SIGKILL)
		atf_tc_fail("failed to kill(2) a process group");
}

ATF_TC(kill_pgrp_zero);
ATF_TC_HEAD(kill_pgrp_zero, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test kill(2) with process group, #1");
}

ATF_TC_BODY(kill_pgrp_zero, tc)
{
	const int maxiter = 3;
	pid_t cpid, ppid;
	int i, sta;

	ppid = fork();
	ATF_REQUIRE(ppid >= 0);

	if (ppid == 0) {

		ATF_REQUIRE(setpgid(0, 0) == 0);

		for (i = 0; i < maxiter; i++) {

			cpid = fork();
			ATF_REQUIRE(cpid >= 0);

			if (cpid == 0)
				pause();
		}

		/*
		 * If the supplied process number is zero,
		 * the signal should be sent to all processes
		 * under the current process group.
		 */
		ATF_REQUIRE(kill(0, SIGKILL) == 0);

		(void)sleep(1);

		_exit(EXIT_SUCCESS);
	}

	(void)waitpid(ppid, &sta, 0);

	if (WIFSIGNALED(sta) == 0 || WTERMSIG(sta) != SIGKILL)
		atf_tc_fail("failed to kill(2) a process group");
}

ATF_TC(kill_int_min);
ATF_TC_HEAD(kill_int_min, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test kill(INT_MIN) fails with ESRCH");
}

ATF_TC_BODY(kill_int_min, tc)
{

	ATF_CHECK_ERRNO(ESRCH, kill(INT_MIN, 0));
}

/*
 * A group whose members the caller may not signal: EPERM, not ESRCH
 * (POSIX kill(), "[EPERM] The process does not have permission to
 * send the signal to any receiving process").
 */
ATF_TC(kill_pgrp_eperm);
ATF_TC_HEAD(kill_pgrp_eperm, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "kill(-pgid) with no permission for any member gives EPERM");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(kill_pgrp_eperm, tc)
{
	struct passwd *pw;
	pid_t leader, sender;
	int sta;

	pw = getpwnam("nobody");
	ATF_REQUIRE(pw != NULL && pw->pw_uid != 0);

	leader = fork();
	ATF_REQUIRE(leader >= 0);
	if (leader == 0) {
		if (setpgid(0, 0) != 0)
			_exit(EXIT_FAILURE);
		pause();
		_exit(EXIT_SUCCESS);
	}
	/* Make sure the group exists before it is signalled. */
	(void)setpgid(leader, leader);

	sender = fork();
	ATF_REQUIRE(sender >= 0);
	if (sender == 0) {
		if (setgid(pw->pw_gid) != 0 || setuid(pw->pw_uid) != 0)
			_exit(1);
		errno = 0;
		if (kill(-leader, 0) != -1 || errno != EPERM)
			_exit(2);
		errno = 0;
		if (kill(-leader, SIGKILL) != -1 || errno != EPERM)
			_exit(3);
		_exit(EXIT_SUCCESS);
	}
	ATF_REQUIRE(waitpid(sender, &sta, 0) == sender);
	ATF_REQUIRE(kill(leader, SIGKILL) == 0);
	(void)waitpid(leader, NULL, 0);
	ATF_REQUIRE_MSG(WIFEXITED(sta), "sender died");
	ATF_CHECK_EQ_MSG(WEXITSTATUS(sta), 0,
	    "step %d: expected EPERM", WEXITSTATUS(sta));

	/* A group that does not exist stays ESRCH. */
	ATF_CHECK_ERRNO(ESRCH, kill(-leader, 0) == -1);
}

static volatile sig_atomic_t siuid_seen = -1;

static void
siuid_handler(int signo, siginfo_t *si, void *ctx)
{

	siuid_seen = (sig_atomic_t)si->si_uid;
}

/*
 * si_uid is the real user ID of the sender (POSIX <signal.h>), for
 * kill() and for sigqueue() alike.
 */
ATF_TC(kill_siginfo_real_uid);
ATF_TC_HEAD(kill_siginfo_real_uid, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "si_uid carries the real user ID of the sender");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(kill_siginfo_real_uid, tc)
{
	struct sigaction sa;
	struct passwd *pw;
	sigset_t set, old;
	pid_t me, sender;
	int sta, round;

	pw = getpwnam("nobody");
	ATF_REQUIRE(pw != NULL && pw->pw_uid != 0);

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = siuid_handler;
	sa.sa_flags = SA_SIGINFO;
	ATF_REQUIRE(sigaction(SIGUSR1, &sa, NULL) == 0);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, &old) == 0);
	me = getpid();

	for (round = 0; round < 2; round++) {
		siuid_seen = -1;
		sender = fork();
		ATF_REQUIRE(sender >= 0);
		if (sender == 0) {
			/* Real ID root, effective ID nobody. */
			if (seteuid(pw->pw_uid) != 0)
				_exit(1);
			if (round == 0 ? kill(me, SIGUSR1) != 0 :
			    sigqueue(me, SIGUSR1, (union sigval){0}) != 0)
				_exit(2);
			_exit(0);
		}
		ATF_REQUIRE(waitpid(sender, &sta, 0) == sender);
		ATF_REQUIRE_MSG(WIFEXITED(sta) && WEXITSTATUS(sta) == 0,
		    "sender failed: %d", sta);
		sigsuspend(&old);
		ATF_CHECK_EQ_MSG(siuid_seen, 0, "%s: si_uid %d, expected 0",
		    round == 0 ? "kill" : "sigqueue", (int)siuid_seen);
	}
}

/*
 * POSIX kill(): "the real or effective user ID of the sending process
 * shall match the real or saved set-user-ID of the receiving process".
 * The receiver's effective user ID alone gives no permission; its
 * saved set-user-ID does.
 */
static pid_t
spawn_with_ids(uid_t r, uid_t e, uid_t s)
{
	int fds[2];
	pid_t pid;
	char c;

	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		close(fds[0]);
		if (setresuid(r, e, s) != 0)
			_exit(1);
		(void)write(fds[1], "x", 1);
		for (;;)
			pause();
	}
	close(fds[1]);
	ATF_REQUIRE(read(fds[0], &c, 1) == 1);
	close(fds[0]);
	return pid;
}

ATF_TC(kill_saved_uid);
ATF_TC_HEAD(kill_saved_uid, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "kill permission uses the receiver's real and saved user IDs");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(kill_saved_uid, tc)
{
	struct passwd *pw;
	pid_t eonly, saved, sender;
	uid_t nobody, other = 1;
	int st;

	pw = getpwnam("nobody");
	ATF_REQUIRE(pw != NULL);
	nobody = pw->pw_uid;
	ATF_REQUIRE(nobody != other);

	eonly = spawn_with_ids(other, nobody, other);
	saved = spawn_with_ids(other, other, nobody);

	ATF_REQUIRE((sender = fork()) != -1);
	if (sender == 0) {
		if (setuid(nobody) != 0)
			_exit(10);
		errno = 0;
		if (kill(eonly, 0) != -1 || errno != EPERM)
			_exit(11);
		if (kill(saved, 0) != 0)
			_exit(12);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(sender, &st, 0) == sender);
	kill(eonly, SIGKILL);
	kill(saved, SIGKILL);
	(void)waitpid(eonly, NULL, 0);
	(void)waitpid(saved, NULL, 0);
	ATF_REQUIRE(WIFEXITED(st));
	ATF_CHECK_MSG(WEXITSTATUS(st) != 11,
	    "receiver's effective user ID alone allowed the signal");
	ATF_CHECK_MSG(WEXITSTATUS(st) != 12,
	    "receiver's saved set-user-ID did not allow the signal");
	ATF_CHECK_EQ(WEXITSTATUS(st), 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, kill_basic);
	ATF_TP_ADD_TC(tp, kill_err);
	ATF_TP_ADD_TC(tp, kill_perm);
	ATF_TP_ADD_TC(tp, kill_pgrp_neg);
	ATF_TP_ADD_TC(tp, kill_pgrp_zero);
	ATF_TP_ADD_TC(tp, kill_int_min);
	ATF_TP_ADD_TC(tp, kill_pgrp_eperm);
	ATF_TP_ADD_TC(tp, kill_siginfo_real_uid);
	ATF_TP_ADD_TC(tp, kill_saved_uid);

	return atf_no_error();
}
