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
 * fchmod(2) and fchown(2) act on what the descriptor refers to: an open
 * file is changed, a descriptor without a mode or owner (a pipe, a
 * socket, a kqueue) fails with EINVAL, and one that is not open with
 * EBADF.  fchown comes in two system calls: the POSIX one (what fchown
 * means when _POSIX_C_SOURCE or _XOPEN_SOURCE is defined) lets the
 * super-user keep the set-ID bits; the older one clears the bit of each
 * ID it changes.  Both go through the file.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static int
newfile(mode_t mode)
{
	int fd;

	fd = open("file", O_RDWR | O_CREAT | O_TRUNC, 0600);
	ATF_REQUIRE(fd != -1);
	ATF_REQUIRE(fchmod(fd, mode) == 0);
	return fd;
}

static mode_t
modeof(int fd)
{
	struct stat st;

	ATF_REQUIRE(fstat(fd, &st) == 0);
	return st.st_mode & 07777;
}

ATF_TC(fchmod_file);
ATF_TC_HEAD(fchmod_file, tc)
{
	atf_tc_set_md_var(tc, "descr", "fchmod changes an open file's mode");
}
ATF_TC_BODY(fchmod_file, tc)
{
	struct stat st;
	int fd;

	fd = newfile(0640);
	ATF_CHECK_EQ(modeof(fd), 0640);
	ATF_REQUIRE(fchmod(fd, 0604) == 0);
	ATF_CHECK_EQ(modeof(fd), 0604);
	ATF_REQUIRE(stat("file", &st) == 0);
	ATF_CHECK_EQ(st.st_mode & 07777, 0604);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(fchmod_fchown_nonfile);
ATF_TC_HEAD(fchmod_fchown_nonfile, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a pipe, a socket and a kqueue have no mode or owner to change");
}
ATF_TC_BODY(fchmod_fchown_nonfile, tc)
{
	int p[2], s[2], kq, i;
	int fds[4];

	ATF_REQUIRE(pipe(p) == 0);
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, s) == 0);
	ATF_REQUIRE((kq = kqueue()) != -1);
	fds[0] = p[0];
	fds[1] = p[1];
	fds[2] = s[0];
	fds[3] = kq;
	for (i = 0; i < 4; i++) {
		errno = 0;
		ATF_CHECK_MSG(fchmod(fds[i], 0600) == -1 && errno == EINVAL,
		    "fchmod of descriptor %d: errno %d", i, errno);
		errno = 0;
		ATF_CHECK_MSG(fchown(fds[i], (uid_t)-1, (gid_t)-1) == -1 &&
		    errno == EINVAL,
		    "fchown of descriptor %d: errno %d", i, errno);
		errno = 0;
		ATF_CHECK_MSG(syscall(SYS_fchown, fds[i], -1, -1) == -1 &&
		    errno == EINVAL,
		    "old fchown of descriptor %d: errno %d", i, errno);
		errno = 0;
		ATF_CHECK_MSG(syscall(SYS___posix_fchown, fds[i], -1, -1) ==
		    -1 && errno == EINVAL,
		    "POSIX fchown of descriptor %d: errno %d", i, errno);
	}
}

ATF_TC(fchmod_fchown_badfd);
ATF_TC_HEAD(fchmod_fchown_badfd, tc)
{
	atf_tc_set_md_var(tc, "descr", "a descriptor that is not open: EBADF");
}
ATF_TC_BODY(fchmod_fchown_badfd, tc)
{
	int fd;

	fd = newfile(0600);
	ATF_REQUIRE(close(fd) == 0);
	errno = 0;
	ATF_CHECK(fchmod(fd, 0600) == -1 && errno == EBADF);
	errno = 0;
	ATF_CHECK(fchown(fd, (uid_t)-1, (gid_t)-1) == -1 && errno == EBADF);
	errno = 0;
	ATF_CHECK(syscall(SYS_fchown, fd, -1, -1) == -1 && errno == EBADF);
	errno = 0;
	ATF_CHECK(syscall(SYS___posix_fchown, fd, -1, -1) == -1 &&
	    errno == EBADF);
	errno = 0;
	ATF_CHECK(fchmod(-1, 0600) == -1 && errno == EBADF);
}

ATF_TC(fchown_setid);
ATF_TC_HEAD(fchown_setid, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the POSIX fchown keeps the super-user's set-ID bits, the older "
	    "one clears the bit of the ID it changes");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(fchown_setid, tc)
{
	int fd;

	fd = newfile(06755);
	ATF_REQUIRE_EQ(modeof(fd), 06755);
	ATF_REQUIRE(syscall(SYS___posix_fchown, fd, -1, 4242) == 0);
	ATF_CHECK_EQ(modeof(fd), 06755);

	ATF_REQUIRE(syscall(SYS_fchown, fd, -1, 4243) == 0);
	ATF_CHECK_EQ(modeof(fd), 04755);
	ATF_REQUIRE(syscall(SYS_fchown, fd, 4244, -1) == 0);
	ATF_CHECK_EQ(modeof(fd), 0755);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fchmod_file);
	ATF_TP_ADD_TC(tp, fchmod_fchown_nonfile);
	ATF_TP_ADD_TC(tp, fchmod_fchown_badfd);
	ATF_TP_ADD_TC(tp, fchown_setid);

	return atf_no_error();
}
