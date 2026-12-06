/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>

#include <ctype.h>
#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#define	LOC_COMMA	"de_DE.ISO8859-1"	/* decimal comma, Latin-1 */
#define	LOC_UTF8	"en_US.UTF-8"
#define	ROUNDS		2000

static locale_t
mklocale(int mask, const char *name)
{
	locale_t loc;

	loc = newlocale(mask, name, (locale_t)0);
	ATF_REQUIRE_MSG(loc != (locale_t)0, "newlocale %s", name);
	return loc;
}

static const char *
fmt(char *buf, size_t len)
{

	snprintf(buf, len, "%.1f", 1.5);
	return buf;
}

ATF_TC(query);
ATF_TC_HEAD(query, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "uselocale returns the previous locale; 0 only queries");
}
ATF_TC_BODY(query, tc)
{
	locale_t c = mklocale(LC_ALL_MASK, "C");

	ATF_CHECK_EQ(uselocale((locale_t)0), LC_GLOBAL_LOCALE);
	ATF_CHECK_EQ(uselocale(c), LC_GLOBAL_LOCALE);
	ATF_CHECK_EQ(uselocale((locale_t)0), c);
	ATF_CHECK_EQ(uselocale(LC_GLOBAL_LOCALE), c);
	ATF_CHECK_EQ(uselocale((locale_t)0), LC_GLOBAL_LOCALE);
	freelocale(c);
}

static pthread_barrier_t start;

static void *
numeric_c_thread(void *arg)
{
	locale_t c = arg;
	char buf[16];
	int i, bad = 0;

	uselocale(c);
	pthread_barrier_wait(&start);
	for (i = 0; i < ROUNDS; i++)
		if (strcmp(fmt(buf, sizeof(buf)), "1.5") != 0)
			bad++;
	uselocale(LC_GLOBAL_LOCALE);
	return (void *)(intptr_t)bad;
}

ATF_TC(numeric);
ATF_TC_HEAD(numeric, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a thread's locale decides its printf decimal point, "
	    "while other threads keep the global one");
}
ATF_TC_BODY(numeric, tc)
{
	locale_t c = mklocale(LC_ALL_MASK, "C");
	pthread_t t;
	char buf[16];
	void *bad;
	int i, mbad = 0;

	ATF_REQUIRE(setlocale(LC_ALL, LOC_COMMA) != NULL);
	pthread_barrier_init(&start, NULL, 2);
	ATF_REQUIRE_EQ(pthread_create(&t, NULL, numeric_c_thread, c), 0);
	pthread_barrier_wait(&start);
	for (i = 0; i < ROUNDS; i++)
		if (strcmp(fmt(buf, sizeof(buf)), "1,5") != 0)
			mbad++;
	ATF_REQUIRE_EQ(pthread_join(t, &bad), 0);
	ATF_CHECK_EQ_MSG((intptr_t)bad, 0, "C thread: %jd wrong",
	    (intmax_t)(intptr_t)bad);
	ATF_CHECK_EQ_MSG(mbad, 0, "global thread: %d wrong", mbad);
	pthread_barrier_destroy(&start);
	freelocale(c);
}

struct ctype_result {
	int	alpha_macro, alpha_func, upper, mbmax;
};

static void
ctype_probe(struct ctype_result *r)
{

	r->alpha_macro = isalpha(0xe9) != 0;
	r->alpha_func = (isalpha)(0xe9) != 0;
	r->upper = toupper(0xe9);
	r->mbmax = (int)MB_CUR_MAX;
}

static void *
ctype_thread(void *arg)
{
	struct ctype_result *r = arg;
	locale_t loc = mklocale(LC_CTYPE_MASK, LOC_COMMA);

	uselocale(loc);
	ctype_probe(r);
	uselocale(LC_GLOBAL_LOCALE);
	freelocale(loc);
	return NULL;
}

static void *
utf8_thread(void *arg)
{
	int *mbmax = arg;
	locale_t loc = mklocale(LC_CTYPE_MASK, LOC_UTF8);

	uselocale(loc);
	*mbmax = (int)MB_CUR_MAX;
	uselocale(LC_GLOBAL_LOCALE);
	freelocale(loc);
	return NULL;
}

