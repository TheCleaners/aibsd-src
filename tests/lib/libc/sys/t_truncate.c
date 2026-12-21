/* $NetBSD: t_truncate.c,v 1.3 2017/01/13 20:03:51 christos Exp $ */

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
__RCSID("$NetBSD: t_truncate.c,v 1.3 2017/01/13 20:03:51 christos Exp $");

#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/uio.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char path[] = "truncate";
static const size_t sizes[] = { 8, 16, 512, 1024, 2048, 4094, 3000, 30 };

ATF_TC_WITH_CLEANUP(ftruncate_basic);
ATF_TC_HEAD(ftruncate_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "A basic test of ftruncate(2)");
}

ATF_TC_BODY(ftruncate_basic, tc)
{
	struct stat st;
	size_t i;
	int fd;

	fd = open(path, O_RDWR | O_CREAT, 0600);
	ATF_REQUIRE(fd >= 0);

	for (i = 0; i < __arraycount(sizes); i++) {

		(void)memset(&st, 0, sizeof(struct stat));

		ATF_REQUIRE(ftruncate(fd, sizes[i]) == 0);
		ATF_REQUIRE(fstat(fd, &st) == 0);

		(void)fprintf(stderr, "truncating to %zu bytes\n", sizes[i]);

		if (sizes[i] != (size_t)st.st_size)
			atf_tc_fail("ftruncate(2) did not truncate");
	}

	(void)close(fd);
	(void)unlink(path);
}

ATF_TC_CLEANUP(ftruncate_basic, tc)
{
	(void)unlink(path);
}

