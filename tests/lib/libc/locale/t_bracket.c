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
 * Bracket expressions in fnmatch(3), regcomp(3) and scanf(3) across
 * locales: multibyte characters, character classes, equivalence
 * classes, collating symbols, and ranges that take characters by value.
 */

#include <sys/stat.h>

#include <fcntl.h>
#include <fnmatch.h>
#include <glob.h>
#include <locale.h>
#include <unistd.h>
#include <wchar.h>
#include <regex.h>
#include <stdio.h>
#include <string.h>

#include <atf-c.h>

#define	MATCH(p, s, f)	ATF_CHECK_MSG(fnmatch(p, s, f) == 0, \
			    "fnmatch(\"%s\", \"%s\") did not match", p, s)
#define	NOMATCH(p, s, f) ATF_CHECK_MSG(fnmatch(p, s, f) == FNM_NOMATCH, \
			    "fnmatch(\"%s\", \"%s\") matched", p, s)

static int
re_match(const char *re, const char *s)
{
	regex_t r;
	int rv, e;

	e = regcomp(&r, re, REG_EXTENDED | REG_NOSUB);
	ATF_REQUIRE_MSG(e == 0, "regcomp(\"%s\") = %d", re, e);
	rv = regexec(&r, s, 0, NULL, 0);
	regfree(&r);
	return rv == 0;
}

#define	REMATCH(re, s)	ATF_CHECK_MSG(re_match(re, s), \
			    "/%s/ did not match \"%s\"", re, s)
#define	RENOMATCH(re, s) ATF_CHECK_MSG(!re_match(re, s), \
			    "/%s/ matched \"%s\"", re, s)

ATF_TC(fnmatch_classes);
ATF_TC_HEAD(fnmatch_classes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "fnmatch(3) takes character classes in bracket expressions");
}
ATF_TC_BODY(fnmatch_classes, tc)
{

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	MATCH("[[:alpha:]]", "a", 0);
	NOMATCH("[[:alpha:]]", "1", 0);
	MATCH("[[:digit:][:upper:]]x", "Qx", 0);
	MATCH("[![:space:]]", "z", 0);
	NOMATCH("[![:space:]]", " ", 0);
	MATCH("file.[[:digit:]][[:digit:]]", "file.42", 0);
	/* ']' first is a member, as in regular expressions */
	MATCH("[]a]", "]", 0);

	ATF_REQUIRE(setlocale(LC_ALL, "de_DE.UTF-8") != NULL);
	MATCH("[[:alpha:]]", "\xc3\xa4", 0);
	MATCH("[[:upper:]]", "\xc3\x84", 0);
	NOMATCH("[[:upper:]]", "\xc3\xa4", 0);
}

ATF_TC(fnmatch_multibyte);
ATF_TC_HEAD(fnmatch_multibyte, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "fnmatch(3) matches characters, not bytes, in a UTF-8 locale");
}
ATF_TC_BODY(fnmatch_multibyte, tc)
{

	ATF_REQUIRE(setlocale(LC_ALL, "en_US.UTF-8") != NULL);
	MATCH("?", "\xc3\xa9", 0);
	NOMATCH("??", "\xc3\xa9", 0);
	MATCH("caf?", "caf\xc3\xa9", 0);
	MATCH("[\xc3\xa9\xc3\xa8]t\xc3\xa9", "\xc3\xa9t\xc3\xa9", 0);
	MATCH("*\xe2\x82\xac", "100\xe2\x82\xac", 0);
	MATCH("\xc3\xa9", "\xc3\x89", FNM_CASEFOLD);
	NOMATCH("\xc3\xa9", "\xc3\x89", 0);
	/* in the C locale a byte is a character */
	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	MATCH("??", "\xc3\xa9", 0);
	NOMATCH("?", "\xc3\xa9", 0);
}

