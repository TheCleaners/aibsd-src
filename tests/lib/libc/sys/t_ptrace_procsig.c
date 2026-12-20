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

/*
 * A signal sent to a whole traced process stops it in the LWP that takes
 * the signal, and the tracer is told which LWP that is.
 */

/* PT_LWPINFO is legacy, but still reports the signal event per LWP. */
#define __LEGACY_PT_LWPINFO

#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <lwp.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int lidpipe[2];

static void *
worker(void *arg)
{
	sigset_t set;
	lwpid_t lid = _lwp_self();

	(void)arg;
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	if (pthread_sigmask(SIG_UNBLOCK, &set, NULL) != 0)
		_exit(10);
	if (write(lidpipe[1], &lid, sizeof(lid)) != sizeof(lid))
		_exit(11);
	for (;;)
		pause();
}

static void
child(void)
{
	pthread_t t;
	sigset_t set;
	lwpid_t lid;

	if (ptrace(PT_TRACE_ME, 0, NULL, 0) == -1)
		_exit(1);
	/* Only the worker can take SIGUSR1. */
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	if (pthread_sigmask(SIG_BLOCK, &set, NULL) != 0)
		_exit(2);
	if (pthread_create(&t, NULL, worker, NULL) != 0)
		_exit(3);
	/* Wait until the worker has unblocked it. */
	if (read(lidpipe[0], &lid, sizeof(lid)) != sizeof(lid))
		_exit(4);
	if (write(lidpipe[1], &lid, sizeof(lid)) != sizeof(lid))
		_exit(5);
	/* To the process, not to an LWP. */
	if (kill(getpid(), SIGUSR1) == -1)
		_exit(6);
	for (;;)
		pause();
}

ATF_TC(procsig_lwp);
ATF_TC_HEAD(procsig_lwp, tc)
{
	atf_tc_set_md_var(tc, "descr", "A signal sent to a traced process "
	    "is reported with the LWP that took it and stopped");
}
ATF_TC_BODY(procsig_lwp, tc)
{
	struct ptrace_siginfo psi;
	struct ptrace_lwpinfo pl;
	lwpid_t wlid;
	pid_t pid;
	int status, nlwp = 0, nsig = 0;

	ATF_REQUIRE(pipe(lidpipe) == 0);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		child();

	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_REQUIRE_MSG(WIFSTOPPED(status), "status %#x", status);
	ATF_REQUIRE_EQ_MSG(WSTOPSIG(status), SIGUSR1, "stopped for %d",
	    WSTOPSIG(status));
	ATF_REQUIRE(read(lidpipe[0], &wlid, sizeof(wlid)) == sizeof(wlid));

	ATF_REQUIRE(ptrace(PT_GET_SIGINFO, pid, &psi, sizeof(psi)) == 0);
	ATF_CHECK_EQ(psi.psi_siginfo.si_signo, SIGUSR1);
	ATF_CHECK_EQ(psi.psi_siginfo.si_code, SI_USER);
	ATF_CHECK_EQ_MSG(psi.psi_lwpid, wlid,
	    "signal reported for LWP %d, the worker that took it is %d",
	    (int)psi.psi_lwpid, (int)wlid);

	/* The stopped LWP is the one with the signal event. */
	memset(&pl, 0, sizeof(pl));
	for (;;) {
		ATF_REQUIRE(ptrace(PT_LWPINFO, pid, &pl, sizeof(pl)) == 0);
		if (pl.pl_lwpid == 0)
			break;
		nlwp++;
		if (pl.pl_event == PL_EVENT_SIGNAL) {
			nsig++;
			ATF_CHECK_EQ_MSG(pl.pl_lwpid, wlid,
			    "LWP %d has the signal event", (int)pl.pl_lwpid);
		}
	}
	ATF_CHECK_EQ(nlwp, 2);
	ATF_CHECK_EQ(nsig, 1);

	ATF_REQUIRE(ptrace(PT_KILL, pid, NULL, 0) == 0);
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK(WIFSIGNALED(status));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, procsig_lwp);
	return atf_no_error();
}
