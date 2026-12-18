/*	$NetBSD: t_o_search.c,v 1.10 2020/02/08 19:58:36 kamil Exp $ */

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
__RCSID("$NetBSD: t_o_search.c,v 1.10 2020/02/08 19:58:36 kamil Exp $");

#include <atf-c.h>

#include <sys/types.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <sys/stat.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <paths.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>

/* O_SEARCH has its POSIX semantics. */
#define USE_O_SEARCH

#ifdef __FreeBSD__
#define	statvfs		statfs
#define	fstatvfs	fstatfs
#endif

#define DIR "dir"
#define FILE "dir/o_search"
#define BASEFILE "o_search"

#ifdef USE_O_SEARCH
/*
 * An NFS server checks search permission on its own, so the O_SEARCH
 * exemption cannot reach it.
 */
static void
expect_fail_on_nfs(int dfd)
{
	struct statvfs vst;

	ATF_REQUIRE(fstatvfs(dfd, &vst) == 0);
	if (strcmp(vst.f_fstypename, "nfs") == 0)
		atf_tc_expect_fail("NFS protocol cannot observe O_SEARCH "
		    "semantics");
}
#endif


ATF_TC(o_search_perm1);
ATF_TC_HEAD(o_search_perm1, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat enforces search permission");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_perm1, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY, 0)) != -1);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(fchmod(dfd, 0644) == 0);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) == -1);
	ATF_REQUIRE(errno == EACCES);

	ATF_REQUIRE(close(dfd) == 0);
}

#ifdef USE_O_SEARCH

ATF_TC(o_search_root_flag1);
ATF_TC_HEAD(o_search_root_flag1, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that root openat honours O_SEARCH");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(o_search_root_flag1, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY|O_SEARCH, 0)) != -1);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(fchmod(dfd, 0644) == 0);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(fchmod(dfd, 0444) == 0);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);

	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(o_search_unpriv_flag1);
ATF_TC_HEAD(o_search_unpriv_flag1, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat honours O_SEARCH");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_unpriv_flag1, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY|O_SEARCH, 0)) != -1);
	expect_fail_on_nfs(dfd);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(fchmod(dfd, 0644) == 0);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(fchmod(dfd, 0444) == 0);

	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) != -1);

	ATF_REQUIRE(close(dfd) == 0);
}

#endif /* USE_O_SEARCH */

ATF_TC(o_search_perm2);
ATF_TC_HEAD(o_search_perm2, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that faccessat enforces search permission");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_perm2, tc)
{
	int dfd;
	int fd;
	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY, 0)) != -1);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(fchmod(dfd, 0644) == 0);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == -1);
	ATF_REQUIRE(errno == EACCES);

	ATF_REQUIRE(close(dfd) == 0);
}

#ifdef USE_O_SEARCH

ATF_TC(o_search_root_flag2);
ATF_TC_HEAD(o_search_root_flag2, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that root fstatat honours O_SEARCH");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(o_search_root_flag2, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY|O_SEARCH, 0)) != -1);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(fchmod(dfd, 0644) == 0);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(fchmod(dfd, 0444) == 0);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(o_search_unpriv_flag2);
ATF_TC_HEAD(o_search_unpriv_flag2, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that fstatat honours O_SEARCH");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_unpriv_flag2, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_RDONLY|O_SEARCH, 0)) != -1);
	expect_fail_on_nfs(dfd);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(fchmod(dfd, 0644) == 0);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(fchmod(dfd, 0444) == 0);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) == 0);

	ATF_REQUIRE(close(dfd) == 0);
}

#endif /* USE_O_SEARCH */


