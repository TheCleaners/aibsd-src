/*	$NetBSD: t_openat.c,v 1.3 2017/01/10 15:13:56 christos Exp $ */

/*-
 * Copyright (c) 2012 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Emmanuel Dreyfus.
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
__RCSID("$NetBSD: t_openat.c,v 1.3 2017/01/10 15:13:56 christos Exp $");

#include <sys/param.h>
#include <sys/stat.h>
#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <paths.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define DIR "dir"
#define FILE "dir/openat"
#define BASEFILE "openat"
#define FILEERR "dir/openaterr"

ATF_TC(openat_fd);
ATF_TC_HEAD(openat_fd, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat works with fd");
}
ATF_TC_BODY(openat_fd, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY, 0)) != -1);
	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDONLY, 0)) != -1);
	ATF_REQUIRE(close(dfd) == 0);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(openat_fdcwd);
ATF_TC_HEAD(openat_fdcwd, tc)
{
	atf_tc_set_md_var(tc, "descr", 
			  "See that openat works with fd as AT_FDCWD");
}
ATF_TC_BODY(openat_fdcwd, tc)
{
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(chdir(DIR) == 0);
	ATF_REQUIRE((fd = openat(AT_FDCWD, BASEFILE, O_RDONLY, 0)) != -1);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(openat_fdcwderr);
ATF_TC_HEAD(openat_fdcwderr, tc)
{
	atf_tc_set_md_var(tc, "descr", 
		  "See that openat fails with fd as AT_FDCWD and bad path");
}
ATF_TC_BODY(openat_fdcwderr, tc)
{
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = openat(AT_FDCWD, FILEERR, O_RDONLY, 0)) == -1);
}

ATF_TC(openat_fderr1);
ATF_TC_HEAD(openat_fderr1, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat fail with bad path");
}
ATF_TC_BODY(openat_fderr1, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((dfd = open(DIR, O_RDONLY, 0)) != -1);
	ATF_REQUIRE((fd = openat(dfd, FILEERR, O_RDONLY, 0)) == -1);
	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(openat_fderr2);
ATF_TC_HEAD(openat_fderr2, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat fails with bad fdat");
}
ATF_TC_BODY(openat_fderr2, tc)
{
	int dfd;
	int fd;
	char cwd[MAXPATHLEN];

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(getcwd(cwd, MAXPATHLEN), O_RDONLY, 0)) != -1);
	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDONLY, 0)) == -1);
	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(openat_fderr3);
ATF_TC_HEAD(openat_fderr3, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat fails with fd as -1");
}
ATF_TC_BODY(openat_fderr3, tc)
{
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((fd = openat(-1, FILE, O_RDONLY, 0)) == -1);
}

ATF_TC(openat_nofollow);
ATF_TC_HEAD(openat_nofollow, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "See that open and openat with O_NOFOLLOW fail with ELOOP "
	    "when the last component is a symbolic link, as POSIX says");
}
ATF_TC_BODY(openat_nofollow, tc)
{
	int dfd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE(symlink(BASEFILE, "dir/filelink") == 0);
	ATF_REQUIRE(symlink(".", "dir/dirlink") == 0);
	ATF_REQUIRE((dfd = open(DIR, O_RDONLY|O_DIRECTORY)) != -1);

	errno = 0;
	ATF_CHECK_EQ(openat(dfd, "filelink", O_RDONLY|O_NOFOLLOW), -1);
	ATF_CHECK_EQ_MSG(errno, ELOOP, "dangling link: %s", strerror(errno));
	errno = 0;
	ATF_CHECK_EQ(openat(dfd, "dirlink", O_RDONLY|O_NOFOLLOW|O_DIRECTORY),
	    -1);
	ATF_CHECK_EQ_MSG(errno, ELOOP, "link to a directory: %s",
	    strerror(errno));
	errno = 0;
	ATF_CHECK_EQ(open("dir/dirlink", O_RDONLY|O_NOFOLLOW), -1);
	ATF_CHECK_EQ_MSG(errno, ELOOP, "open: %s", strerror(errno));
	ATF_REQUIRE(close(dfd) == 0);
}

static void
make(const char *path)
{
	int fd;

	ATF_REQUIRE((fd = open(path, O_CREAT | O_EXCL | O_WRONLY, 0644)) != -1);
	ATF_REQUIRE_EQ(close(fd), 0);
}

ATF_TC(openat_beneath);
ATF_TC_HEAD(openat_beneath, tc)
{
	atf_tc_set_md_var(tc, "descr", "O_RESOLVE_BENEATH: the path doesn't "
	    "lead out of the directory");
}
ATF_TC_BODY(openat_beneath, tc)
{
	static const struct {
		const char	*path;
		int		error;
	} t[] = {
		{ "f",			0 },
		{ ".",			0 },
		{ "a/f",		0 },
		{ "a/..",		0 },
		{ "a/../f",		0 },
		{ "a/b/../.././f",	0 },
		{ "a/up",		0 },
		{ "..",			EXDEV },
		{ "../f",		EXDEV },
		{ "../top/f",		EXDEV },
		{ "a/../../f",		EXDEV },
		{ "a/out",		EXDEV },
		{ "abs",		EXDEV },
		{ "abs/etc",		EXDEV },
		{ "/",			EXDEV },
		{ "/etc",		EXDEV },
		{ "none",		ENOENT },
		{ "f/../f",		ENOTDIR },
	};
	int dfd, fd;

	ATF_REQUIRE_EQ(mkdir("top", 0755), 0);
	ATF_REQUIRE_EQ(mkdir("top/a", 0755), 0);
	ATF_REQUIRE_EQ(mkdir("top/a/b", 0755), 0);
	make("f");
	make("top/f");
	make("top/a/f");
	ATF_REQUIRE_EQ(symlink("../f", "top/a/up"), 0);
	ATF_REQUIRE_EQ(symlink("../../f", "top/a/out"), 0);
	ATF_REQUIRE_EQ(symlink("/", "top/abs"), 0);
	ATF_REQUIRE((dfd = open("top", O_RDONLY | O_DIRECTORY)) != -1);

	for (size_t i = 0; i < __arraycount(t); i++) {
		errno = 0;
		fd = openat(dfd, t[i].path, O_RDONLY | O_RESOLVE_BENEATH);
		ATF_CHECK_MSG((fd == -1) == (t[i].error != 0) &&
		    errno == t[i].error, "%s: %d, errno %d instead of %d",
		    t[i].path, fd, errno, t[i].error);
		if (fd != -1)
			ATF_REQUIRE_EQ(close(fd), 0);
	}

	/* Nor does it create anything there. */
	ATF_CHECK_ERRNO(EXDEV, openat(dfd, "../new",
	    O_CREAT | O_WRONLY | O_RESOLVE_BENEATH, 0644) == -1);
	ATF_CHECK_ERRNO(ENOENT, access("new", F_OK) == -1);
	fd = openat(dfd, "a/../new", O_CREAT | O_WRONLY | O_RESOLVE_BENEATH,
	    0644);
	ATF_CHECK(fd != -1);
	ATF_CHECK_EQ(access("top/new", F_OK), 0);

	/* open(2): beneath the current directory. */
	ATF_CHECK(open("top/../f", O_RDONLY | O_RESOLVE_BENEATH) != -1);
	ATF_CHECK_ERRNO(EXDEV,
	    open("top/../..", O_RDONLY | O_RESOLVE_BENEATH) == -1);
}

