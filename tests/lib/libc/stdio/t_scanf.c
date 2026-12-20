/* $NetBSD: t_scanf.c,v 1.4 2021/09/11 18:18:28 rillig Exp $ */

/*-
 * Copyright (c) 2010 The NetBSD Foundation, Inc.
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

#include <atf-c.h>
#include <pthread.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define NUM     -0x1234
#define STRNUM  ___STRING(NUM)

ATF_TC(sscanf_neghex);
ATF_TC_HEAD(sscanf_neghex, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "PR lib/21691: %%i and %%x fail with negative hex numbers");
}

ATF_TC_BODY(sscanf_neghex, tc)
{
	int i;

	sscanf(STRNUM, "%i", &i);
	ATF_REQUIRE(i == NUM);

	sscanf(STRNUM, "%x", &i);
	ATF_REQUIRE(i == NUM);
}

ATF_TC(sscanf_whitespace);
ATF_TC_HEAD(sscanf_whitespace, tc)
{

	atf_tc_set_md_var(tc, "descr", "verify sscanf skips all whitespace");
}

ATF_TC_BODY(sscanf_whitespace, tc)
{
	const char str[] = "\f\n\r\t\v%z";
	char c;

	/* set of "white space" symbols from isspace(3) */
	c = 0;
	(void)sscanf(str, "%%%c", &c);
	ATF_REQUIRE(c == 'z');
}


ATF_TC(swscanf_count_space);
ATF_TC_HEAD(swscanf_count_space, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "white space skipped by the format counts toward %%n (wide)");
}

ATF_TC_BODY(swscanf_count_space, tc)
{
	unsigned u, v;
	int n, nn;

	/* the narrow and wide scanners must agree */
	n = nn = -1;
	ATF_REQUIRE_EQ(sscanf("12  34", "%u %u%n", &u, &v, &n), 2);
	ATF_REQUIRE_EQ(swscanf(L"12  34", L"%u %u%n", &u, &v, &nn), 2);
	ATF_CHECK_EQ(n, 6);
	ATF_CHECK_EQ(nn, 6);
	n = nn = -1;
	ATF_REQUIRE_EQ(sscanf("12 \t", "%u %n", &u, &n), 1);
	ATF_REQUIRE_EQ(swscanf(L"12 \t", L"%u %n", &u, &nn), 1);
	ATF_CHECK_EQ(n, 4);
	ATF_CHECK_EQ(nn, 4);
	/* and before a literal %% */
	n = nn = -1;
	ATF_REQUIRE_EQ(sscanf("7  %", "%u%%%n", &u, &n), 1);
	ATF_REQUIRE_EQ(swscanf(L"7  %", L"%u%%%n", &u, &nn), 1);
	ATF_CHECK_EQ(n, 4);
	ATF_CHECK_EQ(nn, 4);
}

/*
 * %[a-z] ranges compare their ends in the collation order; the helper
 * must not keep its strings in static storage, or threads scanning
 * at the same time corrupt each other's sets.
 */
static const struct {
	const char *in, *want;
} range_cases[] = {
	{ "abcdef", "abc" },	/* %[a-c] */
	{ "123456", "123" },	/* %[1-3] */
	{ "zyxw", "zyx" },	/* %[x-z] */
	{ "CBAD", "CBA" },	/* %[A-C] */
};

static int
range_scan(size_t k, char *buf)
{
	const char *in = range_cases[k].in;

	switch (k) {
	case 0: return sscanf(in, "%15[a-c]", buf);
	case 1: return sscanf(in, "%15[1-3]", buf);
	case 2: return sscanf(in, "%15[x-z]", buf);
	default: return sscanf(in, "%15[A-C]", buf);
	}
}

static volatile int range_bad;

static void *
range_worker(void *arg)
{
	const size_t k = (size_t)(uintptr_t)arg;
	char buf[16];
	int i;

	for (i = 0; i < 20000 && !range_bad; i++) {
		buf[0] = '\0';
		if (range_scan(k, buf) != 1 ||
		    strcmp(buf, range_cases[k].want) != 0)
			range_bad = 1;
	}
	return NULL;
}

ATF_TC(sscanf_range_threads);
ATF_TC_HEAD(sscanf_range_threads, tc)
{
	atf_tc_set_md_var(tc, "descr", "%%[a-z] ranges are thread-safe");
	atf_tc_set_md_var(tc, "timeout", "120");
}

ATF_TC_BODY(sscanf_range_threads, tc)
{
	pthread_t t[__arraycount(range_cases)];
	size_t k;

	for (k = 0; k < __arraycount(t); k++)
		ATF_REQUIRE(pthread_create(&t[k], NULL, range_worker,
		    (void *)(uintptr_t)k) == 0);
	for (k = 0; k < __arraycount(t); k++)
		ATF_REQUIRE(pthread_join(t[k], NULL) == 0);
	ATF_CHECK_MSG(!range_bad, "a range scan gave a wrong set");
}

