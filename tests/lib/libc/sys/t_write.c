/* $NetBSD: t_write.c,v 1.7 2019/07/16 17:29:18 martin Exp $ */

/*-
 * Copyright (c) 2001, 2008 The NetBSD Foundation, Inc.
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
__COPYRIGHT("@(#) Copyright (c) 2008\
 The NetBSD Foundation, inc. All rights reserved.");
__RCSID("$NetBSD: t_write.c,v 1.7 2019/07/16 17:29:18 martin Exp $");

#include <sys/uio.h>
#include <sys/mman.h>
#include <sys/resource.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <limits.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <paths.h>

static void		 sighandler(int);

static bool		 fail = false;
static const char	*path = "write";

static void
sighandler(int signo __unused)
{
	fail = false;
}

ATF_TC_WITH_CLEANUP(write_err);
ATF_TC_HEAD(write_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks errors from write(2)");
}

ATF_TC_BODY(write_err, tc)
{
	char rbuf[3] = { 'a', 'b', 'c' };
	char wbuf[3] = { 'x', 'y', 'z' };
	int fd;

	errno = 0;
	ATF_REQUIRE_ERRNO(EBADF, write(-1, wbuf, sizeof(wbuf)) == -1);

	fd = open(path, O_RDWR | O_CREAT, 0600);

	if (fd >= 0) {

		errno = 0;
		ATF_REQUIRE_ERRNO(0, write(fd, wbuf, 3) == 3);

		errno = 0;
		ATF_REQUIRE_ERRNO(EINVAL, write(fd, wbuf, SIZE_MAX) == -1);

		errno = 0;
		ATF_REQUIRE_ERRNO(EFAULT, write(fd, (void *)-1, 1) == -1);

		/*
		 * Check that the above bogus write(2)
		 * calls did not corrupt the file.
		 */
		ATF_REQUIRE(lseek(fd, 0, SEEK_SET) == 0);
		ATF_REQUIRE(read(fd, rbuf, 3) == 3);
		ATF_REQUIRE(memcmp(rbuf, wbuf, 3) == 0);

		(void)close(fd);
		(void)unlink(path);
	}
}

ATF_TC_CLEANUP(write_err, tc)
{
	(void)unlink(path);
}

ATF_TC(write_pipe);
ATF_TC_HEAD(write_pipe, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks for EPIPE from write(2)");
}

ATF_TC_BODY(write_pipe, tc)
{
	int fds[2];

	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE(signal(SIGPIPE, sighandler) == 0);

	ATF_REQUIRE(write(fds[1], "x", 1) != -1);
	ATF_REQUIRE(close(fds[0]) == 0);

	errno = 0;
	fail = true;

	if (write(fds[1], "x", 1) != -1 || errno != EPIPE)
		atf_tc_fail_nonfatal("expected EPIPE but write(2) succeeded");

	ATF_REQUIRE(close(fds[1]) == 0);

	if (fail != false)
		atf_tc_fail_nonfatal("SIGPIPE was not raised");
}

ATF_TC_WITH_CLEANUP(write_pos);
ATF_TC_HEAD(write_pos, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks that write(2) "
	    "updates the file position");
}

ATF_TC_BODY(write_pos, tc)
{
	const size_t n = 123;
	size_t i;
	int fd;

	fd = open(path, O_RDWR | O_CREAT, 0600);
	ATF_REQUIRE(fd >= 0);

	for (i = 0; i < n; i++) {
		ATF_REQUIRE(write(fd, "x", 1) == 1);
		ATF_REQUIRE(lseek(fd, 0, SEEK_CUR) == (off_t)(i + 1));
	}

	ATF_REQUIRE(close(fd) == 0);
	ATF_REQUIRE(unlink(path) == 0);
}

ATF_TC_CLEANUP(write_pos, tc)
{
	(void)unlink(path);
}

ATF_TC_WITH_CLEANUP(write_ret);
ATF_TC_HEAD(write_ret, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks return values from write(2)");
}

ATF_TC_BODY(write_ret, tc)
{
	const size_t n = 99;
	char buf[123];
	size_t i, j;
	int fd;

	fd = open(path, O_WRONLY | O_CREAT, 0600);
	ATF_REQUIRE(fd >= 0);

	(void)memset(buf, 'x', sizeof(buf));

	for (i = j = 0; i < n; i++)
		j += write(fd, buf, sizeof(buf));

	if (j != n * 123)
		atf_tc_fail("inconsistent return values from write(2)");

	(void)close(fd);
	(void)unlink(path);
}

ATF_TC_CLEANUP(write_ret, tc)
{
	(void)unlink(path);
}

ATF_TC(writev_iovmax);
ATF_TC_HEAD(writev_iovmax, tc)
{
	atf_tc_set_md_var(tc, "timeout", "10");
	atf_tc_set_md_var(tc, "descr",
	    "Checks that file descriptor is properly FILE_UNUSE()d "
	    "when iovcnt is greater than IOV_MAX");
}

ATF_TC_BODY(writev_iovmax, tc)
{
	ssize_t retval;

	(void)printf("Calling writev(2, NULL, IOV_MAX + 1)...\n");

	errno = 0;
	retval = writev(2, NULL, IOV_MAX + 1);

	ATF_REQUIRE_EQ_MSG(retval, -1, "got: %zd", retval);
	ATF_REQUIRE_EQ_MSG(errno, EINVAL, "got: %s", strerror(errno));
}

ATF_TC(write_fault);

