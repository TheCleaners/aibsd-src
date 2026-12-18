/*	$NetBSD: t_basedirname.c,v 1.2 2011/07/07 09:49:59 jruoho Exp $	*/

/*
 * Regression test for basename(3).
 *
 * Written by Jason R. Thorpe <thorpej@NetBSD.org>, Oct. 2002.
 * Public domain.
 */

#include <atf-c.h>

#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libgen.h>

/* The symbols binaries built against the old <libgen.h> use. */
char	*old_basename(char *) __asm(___STRING(_C_LABEL(basename)));
char	*old_dirname(char *) __asm(___STRING(_C_LABEL(dirname)));

typedef char *(*bdfunc)(char *);

static void
check_table(const char *name, bdfunc fn, const char *const (*tab)[2],
    int may_modify)
{
	char testbuf[32], *res;
	const char *in, *want;
	size_t i;

	for (i = 0; tab[i][1] != NULL; i++) {
		in = tab[i][0];
		want = tab[i][1];
		if (in != NULL) {
			ATF_REQUIRE(strlen(in) < sizeof(testbuf));
			strcpy(testbuf, in);
			res = (*fn)(testbuf);
		} else
			res = (*fn)(NULL);

		ATF_CHECK_MSG(strcmp(res, want) == 0,
		    "%s(\"%s\") = \"%s\", expected \"%s\"", name,
		    in == NULL ? "(null)" : in, res, want);
		if (!may_modify && in != NULL)
			ATF_CHECK_MSG(strcmp(in, testbuf) == 0,
			    "%s(\"%s\") modified its argument", name, in);
		/* in place: the result is the argument or a constant */
		if (may_modify && in != NULL && strcmp(want, ".") != 0 &&
		    strcmp(want, "/") != 0)
			ATF_CHECK_MSG(res >= testbuf &&
			    res < testbuf + sizeof(testbuf),
			    "%s(\"%s\") result not in the argument", name, in);
	}
}

static const char *const basename_tab[][2] = {
#define	T(a, b)	{ a, b },
	T("/usr/lib", "lib") T("/usr/", "usr") T("/", "/")
	T("///", "/") T("//usr//lib//", "lib") T("", ".") T(NULL, ".")
	T("//", "/") T("a", "a") T("a//", "a") T(".", ".") T("..", "..")
	{ NULL, NULL }
};

static const char *const dirname_tab[][2] = {
	T("/usr/lib", "/usr") T("/usr/", "/") T("usr", ".") T("/", "/")
	T(".", ".") T("..", ".") T("", ".") T(NULL, ".") T("//foo", "/")
	T("/usr///lib", "/usr") T("a/b", "a") T("a//", ".") T("///", "/")
	T("a/b/c//", "a/b") T("../x", "..")
#undef T
	{ NULL, NULL }
};

ATF_TC(basename_posix);
ATF_TC_HEAD(basename_posix, tc)
{
	atf_tc_set_md_var(tc, "descr", "basename(3): POSIX.1-2024 results, "
	    "in place");
}

ATF_TC_BODY(basename_posix, tc)
{
	check_table("basename", basename, basename_tab, 1);
}

ATF_TC(dirname_posix);
ATF_TC_HEAD(dirname_posix, tc)
{
	atf_tc_set_md_var(tc, "descr", "dirname(3): POSIX.1-2024 results, "
	    "in place");
}

ATF_TC_BODY(dirname_posix, tc)
{
	check_table("dirname", dirname, dirname_tab, 1);
}

ATF_TC(basedirname_long);
ATF_TC_HEAD(basedirname_long, tc)
{
	atf_tc_set_md_var(tc, "descr", "Paths longer than PATH_MAX: "
	    "both functions always succeed");
}

ATF_TC_BODY(basedirname_long, tc)
{
	const size_t n = 3 * PATH_MAX;
	char *p, *r;

	p = malloc(n + 1);
	ATF_REQUIRE(p != NULL);
	memset(p, 'd', n);
	p[0] = '/';
	p[n - 2] = '/';
	p[n] = '\0';		/* "/ddd...d/d" */

	r = basename(p);
	ATF_CHECK_STREQ(r, "d");
	r = dirname(p);
	ATF_CHECK_EQ(strlen(r), n - 2);
	ATF_CHECK(r == p);
	free(p);
}

ATF_TC(basedirname_readonly);
ATF_TC_HEAD(basedirname_readonly, tc)
{
	atf_tc_set_md_var(tc, "descr", "Arguments that need no change "
	    "are not written to (string literals work)");
}

ATF_TC_BODY(basedirname_readonly, tc)
{
	/* string literals live in read-only memory: a write faults */
	ATF_CHECK_STREQ(basename(__UNCONST("/usr/lib")), "lib");
	ATF_CHECK_STREQ(basename(__UNCONST("lib")), "lib");
	ATF_CHECK_STREQ(basename(__UNCONST("/")), "/");
	ATF_CHECK_STREQ(dirname(__UNCONST("lib")), ".");
	ATF_CHECK_STREQ(dirname(__UNCONST("/lib")), "/");
	ATF_CHECK_STREQ(dirname(__UNCONST("//")), "/");
}

static const char *const thread_in[] = { "/a/bb/ccc", "/dddd/e", "f/g/" };
static const char *const thread_base[] = { "ccc", "e", "g" };
static const char *const thread_dir[] = { "/a/bb", "/dddd", "f" };
static volatile int thread_bad;

static void *
basedirname_worker(void *arg)
{
	const size_t k = (size_t)(uintptr_t)arg;
	char b1[16], b2[16];
	int i;

	for (i = 0; i < 200000 && !thread_bad; i++) {
		strcpy(b1, thread_in[k]);
		strcpy(b2, thread_in[k]);
		if (strcmp(basename(b1), thread_base[k]) != 0 ||
		    strcmp(dirname(b2), thread_dir[k]) != 0)
			thread_bad = 1;
	}
	return NULL;
}

ATF_TC(basedirname_threads);
ATF_TC_HEAD(basedirname_threads, tc)
{
	atf_tc_set_md_var(tc, "descr", "basename and dirname are "
	    "thread-safe (POSIX.1-2024)");
	atf_tc_set_md_var(tc, "timeout", "120");
}

ATF_TC_BODY(basedirname_threads, tc)
{
	pthread_t t[__arraycount(thread_in)];
	size_t k;

	for (k = 0; k < __arraycount(t); k++)
		ATF_REQUIRE(pthread_create(&t[k], NULL, basedirname_worker,
		    (void *)(uintptr_t)k) == 0);
	for (k = 0; k < __arraycount(t); k++)
		ATF_REQUIRE(pthread_join(t[k], NULL) == 0);
	ATF_CHECK_MSG(!thread_bad, "a thread saw another thread's result");
}

ATF_TC(basedirname_old_binaries);
ATF_TC_HEAD(basedirname_old_binaries, tc)
{
	atf_tc_set_md_var(tc, "descr", "The symbols of binaries built "
	    "before keep their results and leave the argument alone");
}

ATF_TC_BODY(basedirname_old_binaries, tc)
{
	check_table("old basename", old_basename, basename_tab, 0);
	check_table("old dirname", old_dirname, dirname_tab, 0);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, basename_posix);
	ATF_TP_ADD_TC(tp, dirname_posix);
	ATF_TP_ADD_TC(tp, basedirname_long);
	ATF_TP_ADD_TC(tp, basedirname_readonly);
	ATF_TP_ADD_TC(tp, basedirname_threads);
	ATF_TP_ADD_TC(tp, basedirname_old_binaries);

	return atf_no_error();
}