ATF_TC(ftruncate_err);
ATF_TC_HEAD(ftruncate_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from ftruncate(2)");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}

ATF_TC_BODY(ftruncate_err, tc)
{
	int fd;

	fd = open("/etc/passwd", O_RDONLY, 0400);
	ATF_REQUIRE(fd >= 0);

	errno = 0;
	ATF_REQUIRE_ERRNO(EBADF, ftruncate(-1, 999) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(EINVAL, ftruncate(fd, 999) == -1);

	(void)close(fd);
}

ATF_TC_WITH_CLEANUP(truncate_basic);
ATF_TC_HEAD(truncate_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "A basic test of truncate(2)");
}

ATF_TC_BODY(truncate_basic, tc)
{
	struct stat st;
	size_t i;
	int fd;

	fd = open(path, O_RDWR | O_CREAT, 0600);
	ATF_REQUIRE(fd >= 0);

	for (i = 0; i < __arraycount(sizes); i++) {

		(void)memset(&st, 0, sizeof(struct stat));

		ATF_REQUIRE(truncate(path, sizes[i]) == 0);
		ATF_REQUIRE(fstat(fd, &st) == 0);

		(void)fprintf(stderr, "truncating to %zu bytes\n", sizes[i]);

		if (sizes[i] != (size_t)st.st_size)
			atf_tc_fail("truncate(2) did not truncate");
	}

	(void)close(fd);
	(void)unlink(path);
}

ATF_TC_CLEANUP(truncate_basic, tc)
{
	(void)unlink(path);
}

ATF_TC(truncate_err);
ATF_TC_HEAD(truncate_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from truncate(2)");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}

ATF_TC_BODY(truncate_err, tc)
{
	char buf[PATH_MAX];

	errno = 0;
	ATF_REQUIRE_ERRNO(EFAULT, truncate((void *)-1, 999) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(EISDIR, truncate("/etc", 999) == -1);

	errno = 0;
	ATF_REQUIRE_ERRNO(ENOENT, truncate("/a/b/c/d/e/f/g", 999) == -1);

	errno = 0;
	snprintf(buf, sizeof(buf), "%s/truncate_test.root_owned",
	    atf_tc_get_config_var(tc, "srcdir"));
	ATF_REQUIRE_ERRNO(EACCES, truncate(buf, 999) == -1);
}

static volatile sig_atomic_t nxfsz;

static void
on_xfsz(int signo __unused)
{

	nxfsz++;
}

ATF_TC_WITH_CLEANUP(truncate_fsize);
ATF_TC_HEAD(truncate_fsize, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks that truncate, ftruncate "
	    "and posix_fallocate respect RLIMIT_FSIZE (EFBIG, SIGXFSZ)");
}

ATF_TC_BODY(truncate_fsize, tc)
{
	struct rlimit rl;
	struct stat st;
	int fd;

	ATF_REQUIRE(signal(SIGXFSZ, on_xfsz) != SIG_ERR);
	ATF_REQUIRE((fd = open(path, O_RDWR | O_CREAT, 0600)) >= 0);
	ATF_REQUIRE(getrlimit(RLIMIT_FSIZE, &rl) == 0);
	rl.rlim_cur = 4096;
	ATF_REQUIRE(setrlimit(RLIMIT_FSIZE, &rl) == 0);

	/* Up to the limit is fine. */
	ATF_REQUIRE(ftruncate(fd, 4096) == 0);
	ATF_REQUIRE(truncate(path, 4096) == 0);
	ATF_REQUIRE_EQ(nxfsz, 0);

	errno = 0;
	ATF_REQUIRE_ERRNO(EFBIG, ftruncate(fd, 4097) == -1);
	ATF_REQUIRE_EQ(nxfsz, 1);
	ATF_REQUIRE_ERRNO(EFBIG, truncate(path, 1 << 20) == -1);
	ATF_REQUIRE_EQ(nxfsz, 2);
	ATF_REQUIRE_EQ(posix_fallocate(fd, 0, 8192), EFBIG);
	ATF_REQUIRE_EQ(nxfsz, 3);

	/* Nothing grew; shrinking still works. */
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_REQUIRE_EQ(st.st_size, 4096);
	ATF_REQUIRE(ftruncate(fd, 100) == 0);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC_CLEANUP(truncate_fsize, tc)
{
	(void)unlink(path);
}

/*
 * The limit is on growth: a file already larger than RLIMIT_FSIZE may
 * be shortened, or have space reserved within its size, as long as the
 * new size does not pass its old one.
 */
ATF_TC_WITH_CLEANUP(truncate_fsize_shrink);
ATF_TC_HEAD(truncate_fsize_shrink, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks that a file larger than "
	    "RLIMIT_FSIZE can still be shortened without EFBIG or SIGXFSZ");
}

ATF_TC_BODY(truncate_fsize_shrink, tc)
{
	struct rlimit rl;
	struct stat st;
	int fd, error;

	ATF_REQUIRE(signal(SIGXFSZ, on_xfsz) != SIG_ERR);
	ATF_REQUIRE((fd = open(path, O_RDWR | O_CREAT, 0600)) >= 0);
	ATF_REQUIRE(ftruncate(fd, 16384) == 0);
	ATF_REQUIRE(getrlimit(RLIMIT_FSIZE, &rl) == 0);
	rl.rlim_cur = 4096;
	ATF_REQUIRE(setrlimit(RLIMIT_FSIZE, &rl) == 0);

	ATF_CHECK(ftruncate(fd, 12288) == 0);
	ATF_CHECK(truncate(path, 8192) == 0);
	error = posix_fallocate(fd, 0, 8192);
	ATF_CHECK_MSG(error == 0 || error == ENOTSUP,
	    "posix_fallocate within the size: %s", strerror(error));
	ATF_CHECK_EQ(nxfsz, 0);

	/* Growing again, even below the old size, is refused. */
	errno = 0;
	ATF_CHECK_ERRNO(EFBIG, ftruncate(fd, 12288) == -1);
	ATF_CHECK_EQ(nxfsz, 1);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 8192);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC_CLEANUP(truncate_fsize_shrink, tc)
{
	(void)unlink(path);
}

/*
 * A write that passes the limit writes what fits and returns the short
 * count; only a write with no room at all fails (POSIX write()).
 */
ATF_TC_WITH_CLEANUP(write_fsize_short);
ATF_TC_HEAD(write_fsize_short, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks that a write across "
	    "RLIMIT_FSIZE is short, and only a write at the limit fails");
}

ATF_TC_BODY(write_fsize_short, tc)
{
	struct rlimit rl;
	struct stat st;
	struct iovec iov[3];
	char buf[512];
	int fd;

	memset(buf, 'x', sizeof(buf));
	ATF_REQUIRE(signal(SIGXFSZ, on_xfsz) != SIG_ERR);
	ATF_REQUIRE((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600)) >= 0);
	ATF_REQUIRE(getrlimit(RLIMIT_FSIZE, &rl) == 0);
	rl.rlim_cur = 1000;
	ATF_REQUIRE(setrlimit(RLIMIT_FSIZE, &rl) == 0);

	ATF_CHECK_EQ(write(fd, buf, 512), 512);
	ATF_CHECK_EQ(write(fd, buf, 512), 1000 - 512);
	ATF_CHECK_EQ(nxfsz, 0);
	errno = 0;
	ATF_CHECK_ERRNO(EFBIG, write(fd, buf, 1) == -1);
	ATF_CHECK_EQ(nxfsz, 1);
	ATF_CHECK_EQ(write(fd, buf, 0), 0);
	ATF_CHECK_EQ(pwrite(fd, buf, 512, 900), 100);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 1000);

	/* several buffers across the limit, and appending */
	ATF_REQUIRE(ftruncate(fd, 0) == 0);
	iov[0].iov_base = buf;
	iov[0].iov_len = 300;
	iov[1].iov_base = buf;
	iov[1].iov_len = 300;
	iov[2].iov_base = buf;
	iov[2].iov_len = 300;
	ATF_CHECK_EQ(pwritev(fd, iov, 3, 200), 800);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 1000);
	ATF_REQUIRE(ftruncate(fd, 900) == 0);
	ATF_REQUIRE(close(fd) == 0);
	ATF_REQUIRE((fd = open(path, O_WRONLY | O_APPEND)) >= 0);
	ATF_CHECK_EQ(write(fd, buf, 512), 100);
	ATF_CHECK_EQ(nxfsz, 1);
	errno = 0;
	ATF_CHECK_ERRNO(EFBIG, write(fd, buf, 1) == -1);
	ATF_CHECK_EQ(nxfsz, 2);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC_CLEANUP(write_fsize_short, tc)
{
	(void)unlink(path);
}

