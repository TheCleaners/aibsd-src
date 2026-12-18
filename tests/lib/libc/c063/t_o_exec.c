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
 * O_EXEC is an access mode of its own (POSIX): it needs execute
 * permission only, gives a descriptor that cannot be read, fails on
 * directories, and shows in F_GETFL under O_ACCMODE.
 */

#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#define PROG	"prog"

/* An executable copy of /bin/echo with the given mode. */
static void
make_prog(mode_t mode)
{
	char buf[8192];
	ssize_t n;
	int in, out;

	ATF_REQUIRE((in = open("/bin/echo", O_RDONLY)) != -1);
	ATF_REQUIRE((out = open(PROG, O_WRONLY | O_CREAT | O_EXCL, 0700))
	    != -1);
	while ((n = read(in, buf, sizeof(buf))) > 0)
		ATF_REQUIRE(write(out, buf, (size_t)n) == n);
	ATF_REQUIRE(n == 0);
	ATF_REQUIRE(close(in) == 0);
	ATF_REQUIRE(close(out) == 0);
	ATF_REQUIRE(chmod(PROG, mode) == 0);
}

/* The descriptor is exec-only: O_EXEC in F_GETFL, no reading. */
static void
check_exec_only(int fd)
{
	char c;
	int fl;

	ATF_REQUIRE((fl = fcntl(fd, F_GETFL)) != -1);
	ATF_CHECK_EQ(fl & O_ACCMODE, O_EXEC);
	ATF_CHECK_ERRNO(EBADF, read(fd, &c, 1) == -1);
	ATF_CHECK_ERRNO(EACCES,
	    mmap(NULL, 1, PROT_READ, MAP_SHARED, fd, 0) == MAP_FAILED);
}

ATF_TC(o_exec_mode);
ATF_TC_HEAD(o_exec_mode, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_EXEC gives an exec-only descriptor that fexecve runs");
}
ATF_TC_BODY(o_exec_mode, tc)
{
	char *const argv[] = { __UNCONST("echo"), NULL };
	pid_t pid;
	int fd, st;

	make_prog(0755);
	ATF_REQUIRE((fd = open(PROG, O_EXEC)) != -1);
	check_exec_only(fd);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		fexecve(fd, argv, NULL);
		_exit(127);
	}
	ATF_REQUIRE(waitpid(pid, &st, 0) == pid);
	ATF_CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(o_exec_noread);
ATF_TC_HEAD(o_exec_noread, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_EXEC opens a file with execute but no read permission");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_exec_noread, tc)
{
	char *const argv[] = { __UNCONST("echo"), NULL };
	pid_t pid;
	int fd, st;

	make_prog(0111);
	ATF_CHECK_ERRNO(EACCES, open(PROG, O_RDONLY) == -1);
	ATF_REQUIRE((fd = open(PROG, O_EXEC)) != -1);
	check_exec_only(fd);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		fexecve(fd, argv, NULL);
		_exit(127);
	}
	ATF_REQUIRE(waitpid(pid, &st, 0) == pid);
	ATF_CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
	ATF_REQUIRE(close(fd) == 0);

	/* and no execute permission means no O_EXEC */
	ATF_REQUIRE(chmod(PROG, 0644) == 0);
	ATF_CHECK_ERRNO(EACCES, open(PROG, O_EXEC) == -1);
}

ATF_TC(o_exec_dir);
ATF_TC_HEAD(o_exec_dir, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_EXEC on a directory fails with EISDIR");
}
ATF_TC_BODY(o_exec_dir, tc)
{

	ATF_REQUIRE(mkdir("dir", 0755) == 0);
	ATF_CHECK_ERRNO(EISDIR, open("dir", O_EXEC) == -1);
	ATF_CHECK_ERRNO(EISDIR, open("dir", O_EXEC | O_DIRECTORY) == -1);
}

ATF_TC(o_exec_one_mode);
ATF_TC_HEAD(o_exec_one_mode, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_EXEC and O_SEARCH do not combine with other access modes");
}
ATF_TC_BODY(o_exec_one_mode, tc)
{

	make_prog(0755);
	ATF_REQUIRE(mkdir("dir", 0755) == 0);
	ATF_CHECK_ERRNO(EINVAL, open(PROG, O_EXEC | O_WRONLY) == -1);
	ATF_CHECK_ERRNO(EINVAL, open(PROG, O_EXEC | O_RDWR) == -1);
	ATF_CHECK_ERRNO(EINVAL, open(PROG, O_EXEC | O_SEARCH) == -1);
	ATF_CHECK_ERRNO(EINVAL, open("dir", O_SEARCH | O_WRONLY) == -1);
	ATF_CHECK_ERRNO(EINVAL, open("dir", O_SEARCH | O_RDWR) == -1);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, o_exec_mode);
	ATF_TP_ADD_TC(tp, o_exec_noread);
	ATF_TP_ADD_TC(tp, o_exec_dir);
	ATF_TP_ADD_TC(tp, o_exec_one_mode);
	return atf_no_error();
}