ATF_TC(o_search_notdir);
ATF_TC_HEAD(o_search_notdir, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat fails with non dir fd");
}
ATF_TC_BODY(o_search_notdir, tc)
{
	int dfd;
	int fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((dfd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE((fd = openat(dfd, BASEFILE, O_RDWR, 0)) == -1);
	ATF_REQUIRE(errno == ENOTDIR);
	ATF_REQUIRE(close(dfd) == 0);

	/* O_SEARCH itself refuses a non-directory */
	ATF_REQUIRE(open(FILE, O_SEARCH, 0) == -1);
	ATF_REQUIRE(errno == ENOTDIR);
}

ATF_TC(o_search_creat);
ATF_TC_HEAD(o_search_creat, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "See that O_CREAT|O_SEARCH opens directories and creates nothing");
}
ATF_TC_BODY(o_search_creat, tc)
{
	struct stat sb;
	int dfd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((dfd = open(DIR, O_CREAT|O_SEARCH, 0644)) != -1);
	ATF_REQUIRE(close(dfd) == 0);

	ATF_REQUIRE(open(FILE, O_CREAT|O_SEARCH, 0644) == -1);
	ATF_REQUIRE(errno == ENOTDIR);
	ATF_REQUIRE(stat(FILE, &sb) == -1);
	ATF_REQUIRE(errno == ENOENT);
}

ATF_TC(o_search_accmode);
ATF_TC_HEAD(o_search_accmode, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "See that O_SEARCH is an access mode of its own");
}
ATF_TC_BODY(o_search_accmode, tc)
{
	char c;
	int dfd, cwd, fl;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((dfd = open(DIR, O_SEARCH, 0)) != -1);
	ATF_REQUIRE((fl = fcntl(dfd, F_GETFL)) != -1);
	ATF_REQUIRE((fl & O_ACCMODE) == O_SEARCH);
	ATF_REQUIRE(read(dfd, &c, 1) == -1);
	ATF_REQUIRE(errno == EBADF);

	/* fchdir works with it, and back again */
	ATF_REQUIRE((cwd = open(".", O_SEARCH, 0)) != -1);
	ATF_REQUIRE(fchdir(dfd) == 0);
	ATF_REQUIRE(fchdir(cwd) == 0);
	ATF_REQUIRE(close(cwd) == 0);
	ATF_REQUIRE(close(dfd) == 0);

	ATF_REQUIRE(open(".", O_SEARCH|O_RDWR, 0) == -1);
	ATF_REQUIRE(errno == EINVAL);
}

