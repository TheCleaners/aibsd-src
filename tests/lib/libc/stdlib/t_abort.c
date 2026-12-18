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

/*
 * abort() flushes open output streams, but must never block doing so:
 * a stream held by another thread, or by the aborting thread itself
 * (abort from a signal handler that interrupted a stdio call), is
 * skipped.
 */

#include <sys/resource.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Parent: wait for the child up to 10 s; it must die by SIGABRT. */
static void
expect_abort(pid_t pid)
{
	struct timespec ts = { 0, 10 * 1000 * 1000 };
	int status, i;
	pid_t r;

	for (i = 0; i < 1000; i++) {
		r = waitpid(pid, &status, WNOHANG);
		ATF_REQUIRE_MSG(r != -1, "waitpid: %s", strerror(errno));
		if (r == pid)
			break;
		nanosleep(&ts, NULL);
	}
	if (i == 1000) {
		kill(pid, SIGKILL);
		waitpid(pid, &status, 0);
		atf_tc_fail("abort hung");
	}
	ATF_REQUIRE_MSG(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT,
	    "child status %#x, not killed by SIGABRT", status);
}

/* Read the pipe to EOF. */
static size_t
drain(int fd, char *buf, size_t len)
{
	size_t n = 0;
	ssize_t r;

	while (n < len - 1 && (r = read(fd, buf + n, len - 1 - n)) > 0)
		n += (size_t)r;
	buf[n] = '\0';
	return n;
}

static void
child_setup(void)
{
	struct rlimit rl = { 0, 0 };

	(void)setrlimit(RLIMIT_CORE, &rl);
}

ATF_TC(abort_flushes);
ATF_TC_HEAD(abort_flushes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "abort writes out buffered stream output");
}
ATF_TC_BODY(abort_flushes, tc)
{
	char buf[64];
	int fds[2];
	pid_t pid;

	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		FILE *f;

		child_setup();
		close(fds[0]);
		if ((f = fdopen(fds[1], "w")) == NULL)
			_exit(1);
		setvbuf(f, NULL, _IOFBF, BUFSIZ);
		fputs("buffered", f);
		abort();
	}
	close(fds[1]);
	drain(fds[0], buf, sizeof buf);
	close(fds[0]);
	expect_abort(pid);
	ATF_CHECK_STREQ(buf, "buffered");
}

static pthread_mutex_t held_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t held_cv = PTHREAD_COND_INITIALIZER;
static int held;

static void *
hold_stream(void *arg)
{
	FILE *f = arg;

	flockfile(f);
	pthread_mutex_lock(&held_mtx);
	held = 1;
	pthread_cond_signal(&held_cv);
	pthread_mutex_unlock(&held_mtx);
	for (;;)
		pause();
	/* NOTREACHED */
	return NULL;
}

ATF_TC(abort_other_thread_holds);
ATF_TC_HEAD(abort_other_thread_holds, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "abort does not wait for a stream another thread holds, "
	    "and still flushes the others");
}
ATF_TC_BODY(abort_other_thread_holds, tc)
{
	char buf[64];
	int lfds[2], fds[2];
	pid_t pid;

	ATF_REQUIRE(pipe(lfds) == 0);
	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		pthread_t t;
		FILE *locked, *f;

		child_setup();
		close(fds[0]);
		close(lfds[0]);
		if ((locked = fdopen(lfds[1], "w")) == NULL ||
		    (f = fdopen(fds[1], "w")) == NULL)
			_exit(1);
		setvbuf(locked, NULL, _IOFBF, BUFSIZ);
		setvbuf(f, NULL, _IOFBF, BUFSIZ);
		fputs("held", locked);
		fputs("free", f);
		if (pthread_create(&t, NULL, hold_stream, locked) != 0)
			_exit(1);
		pthread_mutex_lock(&held_mtx);
		while (!held)
			pthread_cond_wait(&held_cv, &held_mtx);
		pthread_mutex_unlock(&held_mtx);
		abort();
	}
	close(fds[1]);
	close(lfds[1]);
	drain(fds[0], buf, sizeof buf);
	expect_abort(pid);
	ATF_CHECK_STREQ(buf, "free");
	drain(lfds[0], buf, sizeof buf);
	ATF_CHECK_STREQ(buf, "");
	close(fds[0]);
	close(lfds[0]);
}

static int report_fd;

static void
on_alarm(int sig)
{

	(void)sig;
	abort();
}

/* Write hook: records each call, then is interrupted by abort. */
static ssize_t
hook_write(void *cookie, const void *buf, size_t len)
{

	(void)cookie;
	(void)buf;
	(void)write(report_fd, "W", 1);
	raise(SIGALRM);
	return (ssize_t)len;
}

static void *
idle(void *arg)
{

	for (;;)
		pause();
	/* NOTREACHED */
	return arg;
}

ATF_TC(abort_inside_stdio_call);
ATF_TC_HEAD(abort_inside_stdio_call, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "abort from a handler that interrupted a write on the same "
	    "thread does not re-enter the half-done stream");
}
ATF_TC_BODY(abort_inside_stdio_call, tc)
{
	char buf[64];
	int fds[2];
	pid_t pid;

	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		pthread_t t;
		FILE *f;

		child_setup();
		close(fds[0]);
		report_fd = fds[1];
		/* stdio locks only once the process has threads */
		if (pthread_create(&t, NULL, idle, NULL) != 0)
			_exit(1);
		signal(SIGALRM, on_alarm);
		if ((f = fwopen2(NULL, hook_write)) == NULL)
			_exit(1);
		setvbuf(f, NULL, _IOFBF, BUFSIZ);
		fputs("data", f);
		fflush(f);
		_exit(1);
	}
	close(fds[1]);
	drain(fds[0], buf, sizeof buf);
	close(fds[0]);
	expect_abort(pid);
	ATF_CHECK_STREQ_MSG(buf, "W",
	    "write hook ran %zu times, expected once", strlen(buf));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, abort_flushes);
	ATF_TP_ADD_TC(tp, abort_other_thread_holds);
	ATF_TP_ADD_TC(tp, abort_inside_stdio_call);
	return atf_no_error();
}
