/* $NetBSD: t_getrusage.c,v 1.9 2024/04/12 07:16:50 gson Exp $ */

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
__RCSID("$NetBSD: t_getrusage.c,v 1.9 2024/04/12 07:16:50 gson Exp $");

#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <stdint.h>
#include <unistd.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>

static void		work(void);
static void		sighandler(int);

static const size_t	maxiter = 2000;

static void
sighandler(int signo __unused)
{
	/* Nothing. */
}

static void
work(void)
{
	size_t n = UINT16_MAX * 10;

	while (n > 0) {
#ifdef __or1k__
		 asm volatile("l.nop");	/* Do something. */
#elif defined(__ia64__)
		 asm volatile("nop 0"); /* Do something. */
#else
		 asm volatile("nop");	/* Do something. */
#endif
		 n--;
	}
}

ATF_TC(getrusage_err);
ATF_TC_HEAD(getrusage_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test error conditions");
}

ATF_TC_BODY(getrusage_err, tc)
{
	struct rusage ru;

	errno = 0;

	ATF_REQUIRE(getrusage(INT_MAX, &ru) != 0);
	ATF_REQUIRE(errno == EINVAL);

	errno = 0;

	ATF_REQUIRE(getrusage(RUSAGE_SELF, (void *)0) != 0);
	ATF_REQUIRE(errno == EFAULT);
}

ATF_TC(getrusage_sig);
ATF_TC_HEAD(getrusage_sig, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test signal count with getrusage(2)");
}

ATF_TC_BODY(getrusage_sig, tc)
{
	struct rusage ru;
	const long n = 5;
	int i;

	/*
	 * Test that signals are recorded.
	 */
	ATF_REQUIRE(signal(SIGUSR1, sighandler) != SIG_ERR);

	for (i = 0; i < n; i++)
		ATF_REQUIRE(raise(SIGUSR1) == 0);

	(void)memset(&ru, 0, sizeof(struct rusage));
	ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);

	if (n != ru.ru_nsignals)
		atf_tc_fail("getrusage(2) did not record signals");
}

ATF_TC(getrusage_maxrss);
ATF_TC_HEAD(getrusage_maxrss, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test maxrss growing with getrusage(2)");
	atf_tc_set_md_var(tc, "require.memory", "64M");
}

ATF_TC_BODY(getrusage_maxrss, tc)
{
	struct rusage ru;
	long maxrss;
	int i, fd;

#define	DUMP_FILE	"dump"

	fd = open(DUMP_FILE, O_WRONLY|O_CREAT|O_TRUNC, 0222);
	ATF_REQUIRE(fd != -1);

	(void)memset(&ru, 0, sizeof(struct rusage));
	ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);
	maxrss = ru.ru_maxrss;

#define CHUNK (1024 * 1024)
	for (i = 0; i < 40; i++) {
		void *p = malloc(CHUNK);
		memset(p, 0, CHUNK);
		write(fd, p, CHUNK);
	}
	close(fd);
	unlink(DUMP_FILE);

	ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);
	ATF_REQUIRE_MSG(maxrss < ru.ru_maxrss,
	    "maxrss: %ld, ru.ru_maxrss: %ld", maxrss, ru.ru_maxrss);
}

/*
 * A child, or a program that is executed, starts with little memory and must
 * not count what the process had before.
 */
#define	MAXRSS_BIG	(64 * 1024 * 1024)

static long
child_maxrss(bool exec)
{
	struct rusage ru;
	pid_t pid;
	char *p;
	int status;

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		if (!exec)
			_exit(0);
		if ((p = malloc(MAXRSS_BIG)) == NULL)
			_exit(1);
		explicit_memset(p, 1, MAXRSS_BIG);
		execl("/usr/bin/true", "true", (char *)NULL);
		_exit(2);
	}
	ATF_REQUIRE_EQ(wait4(pid, &status, 0, &ru), pid);
	ATF_REQUIRE_EQ(status, 0);
	return ru.ru_maxrss;
}

ATF_TC(getrusage_maxrss_fork);
ATF_TC_HEAD(getrusage_maxrss_fork, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A child doesn't start with the maxrss of its parent");
}

ATF_TC_BODY(getrusage_maxrss_fork, tc)
{
	struct rusage ru;
	long maxrss;
	char *p;

	ATF_REQUIRE((p = malloc(MAXRSS_BIG)) != NULL);
	explicit_memset(p, 1, MAXRSS_BIG);
	ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);
	ATF_REQUIRE(ru.ru_maxrss >= MAXRSS_BIG / 1024);

	maxrss = child_maxrss(false);
	ATF_CHECK_MSG(maxrss < MAXRSS_BIG / 1024 / 2, "maxrss: %ld", maxrss);
}

ATF_TC(getrusage_maxrss_exec);
ATF_TC_HEAD(getrusage_maxrss_exec, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A program doesn't start with the maxrss of the one before");
}

ATF_TC_BODY(getrusage_maxrss_exec, tc)
{
	long maxrss;

	maxrss = child_maxrss(true);
	ATF_CHECK_MSG(maxrss < MAXRSS_BIG / 1024 / 2, "maxrss: %ld", maxrss);
}

ATF_TC(getrusage_msgsnd);
ATF_TC_HEAD(getrusage_msgsnd, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test send growing with getrusage(2)");
}