static int movefd1, movefd2;
static volatile sig_atomic_t moving;

static void *
mover(void *cookie)
{

	while (moving) {
		if (renameat(movefd1, "b", movefd2, "b") == -1 ||
		    renameat(movefd2, "b", movefd1, "b") == -1)
			return cookie;
	}
	return NULL;
}

/*
 * Move a directory in and out while its ".." is looked up.  The file is
 * next to it only when it's outside.  Links to many "." in between give the
 * mover the time that it needs.
 */
static unsigned
escapes(int top, int flag)
{
	static const char path[] = "a/b/s/s/s/s/s/s/s/s/s/s/s/s/s/s/s/s/s/s/"
	    "s/s/../secret";
	struct timespec now, end;
	unsigned n = 0;
	int fd;

	ATF_REQUIRE_EQ(clock_gettime(CLOCK_MONOTONIC, &end), 0);
	end.tv_sec += 2;
	do {
		fd = openat(top, path, O_RDONLY | flag);
		if (fd != -1) {
			n++;
			ATF_REQUIRE_EQ(close(fd), 0);
		} else
			ATF_REQUIRE_MSG(errno == ENOENT || (flag != 0 &&
			    (errno == EAGAIN || errno == EXDEV)),
			    "errno %d", errno);
		ATF_REQUIRE_EQ(clock_gettime(CLOCK_MONOTONIC, &now), 0);
	} while (timespeccmp(&now, &end, <));
	return n;
}