#ifdef USE_O_SEARCH
ATF_TC(o_search_nord);
ATF_TC_HEAD(o_search_nord, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that openat succeeds with no read permission");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_nord, tc)
{
	int dfd, fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(chmod(DIR, 0100) == 0);
	ATF_REQUIRE((dfd = open(DIR, O_SEARCH, 0)) != -1);

	ATF_REQUIRE(faccessat(dfd, BASEFILE, W_OK, 0) != -1);

	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(o_search_getdents);
ATF_TC_HEAD(o_search_getdents, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that O_SEARCH forbids getdents");
}
ATF_TC_BODY(o_search_getdents, tc)
{
	char buf[1024];
	int dfd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((dfd = open(DIR, O_SEARCH, 0)) != -1);
	ATF_REQUIRE(getdents(dfd, buf, sizeof(buf)) < 0);
	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(o_search_revokex);
ATF_TC_HEAD(o_search_revokex, tc)
{
	atf_tc_set_md_var(tc, "descr", "See that *at behaves after chmod -x");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_revokex, tc)
{
	struct stat sb;
	int dfd, fd;

	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(FILE, O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE((dfd = open(DIR, O_SEARCH, 0)) != -1);

	/* Drop permissions. The kernel must still not check the exec bit. */
	ATF_REQUIRE(chmod(DIR, 0000) == 0);

	expect_fail_on_nfs(dfd);

	ATF_REQUIRE(fstatat(dfd, BASEFILE, &sb, 0) == 0);

	ATF_REQUIRE(close(dfd) == 0);
}

ATF_TC(o_search_only_first);
ATF_TC_HEAD(o_search_only_first, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "See that O_SEARCH exempts its own directory only");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(o_search_only_first, tc)
{
	struct stat sb;
	int dfd, fd;

	/* dir/sub/o_search, with search denied on dir/sub */
	ATF_REQUIRE(mkdir(DIR, 0755) == 0);
	ATF_REQUIRE(mkdir(DIR "/sub", 0755) == 0);
	ATF_REQUIRE((fd = open(DIR "/sub/" BASEFILE, O_CREAT|O_RDWR, 0644))
	    != -1);
	ATF_REQUIRE(close(fd) == 0);
	ATF_REQUIRE((fd = open(DIR "/file", O_CREAT|O_RDWR, 0644)) != -1);
	ATF_REQUIRE(close(fd) == 0);
	ATF_REQUIRE(symlink("file", DIR "/link") == 0);

	ATF_REQUIRE((dfd = open(DIR, O_SEARCH, 0)) != -1);
	expect_fail_on_nfs(dfd);
	ATF_REQUIRE(chmod(DIR, 0000) == 0);
	ATF_REQUIRE(chmod(DIR "/sub", 0600) == -1);	/* needs search on dir */
	ATF_REQUIRE(fchmodat(dfd, "sub", 0600, 0) == 0);

	/* the second component is checked as usual */
	ATF_REQUIRE(fstatat(dfd, "sub", &sb, 0) == 0);
	ATF_REQUIRE(fstatat(dfd, "sub/" BASEFILE, &sb, 0) == -1);
	ATF_REQUIRE(errno == EACCES);

	/*
	 * A symlink's target is a new lookup in dir: not exempt, though
	 * "file" itself is.
	 */
	ATF_REQUIRE(fstatat(dfd, "file", &sb, 0) == 0);
	ATF_REQUIRE(fstatat(dfd, "link", &sb, AT_SYMLINK_NOFOLLOW) == 0);
	ATF_REQUIRE(fstatat(dfd, "link", &sb, 0) == -1);
	ATF_REQUIRE(errno == EACCES);

	/* the namecache does not bypass the check either */
	ATF_REQUIRE(fchmodat(dfd, "sub", 0755, 0) == 0);
	ATF_REQUIRE(fstatat(dfd, "sub/" BASEFILE, &sb, 0) == 0);
	ATF_REQUIRE(fchmodat(dfd, "sub", 0600, 0) == 0);
	ATF_REQUIRE(fstatat(dfd, "sub/" BASEFILE, &sb, 0) == -1);
	ATF_REQUIRE(errno == EACCES);

	/* a descriptor opened without O_SEARCH gets no exemption */
	ATF_REQUIRE(fchmodat(dfd, "sub", 0755, 0) == 0);
	ATF_REQUIRE(chmod(DIR, 0755) == 0);
	ATF_REQUIRE((fd = open(DIR, O_RDONLY, 0)) != -1);
	ATF_REQUIRE(chmod(DIR, 0444) == 0);
	ATF_REQUIRE(fstatat(fd, "sub", &sb, 0) == -1);
	ATF_REQUIRE(errno == EACCES);
	ATF_REQUIRE(fstatat(dfd, "sub", &sb, 0) == 0);

	ATF_REQUIRE(chmod(DIR, 0755) == 0);
	ATF_REQUIRE(close(fd) == 0);
	ATF_REQUIRE(close(dfd) == 0);
}
#endif /* USE_O_SEARCH */

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, o_search_perm1);
#ifdef USE_O_SEARCH
	ATF_TP_ADD_TC(tp, o_search_root_flag1);
	ATF_TP_ADD_TC(tp, o_search_unpriv_flag1);
#endif
	ATF_TP_ADD_TC(tp, o_search_perm2);
#ifdef USE_O_SEARCH
	ATF_TP_ADD_TC(tp, o_search_root_flag2);
	ATF_TP_ADD_TC(tp, o_search_unpriv_flag2);
#endif
	ATF_TP_ADD_TC(tp, o_search_notdir);
	ATF_TP_ADD_TC(tp, o_search_creat);
	ATF_TP_ADD_TC(tp, o_search_accmode);
#ifdef USE_O_SEARCH
	ATF_TP_ADD_TC(tp, o_search_nord);
	ATF_TP_ADD_TC(tp, o_search_getdents);
	ATF_TP_ADD_TC(tp, o_search_revokex);
	ATF_TP_ADD_TC(tp, o_search_only_first);
#endif

	return atf_no_error();
}