ATF_TC_BODY(getrusage_msgsnd, tc)
{
	struct rusage ru;
	long msgsnd;
	int s, i;
	struct sockaddr_in sin;

	ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);
	msgsnd = ru.ru_msgsnd;

	s = socket(AF_INET, SOCK_DGRAM, 0);
	ATF_REQUIRE(s >= 0);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_len = sizeof(sin);
	sin.sin_addr.s_addr = ntohl(INADDR_LOOPBACK);
	sin.sin_port = htons(3333);

	for (i = 0; i < 10; i++)
		ATF_REQUIRE(sendto(s, &sin, sizeof(sin), 0, (void *)&sin,
			(socklen_t)sizeof(sin)) != -1);

	ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);
	ATF_REQUIRE(msgsnd + 10 == ru.ru_msgsnd);
	close(s);
}

ATF_TC(getrusage_utime_back);
ATF_TC_HEAD(getrusage_utime_back, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test bogus values from getrusage(2)");
}

ATF_TC_BODY(getrusage_utime_back, tc)
{
	struct rusage ru1, ru2;
	size_t i;

	/*
	 * Test that two consecutive calls are sane.
	 */
	atf_tc_expect_fail("PR kern/30115");

	for (i = 0; i < maxiter; i++) {

		(void)memset(&ru1, 0, sizeof(struct rusage));
		(void)memset(&ru2, 0, sizeof(struct rusage));

		work();

		ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru1) == 0);

		work();

		ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru2) == 0);

		if (timercmp(&ru2.ru_utime, &ru1.ru_utime, <) != 0)
			atf_tc_fail("user time went backwards");
	}

	atf_tc_fail("anticipated error did not occur");
}

ATF_TC(getrusage_utime_zero);
ATF_TC_HEAD(getrusage_utime_zero, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test zero utime from getrusage(2)");
}

ATF_TC_BODY(getrusage_utime_zero, tc)
{
	struct rusage ru;
	size_t i;

	/*
	 * Test that getrusage(2) does not return
	 * zero user time for the calling process.
	 *
	 * See also (duplicate) PR port-amd64/41734.
	 */
	atf_tc_expect_fail("PR kern/30115");

	for (i = 0; i < maxiter; i++) {

		work();

		(void)memset(&ru, 0, sizeof(struct rusage));

		ATF_REQUIRE(getrusage(RUSAGE_SELF, &ru) == 0);

		if (ru.ru_utime.tv_sec == 0 && ru.ru_utime.tv_usec == 0)
			atf_tc_fail("zero user time from getrusage(2)");
	}

	atf_tc_fail("anticipated error did not occur");
}

ATF_TC(getrusage_thread);
ATF_TC_HEAD(getrusage_thread, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test the usage of one thread");
}

static double
seconds(const struct rusage *ru)
{

	return (double)(ru->ru_utime.tv_sec + ru->ru_stime.tv_sec) +
	    (double)(ru->ru_utime.tv_usec + ru->ru_stime.tv_usec) / 1e6;
}

static void *
idle_thread(void *ru)
{

	ATF_REQUIRE_EQ(getrusage(RUSAGE_THREAD, ru), 0);
	return NULL;
}

ATF_TC_BODY(getrusage_thread, tc)
{
	struct rusage self, me, other;
	struct timespec ts;
	pthread_t t;
	double used;

	do {
		work();
		ATF_REQUIRE_EQ(clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts), 0);
	} while (ts.tv_sec == 0 && ts.tv_nsec < 200000000);
	ATF_REQUIRE_EQ(pthread_create(&t, NULL, idle_thread, &other), 0);
	ATF_REQUIRE_EQ(pthread_join(t, NULL), 0);

	/* What the thread has used lies between the clocks around it. */
	ATF_REQUIRE_EQ(clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts), 0);
	used = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
	ATF_REQUIRE_EQ(getrusage(RUSAGE_THREAD, &me), 0);
	ATF_CHECK_MSG(seconds(&me) >= used - 2e-6, "%f < %f", seconds(&me),
	    used);
	ATF_REQUIRE_EQ(clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts), 0);
	used = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
	ATF_CHECK_MSG(seconds(&me) <= used + 2e-6, "%f > %f", seconds(&me),
	    used);

	/*
	 * That of the process may be less than its thread's: it leaves
	 * out the share of the clock ticks that hit an interrupt.
	 */
	ATF_REQUIRE_EQ(getrusage(RUSAGE_SELF, &self), 0);
	ATF_REQUIRE_EQ(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts), 0);
	used = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
	ATF_CHECK_MSG(seconds(&self) <= used + 2e-6, "%f > %f",
	    seconds(&self), used);
	ATF_CHECK_MSG(seconds(&self) > 0, "%f", seconds(&self));

	/* The other one has done next to nothing. */
	ATF_CHECK_MSG(seconds(&other) < 0.1, "%f", seconds(&other));
	ATF_CHECK(other.ru_minflt <= self.ru_minflt);
	ATF_CHECK_EQ(other.ru_maxrss > 0, true);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, getrusage_err);
	ATF_TP_ADD_TC(tp, getrusage_sig);
	ATF_TP_ADD_TC(tp, getrusage_maxrss);
	ATF_TP_ADD_TC(tp, getrusage_maxrss_fork);
	ATF_TP_ADD_TC(tp, getrusage_maxrss_exec);
	ATF_TP_ADD_TC(tp, getrusage_msgsnd);
	ATF_TP_ADD_TC(tp, getrusage_utime_back);
	ATF_TP_ADD_TC(tp, getrusage_utime_zero);
	ATF_TP_ADD_TC(tp, getrusage_thread);

	return atf_no_error();
}
