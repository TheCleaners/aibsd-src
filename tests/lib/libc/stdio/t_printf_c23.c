/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 printf additions (7.23.6.1, 7.31.2.1): the b and B conversions
 * and the wN and wfN length modifiers, narrow and wide, with positional
 * arguments, and the <inttypes.h> PRIb and PRIB macros.
 */

#include <atf-c.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static char buf[256];

#define	CHECK(want, ...) do {						\
	int r_ = snprintf(buf, sizeof(buf), __VA_ARGS__);		\
	ATF_CHECK_MSG(strcmp(buf, want) == 0 &&				\
	    r_ == (int)strlen(want), "%s: got \"%s\" (%d), want \"%s\"",\
	    #__VA_ARGS__, buf, r_, want);				\
} while (0)

#define	FAILS(...) do {							\
	errno = 0;							\
	int r_ = snprintf(buf, sizeof(buf), __VA_ARGS__);		\
	ATF_CHECK_MSG(r_ == -1 && errno == EINVAL,			\
	    "%s: returned %d, errno %d, \"%s\"", #__VA_ARGS__, r_,	\
	    errno, buf);						\
} while (0)

#define	ONES64	"1111111111111111111111111111111111111111111111111111111111111111"

ATF_TC_WITHOUT_HEAD(binary);
ATF_TC_BODY(binary, tc)
{
	CHECK("0", "%b", 0U);
	CHECK("101", "%b", 5U);
	CHECK("101", "%B", 5U);
	CHECK("0b101", "%#b", 5U);
	CHECK("0B101", "%#B", 5U);
	CHECK("0", "%#b", 0U);			/* no prefix for 0 */
	CHECK("00000101", "%08b", 5U);
	CHECK("0b00000101", "%#010b", 5U);
	CHECK("101   |", "%-6b|", 5U);
	CHECK("   101", "%6b", 5U);
	CHECK("000101", "%.6b", 5U);
	CHECK("", "%.0b", 0U);
	CHECK("", "%#.0b", 0U);
	/* flags that have no effect here (compilers say so) */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
	CHECK("  000101", "%08.6b", 5U);	/* precision drops 0 flag */
	CHECK("101", "%+b", 5U);		/* unsigned: no sign */
	CHECK("101", "% b", 5U);
#pragma GCC diagnostic pop
	CHECK("11111111111111111111111111111111", "%b", UINT_MAX);
	CHECK("10000000000000000000000000000000", "%b", 1U << 31);
	CHECK("101", "%hhb", 0x105U);
	CHECK("101", "%hb", 0x10005U);
	CHECK(ONES64, "%llb", ULLONG_MAX);
	CHECK(ONES64, "%jb", UINTMAX_MAX);
	CHECK(sizeof(long) == 8 ? ONES64 : &ONES64[32], "%lb", ULONG_MAX);
	CHECK(sizeof(size_t) == 8 ? ONES64 : &ONES64[32], "%zb", SIZE_MAX);
	CHECK("1010", "%tb", (ptrdiff_t)10);
	/* hex is unchanged */
	CHECK("0x1b", "%#x", 0x1bU);
	CHECK("0X1B", "%#X", 0x1bU);
}

ATF_TC_WITHOUT_HEAD(positional);
ATF_TC_BODY(positional, tc)
{
	CHECK("101 0B11", "%2$b %1$#B", 3U, 5U);
	CHECK("11 -5 1111", "%3$b %2$w32d %1$w16b", 15U, -5, 3U);
}

ATF_TC_WITHOUT_HEAD(width_modifiers);
ATF_TC_BODY(width_modifiers, tc)
{
	char want[64];
	int8_t n8 = 0;
	int64_t n64 = 0;

	CHECK("-1", "%w8d", 255);
	CHECK("255", "%w8u", 255);
	CHECK("-128", "%w8i", 128);
	CHECK("2345", "%w16x", 0x12345);
	CHECK("1111111111111111", "%w16b", 0xffff);
	CHECK("-2147483648", "%w32d", INT32_MIN);
	CHECK("37777777777", "%w32o", UINT32_MAX);
	CHECK("-9223372036854775808", "%w64d", INT64_MIN);
	CHECK("FFFFFFFFFFFFFFFF", "%w64X", UINT64_MAX);
	CHECK(ONES64, "%w64b", UINT64_MAX);
	CHECK("0x7f", "%#w8x", 0x7f);
	/* the fast types are this port's */
	snprintf(want, sizeof(want), "%" PRIuFAST8, (uint_fast8_t)65537);
	CHECK(want, "%wf8u", (uint_fast8_t)65537);
	snprintf(want, sizeof(want), "%" PRIuFAST16, (uint_fast16_t)65537);
	CHECK(want, "%wf16u", (uint_fast16_t)65537);
	snprintf(want, sizeof(want), "%" PRIdFAST32, (int_fast32_t)-7);
	CHECK(want, "%wf32d", (int_fast32_t)-7);
	CHECK("-9223372036854775807", "%wf64d", (int_fast64_t)-INT64_MAX);
	/* n stores through a pointer of that width */
	CHECK("abc", "abc%w8n", &n8);
	ATF_CHECK_EQ(n8, 3);
	CHECK("abcd", "abcd%w64n", &n64);
	ATF_CHECK_EQ(n64, 4);
}