ATF_TC_HEAD(write_fault, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Check that writing to non-permitted space returns EFAULT");
}

#define SIZE 8192

ATF_TC_BODY(write_fault, tc)
{
	int fd[2];
	ATF_REQUIRE(pipe(fd) != -1);
	// Can't use /dev/null cause it doesn't access the buffer.

	void *map = mmap(NULL, SIZE, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);  
	ATF_REQUIRE(map != MAP_FAILED);

	ssize_t retval = write(fd[1], map, SIZE); 

	ATF_REQUIRE_EQ_MSG(retval, -1, "got: %zd", retval);
	ATF_REQUIRE_EQ_MSG(errno, EFAULT, "got: %s", strerror(errno));

	munmap(map, SIZE);
	close(fd[0]);         
	close(fd[1]);         
}

ATF_TC(read_fault);

ATF_TC_HEAD(read_fault, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Check that reading from non-permitted space returns EFAULT");
}

ATF_TC_BODY(read_fault, tc)
{
	int fd = open(_PATH_DEVZERO, O_RDONLY);
	ATF_REQUIRE(fd != -1);

	void *map = mmap(NULL, SIZE, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);  
	ATF_REQUIRE(map != MAP_FAILED);

	ssize_t retval = read(fd, map, SIZE); 

	ATF_REQUIRE_EQ_MSG(retval, -1, "got: %zd", retval);
	ATF_REQUIRE_EQ_MSG(errno, EFAULT, "got: %s", strerror(errno));

	munmap(map, SIZE);
	close(fd);         
}

ATF_TC_WITH_CLEANUP(pwrite_append);
ATF_TC_HEAD(pwrite_append, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "with O_APPEND, write(2) appends and pwrite(2) writes where it "
	    "is told (POSIX: regardless of whether O_APPEND is set)");
}
ATF_TC_BODY(pwrite_append, tc)
{
	char buf[3];
	int fd;

	ATF_REQUIRE((fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_APPEND,
	    0600)) != -1);
	ATF_REQUIRE_EQ(write(fd, "ab", 2), 2);
	ATF_REQUIRE_EQ(pwrite(fd, "X", 1, 0), 1);
	ATF_REQUIRE_EQ(pread(fd, buf, 3, 0), 2);
	ATF_CHECK(memcmp(buf, "Xb", 2) == 0);
	ATF_REQUIRE_EQ(write(fd, "c", 1), 1);
	ATF_REQUIRE_EQ(pread(fd, buf, 3, 0), 3);
	ATF_CHECK(memcmp(buf, "Xbc", 3) == 0);
	ATF_REQUIRE(close(fd) == 0);
}
ATF_TC_CLEANUP(pwrite_append, tc)
{
	(void)unlink(path);
}

ATF_TC_WITH_CLEANUP(write_past_4g);
ATF_TC_HEAD(write_past_4g, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "writes across and past 2^32 bytes are whole, with no file "
	    "size limit (32-bit kernels too)");
}
ATF_TC_BODY(write_past_4g, tc)
{
	char buf[8192] = { 0 };
	struct rlimit rl;
	long bits;
	ssize_t n;
	int fd;

	/* No file size limit below what the case writes. */
	ATF_REQUIRE(getrlimit(RLIMIT_FSIZE, &rl) == 0);
	rl.rlim_cur = rl.rlim_max;
	ATF_REQUIRE(setrlimit(RLIMIT_FSIZE, &rl) == 0);
	if (rl.rlim_cur != RLIM_INFINITY && rl.rlim_cur < 0x200002000ULL)
		atf_tc_skip("RLIMIT_FSIZE hard limit %ju",
		    (uintmax_t)rl.rlim_cur);

	ATF_REQUIRE((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600)) !=
	    -1);
	bits = fpathconf(fd, _PC_FILESIZEBITS);
	n = pwrite(fd, buf, sizeof(buf), 0xfffff000LL);
	if (n == -1 && errno == ENOSPC) {
		/* tmpfs charges a file's whole size, holes included */
		(void)close(fd);
		atf_tc_skip("no room for an 8 GiB sparse file here: %s",
		    strerror(errno));
	}
	/*
	 * EFBIG only where the file system cannot hold such a file: with
	 * no limit, EFBIG is the very failure this case looks for.
	 */
	if (n == -1 && errno == EFBIG && bits != -1 && bits <= 33) {
		(void)close(fd);
		atf_tc_skip("file system holds files of %ld bits", bits);
	}
	ATF_CHECK_EQ(n, (ssize_t)sizeof(buf));
	ATF_CHECK_EQ(pwrite(fd, buf, 1, 0xffffffffLL), 1);
	ATF_CHECK_EQ(pwrite(fd, buf, sizeof(buf), 0x200000000LL - 100),
	    (ssize_t)sizeof(buf));
	ATF_REQUIRE(close(fd) == 0);
}
ATF_TC_CLEANUP(write_past_4g, tc)
{
	(void)unlink(path);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, write_err);
	ATF_TP_ADD_TC(tp, write_pipe);
	ATF_TP_ADD_TC(tp, write_pos);
	ATF_TP_ADD_TC(tp, write_ret);
	ATF_TP_ADD_TC(tp, writev_iovmax);
	ATF_TP_ADD_TC(tp, write_fault);
	ATF_TP_ADD_TC(tp, read_fault);
	ATF_TP_ADD_TC(tp, pwrite_append);
	ATF_TP_ADD_TC(tp, write_past_4g);

	return atf_no_error();
}
