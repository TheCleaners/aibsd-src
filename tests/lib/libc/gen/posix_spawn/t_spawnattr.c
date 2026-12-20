/* $NetBSD: t_spawnattr.c,v 1.7 2025/03/16 15:35:36 riastradh Exp $ */

/*-
 * Copyright (c) 2012 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Charles Zhang <charles@NetBSD.org> and
 * Martin Husemann <martin@NetBSD.org>.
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
__RCSID("$NetBSD: t_spawnattr.c,v 1.7 2025/03/16 15:35:36 riastradh Exp $");

#include <sys/param.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

static int
get_different_scheduler(void)
{
	int sched;

	/*
	 * We don't want to use SCHED_OTHER because it does not have
	 * different priorities.
	 */

	/* get current schedule policy */
	RL(sched = sched_getscheduler(0));
	switch (sched) {
	case SCHED_RR:
		return SCHED_FIFO;
	case SCHED_FIFO:
	case SCHED_OTHER:
		return SCHED_RR;
	default:
		abort();
	}
}

static int
get_different_priority(int scheduler)
{
	int min, max, new, priority;
	struct sched_param param;

	/* Get the priority range for the new scheduler */
	RL(max = sched_get_priority_max(scheduler));
	RL(min = sched_get_priority_min(scheduler));

	RL(sched_getparam(0, &param));
	priority = param.sched_priority;

	/* new schedule policy */
	for (new = min; new <= max; new++)
		if (priority != new)
			break;

	ATF_REQUIRE_MSG(priority != new, "could not find different priority");
	printf("min %d max %d for scheduler %d, returning %d\n",
	    min, max, scheduler, new);
	return new;
}

ATF_TC(t_spawnattr);
ATF_TC_HEAD(t_spawnattr, tc)
{
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "descr",
	    "Tests posix_spawn with scheduler attributes");
}
ATF_TC_BODY(t_spawnattr, tc)
{
	int pid, scheduler, child_scheduler, priority, status, pfd[2];
	char helper_arg[128];
	char * const args[] = { __UNCONST("h_spawnattr"), helper_arg, NULL };
	struct sched_param sp, child_sp;
	sigset_t sig;
	posix_spawnattr_t attr;
	char helper[FILENAME_MAX];

	/*
	 * create a pipe to control the child
	 */
	RL(pipe(pfd));
	snprintf(helper_arg, sizeof(helper_arg), "%d", pfd[0]);

	RZ(posix_spawnattr_init(&attr));

	scheduler = get_different_scheduler();
	priority = get_different_priority(scheduler);
	sp.sched_priority = priority;
	printf("using scheduler %d, priority %d\n", scheduler, priority);

	RL(sigemptyset(&sig));
	RL(sigaddset(&sig, SIGUSR1));

	RZ(posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSCHEDULER |
		POSIX_SPAWN_SETSCHEDPARAM | POSIX_SPAWN_SETPGROUP |
		POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF |
		POSIX_SPAWN_SETSIGDEF));
	RZ(posix_spawnattr_setpgroup(&attr, 0));
	RZ(posix_spawnattr_setschedparam(&attr, &sp));
	RZ(posix_spawnattr_setschedpolicy(&attr, scheduler));
	RZ(posix_spawnattr_setsigmask(&attr, &sig));
	RZ(posix_spawnattr_setsigdefault(&attr, &sig));

	snprintf(helper, sizeof(helper), "%s/h_spawnattr",
	    atf_tc_get_config_var(tc, "srcdir"));
	RZ(posix_spawn(&pid, helper, NULL, &attr, args, NULL));
	ATF_REQUIRE_MSG(pid > 0, "pid=%lld", (long long)pid);

	RL(child_scheduler = sched_getscheduler(pid));
	ATF_REQUIRE_MSG(scheduler == child_scheduler,
	    "scheduler = %d, child_scheduler = %d, pid %d, errno %d",
	    scheduler, child_scheduler, pid, errno);

	RL(sched_getparam(pid, &child_sp));
	ATF_REQUIRE_MSG(child_sp.sched_priority == sp.sched_priority,
	    "priority is: %d, but we requested: %d",
	    child_sp.sched_priority, sp.sched_priority);

	ATF_REQUIRE_MSG(pid == getpgid(pid), "child pid: %d, child pgid: %d",
	    pid, getpgid(pid));

	/* ready, let child go */
	RL(write(pfd[1], "q", 1));
	RL(close(pfd[0]));
	RL(close(pfd[1]));

	/* wait and check result from child */
	RL(waitpid(pid, &status, 0));
	ATF_REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS);

	RZ(posix_spawnattr_destroy(&attr));
}

