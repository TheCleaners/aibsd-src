/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 scanf additions (7.23.6.2, 7.31.2.2): the b conversion with its
 * optional 0b or 0B, and the wN and wfN length modifiers, narrow and
 * wide, the <inttypes.h> SCNb macros, and %i taking 0b (int_prefix:
 * every entry point, and the classic sscanf that still stops at the b).
 */

/* GCC before 15 reports 202000L for -std=gnu23: ask for C23 explicitly */
#define	_ISOC23_SOURCE

#include <atf-c.h>
#include <locale.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* scan s with "%b%n": the value, and how much of s it took */
#define	SCAN_B(s, want, used) do {					\
	unsigned v_ = 12345;						\
	int n_ = -1;							\
	int r_ = sscanf(s, "%b%n", &v_, &n_);				\
	ATF_CHECK_MSG(r_ == 1 && v_ == (unsigned)(want) && n_ == (used),\
	    "\"%s\": r=%d v=%u n=%d, want %u and %d", s, r_, v_, n_,	\
	    (unsigned)(want), used);					\
} while (0)

ATF_TC_WITHOUT_HEAD(binary);
ATF_TC_BODY(binary, tc)
{
	unsigned v = 77;
	int n = -1;

	SCAN_B("101", 5, 3);
	SCAN_B("0b101", 5, 5);
	SCAN_B("0B101", 5, 5);
	SCAN_B("  0b0", 0, 5);
	SCAN_B("+0b11", 3, 5);
	SCAN_B("-1", -1U, 2);
	SCAN_B("-0b11", -3U, 5);
	SCAN_B("0b", 0, 1);		/* b alone is not a digit: pushed back */
	SCAN_B("0x5", 0, 1);		/* no hex prefix for %b */
	SCAN_B("1012", 5, 3);
	SCAN_B("00b1", 0, 2);		/* prefix only right after one 0 */
	SCAN_B("11111111111111111111111111111111", 0xffffffffU, 32);

	/* not a binary digit at all */
	ATF_CHECK_EQ(sscanf("2", "%b", &v), 0);
	ATF_CHECK_EQ(v, 77);
	ATF_CHECK_EQ(sscanf("b1", "%b", &v), 0);

	/* widths count the prefix */
	ATF_CHECK_EQ(sscanf("0b101", "%3b%n", &v, &n), 1);
	ATF_CHECK_EQ(v, 1);
	ATF_CHECK_EQ(n, 3);
	ATF_CHECK_EQ(sscanf("0b101", "%2b%n", &v, &n), 1);
	ATF_CHECK_EQ(v, 0);
	ATF_CHECK_EQ(n, 1);

	/* length modifiers */
	unsigned char hh = 0;
	unsigned long long ll = 0;
	uintmax_t j = 0;

	ATF_CHECK_EQ(sscanf("0b11111111", "%hhb", &hh), 1);
	ATF_CHECK_EQ(hh, 255);
	ATF_CHECK_EQ(sscanf("1" "000000000000000000000000000000000000000000000"
	    "000000000000000000", "%llb", &ll), 1);
	ATF_CHECK_EQ(ll, 1ULL << 63);
	ATF_CHECK_EQ(sscanf("0b1010", "%jb", &j), 1);
	ATF_CHECK_EQ(j, 10);
}

ATF_TC_WITHOUT_HEAD(unchanged);
ATF_TC_BODY(unchanged, tc)
{
	unsigned x = 0;
	int i = 0, n = -1;

	/* b is still a hex digit, and 0b still ends %i at the b here */
	ATF_CHECK_EQ(sscanf("0x1b", "%x", &x), 1);
	ATF_CHECK_EQ(x, 0x1b);
	ATF_CHECK_EQ(sscanf("1B", "%x", &x), 1);
	ATF_CHECK_EQ(x, 0x1b);
	ATF_CHECK_EQ(sscanf("0b1", "%x", &x), 1);
	ATF_CHECK_EQ(x, 0xb1);
	ATF_CHECK_EQ(sscanf("0x1b", "%i", &i), 1);
	ATF_CHECK_EQ(i, 27);
	ATF_CHECK_EQ(sscanf("017", "%i", &i), 1);
	ATF_CHECK_EQ(i, 15);
	ATF_CHECK_EQ(sscanf("0x", "%x%n", &x, &n), 1);
	ATF_CHECK_EQ(x, 0);
	ATF_CHECK_EQ(n, 1);
	ATF_CHECK_EQ(sscanf("1234567", "%o%n", &x, &n), 1);
	ATF_CHECK_EQ(x, 01234567);
	ATF_CHECK_EQ(n, 7);
}