ATF_TC(scanf_alloc);
ATF_TC_HEAD(scanf_alloc, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "%%ms, %%m[ and %%mc allocate the buffer (POSIX)");
}
ATF_TC_BODY(scanf_alloc, tc)
{
	char *a = NULL, *b = NULL;
	char sentinel[] = "unchanged";

	ATF_REQUIRE_EQ(sscanf("hello world", "%ms %ms", &a, &b), 2);
	ATF_CHECK_STREQ(a, "hello");
	ATF_CHECK_STREQ(b, "world");
	free(a);
	free(b);

	ATF_REQUIRE_EQ(sscanf("abc123", "%m[a-z]%ms", &a, &b), 2);
	ATF_CHECK_STREQ(a, "abc");
	ATF_CHECK_STREQ(b, "123");
	free(a);
	free(b);

	/* %mc: exactly the field, no terminator promised */
	ATF_REQUIRE_EQ(sscanf("xyzw", "%3mc", &a), 1);
	ATF_CHECK(memcmp(a, "xyz", 3) == 0);
	free(a);
	ATF_REQUIRE_EQ(sscanf("q", "%mc", &a), 1);
	ATF_CHECK_EQ(a[0], 'q');
	free(a);

	/* width limits the field */
	ATF_REQUIRE_EQ(sscanf("abcdefgh", "%4ms", &a), 1);
	ATF_CHECK_STREQ(a, "abcd");
	free(a);

	/* suppressed: no argument taken */
	ATF_REQUIRE_EQ(sscanf("skip keep", "%*ms %ms", &a), 1);
	ATF_CHECK_STREQ(a, "keep");
	free(a);

	/* no match: nothing assigned */
	a = sentinel;
	ATF_CHECK_EQ(sscanf("123", "%m[a-z]", &a), 0);
	ATF_CHECK(a == sentinel);
	ATF_CHECK_EQ(sscanf("", "%ms", &a), EOF);
	ATF_CHECK(a == sentinel);
}

ATF_TC(scanf_alloc_long);
ATF_TC_HEAD(scanf_alloc_long, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "%%ms grows its buffer for long input across stream refills");
}
ATF_TC_BODY(scanf_alloc_long, tc)
{
	enum { LEN = 100000 };
	char *in, *a = NULL, *b = NULL;
	FILE *f;

	ATF_REQUIRE((in = malloc(LEN + 8)) != NULL);
	memset(in, 'x', LEN);
	memcpy(in + LEN, " yy", 4);
	ATF_REQUIRE((f = fmemopen(in, LEN + 3, "r")) != NULL);
	ATF_REQUIRE_EQ(fscanf(f, "%ms %m[y]", &a, &b), 2);
	ATF_CHECK_EQ(strlen(a), LEN);
	ATF_CHECK(strspn(a, "x") == LEN);
	ATF_CHECK_STREQ(b, "yy");
	free(a);
	free(b);
	fclose(f);
	free(in);
}

ATF_TC(wscanf_alloc);
ATF_TC_HEAD(wscanf_alloc, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "%%mls and the wide functions' %%m forms allocate the buffer");
}
ATF_TC_BODY(wscanf_alloc, tc)
{
	char *a = NULL;
	wchar_t *w = NULL, *v = NULL;

#ifdef __clang__
	/* clang's format check does not know m with l (POSIX.1-2008). */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-invalid-specifier"
#pragma clang diagnostic ignored "-Wformat-extra-args"
#endif
	ATF_REQUIRE_EQ(sscanf("wide chars", "%mls %ml[a-z]", &w, &v), 2);
#ifdef __clang__
#pragma clang diagnostic pop
#endif
	ATF_CHECK(wcscmp(w, L"wide") == 0);
	ATF_CHECK(wcscmp(v, L"chars") == 0);
	free(w);
	free(v);

	ATF_REQUIRE_EQ(swscanf(L"narrow wide abc", L"%ms %mls %m[abc]",
	    &a, &w, &v), 3);
	ATF_CHECK_STREQ(a, "narrow");
	ATF_CHECK(wcscmp(w, L"wide") == 0);
	ATF_CHECK_STREQ((char *)v, "abc");
	free(a);
	free(w);
	free(v);

	ATF_REQUIRE_EQ(swscanf(L"abc def", L"%m[abc] %ml[def]", &a, &w),
	    2);
	ATF_CHECK_STREQ(a, "abc");
	ATF_CHECK(wcscmp(w, L"def") == 0);
	free(a);
	free(w);

	ATF_REQUIRE_EQ(swscanf(L"pq", L"%2mlc", &w), 1);
	ATF_CHECK(w[0] == L'p' && w[1] == L'q');
	free(w);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, sscanf_neghex);
	ATF_TP_ADD_TC(tp, sscanf_whitespace);
	ATF_TP_ADD_TC(tp, swscanf_count_space);

	ATF_TP_ADD_TC(tp, sscanf_range_threads);
	ATF_TP_ADD_TC(tp, scanf_alloc);
	ATF_TP_ADD_TC(tp, scanf_alloc_long);
	ATF_TP_ADD_TC(tp, wscanf_alloc);
	return atf_no_error();
}