ATF_TC(t_spawn_resetids);

ATF_TC_HEAD(t_spawn_resetids, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "posix_spawn a child and with POSIX_SPAWN_RESETIDS flag");
}

ATF_TC_BODY(t_spawn_resetids, tc)
{
	char buf[FILENAME_MAX];
	char * const args[] = {
	     __UNCONST("h_spawn"), __UNCONST("--resetids"), NULL
	};
	posix_spawnattr_t attr;
	int status;
	pid_t pid;

	RZ(posix_spawnattr_init(&attr));
	RZ(posix_spawnattr_setflags(&attr, POSIX_SPAWN_RESETIDS));

	snprintf(buf, sizeof(buf), "%s/h_spawn",
	    atf_tc_get_config_var(tc, "srcdir"));

	RZ(posix_spawn(&pid, buf, NULL, &attr, args, NULL));
	ATF_REQUIRE_MSG(pid > 0, "pid=%lld", (long long)pid);
	RL(waitpid(pid, &status, 0));
	ATF_REQUIRE_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "status=0x%x", status);

	RZ(posix_spawnattr_destroy(&attr));
}

ATF_TC(t_spawn_setsid);
ATF_TC_HEAD(t_spawn_setsid, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "POSIX_SPAWN_SETSID makes the child lead a new session and "
	    "process group (POSIX.1-2024)");
}
/*
 * Spawn cat with POSIX_SPAWN_SETSID n times; the child must lead its
 * own session and process group as soon as posix_spawn returns.
 * Returns the number of the first spawn that did not, or -1.
 */
static int
spawn_setsid_loop(int n, pid_t *badsid, pid_t *badpid)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	char *args[] = { __UNCONST("cat"), NULL };
	int pfd[2], status, i, bad = -1;
	pid_t pid, sid, pgid;

	if (posix_spawnattr_init(&attr) != 0 ||
	    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID) != 0)
		return 0;
	for (i = 0; i < n && bad < 0; i++) {
		/* cat holds still on the pipe until we close it */
		if (pipe(pfd) == -1)
			return i;
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, pfd[0], STDIN_FILENO);
		posix_spawn_file_actions_addclose(&fa, pfd[1]);
		if (posix_spawn(&pid, "/bin/cat", &fa, &attr, args,
		    NULL) != 0)
			return i;
		sid = getsid(pid);
		pgid = getpgid(pid);
		if (sid != pid || pgid != pid || sid == getsid(0)) {
			*badsid = sid;
			*badpid = pid;
			bad = i;
		}
		close(pfd[0]);
		close(pfd[1]);
		posix_spawn_file_actions_destroy(&fa);
		if (waitpid(pid, &status, 0) != pid ||
		    !WIFEXITED(status) || WEXITSTATUS(status) != 0)
			bad = bad < 0 ? i : bad;
	}
	posix_spawnattr_destroy(&attr);
	return bad;
}

ATF_TC_BODY(t_spawn_setsid, tc)
{
	posix_spawnattr_t attr;
	char *args[] = { __UNCONST("cat"), NULL };
	pid_t pid = 0, sid = 0, w[8];
	int i, status, bad;

	/*
	 * Spawners in parallel, so that a child still on its way to
	 * setsid when posix_spawn returns is seen.
	 */
	for (i = 0; i < (int)__arraycount(w); i++) {
		RL(w[i] = fork());
		if (w[i] == 0)
			_exit(spawn_setsid_loop(200, &sid, &pid) < 0 ? 0 : 1);
	}
	bad = spawn_setsid_loop(200, &sid, &pid);
	ATF_CHECK_MSG(bad < 0, "spawn %d: sid %d, pid %d", bad, sid, pid);
	for (i = 0; i < (int)__arraycount(w); i++) {
		RL(waitpid(w[i], &status, 0));
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "spawner %d saw a child outside its own session", i);
	}

	RZ(posix_spawnattr_init(&attr));
	/* with POSIX_SPAWN_SETPGROUP the result is unspecified: refused */
	RZ(posix_spawnattr_setflags(&attr,
	    POSIX_SPAWN_SETSID | POSIX_SPAWN_SETPGROUP));
	ATF_CHECK_EQ(posix_spawn(&pid, "/bin/cat", NULL, &attr, args, NULL),
	    EINVAL);

	RZ(posix_spawnattr_destroy(&attr));
}

