/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The wide integer conversions must split their input exactly as the
 * narrow ones do.  In particular a 0x with no hex digit after it is
 * the number 0 followed by "x...": the end pointer goes after the 0
 * (C 7.24.1.7 subject sequence, by reference from 7.31.4.1.2).
 */

#include <atf-c.h>
#include <inttypes.h>
#include <stdlib.h>
#include <wchar.h>

static const struct {
	const char	*s;
	int		 base;
} cases[] = {
	{ "0x",		0 },
	{ "0x",		16 },
	{ "0xg",	0 },
	{ "0Xz",	16 },
	{ "-0x",	0 },
	{ "  +0x q",	16 },
	{ "0x1f",	0 },
	{ "0X1F",	16 },
	{ "0x0",	0 },
	{ "017",	0 },
	{ "0",		0 },
	{ "x1",		16 },
	{ "",		0 },
};

static void
widen(wchar_t *w, size_t n, const char *s)
{
	size_t i;

	for (i = 0; s[i] != '\0' && i + 1 < n; i++)
		w[i] = (wchar_t)(unsigned char)s[i];
	w[i] = L'\0';
}

#define	SAME(wfn, nfn, type)						\
	for (size_t i = 0; i < __arraycount(cases); i++) {		\
		wchar_t w[32], *wend;					\
		char *nend;						\
		widen(w, __arraycount(w), cases[i].s);			\
		type wv = wfn(w, &wend, cases[i].base);			\
		type nv = nfn(cases[i].s, &nend, cases[i].base);	\
		ATF_CHECK_MSG(wv == nv && wend - w == nend - cases[i].s,\
		    "%s(L\"%s\", %d) = %jd, %td used; %s: %jd, %td used",\
		    #wfn, cases[i].s, cases[i].base, (intmax_t)wv,	\
		    wend - w, #nfn, (intmax_t)nv, nend - cases[i].s);	\
	}

ATF_TC_WITHOUT_HEAD(hex_prefix_without_digit);
ATF_TC_BODY(hex_prefix_without_digit, tc)
{
	wchar_t *end;

	ATF_CHECK_EQ(wcstol(L"0xg", &end, 0), 0);
	ATF_CHECK_MSG(*end == L'x', "end at L'%lc', want L'x'", (wint_t)*end);
	ATF_CHECK_EQ(wcstoul(L"0x", &end, 16), 0);
	ATF_CHECK_MSG(*end == L'x', "end at L'%lc', want L'x'", (wint_t)*end);
}

ATF_TC_WITHOUT_HEAD(same_as_narrow);
ATF_TC_BODY(same_as_narrow, tc)
{
	SAME(wcstol, strtol, long);
	SAME(wcstoul, strtoul, unsigned long);
	SAME(wcstoll, strtoll, long long);
	SAME(wcstoull, strtoull, unsigned long long);
	SAME(wcstoimax, strtoimax, intmax_t);
	SAME(wcstoumax, strtoumax, uintmax_t);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, hex_prefix_without_digit);
	ATF_TP_ADD_TC(tp, same_as_narrow);

	return atf_no_error();
}
