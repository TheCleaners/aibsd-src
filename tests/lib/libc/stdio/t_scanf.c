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

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, sscanf_neghex);
	ATF_TP_ADD_TC(tp, sscanf_whitespace);
	ATF_TP_ADD_TC(tp, swscanf_count_space);

	ATF_TP_ADD_TC(tp, sscanf_range_threads);
	return atf_no_error();
}