ATF_TC(t_spawn_schedparam);
ATF_TC_HEAD(t_spawn_schedparam, tc)
{
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "descr",
	    "POSIX_SPAWN_SETSCHEDPARAM alone sets the child's priority "
	    "and leaves the caller's alone");
}
ATF_TC_BODY(t_spawn_schedparam, tc)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	char *args[] = { __UNCONST("cat"), NULL };
	struct sched_param mine, req, got;
	int min, max, pfd[2], status, policy;
	pid_t pid;

	/* a policy with priorities to tell apart, kept by the child */
	RL(min = sched_get_priority_min(SCHED_RR));
	RL(max = sched_get_priority_max(SCHED_RR));
	ATF_REQUIRE(max > min);
	mine.sched_priority = min;
	RL(sched_setscheduler(0, SCHED_RR, &mine));
	req.sched_priority = min + 1;

	RZ(posix_spawnattr_init(&attr));
	RZ(posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSCHEDPARAM));
	RZ(posix_spawnattr_setschedparam(&attr, &req));
	RL(pipe(pfd));
	RZ(posix_spawn_file_actions_init(&fa));
	RZ(posix_spawn_file_actions_adddup2(&fa, pfd[0], STDIN_FILENO));
	RZ(posix_spawn_file_actions_addclose(&fa, pfd[1]));
	RZ(posix_spawn(&pid, "/bin/cat", &fa, &attr, args, NULL));

	RL(policy = sched_getscheduler(pid));
	ATF_CHECK_EQ_MSG(policy, SCHED_RR, "child policy %d", policy);
	RL(sched_getparam(pid, &got));
	ATF_CHECK_EQ_MSG(got.sched_priority, req.sched_priority,
	    "child priority %d, requested %d", got.sched_priority,
	    req.sched_priority);

	RL(close(pfd[0]));
	RL(close(pfd[1]));
	RL(waitpid(pid, &status, 0));
	ATF_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);

	/* checked after the child is gone: nothing may land late either */
	RL(sched_getparam(0, &got));
	ATF_CHECK_EQ_MSG(got.sched_priority, mine.sched_priority,
	    "caller's priority changed to %d", got.sched_priority);

	posix_spawn_file_actions_destroy(&fa);
	RZ(posix_spawnattr_destroy(&attr));
}

ATF_TC(t_spawn_sigdef);
ATF_TC_HEAD(t_spawn_sigdef, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A signal sent as soon as posix_spawn returns takes the "
	    "default action set by POSIX_SPAWN_SETSIGDEF");
}
/*
 * Spawn cat n times with SIGUSR1 ignored by the caller and set to
 * SIG_DFL by the spawn attributes, and send SIGUSR1 at once: it must
 * kill the child.  Returns the number of the first spawn it did not
 * kill, or -1.
 */
static int
spawn_sigdef_loop(int n, int *badstatus)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	char *args[] = { __UNCONST("cat"), NULL };
	sigset_t def;
	int pfd[2], status, i;
	pid_t pid;

	sigemptyset(&def);
	sigaddset(&def, SIGUSR1);
	if (signal(SIGUSR1, SIG_IGN) == SIG_ERR ||
	    posix_spawnattr_init(&attr) != 0 ||
	    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF) != 0 ||
	    posix_spawnattr_setsigdefault(&attr, &def) != 0)
		return 0;
	for (i = 0; i < n; i++) {
		if (pipe(pfd) == -1)
			return i;
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, pfd[0], STDIN_FILENO);
		posix_spawn_file_actions_addclose(&fa, pfd[1]);
		if (posix_spawn(&pid, "/bin/cat", &fa, &attr, args,
		    NULL) != 0)
			return i;
		if (kill(pid, SIGUSR1) == -1)
			return i;
		close(pfd[0]);
		close(pfd[1]);
		posix_spawn_file_actions_destroy(&fa);
		if (waitpid(pid, &status, 0) != pid)
			return i;
		if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGUSR1) {
			*badstatus = status;
			return i;
		}
	}
	posix_spawnattr_destroy(&attr);
	return -1;
}

