/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 7.24.1.7: with base 0 or 2 the integer conversions take a 0b or
 * 0B prefix.  Built with -std=gnu23, so the headers bind every name to
 * its __isoc23_ entry point; the classic symbols, which keep the old
 * behaviour for existing programs and binaries, are reached through
 * explicit renames.
 */

/* GCC before 15 reports 202000L for -std=gnu23: ask for C23 explicitly */
#define	_ISOC23_SOURCE

#include <atf-c.h>
#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>

/* the classic entry points */
long	classic_strtol(const char *, char **, int) __RENAME(strtol);
unsigned long long classic_strtoull(const char *, char **, int)
	    __RENAME(strtoull);
intmax_t classic_strtoimax(const char *, char **, int) __RENAME(strtoimax);
long	classic_wcstol(const wchar_t *, wchar_t **, int) __RENAME(wcstol);
intmax_t classic_strtoi(const char *, char **, int, intmax_t, intmax_t,
	    int *) __RENAME(strtoi);

struct cse {
	const char	*s;
	int		 base;
	long long	 val;
	int		 used;		/* characters converted */
};

static const struct cse c23[] = {
	{ "0b101",	0,	5,	5 },
	{ "0B11",	0,	3,	4 },
	{ "-0b11",	0,	-3,	5 },
	{ "+0b1",	0,	1,	4 },
	{ "  0b10z",	0,	2,	6 },
	{ "0b101",	2,	5,	5 },
	{ "101",	2,	5,	3 },
	{ "0b",		0,	0,	1 },	/* no binary digit: just "0" */
	{ "0b2",	0,	0,	1 },
	{ "0b",		2,	0,	1 },
	{ "0b1",	16,	0xb1,	3 },	/* b is a hex digit */
	{ "0b1",	10,	0,	1 },
	{ "0b1",	8,	0,	1 },
	{ "0x1f",	0,	31,	4 },
	{ "017",	0,	15,	3 },
};

static const struct cse classic[] = {
	{ "0b101",	0,	0,	1 },
	{ "0b101",	2,	0,	1 },
	{ "-0b11",	0,	0,	2 },
	{ "0x1f",	0,	31,	4 },
};

#define	NARROW(fn, type)						\
	for (size_t i = 0; i < __arraycount(c23); i++) {		\
		char *end;						\
		type v = fn(c23[i].s, &end, c23[i].base);		\
		ATF_CHECK_MSG(v == (type)c23[i].val &&			\
		    end - c23[i].s == c23[i].used,			\
		    "%s(\"%s\", %d): %lld, %td used", #fn, c23[i].s,	\
		    c23[i].base, (long long)v, end - c23[i].s);		\
	}

#define	NARROW_L(fn, type)						\
	for (size_t i = 0; i < __arraycount(c23); i++) {		\
		char *end;						\
		type v = fn(c23[i].s, &end, c23[i].base, loc);		\
		ATF_CHECK_MSG(v == (type)c23[i].val &&			\
		    end - c23[i].s == c23[i].used,			\
		    "%s(\"%s\", %d): %lld, %td used", #fn, c23[i].s,	\
		    c23[i].base, (long long)v, end - c23[i].s);		\
	}

ATF_TC_WITHOUT_HEAD(narrow);
ATF_TC_BODY(narrow, tc)
{
	NARROW(strtol, long);
	NARROW(strtoul, unsigned long);
	NARROW(strtoll, long long);
	NARROW(strtoull, unsigned long long);
	NARROW(strtoimax, intmax_t);
	NARROW(strtoumax, uintmax_t);
}

ATF_TC_WITHOUT_HEAD(narrow_l);
ATF_TC_BODY(narrow_l, tc)
{
	locale_t loc = newlocale(LC_ALL_MASK, "C", NULL);

	ATF_REQUIRE(loc != NULL);
	NARROW_L(strtol_l, long);
	NARROW_L(strtoul_l, unsigned long);
	NARROW_L(strtoll_l, long long);
	NARROW_L(strtoull_l, unsigned long long);
	NARROW_L(strtoimax_l, intmax_t);
	NARROW_L(strtoumax_l, uintmax_t);
	freelocale(loc);
}