ATF_TC(ctype);
ATF_TC_HEAD(ctype, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the <ctype.h> macros, functions and MB_CUR_MAX follow the "
	    "thread's locale");
}
ATF_TC_BODY(ctype, tc)
{
	struct ctype_result th, gl;
	pthread_t t;
	int mbmax = 0;

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	ATF_REQUIRE_EQ(pthread_create(&t, NULL, ctype_thread, &th), 0);
	ATF_REQUIRE_EQ(pthread_join(t, NULL), 0);
	ctype_probe(&gl);

	ATF_CHECK_MSG(th.alpha_macro, "isalpha macro, Latin-1 thread");
	ATF_CHECK_MSG(th.alpha_func, "isalpha function, Latin-1 thread");
	ATF_CHECK_EQ(th.upper, 0xc9);
	ATF_CHECK_MSG(!gl.alpha_macro && !gl.alpha_func, "C, global");
	ATF_CHECK_EQ(gl.upper, 0xe9);
	ATF_CHECK_EQ(gl.mbmax, 1);

	ATF_REQUIRE_EQ(pthread_create(&t, NULL, utf8_thread, &mbmax), 0);
	ATF_REQUIRE_EQ(pthread_join(t, NULL), 0);
	ATF_CHECK_MSG(mbmax > 1, "MB_CUR_MAX in a UTF-8 thread: %d", mbmax);
	ATF_CHECK_EQ((int)MB_CUR_MAX, 1);
}

ATF_TC(mb_cur_max_old_binaries);
ATF_TC_HEAD(mb_cur_max_old_binaries, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "__mb_cur_max, which binaries built before per-thread locales "
	    "read as MB_CUR_MAX in every thread, is at least what any "
	    "thread installed; MB_CUR_MAX stays the global value");
}
ATF_TC_BODY(mb_cur_max_old_binaries, tc)
{
	pthread_t t;
	int mbmax = 0;

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	ATF_CHECK_EQ(__mb_cur_max, 1);

	ATF_REQUIRE_EQ(pthread_create(&t, NULL, utf8_thread, &mbmax), 0);
	ATF_REQUIRE_EQ(pthread_join(t, NULL), 0);
	ATF_REQUIRE_MSG(mbmax > 1, "MB_CUR_MAX in a UTF-8 thread: %d", mbmax);
	ATF_CHECK_EQ_MSG((int)__mb_cur_max, mbmax,
	    "__mb_cur_max %zu after a UTF-8 thread", __mb_cur_max);
	ATF_CHECK_EQ((int)MB_CUR_MAX, 1);

	/* setlocale(3) does not lower it below what threads installed. */
	ATF_REQUIRE(setlocale(LC_CTYPE, "C") != NULL);
	ATF_CHECK_EQ((int)__mb_cur_max, mbmax);
	ATF_CHECK_EQ((int)MB_CUR_MAX, 1);
	ATF_REQUIRE(setlocale(LC_CTYPE, LOC_UTF8) != NULL);
	ATF_CHECK_EQ((int)MB_CUR_MAX, mbmax);
	ATF_CHECK_EQ((int)__mb_cur_max, mbmax);
}

ATF_TC(setlocale_global);
ATF_TC_HEAD(setlocale_global, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "setlocale changes the global locale, not an installed one");
}
ATF_TC_BODY(setlocale_global, tc)
{
	locale_t c = mklocale(LC_ALL_MASK, "C");
	char buf[16];

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	uselocale(c);
	ATF_REQUIRE(setlocale(LC_ALL, LOC_COMMA) != NULL);
	ATF_CHECK_STREQ(fmt(buf, sizeof(buf)), "1.5");
	ATF_CHECK_STREQ(localeconv()->decimal_point, ".");
	/* A query reports the global locale too. */
	ATF_CHECK_STREQ(setlocale(LC_NUMERIC, NULL), LOC_COMMA);
	uselocale(LC_GLOBAL_LOCALE);
	ATF_CHECK_STREQ(fmt(buf, sizeof(buf)), "1,5");
	ATF_CHECK_STREQ(localeconv()->decimal_point, ",");
	freelocale(c);
}

static void *
query_thread(void *arg)
{

	return uselocale((locale_t)0);
}

ATF_TC(new_thread);
ATF_TC_HEAD(new_thread, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a new thread starts with the global locale");
}
ATF_TC_BODY(new_thread, tc)
{
	locale_t c = mklocale(LC_ALL_MASK, "C");
	pthread_t t;
	void *r;

	uselocale(c);
	ATF_REQUIRE_EQ(pthread_create(&t, NULL, query_thread, NULL), 0);
	ATF_REQUIRE_EQ(pthread_join(t, &r), 0);
	ATF_CHECK_EQ((locale_t)r, LC_GLOBAL_LOCALE);
	uselocale(LC_GLOBAL_LOCALE);
	freelocale(c);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, query);
	ATF_TP_ADD_TC(tp, numeric);
	ATF_TP_ADD_TC(tp, ctype);
	ATF_TP_ADD_TC(tp, mb_cur_max_old_binaries);
	ATF_TP_ADD_TC(tp, setlocale_global);
	ATF_TP_ADD_TC(tp, new_thread);

	return atf_no_error();
}
