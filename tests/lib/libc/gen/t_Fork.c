/*	$NetBSD$	*/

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

#include <sys/mman.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

static volatile int handlers_run;

static void prepare(void) { handlers_run |= 1; }
static void parent(void) { handlers_run |= 2; }
static void child(void) { handlers_run |= 4; }

static int
child_status(pid_t pid)
{
	int status;

	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_REQUIRE_MSG(WIFEXITED(status), "status %#x", status);
	return WEXITSTATUS(status);
}

ATF_TC_WITHOUT_HEAD(no_handlers);
ATF_TC_BODY(no_handlers, tc)
{
	pid_t pid;

	ATF_REQUIRE(pthread_atfork(prepare, parent, child) == 0);
	pid = _Fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		_exit(handlers_run == 0 ? 0 : 1);
	ATF_CHECK_EQ(handlers_run, 0);
	ATF_CHECK_EQ(child_status(pid), 0);

	/* fork() still runs them */
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0)
		_exit(handlers_run == 5 ? 0 : 1);
	ATF_CHECK_EQ(handlers_run, 3);
	ATF_CHECK_EQ(child_status(pid), 0);
}

static void *
idle(void *arg)
{

	for (;;)
		pause();
	return NULL;
}

/*
 * The child's thread must be the thread library's current thread
 * again: a robust mutex the child dies holding is reported to the
 * next owner, which needs the child's own robust list.
 */
ATF_TC_WITHOUT_HEAD(threaded_robust);
ATF_TC_BODY(threaded_robust, tc)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t *m;
	pthread_t t;
	pid_t pid;

	m = mmap(NULL, sizeof(*m), PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	ATF_REQUIRE(m != MAP_FAILED);
	ATF_REQUIRE(pthread_mutexattr_init(&ma) == 0);
	ATF_REQUIRE(pthread_mutexattr_setpshared(&ma,
	    PTHREAD_PROCESS_SHARED) == 0);
	ATF_REQUIRE(pthread_mutexattr_setrobust(&ma,
	    PTHREAD_MUTEX_ROBUST) == 0);
	ATF_REQUIRE(pthread_mutex_init(m, &ma) == 0);
	ATF_REQUIRE(pthread_create(&t, NULL, idle, NULL) == 0);

	/* the parent's thread registers its robust list */
	ATF_REQUIRE(pthread_mutex_lock(m) == 0);
	ATF_REQUIRE(pthread_mutex_unlock(m) == 0);

	pid = _Fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		if (pthread_mutex_lock(m) != 0)
			_exit(2);
		if (!pthread_equal(pthread_self(), pthread_self()))
			_exit(3);
		_exit(0);		/* dies holding it */
	}
	ATF_REQUIRE_EQ(child_status(pid), 0);
	ATF_CHECK_EQ(pthread_mutex_trylock(m), EOWNERDEAD);
}

static volatile pid_t handler_pid = -2;

static void
on_usr1(int signo)
{
	pid_t pid;

	pid = _Fork();
	if (pid == 0)
		_exit(7);
	handler_pid = pid;
}

ATF_TC_WITHOUT_HEAD(from_handler);
ATF_TC_BODY(from_handler, tc)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_usr1;
	ATF_REQUIRE(sigaction(SIGUSR1, &sa, NULL) == 0);
	ATF_REQUIRE(raise(SIGUSR1) == 0);
	ATF_REQUIRE(handler_pid > 0);
	ATF_CHECK_EQ(child_status(handler_pid), 7);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, no_handlers);
	ATF_TP_ADD_TC(tp, threaded_robust);
	ATF_TP_ADD_TC(tp, from_handler);
	return atf_no_error();
}