ATF_TC(fnmatch_equivalence);
ATF_TC_HEAD(fnmatch_equivalence, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "[=x=] and [.x.] in fnmatch(3) follow the locale's collation");
}
ATF_TC_BODY(fnmatch_equivalence, tc)
{

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	MATCH("[[=a=]]", "a", 0);
	NOMATCH("[[=a=]]", "b", 0);
	MATCH("[[.a.]]", "a", 0);

	ATF_REQUIRE(setlocale(LC_ALL, "fr_FR.UTF-8") != NULL);
	MATCH("[[=e=]]t[[=e=]]", "\xc3\xa9t\xc3\xa9", 0);
	MATCH("[[=e=]]", "\xc3\xaa", 0);
	MATCH("[[=e=]]", "e", 0);
	NOMATCH("[[=e=]]", "f", 0);
	NOMATCH("[![=e=]]", "\xc3\xa8", 0);
	MATCH("[[.\xc3\xa9.]]", "\xc3\xa9", 0);

	/* TAB's class holds no primary-ignorable character */
	ATF_REQUIRE(setlocale(LC_ALL, "en_US.UTF-8") != NULL);
	MATCH("[[=\t=]]", "\t", 0);
	NOMATCH("[[=\t=]]", "\xc3\x97", 0);
	NOMATCH("[[=\t=]]", "\xc2\xa3", 0);
	/* the primary-ignorable characters form one class of their own */
	MATCH("[[=\x01=]]", "\x02", 0);
	NOMATCH("[[=\x01=]]", "\t", 0);

	/* a substitution key (an expansion) is a class too */
	ATF_REQUIRE(setlocale(LC_ALL, "de_DE.UTF-8") != NULL);
	MATCH("[[=\xc3\x9f=]]", "\xc3\x9f", 0);
	NOMATCH("[[=\xc3\x9f=]]", "s", 0);

	ATF_REQUIRE(setlocale(LC_ALL, "fr_FR.ISO8859-1") != NULL);
	MATCH("[[=e=]]", "\xe9", 0);
	NOMATCH("[[=e=]]", "f", 0);
}

ATF_TC(ranges_by_value);
ATF_TC_HEAD(ranges_by_value, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Ranges take characters by value in every locale, so [a-z] "
	    "takes no capitals where collation puts A between a and b");
}
ATF_TC_BODY(ranges_by_value, tc)
{
	static const char *locs[] = { "C", "en_US.UTF-8", "en_US.ISO8859-1",
	    "de_DE.ISO8859-15" };
	char a[8];
	size_t i;

	for (i = 0; i < __arraycount(locs); i++) {
		ATF_REQUIRE(setlocale(LC_ALL, locs[i]) != NULL);
		MATCH("[a-z]", "q", 0);
		NOMATCH("[a-z]", "B", 0);
		NOMATCH("[a-z]", "Z", 0);
		REMATCH("^[a-z]+$", "abc");
		RENOMATCH("^[a-z]+$", "aBc");
		ATF_CHECK_EQ(sscanf("abCd", "%7[a-z]", a), 1);
		ATF_CHECK_STREQ(a, "ab");
	}
	/* the wide scanset has the same ranges, and '^' is not a member */
	{
		wchar_t w[8];

		ATF_CHECK_EQ(swscanf(L"abCd", L"%7l[a-z]", w), 1);
		ATF_CHECK(wcscmp(w, L"ab") == 0);
		ATF_CHECK_EQ(swscanf(L"abde", L"%7l[a-c-e]", w), 1);
		ATF_CHECK(wcscmp(w, L"abde") == 0);
		ATF_CHECK_EQ(swscanf(L"a-b", L"%7l[-a]", w), 1);
		ATF_CHECK(wcscmp(w, L"a-") == 0);
		ATF_CHECK_EQ(swscanf(L"x^yz", L"%7l[^z]", w), 1);
		ATF_CHECK(wcscmp(w, L"x^y") == 0);
	}
	/* the order the locale collates in is not the order ranges use */
	ATF_REQUIRE(setlocale(LC_ALL, "en_US.ISO8859-1") != NULL);
	ATF_CHECK(strcoll("B", "b") > 0 && strcoll("B", "c") < 0);
}

ATF_TC(regex_equivalence);
ATF_TC_HEAD(regex_equivalence, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "[=x=] in regcomp(3) takes every character of x's primary "
	    "weight");
}
ATF_TC_BODY(regex_equivalence, tc)
{

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	REMATCH("^[[=a=]]$", "a");
	RENOMATCH("^[[=a=]]$", "b");

	ATF_REQUIRE(setlocale(LC_ALL, "fr_FR.UTF-8") != NULL);
	REMATCH("^[[=e=]]$", "\xc3\xa9");
	REMATCH("^[[=e=]]$", "\xc3\xab");
	REMATCH("^[[=e=]]$", "e");
	RENOMATCH("^[[=e=]]$", "f");
	REMATCH("^r[[=e=]]sum[[=e=]]$", "r\xc3\xa9sum\xc3\xa9");

	REMATCH("^[^[=e=]]$", "f");
	RENOMATCH("^[^[=e=]]$", "\xc3\xa9");

	/*
	 * TAB has the smallest real primary weight; the characters the
	 * locale ignores at the primary level (controls, the Latin-1
	 * signs, multiplication and division) are a class apart.
	 */
	ATF_REQUIRE(setlocale(LC_ALL, "en_US.UTF-8") != NULL);
	REMATCH("^[[=\t=]]$", "\t");
	RENOMATCH("^[[=\t=]]$", "\xc3\x97");
	RENOMATCH("^[[=\t=]]$", "\xc2\xa3");
	RENOMATCH("^[[=\t=]]$", "\x01");
	REMATCH("^[^[=\t=]]$", "\xc3\x97");

	ATF_REQUIRE(setlocale(LC_ALL, "fr_FR.ISO8859-1") != NULL);
	REMATCH("^[[=e=]]$", "\xe9");
	RENOMATCH("^[[=e=]]$", "f");
}

