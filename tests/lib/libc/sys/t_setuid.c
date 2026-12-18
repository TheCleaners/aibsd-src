/* $NetBSD: t_setuid.c,v 1.1 2011/07/07 06:57:54 jruoho Exp $ */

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
__RCSID("$NetBSD: t_setuid.c,v 1.1 2011/07/07 06:57:54 jruoho Exp $");

#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <pwd.h>
#include <stdlib.h>
#include <unistd.h>

ATF_TC(setuid_perm);
ATF_TC_HEAD(setuid_perm, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test setuid(0) as normal user");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}

ATF_TC_BODY(setuid_perm, tc)
{
	errno = 0;

	ATF_REQUIRE(setuid(0) == -1);
	ATF_REQUIRE(errno == EPERM);
}

ATF_TC(setuid_real);
ATF_TC_HEAD(setuid_real, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test setuid(2) with real UID");
}

ATF_TC_BODY(setuid_real, tc)
{
	uid_t uid = getuid();

	ATF_REQUIRE(setuid(uid) == 0);

	ATF_REQUIRE(getuid() == uid);
	ATF_REQUIRE(geteuid() == uid);
}

ATF_TC(setuid_root);
ATF_TC_HEAD(setuid_root, tc)
{
	atf_tc_set_md_var(tc, "descr", "A basic test of setuid(2)");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(setuid_root, tc)
{
	struct passwd *pw;
	int rv, sta;
	pid_t pid;
	uid_t uid;

	while ((pw = getpwent()) != NULL) {

		pid = fork();
		ATF_REQUIRE(pid >= 0);

		if (pid == 0) {

			rv = setuid(pw->pw_uid);

			if (rv != 0)
				_exit(EXIT_FAILURE);

			uid = getuid();

			if (uid != pw->pw_uid)
				_exit(EXIT_FAILURE);

			_exit(EXIT_SUCCESS);
		}

		(void)wait(&sta);

		if (WIFEXITED(sta) == 0 || WEXITSTATUS(sta) != EXIT_SUCCESS)
			atf_tc_fail("failed to change UID to %u", pw->pw_uid);
	}
}

/*
 * A set-ID program: real 1001, effective and saved 1002, set up with
 * setresuid/setresgid in a child of root.
 */
#define	CHECK(n, cond)	do { if (!(cond)) _exit(n); } while (0)

static void
run_child(void (*fn)(void))
{
	pid_t pid;
	int sta;

	pid = fork();
	ATF_REQUIRE(pid >= 0);
	if (pid == 0) {
		fn();
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &sta, 0) == pid);
	ATF_REQUIRE_MSG(WIFEXITED(sta) && WEXITSTATUS(sta) == 0,
	    "child failed at check %d", WIFEXITED(sta) ? WEXITSTATUS(sta) : -1);
}

static void
saved_uid_child(void)
{
	uid_t r, e, s;

	CHECK(1, setresuid(1001, 1002, 1002) == 0);
	CHECK(2, seteuid(1001) == 0);
	/* the saved ID becomes the effective one, alone */
	CHECK(3, setuid(1002) == 0);
	CHECK(4, getresuid(&r, &e, &s) == 0 &&
	    r == 1001 && e == 1002 && s == 1002);
	/* unprivileged: the real ID becomes effective, the saved ID stays */
	CHECK(5, setuid(1001) == 0);
	CHECK(6, getresuid(&r, &e, &s) == 0 &&
	    r == 1001 && e == 1001 && s == 1002);
	CHECK(7, setuid(1002) == 0);
	/* anything else stays refused */
	errno = 0;
	CHECK(8, setuid(4242) == -1 && errno == EPERM);
	/* setresuid drops all three for good */
	CHECK(9, setresuid(1001, 1001, 1001) == 0);
	errno = 0;
	CHECK(10, setuid(1002) == -1 && errno == EPERM);
	CHECK(11, seteuid(1002) == -1 && errno == EPERM);
}

static void
saved_gid_child(void)
{
	gid_t r, e, s;

	CHECK(1, setresgid(2001, 2002, 2002) == 0);
	CHECK(2, setresuid(1001, 1001, 1001) == 0);
	CHECK(3, setegid(2001) == 0);
	CHECK(4, setgid(2002) == 0);
	CHECK(5, getresgid(&r, &e, &s) == 0 &&
	    r == 2001 && e == 2002 && s == 2002);
	CHECK(6, setgid(2001) == 0);
	CHECK(7, getresgid(&r, &e, &s) == 0 &&
	    r == 2001 && e == 2001 && s == 2002);
	CHECK(8, setgid(2002) == 0);
	CHECK(9, setresgid(2001, 2001, 2001) == 0);
	errno = 0;
	CHECK(10, setgid(2002) == -1 && errno == EPERM);
	CHECK(11, setegid(2002) == -1 && errno == EPERM);
}

ATF_TC(setuid_saved);
ATF_TC_HEAD(setuid_saved, tc)
{
	atf_tc_set_md_var(tc, "descr", "setuid(2) to the saved set-user-ID "
	    "and, unprivileged, to the real ID change only the effective ID");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(setuid_saved, tc)
{
	run_child(saved_uid_child);
}

ATF_TC(setgid_saved);
ATF_TC_HEAD(setgid_saved, tc)
{
	atf_tc_set_md_var(tc, "descr", "setgid(2) to the saved set-group-ID "
	    "and, unprivileged, to the real ID change only the effective ID");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(setgid_saved, tc)
{
	run_child(saved_gid_child);
}

ATF_TC(saved_ids_option);
ATF_TC_HEAD(saved_ids_option, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "_POSIX_SAVED_IDS is defined and sysconf agrees");
}

ATF_TC_BODY(saved_ids_option, tc)
{
#if !defined(_POSIX_SAVED_IDS) || _POSIX_SAVED_IDS <= 0
	atf_tc_fail("_POSIX_SAVED_IDS not defined > 0");
#endif
	ATF_REQUIRE(sysconf(_SC_SAVED_IDS) > 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, setuid_perm);
	ATF_TP_ADD_TC(tp, setuid_real);
	ATF_TP_ADD_TC(tp, setuid_root);
	ATF_TP_ADD_TC(tp, setuid_saved);
	ATF_TP_ADD_TC(tp, setgid_saved);
	ATF_TP_ADD_TC(tp, saved_ids_option);

	return atf_no_error();
}