static void
moves(int depth)
{
	char dots[MAXPATHLEN - 100];
	pthread_t t;
	void *failed;
	unsigned n;
	int top, fd, next;

	ATF_REQUIRE_EQ(mkdir("top", 0755), 0);
	ATF_REQUIRE_EQ(mkdir("top/a", 0755), 0);
	ATF_REQUIRE_EQ(mkdir("top/a/b", 0755), 0);
	ATF_REQUIRE((top = open("top", O_RDONLY | O_DIRECTORY)) != -1);
	ATF_REQUIRE((movefd1 = open("top/a", O_RDONLY | O_DIRECTORY)) != -1);
	ATF_REQUIRE((fd = open(".", O_RDONLY | O_DIRECTORY)) != -1);
	for (size_t i = 0; i < sizeof(dots) - 1; i++)
		dots[i] = i % 2 == 0 ? '.' : '/';
	dots[sizeof(dots) - 1] = '\0';
	ATF_REQUIRE_EQ(symlink(dots, "top/a/b/s"), 0);
	while (depth-- > 0) {
		ATF_REQUIRE_EQ(mkdirat(fd, "d", 0755), 0);
		ATF_REQUIRE((next = openat(fd, "d", O_RDONLY | O_DIRECTORY))
		    != -1);
		ATF_REQUIRE_EQ(close(fd), 0);
		fd = next;
	}
	movefd2 = fd;
	ATF_REQUIRE((fd = openat(movefd2, "secret", O_CREAT | O_WRONLY, 0644))
	    != -1);
	ATF_REQUIRE_EQ(close(fd), 0);

	moving = 1;
	ATF_REQUIRE_EQ(pthread_create(&t, NULL, mover, &top), 0);
	n = escapes(top, 0);
	printf("without the flag, %u times outside\n", n);
	n = escapes(top, O_RESOLVE_BENEATH);
	moving = 0;
	ATF_REQUIRE_EQ(pthread_join(t, &failed), 0);
	ATF_REQUIRE_MSG(failed == NULL, "renameat failed");
	ATF_CHECK_EQ_MSG(n, 0, "%u times outside", n);
}

ATF_TC(openat_beneath_moved);
ATF_TC_HEAD(openat_beneath_moved, tc)
{
	atf_tc_set_md_var(tc, "descr", "O_RESOLVE_BENEATH: not even if "
	    "somebody moves a directory out of it");
}
ATF_TC_BODY(openat_beneath_moved, tc)
{

	moves(1);
}

ATF_TC(openat_beneath_moved_deep);
ATF_TC_HEAD(openat_beneath_moved_deep, tc)
{
	atf_tc_set_md_var(tc, "descr", "O_RESOLVE_BENEATH: nor if that's "
	    "far from the root");
}
ATF_TC_BODY(openat_beneath_moved_deep, tc)
{

	moves(1000);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, openat_fd);
	ATF_TP_ADD_TC(tp, openat_fdcwd);
	ATF_TP_ADD_TC(tp, openat_fdcwderr);
	ATF_TP_ADD_TC(tp, openat_fderr1);
	ATF_TP_ADD_TC(tp, openat_fderr2);
	ATF_TP_ADD_TC(tp, openat_fderr3);
	ATF_TP_ADD_TC(tp, openat_nofollow);

	ATF_TP_ADD_TC(tp, openat_beneath);
	ATF_TP_ADD_TC(tp, openat_beneath_moved);
	ATF_TP_ADD_TC(tp, openat_beneath_moved_deep);

	return atf_no_error();
}
