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

#include <atf-c.h>
#include <locale.h>
#include <pthread.h>
#include <string.h>

#define	L1	"en_US.ISO8859-1"

ATF_TC_WITHOUT_HEAD(object);
ATF_TC_BODY(object, tc)
{
	locale_t a, b;
	const char *all;

	a = newlocale(LC_ALL_MASK, L1, (locale_t)0);
	if (a == (locale_t)0)
		atf_tc_skip("no " L1 " locale");
	ATF_CHECK_STREQ(getlocalename_l(LC_CTYPE, a), L1);
	ATF_CHECK_STREQ(getlocalename_l(LC_NUMERIC, a), L1);
	/* LC_ALL names what setlocale() would for the same request */
	ATF_REQUIRE(setlocale(LC_ALL, L1) != NULL);
	ATF_CHECK_STREQ(getlocalename_l(LC_ALL, a), setlocale(LC_ALL, NULL));
	(void)setlocale(LC_ALL, "C");
	/* one name for all categories gives that name alone */
	b = newlocale(LC_ALL_MASK, "C", (locale_t)0);
	ATF_REQUIRE(b != (locale_t)0);
	ATF_CHECK_STREQ(getlocalename_l(LC_ALL, b), "C");
	freelocale(b);

	/* mixed categories: the composite form, valid for setlocale */
	b = newlocale(LC_NUMERIC_MASK, "C", a);
	ATF_REQUIRE(b != (locale_t)0);
	ATF_CHECK_STREQ(getlocalename_l(LC_NUMERIC, b), "C");
	ATF_CHECK_STREQ(getlocalename_l(LC_CTYPE, b), L1);
	all = getlocalename_l(LC_ALL, b);
	ATF_CHECK(strchr(all, '/') != NULL);
	ATF_REQUIRE(setlocale(LC_ALL, all) != NULL);
	ATF_CHECK_STREQ(setlocale(LC_NUMERIC, NULL), "C");
	ATF_CHECK_STREQ(setlocale(LC_CTYPE, NULL), L1);
	ATF_CHECK_STREQ(setlocale(LC_ALL, NULL), all);
	(void)setlocale(LC_ALL, "C");

	ATF_CHECK(getlocalename_l(-1, b) == NULL);
	ATF_CHECK(getlocalename_l(_LC_LAST, b) == NULL);
	ATF_CHECK(getlocalename_l(1000, b) == NULL);
	freelocale(b);
}

ATF_TC_WITHOUT_HEAD(global);
ATF_TC_BODY(global, tc)
{
	char saved[256];

	ATF_CHECK_STREQ(getlocalename_l(LC_ALL, LC_GLOBAL_LOCALE), "C");
	if (setlocale(LC_TIME, L1) == NULL)
		atf_tc_skip("no " L1 " locale");
	ATF_CHECK_STREQ(getlocalename_l(LC_TIME, LC_GLOBAL_LOCALE), L1);
	ATF_CHECK_STREQ(getlocalename_l(LC_CTYPE, LC_GLOBAL_LOCALE), "C");
	(void)strlcpy(saved, getlocalename_l(LC_ALL, LC_GLOBAL_LOCALE),
	    sizeof(saved));
	ATF_CHECK_STREQ(saved, setlocale(LC_ALL, NULL));
	/* the thread's own installed locale does not change the answer */
	ATF_CHECK(uselocale(LC_GLOBAL_LOCALE) == LC_GLOBAL_LOCALE);
	(void)setlocale(LC_ALL, "C");
	ATF_REQUIRE(setlocale(LC_ALL, saved) != NULL);
	ATF_CHECK_STREQ(setlocale(LC_TIME, NULL), L1);
	(void)setlocale(LC_ALL, "C");
}

static const char *thread_name;

static void *
other(void *arg)
{

	thread_name = getlocalename_l(LC_CTYPE, LC_GLOBAL_LOCALE);
	return NULL;
}

ATF_TC_WITHOUT_HEAD(global_per_thread);
ATF_TC_BODY(global_per_thread, tc)
{
	pthread_t t;
	const char *mine;

	mine = getlocalename_l(LC_CTYPE, LC_GLOBAL_LOCALE);
	ATF_REQUIRE(pthread_create(&t, NULL, other, NULL) == 0);
	ATF_REQUIRE(pthread_join(t, NULL) == 0);
	/* each thread has its own buffer */
	ATF_CHECK(mine != thread_name);
	ATF_CHECK_STREQ(mine, "C");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, object);
	ATF_TP_ADD_TC(tp, global);
	ATF_TP_ADD_TC(tp, global_per_thread);
	return atf_no_error();
}