/* invalid on purpose: the compiler must not reject them first */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunknown-warning-option"
#pragma GCC diagnostic ignored "-Wformat"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
#pragma GCC diagnostic ignored "-Wformat-invalid-specifier"
ATF_TC_WITHOUT_HEAD(bad_width);
ATF_TC_BODY(bad_width, tc)
{
	FAILS("%w7d", 1);
	FAILS("%w0d", 1);
	FAILS("%w08d", 1);
	FAILS("%w128d", 1);
	FAILS("%w99999999999999999999d", 1);
	FAILS("%wd", 1);
	FAILS("%wfd", 1);
	FAILS("%wf7d", 1);
	FAILS("ok %d %w3d", 1, 2);
	FAILS("%2$w5d %1$d", 1, 2);
}
#pragma GCC diagnostic pop

ATF_TC_WITHOUT_HEAD(macros);
ATF_TC_BODY(macros, tc)
{
	CHECK("101", "%" PRIb8, (uint8_t)5);
	CHECK("0B101", "%#" PRIB16, (uint16_t)5);
	CHECK("11111111111111111111111111111111", "%" PRIb32, UINT32_MAX);
	CHECK(ONES64, "%" PRIb64, UINT64_MAX);
	CHECK("1", "%" PRIbLEAST8, (uint_least8_t)1);
	CHECK("10", "%" PRIbFAST8, (uint_fast8_t)2);
	CHECK("11", "%" PRIbFAST16, (uint_fast16_t)3);
	CHECK("100", "%" PRIbFAST32, (uint_fast32_t)4);
	CHECK(ONES64, "%" PRIBFAST64, UINT_FAST64_MAX);
	CHECK(ONES64, "%" PRIbMAX, UINTMAX_MAX);
	CHECK("1000", "%" PRIbPTR, (uintptr_t)8);
}

ATF_TC_WITHOUT_HEAD(wide);
ATF_TC_BODY(wide, tc)
{
	wchar_t w[64];

	ATF_CHECK_EQ(swprintf(w, 64, L"%#b|%B|%w16x", 5U, 6U, 0x12345), 14);
	ATF_CHECK_MSG(wcscmp(w, L"0b101|110|2345") == 0, "got %ls", w);
	ATF_CHECK_EQ(swprintf(w, 64, L"%2$#B %1$wf32d", -3, 2U), 7);
	ATF_CHECK_MSG(wcscmp(w, L"0B10 -3") == 0, "got %ls", w);
	errno = 0;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
	ATF_CHECK_EQ(swprintf(w, 64, L"%w12d", 1), -1);
#pragma GCC diagnostic pop
	ATF_CHECK_EQ(errno, EINVAL);
}

/*
 * _PRINTF_NAN_LEN_MAX (7.23.1) bounds what printf writes for any NaN,
 * whatever its sign or payload; with our printf it must be the exact
 * maximum, so a value too small or too large both fail.
 */
ATF_TC_WITHOUT_HEAD(nan_len_max);
ATF_TC_BODY(nan_len_max, tc)
{
	const double d[] = {
		NAN, -NAN, __builtin_nan(""), __builtin_nan("1"),
		__builtin_nan("0xfffffffffffff"), -__builtin_nan("12345"),
		__builtin_nans(""), -__builtin_nans("7"),
	};
	const long double ld[] = {
		__builtin_nanl(""), -__builtin_nanl("0x7fffffff"),
		-__builtin_nansl("3"),
	};
	char out[64];
	wchar_t wout[64];
	int n, max = 0;

#define	NANLEN(call, what)						\
	do {								\
		n = (call);						\
		ATF_CHECK_MSG(n >= 0 && n <= _PRINTF_NAN_LEN_MAX,	\
		    "%s: %d characters", what, n);			\
		if (n > max)						\
			max = n;					\
	} while (0)
#define	NANFMT(c)							\
	do {								\
		for (size_t i = 0; i < __arraycount(d); i++) {		\
			NANLEN(snprintf(out, sizeof(out), "%" c, d[i]),	\
			    "%" c);					\
			NANLEN(swprintf(wout, __arraycount(wout),	\
			    L"%" c, d[i]), "wide %" c);			\
		}							\
		for (size_t i = 0; i < __arraycount(ld); i++)		\
			NANLEN(snprintf(out, sizeof(out), "%L" c, ld[i]),\
			    "%L" c);					\
	} while (0)

	NANFMT("f");
	NANFMT("F");
	NANFMT("e");
	NANFMT("E");
	NANFMT("g");
	NANFMT("G");
	NANFMT("a");
	NANFMT("A");
#undef	NANFMT
#undef	NANLEN

	ATF_CHECK_EQ_MSG(max, _PRINTF_NAN_LEN_MAX,
	    "longest NaN output %d, _PRINTF_NAN_LEN_MAX %d", max,
	    _PRINTF_NAN_LEN_MAX);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, binary);
	ATF_TP_ADD_TC(tp, positional);
	ATF_TP_ADD_TC(tp, width_modifiers);
	ATF_TP_ADD_TC(tp, bad_width);
	ATF_TP_ADD_TC(tp, macros);
	ATF_TP_ADD_TC(tp, wide);
	ATF_TP_ADD_TC(tp, nan_len_max);

	return atf_no_error();
}