static void
widen(wchar_t *w, size_t n, const char *s)
{
	size_t i;

	for (i = 0; s[i] != '\0' && i + 1 < n; i++)
		w[i] = (wchar_t)(unsigned char)s[i];
	w[i] = L'\0';
}

#define	WIDE(fn, type, ...)						\
	for (size_t i = 0; i < __arraycount(c23); i++) {		\
		wchar_t w[32], *end;					\
		widen(w, __arraycount(w), c23[i].s);			\
		type v = fn(w, &end, c23[i].base __VA_ARGS__);		\
		ATF_CHECK_MSG(v == (type)c23[i].val &&			\
		    end - w == c23[i].used,				\
		    "%s(L\"%s\", %d): %lld, %td used", #fn, c23[i].s,	\
		    c23[i].base, (long long)v, end - w);		\
	}

ATF_TC_WITHOUT_HEAD(wide);
ATF_TC_BODY(wide, tc)
{
	locale_t loc = newlocale(LC_ALL_MASK, "C", NULL);

	ATF_REQUIRE(loc != NULL);
	WIDE(wcstol, long);
	WIDE(wcstoul, unsigned long);
	WIDE(wcstoll, long long);
	WIDE(wcstoull, unsigned long long);
	WIDE(wcstoimax, intmax_t);
	WIDE(wcstoumax, uintmax_t);
	WIDE(wcstol_l, long, , loc);
	WIDE(wcstoul_l, unsigned long, , loc);
	WIDE(wcstoll_l, long long, , loc);
	WIDE(wcstoull_l, unsigned long long, , loc);
	WIDE(wcstoimax_l, intmax_t, , loc);
	WIDE(wcstoumax_l, uintmax_t, , loc);
	freelocale(loc);
}

ATF_TC_WITHOUT_HEAD(strtoi);
ATF_TC_BODY(strtoi, tc)
{
	char *end;
	int e;

	ATF_CHECK_EQ(strtoi("0b101", &end, 0, 0, 100, &e), 5);
	ATF_CHECK_EQ(e, 0);
	ATF_CHECK_EQ(strtou("0B11", &end, 2, 0, 100, &e), 3);
	ATF_CHECK_EQ(e, 0);
	/* "0" converted, "b2" left over */
	ATF_CHECK_EQ(strtoi("0b2", &end, 0, 0, 100, &e), 0);
	ATF_CHECK_EQ(e, ENOTSUP);
	ATF_CHECK_EQ(*end, 'b');
}

ATF_TC_WITHOUT_HEAD(classic_unchanged);
ATF_TC_BODY(classic_unchanged, tc)
{
	for (size_t i = 0; i < __arraycount(classic); i++) {
		char *end;
		long v = classic_strtol(classic[i].s, &end, classic[i].base);

		ATF_CHECK_MSG(v == classic[i].val &&
		    end - classic[i].s == classic[i].used,
		    "strtol(\"%s\", %d): %ld, %td used", classic[i].s,
		    classic[i].base, v, end - classic[i].s);
	}

	char *end;
	wchar_t *wend;
	int e;

	ATF_CHECK_EQ(classic_strtoull("0b11", &end, 0), 0);
	ATF_CHECK_EQ(*end, 'b');
	ATF_CHECK_EQ(classic_strtoimax("0b11", &end, 0), 0);
	ATF_CHECK_EQ(*end, 'b');
	ATF_CHECK_EQ(classic_wcstol(L"0b11", &wend, 0), 0);
	ATF_CHECK_EQ(*wend, L'b');
	ATF_CHECK_EQ(classic_strtoi("0b11", &end, 0, 0, 100, &e), 0);
	ATF_CHECK_EQ(e, ENOTSUP);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, narrow);
	ATF_TP_ADD_TC(tp, narrow_l);
	ATF_TP_ADD_TC(tp, wide);
	ATF_TP_ADD_TC(tp, strtoi);
	ATF_TP_ADD_TC(tp, classic_unchanged);

	return atf_no_error();
}
