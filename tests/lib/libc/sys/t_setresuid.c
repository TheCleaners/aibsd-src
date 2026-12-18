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
 * setresuid, setresgid, getresuid, getresgid (POSIX.1-2024, XSI).
 * Every case runs in a child, so the test's own ids never change.
 */

#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <unistd.h>

static void
in_child(void (*fn)(void))
{
	pid_t pid;
	int st;

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		fn();
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &st, 0) == pid);
	ATF_REQUIRE_MSG(WIFEXITED(st) && WEXITSTATUS(st) == 0,
	    "child failed at check %d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

#define	CHECK(n, cond)	do { if (!(cond)) _exit(n); } while (0)

static void
uid_child(void)
{
	uid_t r, e, s;

	/* root: any value, all three */
	CHECK(1, setresuid(1001, 1002, 1003) == 0);
	CHECK(2, getresuid(&r, &e, &s) == 0);
	CHECK(3, r == 1001 && e == 1002 && s == 1003);

	/* unprivileged now: any permutation of the current ids */
	CHECK(4, setresuid(1003, 1001, 1002) == 0);
	CHECK(5, getresuid(&r, &e, &s) == 0 &&
	    r == 1003 && e == 1001 && s == 1002);

	/* -1 leaves an id alone */
	CHECK(6, setresuid((uid_t)-1, 1003, (uid_t)-1) == 0);
	CHECK(7, getresuid(&r, &e, &s) == 0 &&
	    r == 1003 && e == 1003 && s == 1002);

	/* a foreign id is refused, and nothing changes */
	errno = 0;
	CHECK(8, setresuid(1002, 4242, (uid_t)-1) == -1 && errno == EPERM);
	CHECK(9, getresuid(&r, &e, &s) == 0 &&
	    r == 1003 && e == 1003 && s == 1002);
	CHECK(10, getuid() == 1003 && geteuid() == 1003);

	/* back to root is no longer possible */
	CHECK(11, setresuid(0, 0, 0) == -1 && errno == EPERM);
}

static void
gid_child(void)
{
	gid_t r, e, s;

	CHECK(1, setresgid(2001, 2002, 2003) == 0);
	CHECK(2, getresgid(&r, &e, &s) == 0);
	CHECK(3, r == 2001 && e == 2002 && s == 2003);
	CHECK(4, getgid() == 2001 && getegid() == 2002);

	/* give up root; then only the current gids may be used */
	CHECK(5, setresuid(1001, 1001, 1001) == 0);
	CHECK(6, setresgid(2003, 2001, (gid_t)-1) == 0);
	CHECK(7, getresgid(&r, &e, &s) == 0 &&
	    r == 2003 && e == 2001 && s == 2003);
	errno = 0;
	CHECK(8, setresgid(4242, (gid_t)-1, (gid_t)-1) == -1 &&
	    errno == EPERM);
	CHECK(9, getresgid(&r, &e, &s) == 0 &&
	    r == 2003 && e == 2001 && s == 2003);
}

static void
saved_child(void)
{
	uid_t r, e, s;

	/*
	 * The saved id keeps a set-id program's privilege while the
	 * effective id is lowered, and lets it come back.
	 */
	CHECK(1, setresuid(1001, 1002, 1002) == 0);
	CHECK(2, setresuid((uid_t)-1, 1001, (uid_t)-1) == 0);
	CHECK(3, geteuid() == 1001);
	CHECK(4, setresuid((uid_t)-1, 1002, (uid_t)-1) == 0);
	CHECK(5, getresuid(&r, &e, &s) == 0 &&
	    r == 1001 && e == 1002 && s == 1002);
	/* dropping all three is permanent */
	CHECK(6, setresuid(1001, 1001, 1001) == 0);
	CHECK(7, setresuid((uid_t)-1, 1002, (uid_t)-1) == -1 &&
	    errno == EPERM);
}

ATF_TC(setresuid_basic);
ATF_TC_HEAD(setresuid_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "setresuid and getresuid");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(setresuid_basic, tc)
{
	in_child(uid_child);
}

ATF_TC(setresgid_basic);
ATF_TC_HEAD(setresgid_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "setresgid and getresgid");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(setresgid_basic, tc)
{
	in_child(gid_child);
}

ATF_TC(setresuid_saved);
ATF_TC_HEAD(setresuid_saved, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The saved set-user-ID lets the effective one come back");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(setresuid_saved, tc)
{
	in_child(saved_child);
}

ATF_TC(getresuid_unpriv);
ATF_TC_HEAD(getresuid_unpriv, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "getresuid/getresgid agree with getuid and friends");
}
ATF_TC_BODY(getresuid_unpriv, tc)
{
	uid_t r, e, s;
	gid_t gr, ge, gs;

	ATF_REQUIRE(getresuid(&r, &e, &s) == 0);
	ATF_REQUIRE(r == getuid() && e == geteuid());
	ATF_REQUIRE(getresgid(&gr, &ge, &gs) == 0);
	ATF_REQUIRE(gr == getgid() && ge == getegid());
	/* no change requested: always allowed */
	ATF_REQUIRE(setresuid((uid_t)-1, (uid_t)-1, (uid_t)-1) == 0);
	ATF_REQUIRE(setresuid(r, e, s) == 0);
	ATF_REQUIRE_ERRNO(EFAULT, getresuid(NULL, &e, &s) == -1);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, setresuid_basic);
	ATF_TP_ADD_TC(tp, setresgid_basic);
	ATF_TP_ADD_TC(tp, setresuid_saved);
	ATF_TP_ADD_TC(tp, getresuid_unpriv);

	return atf_no_error();
}
