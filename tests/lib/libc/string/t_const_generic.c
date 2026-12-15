/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23's generic search functions (7.24.5.1, 7.26.5, 7.31.4.5) return a
 * pointer to const when the searched object is const, and a plain
 * pointer otherwise.  The types are checked at compile time; the
 * values, and that the argument is evaluated once, at run time.
 */

#define	_ISOC23_SOURCE
#include <atf-c.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define	IS(e, t)	_Generic((e), t: 1, default: 0)

static const char cs[] = "hello, world";
static char ms[] = "hello, world";
static const wchar_t cws[] = L"hello, world";
static wchar_t mws[] = L"hello, world";
static const int cia[] = { 1, 3, 5, 7 };
static int mia[] = { 1, 3, 5, 7 };

static int
cmp(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

/* const in, const out */
_Static_assert(IS(memchr(cs, 'o', sizeof(cs)), const void *), "memchr");
_Static_assert(IS(strchr(cs, 'o'), const char *), "strchr");
_Static_assert(IS(strrchr(cs, 'o'), const char *), "strrchr");
_Static_assert(IS(strpbrk(cs, "wd"), const char *), "strpbrk");
_Static_assert(IS(strstr(cs, "wor"), const char *), "strstr");
_Static_assert(IS(wcschr(cws, L'o'), const wchar_t *), "wcschr");
_Static_assert(IS(wcsrchr(cws, L'o'), const wchar_t *), "wcsrchr");
_Static_assert(IS(wcspbrk(cws, L"wd"), const wchar_t *), "wcspbrk");
_Static_assert(IS(wcsstr(cws, L"wor"), const wchar_t *), "wcsstr");
_Static_assert(IS(wmemchr(cws, L'o', 12), const wchar_t *), "wmemchr");
_Static_assert(IS(bsearch(&cia[1], cia, 4, sizeof(int), cmp), const void *),
    "bsearch");

/* plain in, plain out */
_Static_assert(IS(memchr(ms, 'o', sizeof(ms)), void *), "memchr m");
_Static_assert(IS(strchr(ms, 'o'), char *), "strchr m");
_Static_assert(IS(strrchr(ms, 'o'), char *), "strrchr m");
_Static_assert(IS(strpbrk(ms, "wd"), char *), "strpbrk m");
_Static_assert(IS(strstr(ms, "wor"), char *), "strstr m");
_Static_assert(IS(wcschr(mws, L'o'), wchar_t *), "wcschr m");
_Static_assert(IS(wcsrchr(mws, L'o'), wchar_t *), "wcsrchr m");
_Static_assert(IS(wcspbrk(mws, L"wd"), wchar_t *), "wcspbrk m");
_Static_assert(IS(wcsstr(mws, L"wor"), wchar_t *), "wcsstr m");
_Static_assert(IS(wmemchr(mws, L'o', 12), wchar_t *), "wmemchr m");
_Static_assert(IS(bsearch(&mia[1], mia, 4, sizeof(int), cmp), void *),
    "bsearch m");

/* void * stays void * (string literals depend on -Wwrite-strings) */
_Static_assert(IS(memchr((void *)ms, 'o', 3), void *), "void *");
_Static_assert(IS(memchr((const void *)ms, 'o', 3), const void *),
    "const void *");
/* the function itself keeps its prototype */
_Static_assert(IS((strchr)(cs, 'o'), char *), "(strchr)");

ATF_TC_WITHOUT_HEAD(values);
ATF_TC_BODY(values, tc)
{
	ATF_CHECK(memchr(cs, 'o', sizeof(cs)) == cs + 4);
	ATF_CHECK(strchr(cs, 'o') == cs + 4);
	ATF_CHECK(strrchr(cs, 'o') == cs + 8);
	ATF_CHECK(strpbrk(cs, "wd") == cs + 7);
	ATF_CHECK(strstr(cs, "wor") == cs + 7);
	ATF_CHECK(strchr(ms, 'z') == NULL);
	ATF_CHECK(wcschr(cws, L'o') == cws + 4);
	ATF_CHECK(wcsrchr(mws, L'o') == mws + 8);
	ATF_CHECK(wcspbrk(cws, L"wd") == cws + 7);
	ATF_CHECK(wcsstr(mws, L"wor") == mws + 7);
	ATF_CHECK(wmemchr(cws, L'o', 12) == cws + 4);
	ATF_CHECK(bsearch(&mia[2], cia, 4, sizeof(int), cmp) == &cia[2]);
	ATF_CHECK(bsearch(&mia[2], mia, 4, sizeof(int), cmp) == &mia[2]);

	/* writable through a plain result */
	*strchr(ms, ',') = ';';
	ATF_CHECK(ms[5] == ';');
}

ATF_TC_WITHOUT_HEAD(single_evaluation);
ATF_TC_BODY(single_evaluation, tc)
{
	const char *p = cs;
	int n = 0;

	ATF_CHECK(strchr((n++, p), 'w') == cs + 7);
	ATF_CHECK(strstr((n++, p), "or") == cs + 8);
	ATF_CHECK(memchr((n++, p), 'h', 1) == cs);
	ATF_CHECK(bsearch(&cia[0], (n++, cia), 4, sizeof(int), cmp) == cia);
	ATF_CHECK_EQ(n, 4);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, values);
	ATF_TP_ADD_TC(tp, single_evaluation);

	return atf_no_error();
}
