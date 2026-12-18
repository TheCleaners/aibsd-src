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
 * Stand-alone month names: nl_langinfo ALTMON_n and ABALTMON_n,
 * strftime %OB and %Ob, strptime of either form (POSIX.1-2024).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <langinfo.h>
#include <locale.h>
#include <string.h>
#include <time.h>

static locale_t
time_locale(const char *name)
{
	locale_t loc;

	loc = newlocale(LC_CTYPE_MASK | LC_TIME_MASK, name, (locale_t)0);
	if (loc == (locale_t)0)
		atf_tc_skip("locale %s not installed", name);
	return loc;
}

/* A macro, so that the format stays a literal for -Wformat-nonliteral. */
#define check_fmt(loc, mon, fmt, want) do {				\
	struct tm tm_;							\
	char buf_[128];							\
									\
	memset(&tm_, 0, sizeof(tm_));					\
	tm_.tm_mon = (mon);						\
	tm_.tm_mday = 1;						\
	tm_.tm_year = 126;						\
	ATF_REQUIRE(strftime_l(buf_, sizeof(buf_), fmt, &tm_, loc) > 0);	\
	ATF_CHECK_MSG(strcmp(buf_, want) == 0,				\
	    "%s month %d: \"%s\", want \"%s\"", fmt, mon, buf_, want);	\
} while (0)

static void
check_parse(locale_t loc, const char *s, const char *fmt, int mon)
{
	struct tm tm;
	const char *end;

	memset(&tm, 0, sizeof(tm));
	tm.tm_mon = -1;
	end = strptime_l(s, fmt, &tm, loc);
	ATF_CHECK_MSG(end != NULL && *end == '\0',
	    "strptime(\"%s\", \"%s\") stopped at %s", s, fmt,
	    end == NULL ? "NULL" : end);
	ATF_CHECK_EQ_MSG(tm.tm_mon, mon, "strptime(\"%s\", \"%s\"): month %d",
	    s, fmt, tm.tm_mon);
}

ATF_TC(altmon_posix);
ATF_TC_HEAD(altmon_posix, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "POSIX locale: ALTMON and ABALTMON equal MON and ABMON");
}
ATF_TC_BODY(altmon_posix, tc)
{
	locale_t loc = time_locale("C");
	int i;

	for (i = 0; i < 12; i++) {
		ATF_CHECK_STREQ(nl_langinfo_l(ALTMON_1 + i, loc),
		    nl_langinfo_l(MON_1 + i, loc));
		ATF_CHECK_STREQ(nl_langinfo_l(ABALTMON_1 + i, loc),
		    nl_langinfo_l(ABMON_1 + i, loc));
	}
	ATF_CHECK_STREQ(nl_langinfo(ALTMON_1), "January");
	ATF_CHECK_STREQ(nl_langinfo(ABALTMON_12), "Dec");
	check_fmt(loc, 1, "%OB", "February");
	check_fmt(loc, 1, "%Ob", "Feb");
	check_parse(loc, "March", "%OB", 2);
	check_parse(loc, "Mar", "%Ob", 2);
	/* Next to the new items, nothing is defined. */
	ATF_CHECK_STREQ(nl_langinfo(ALTMON_1 - 1), "");
	ATF_CHECK_STREQ(nl_langinfo(ABALTMON_12 + 1), "");
	ATF_CHECK_STREQ(nl_langinfo(-1), "");
	freelocale(loc);
}

ATF_TC(altmon_ru);
ATF_TC_HEAD(altmon_ru, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "ru_RU: genitive in MON and %%B, nominative in ALTMON and %%OB");
}
ATF_TC_BODY(altmon_ru, tc)
{
	locale_t loc = time_locale("ru_RU.UTF-8");

	ATF_CHECK_STREQ(nl_langinfo_l(MON_1, loc), "января");
	ATF_CHECK_STREQ(nl_langinfo_l(ALTMON_1, loc), "январь");
	ATF_CHECK_STREQ(nl_langinfo_l(ABMON_3, loc), "марта");
	ATF_CHECK_STREQ(nl_langinfo_l(ABALTMON_3, loc), "март");
	check_fmt(loc, 0, "%B", "января");
	check_fmt(loc, 0, "%OB", "январь");
	check_fmt(loc, 2, "%b", "марта");
	check_fmt(loc, 2, "%Ob", "март");
	check_fmt(loc, 4, "%Ob", "май");
	/* Either form parses, with any of %B %b %h %OB %Ob %Oh. */
	check_parse(loc, "января", "%B", 0);
	check_parse(loc, "январь", "%B", 0);
	check_parse(loc, "январь", "%OB", 0);
	check_parse(loc, "марта", "%Ob", 2);
	check_parse(loc, "март", "%b", 2);
	check_parse(loc, "май", "%Oh", 4);
	freelocale(loc);
}

ATF_TC(altmon_pl);
ATF_TC_HEAD(altmon_pl, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pl_PL: strptime takes the longest name, not the first prefix");
}
ATF_TC_BODY(altmon_pl, tc)
{
	locale_t loc = time_locale("pl_PL.UTF-8");

	ATF_CHECK_STREQ(nl_langinfo_l(MON_1, loc), "stycznia");
	ATF_CHECK_STREQ(nl_langinfo_l(ALTMON_1, loc), "styczeń");
	check_fmt(loc, 11, "%OB", "grudzień");
	/* "sty" (ABMON_1) is a prefix of both full forms. */
	check_parse(loc, "styczeń", "%b", 0);
	check_parse(loc, "stycznia", "%b", 0);
	check_parse(loc, "sty", "%b", 0);
	check_parse(loc, "1 lutego 2026", "%d %B %Y", 1);
	check_parse(loc, "luty 2026", "%OB %Y", 1);
	freelocale(loc);
}

ATF_TC(altmon_lt);
ATF_TC_HEAD(altmon_lt, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "lt_LT: dates use the genitive, the stand-alone name is nominative");
}
ATF_TC_BODY(altmon_lt, tc)
{
	locale_t loc = time_locale("lt_LT.UTF-8");

	check_fmt(loc, 0, "%B", "sausio");
	check_fmt(loc, 0, "%OB", "sausis");
	freelocale(loc);
}

ATF_TC(altmon_fallback);
ATF_TC_HEAD(altmon_fallback, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A locale file without stand-alone names gets MON and ABMON");
}
ATF_TC_BODY(altmon_fallback, tc)
{
	/* ja_JP.ct is installed without the altmon keys. */
	locale_t loc = time_locale("ja_JP.ct");
	int i;

	for (i = 0; i < 12; i++) {
		ATF_CHECK_STREQ(nl_langinfo_l(ALTMON_1 + i, loc),
		    nl_langinfo_l(MON_1 + i, loc));
		ATF_CHECK_STREQ(nl_langinfo_l(ABALTMON_1 + i, loc),
		    nl_langinfo_l(ABMON_1 + i, loc));
	}
	ATF_CHECK(strlen(nl_langinfo_l(ALTMON_1, loc)) > 0);
	freelocale(loc);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, altmon_posix);
	ATF_TP_ADD_TC(tp, altmon_ru);
	ATF_TP_ADD_TC(tp, altmon_pl);
	ATF_TP_ADD_TC(tp, altmon_lt);
	ATF_TP_ADD_TC(tp, altmon_fallback);

	return atf_no_error();
}
