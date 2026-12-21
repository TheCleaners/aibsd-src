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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/wait.h>

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#include <atf-c.h>

/*
 * POSIX setpgid(): "[ESRCH] The value of the pid argument does not
 * match the process ID of the calling process or of a child process
 * of the calling process."  A grandchild is not a child.
 */
ATF_TC(setpgid_grandchild);
ATF_TC_HEAD(setpgid_grandchild, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "setpgid on a grandchild fails with ESRCH");
}

ATF_TC_BODY(setpgid_grandchild, tc)
{
	int pfd[2];
	pid_t child, grandchild;

	ATF_REQUIRE(pipe(pfd) == 0);
	child = fork();
	ATF_REQUIRE(child >= 0);
	if (child == 0) {
		grandchild = fork();
		if (grandchild < 0)
			_exit(1);
		if (grandchild == 0) {
			pause();
			_exit(0);
		}
		(void)write(pfd[1], &grandchild, sizeof(grandchild));
		pause();
		_exit(0);
	}
	ATF_REQUIRE(read(pfd[0], &grandchild, sizeof(grandchild)) ==
	    sizeof(grandchild));

	errno = 0;
	ATF_CHECK_MSG(setpgid(grandchild, grandchild) == -1 && errno == ESRCH,
	    "setpgid on a grandchild: errno %d, expected ESRCH", errno);
	/* The child itself still may be moved. */
	ATF_CHECK(setpgid(child, child) == 0);

	(void)kill(grandchild, SIGKILL);
	(void)kill(child, SIGKILL);
	(void)waitpid(child, NULL, 0);
}

/*
 * POSIX setpgid(): "[EPERM] The process indicated by the pid argument
 * is a session leader", also when it names the group the leader is in.
 */
ATF_TC(setpgid_session_leader);
ATF_TC_HEAD(setpgid_session_leader, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "setpgid on a session leader fails with EPERM, even as a no-op");
}

ATF_TC_BODY(setpgid_session_leader, tc)
{
	pid_t child;
	int sta;

	child = fork();
	ATF_REQUIRE(child >= 0);
	if (child == 0) {
		if (setsid() == -1)
			_exit(1);
		errno = 0;
		if (setpgid(0, 0) != -1 || errno != EPERM)
			_exit(2);
		errno = 0;
		if (setpgid(0, getpid()) != -1 || errno != EPERM)
			_exit(3);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(child, &sta, 0) == child);
	ATF_REQUIRE(WIFEXITED(sta));
	ATF_CHECK_EQ_MSG(WEXITSTATUS(sta), 0, "step %d failed",
	    WEXITSTATUS(sta));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, setpgid_grandchild);
	ATF_TP_ADD_TC(tp, setpgid_session_leader);

	return atf_no_error();
}