/*
 * SIGXFSZ is generated for the thread that made the call.  Both threads
 * block it, so it stays pending wherever it was sent: the worker sees it
 * pending; once the worker has exited, a signal sent to the thread is
 * gone with it, while one sent to the process would still be pending in
 * the thread that is left.  No handler, no sleep.
 */
static int xfsz_fd;

static void *
xfsz_grow(void *arg __unused)
{
	sigset_t pend;

	errno = 0;
	ATF_CHECK_ERRNO(EFBIG, ftruncate(xfsz_fd, 8192) == -1);
	ATF_REQUIRE(sigpending(&pend) == 0);
	return (void *)(intptr_t)sigismember(&pend, SIGXFSZ);
}

ATF_TC_WITH_CLEANUP(truncate_fsize_thread);
ATF_TC_HEAD(truncate_fsize_thread, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks that SIGXFSZ goes to the "
	    "thread that passed RLIMIT_FSIZE");
}

ATF_TC_BODY(truncate_fsize_thread, tc)
{
	struct rlimit rl;
	sigset_t set, pend;
	pthread_t t;
	void *inworker;

	sigemptyset(&set);
	sigaddset(&set, SIGXFSZ);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);
	ATF_REQUIRE(sigpending(&pend) == 0);
	ATF_REQUIRE(!sigismember(&pend, SIGXFSZ));
	ATF_REQUIRE((xfsz_fd = open(path, O_RDWR | O_CREAT, 0600)) >= 0);
	ATF_REQUIRE(getrlimit(RLIMIT_FSIZE, &rl) == 0);
	rl.rlim_cur = 4096;
	ATF_REQUIRE(setrlimit(RLIMIT_FSIZE, &rl) == 0);

	/* The new thread inherits the blocked mask. */
	ATF_REQUIRE(pthread_create(&t, NULL, xfsz_grow, NULL) == 0);
	ATF_REQUIRE(pthread_join(t, &inworker) == 0);
	ATF_CHECK_EQ_MSG((intptr_t)inworker, 1,
	    "SIGXFSZ was not pending for the calling thread");
	ATF_REQUIRE(sigpending(&pend) == 0);
	ATF_CHECK_MSG(!sigismember(&pend, SIGXFSZ),
	    "SIGXFSZ was sent to the process, not to the thread");
	ATF_REQUIRE(close(xfsz_fd) == 0);
}

ATF_TC_CLEANUP(truncate_fsize_thread, tc)
{
	(void)unlink(path);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, ftruncate_basic);
	ATF_TP_ADD_TC(tp, ftruncate_err);
	ATF_TP_ADD_TC(tp, truncate_basic);
	ATF_TP_ADD_TC(tp, truncate_err);
	ATF_TP_ADD_TC(tp, truncate_fsize);
	ATF_TP_ADD_TC(tp, truncate_fsize_shrink);
	ATF_TP_ADD_TC(tp, truncate_fsize_thread);
	ATF_TP_ADD_TC(tp, write_fsize_short);

	return atf_no_error();
}