ATF_TC_WITHOUT_HEAD(width_modifiers);
ATF_TC_BODY(width_modifiers, tc)
{
	struct {
		int8_t	before;
		int8_t	v;
		int8_t	after;
	} c8 = { 0x55, 0, 0x55 };
	int16_t h16 = 0;
	int32_t d32 = 0;
	int64_t d64 = 0;
	uint64_t b64 = 0;
	int_fast8_t f8 = 0;
	uint_fast16_t f16 = 0;
	int_fast32_t f32 = 0;
	int32_t n32 = 0;

	ATF_CHECK_EQ(sscanf("-1", "%w8d", &c8.v), 1);
	ATF_CHECK_EQ(c8.v, -1);
	ATF_CHECK_EQ(c8.before, 0x55);		/* one byte stored */
	ATF_CHECK_EQ(c8.after, 0x55);
	ATF_CHECK_EQ(sscanf("7fff", "%w16x", &h16), 1);
	ATF_CHECK_EQ(h16, 0x7fff);
	ATF_CHECK_EQ(sscanf("-2147483648", "%w32d", &d32), 1);
	ATF_CHECK_EQ(d32, INT32_MIN);
	ATF_CHECK_EQ(sscanf("-9223372036854775807", "%w64i", &d64), 1);
	ATF_CHECK_EQ(d64, -INT64_MAX);
	ATF_CHECK_EQ(sscanf("0b1" "000000000000000000000000000000000000000000000"
	    "000000000000000000", "%w64b", &b64), 1);
	ATF_CHECK_EQ(b64, UINT64_C(1) << 63);
	/*
	 * clang's format check takes int_fast8_t and int_fast16_t to be
	 * char and short; on several ports they are int here.
	 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
	ATF_CHECK_EQ(sscanf("-100", "%wf8d", &f8), 1);
	ATF_CHECK_EQ(f8, -100);
	ATF_CHECK_EQ(sscanf("65535", "%wf16u", &f16), 1);
#pragma GCC diagnostic pop
	ATF_CHECK_EQ(f16, 65535);
	ATF_CHECK_EQ(sscanf("-70000", "%wf32d", &f32), 1);
	ATF_CHECK_EQ(f32, -70000);
	ATF_CHECK_EQ(sscanf("abcde", "abcde%w32n", &n32), 0);
	ATF_CHECK_EQ(n32, 5);
}

/* invalid on purpose: the compiler must not reject them first */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunknown-warning-option"
#pragma GCC diagnostic ignored "-Wformat"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-invalid-specifier"
ATF_TC_WITHOUT_HEAD(bad_width);
ATF_TC_BODY(bad_width, tc)
{
	static const char *const bad[] = {
		"%w7d", "%w0d", "%w08d", "%w128d", "%wd", "%wfd", "%wf7d",
		"%w99999999999999999999d",
	};
	int a = 0, b = 99;

	for (size_t i = 0; i < __arraycount(bad); i++) {
		errno = 0;
		ATF_CHECK_MSG(sscanf("12", bad[i], &a) == 0 && errno == EINVAL,
		    "\"%s\" accepted", bad[i]);
	}
	/* the conversions before it still count */
	errno = 0;
	ATF_CHECK_EQ(sscanf("1 2", "%d %w3d", &a, &b), 1);
	ATF_CHECK_EQ(a, 1);
	ATF_CHECK_EQ(b, 99);
	ATF_CHECK_EQ(errno, EINVAL);
}
#pragma GCC diagnostic pop

ATF_TC_WITHOUT_HEAD(macros);
ATF_TC_BODY(macros, tc)
{
	uint8_t u8 = 0;
	uint_fast16_t uf16 = 0;
	uint64_t u64 = 0;
	uintptr_t up = 0;

	ATF_CHECK_EQ(sscanf("0b11111111", "%" SCNb8, &u8), 1);
	ATF_CHECK_EQ(u8, 255);
	ATF_CHECK_EQ(sscanf("101", "%" SCNbFAST16, &uf16), 1);
	ATF_CHECK_EQ(uf16, 5);
	ATF_CHECK_EQ(sscanf("0B1111", "%" SCNb64, &u64), 1);
	ATF_CHECK_EQ(u64, 15);
	ATF_CHECK_EQ(sscanf("1000", "%" SCNbPTR, &up), 1);
	ATF_CHECK_EQ(up, 8);
}

ATF_TC_WITHOUT_HEAD(wide);
ATF_TC_BODY(wide, tc)
{
	unsigned v = 0;
	int16_t h = 0;
	int n = -1;

	ATF_CHECK_EQ(swscanf(L"0b101 7fff", L"%b %w16x%n", &v, &h, &n), 2);
	ATF_CHECK_EQ(v, 5);
	ATF_CHECK_EQ(h, 0x7fff);
	ATF_CHECK_EQ(n, 10);
	ATF_CHECK_EQ(swscanf(L"0b2", L"%b%n", &v, &n), 1);
	ATF_CHECK_EQ(v, 0);
	ATF_CHECK_EQ(n, 1);
	ATF_CHECK_EQ(swscanf(L"0x1b", L"%x", &v), 1);
	ATF_CHECK_EQ(v, 0x1b);
	ATF_CHECK_EQ(swscanf(L"1012", L"%b%n", &v, &n), 1);
	ATF_CHECK_EQ(v, 5);
	ATF_CHECK_EQ(n, 3);
}

/* the classic entry point, which existing programs and binaries use */
int	classic_sscanf(const char *, const char *, ...) __RENAME(sscanf);

static int __scanflike(2, 3)
v_narrow(const char *str, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsscanf(str, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_wide(const wchar_t *str, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vswscanf(str, fmt, ap);
	va_end(ap);
	return r;
}

/* a stream holding s, with the wanted orientation */
static FILE *
stream(const char *s)
{
	FILE *fp = tmpfile();

	ATF_REQUIRE(fp != NULL);
	ATF_REQUIRE(fputs(s, fp) >= 0);
	rewind(fp);
	return fp;
}

ATF_TC_WITHOUT_HEAD(int_prefix);
ATF_TC_BODY(int_prefix, tc)
{
	locale_t loc = newlocale(LC_ALL_MASK, "C", NULL);
	int i = 0, j = 0, n = -1;
	FILE *fp;

	ATF_REQUIRE(loc != NULL);

	/* C23 %i: 0b selects binary */
	ATF_CHECK_EQ(sscanf("0b101", "%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 5);
	ATF_CHECK_EQ(n, 5);
	ATF_CHECK_EQ(sscanf("-0B11", "%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, -3);
	ATF_CHECK_EQ(n, 5);
	/* no binary digit after 0b: the b is pushed back, "0" read */
	ATF_CHECK_EQ(sscanf("0b2", "%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 0);
	ATF_CHECK_EQ(n, 1);
	/* binary digits only: 2 ends the number */
	ATF_CHECK_EQ(sscanf("0b1012", "%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 5);
	ATF_CHECK_EQ(n, 5);
	/* prefix only right after a single leading 0 */
	ATF_CHECK_EQ(sscanf("00b1", "%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 0);
	ATF_CHECK_EQ(n, 2);
	/* %d and %o do not take it */
	ATF_CHECK_EQ(sscanf("0b1", "%d%n", &i, &n), 1);
	ATF_CHECK_EQ(n, 1);
	ATF_CHECK_EQ(sscanf("0b1", "%o%n", &i, &n), 1);
	ATF_CHECK_EQ(n, 1);

	/* every narrow entry point */
	ATF_CHECK_EQ(sscanf_l("0b11", loc, "%i", &i), 1);
	ATF_CHECK_EQ(i, 3);
	ATF_CHECK_EQ(v_narrow("0b111", "%i", &i), 1);
	ATF_CHECK_EQ(i, 7);
	fp = stream("0b1 0b10");
	ATF_CHECK_EQ(fscanf(fp, "%i", &i), 1);
	ATF_CHECK_EQ(fscanf_l(fp, loc, "%i", &j), 1);
	ATF_CHECK_EQ(i, 1);
	ATF_CHECK_EQ(j, 2);
	fclose(fp);
	fp = stream("0b100");
	ATF_REQUIRE(dup2(fileno(fp), STDIN_FILENO) == STDIN_FILENO);
	ATF_CHECK_EQ(scanf("%i", &i), 1);
	ATF_CHECK_EQ(i, 4);
	fclose(fp);

	/* every wide entry point */
	ATF_CHECK_EQ(swscanf(L"0b101", L"%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 5);
	ATF_CHECK_EQ(n, 5);
	ATF_CHECK_EQ(swscanf(L"0b2", L"%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 0);
	ATF_CHECK_EQ(n, 1);
	ATF_CHECK_EQ(swscanf_l(L"0b11", loc, L"%i", &i), 1);
	ATF_CHECK_EQ(i, 3);
	ATF_CHECK_EQ(v_wide(L"0b111", L"%i", &i), 1);
	ATF_CHECK_EQ(i, 7);
	fp = stream("0b1 0b10");
	ATF_CHECK_EQ(fwscanf(fp, L"%i", &i), 1);
	ATF_CHECK_EQ(fwscanf_l(fp, loc, L"%i", &j), 1);
	ATF_CHECK_EQ(i, 1);
	ATF_CHECK_EQ(j, 2);
	fclose(fp);

	/* the classic symbol keeps stopping at the b */
	ATF_CHECK_EQ(classic_sscanf("0b101", "%i%n", &i, &n), 1);
	ATF_CHECK_EQ(i, 0);
	ATF_CHECK_EQ(n, 1);

	freelocale(loc);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, binary);
	ATF_TP_ADD_TC(tp, unchanged);
	ATF_TP_ADD_TC(tp, width_modifiers);
	ATF_TP_ADD_TC(tp, bad_width);
	ATF_TP_ADD_TC(tp, macros);
	ATF_TP_ADD_TC(tp, wide);
	ATF_TP_ADD_TC(tp, int_prefix);

	return atf_no_error();
}