ATF_TC(regex_range_edge);
ATF_TC_HEAD(regex_range_edge, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A range ending one past the single-byte table keeps its last "
	    "character");
}
ATF_TC_BODY(regex_range_edge, tc)
{

	ATF_REQUIRE(setlocale(LC_ALL, "en_US.UTF-8") != NULL);
	/* the table holds 128 characters here: '~' to U+0080 */
	REMATCH("^[~-\xc2\x80]$", "~");
	REMATCH("^[~-\xc2\x80]$", "\x7f");
	REMATCH("^[~-\xc2\x80]$", "\xc2\x80");
	RENOMATCH("^[~-\xc2\x80]$", "\xc2\x81");
	/* and with one character past it */
	REMATCH("^[~-\xc2\x81]$", "\xc2\x81");
}

static void
touch(const char *name)
{
	int fd;

	ATF_REQUIRE_MSG((fd = open(name, O_CREAT | O_WRONLY, 0644)) != -1,
	    "%s", name);
	close(fd);
}

/* The names glob(3) finds for pattern, space-separated, in order. */
static const char *
globbed(const char *pattern)
{
	static char out[256];
	glob_t g;
	size_t i;

	out[0] = '\0';
	if (glob(pattern, 0, NULL, &g) != 0)
		return out;
	for (i = 0; i < g.gl_pathc; i++) {
		if (i > 0)
			strlcat(out, " ", sizeof(out));
		strlcat(out, g.gl_pathv[i], sizeof(out));
	}
	globfree(&g);
	return out;
}

ATF_TC(glob_brackets);
ATF_TC_HEAD(glob_brackets, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "glob(3) brackets match as fnmatch(3) does");
}
ATF_TC_BODY(glob_brackets, tc)
{

	ATF_REQUIRE(setlocale(LC_ALL, "en_US.UTF-8") != NULL);
	touch("a1");
	touch("B2");
	touch("3c");
	touch("\xc3\xa9t\xc3\xa9");
	touch("1]");
	touch("[q");

	ATF_CHECK_STREQ(globbed("[[:alpha:]]*"), "a1 B2 \xc3\xa9t\xc3\xa9");
	ATF_CHECK_STREQ(globbed("[[:digit:]]*"), "1] 3c");
	ATF_CHECK_STREQ(globbed("[![:alnum:]]*"), "[q");
	ATF_CHECK_STREQ(globbed("?t?"), "\xc3\xa9t\xc3\xa9");
	ATF_CHECK_STREQ(globbed("[[=e=]]t[[=e=]]"), "\xc3\xa9t\xc3\xa9");
	ATF_CHECK_STREQ(globbed("[a-z]*"), "a1");
	ATF_CHECK_STREQ(globbed("1[]]"), "1]");
	ATF_CHECK_STREQ(globbed("\\[q"), "[q");
	ATF_CHECK_STREQ(globbed("[[]q"), "[q");
	/* an unclosed '[' is an ordinary character */
	ATF_CHECK_STREQ(globbed("[q"), "[q");
}

ATF_TC(fnmatch_backtracking);
ATF_TC_HEAD(fnmatch_backtracking, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Many stars against a long failing string finish quickly");
	atf_tc_set_md_var(tc, "timeout", "20");
}
ATF_TC_BODY(fnmatch_backtracking, tc)
{
	char s[4097];

	memset(s, 'a', sizeof(s) - 1);
	s[sizeof(s) - 1] = '\0';
	NOMATCH("*a*a*a*a*a*a*a*a*a*a*a*a*a*a*a*a*b", s, 0);
	MATCH("*a*a*a*a*a*a*a*a*a*a*a*a*a*a*a*a*", s, 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fnmatch_classes);
	ATF_TP_ADD_TC(tp, fnmatch_multibyte);
	ATF_TP_ADD_TC(tp, fnmatch_equivalence);
	ATF_TP_ADD_TC(tp, ranges_by_value);
	ATF_TP_ADD_TC(tp, regex_equivalence);
	ATF_TP_ADD_TC(tp, regex_range_edge);
	ATF_TP_ADD_TC(tp, glob_brackets);
	ATF_TP_ADD_TC(tp, fnmatch_backtracking);

	return atf_no_error();
}