ATF_TC_BODY(t_spawn_sigdef, tc)
{
	pid_t w[4];
	int i, status, bad, badstatus = 0;

	/* spawners in parallel, as for t_spawn_setsid */
	for (i = 0; i < (int)__arraycount(w); i++) {
		RL(w[i] = fork());
		if (w[i] == 0)
			_exit(spawn_sigdef_loop(200, &badstatus) < 0 ? 0 : 1);
	}
	bad = spawn_sigdef_loop(200, &badstatus);
	ATF_CHECK_MSG(bad < 0, "spawn %d: status 0x%x", bad, badstatus);
	for (i = 0; i < (int)__arraycount(w); i++) {
		RL(waitpid(w[i], &status, 0));
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "spawner %d saw a child survive SIGUSR1", i);
	}
}

ATF_TC(t_spawn_pgroup);
ATF_TC_HEAD(t_spawn_pgroup, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The process group set by POSIX_SPAWN_SETPGROUP exists as soon "
	    "as posix_spawn returns");
}
/*
 * Spawn cat n times into a new process group of its own and look the
 * group up at once, as a job-control shell does before tcsetpgrp(3).
 * Returns the number of the first spawn whose group was not in place,
 * or -1.
 */
static int
spawn_pgroup_loop(int n, pid_t *badpgid)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	char *args[] = { __UNCONST("cat"), NULL };
	int pfd[2], status, i, bad = -1;
	pid_t pid, pg;

	if (posix_spawnattr_init(&attr) != 0 ||
	    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP) != 0 ||
	    posix_spawnattr_setpgroup(&attr, 0) != 0)
		return 0;
	for (i = 0; i < n && bad < 0; i++) {
		if (pipe(pfd) == -1)
			return i;
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, pfd[0], STDIN_FILENO);
		posix_spawn_file_actions_addclose(&fa, pfd[1]);
		if (posix_spawn(&pid, "/bin/cat", &fa, &attr, args,
		    NULL) != 0)
			return i;
		pg = getpgid(pid);
		if (pg != pid || killpg(pid, 0) == -1) {
			*badpgid = pg;
			bad = i;
		}
		close(pfd[0]);
		close(pfd[1]);
		posix_spawn_file_actions_destroy(&fa);
		if (waitpid(pid, &status, 0) != pid)
			return i;
	}
	posix_spawnattr_destroy(&attr);
	return bad;
}

ATF_TC_BODY(t_spawn_pgroup, tc)
{
	pid_t w[4], badpgid = 0;
	int i, status, bad;

	/* spawners in parallel, as for t_spawn_setsid */
	for (i = 0; i < (int)__arraycount(w); i++) {
		RL(w[i] = fork());
		if (w[i] == 0)
			_exit(spawn_pgroup_loop(500, &badpgid) < 0 ? 0 : 1);
	}
	bad = spawn_pgroup_loop(500, &badpgid);
	ATF_CHECK_MSG(bad < 0, "spawn %d: process group %d", bad,
	    (int)badpgid);
	for (i = 0; i < (int)__arraycount(w); i++) {
		RL(waitpid(w[i], &status, 0));
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "spawner %d saw a child outside its new group", i);
	}
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, t_spawnattr);
	ATF_TP_ADD_TC(tp, t_spawn_resetids);
	ATF_TP_ADD_TC(tp, t_spawn_setsid);
	ATF_TP_ADD_TC(tp, t_spawn_schedparam);
	ATF_TP_ADD_TC(tp, t_spawn_sigdef);
	ATF_TP_ADD_TC(tp, t_spawn_pgroup);

	return atf_no_error();
}
