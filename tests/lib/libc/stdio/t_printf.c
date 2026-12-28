/* $NetBSD: t_printf.c,v 1.20 2026/04/10 20:36:21 rillig Exp $ */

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

#include <sys/types.h>
#include <sys/resource.h>

#include <atf-c.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

ATF_TC(snprintf_c99);
ATF_TC_HEAD(snprintf_c99, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Test printf(3) C99 conformance (PR lib/22019)");
}

ATF_TC_BODY(snprintf_c99, tc)
{
	char s[4];

	(void)memset(s, '\0', sizeof(s));
	(void)snprintf(s, sizeof(s), "%#.o", 0);
	(void)printf("printf = %#.o\n", 0);
	(void)fprintf(stderr, "snprintf = %s", s);

	ATF_REQUIRE(strlen(s) == 1);
	ATF_REQUIRE(s[0] == '0');
}

ATF_TC(snprintf_dotzero);
ATF_TC_HEAD(snprintf_dotzero, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "PR lib/32951: %%.0f formats (0.0,0.5] to \"0.\"");
}

ATF_TC_BODY(snprintf_dotzero, tc)
{
	char s[4];

	ATF_CHECK(snprintf(s, sizeof(s), "%.0f", 0.1) == 1);
	ATF_REQUIRE_STREQ(s, "0");
}

ATF_TC(snprintf_posarg);
ATF_TC_HEAD(snprintf_posarg, tc)
{

	atf_tc_set_md_var(tc, "descr", "test for positional arguments");
}

ATF_TC_BODY(snprintf_posarg, tc)
{
	char s[16];

	ATF_CHECK(snprintf(s, sizeof(s), "%1$d", -23) == 3);
	ATF_REQUIRE_STREQ(s, "-23");
}

ATF_TC(snprintf_posarg_width);
ATF_TC_HEAD(snprintf_posarg_width, tc)
{

	atf_tc_set_md_var(tc, "descr", "test for positional arguments with "
	    "field width");
}

ATF_TC_BODY(snprintf_posarg_width, tc)
{
	char s[16];

	ATF_CHECK(snprintf(s, sizeof(s), "%1$*2$d", -23, 4) == 4);
	ATF_REQUIRE_STREQ(s, " -23");
}

ATF_TC(snprintf_posarg_error);
ATF_TC_HEAD(snprintf_posarg_error, tc)
{

	atf_tc_set_md_var(tc, "descr", "test for positional arguments out "
	    "of bounds");
}

ATF_TC_BODY(snprintf_posarg_error, tc)
{
	char s[16], fmt[32];

	snprintf(fmt, sizeof(fmt), "%%%zu$d", SIZE_MAX / sizeof(size_t));

	ATF_CHECK(snprintf(s, sizeof(s), fmt, -23) == -1);
}

ATF_TC(snprintf_huge_n);
ATF_TC_HEAD(snprintf_huge_n, tc)
{

	atf_tc_set_md_var(tc, "descr", "n larger than INT_MAX only bounds "
	    "the bytes stored (POSIX.1-2024)");
}

ATF_TC_BODY(snprintf_huge_n, tc)
{
	static const size_t ns[] = {
		(size_t)INT_MAX + 1, (size_t)INT_MAX + 10, SIZE_MAX,
	};
	char s[16];
	size_t i;

	for (i = 0; i < __arraycount(ns); i++) {
		memset(s, 'z', sizeof(s));
		errno = 0;
		ATF_CHECK_EQ_MSG(snprintf(s, ns[i], "%d-%s", 42, "ok"), 5,
		    "n = %zu: errno %d", ns[i], errno);
		ATF_CHECK_STREQ(s, "42-ok");
		ATF_CHECK_EQ(s[6], 'z');

		memset(s, 'z', sizeof(s));
		ATF_CHECK_EQ_MSG(snprintf_ss(s, ns[i], "%d-%s", 42, "ok"), 5,
		    "snprintf_ss, n = %zu", ns[i]);
		ATF_CHECK_STREQ(s, "42-ok");
	}
}

ATF_TC(snprintf_float);
ATF_TC_HEAD(snprintf_float, tc)
{

	atf_tc_set_md_var(tc, "descr", "test that floating conversions don't"
	    " leak memory");
}

ATF_TC_BODY(snprintf_float, tc)
{
	union {
		double d;
		uint64_t bits;
	} u;
	uint32_t ul, uh;
	time_t now;
	char buf[1000];
	struct rlimit rl;

	time(&now);
	srand(now);
	printf("seed %u\n", (unsigned)now);

	/*
	 * The limits below are smaller than the process already is, so
	 * no new mapping can be made from then on.  The conversion
	 * allocates by the length of its digit string, so convert every
	 * magnitude once first: then each allocation size has heap ready,
	 * instead of passing by what happened to be there.  A leak still
	 * runs out of it.
	 */
	for (double d = DBL_TRUE_MIN; d < DBL_MAX / 10; d *= 10)
		ATF_CHECK(snprintf(buf, sizeof buf, " %.2f", d) != -1);
	ATF_CHECK(snprintf(buf, sizeof buf, " %.2f", DBL_MAX) != -1);

	rl.rlim_cur = rl.rlim_max = 1 * 1024 * 1024;
	ATF_CHECK(setrlimit(RLIMIT_AS, &rl) != -1);
	rl.rlim_cur = rl.rlim_max = 1 * 1024 * 1024;
	ATF_CHECK(setrlimit(RLIMIT_DATA, &rl) != -1);
	for (size_t i = 0; i < 10000; i++) {
		ul = rand();
		uh = rand();
		u.bits = (uint64_t)uh << 32 | ul;
		ATF_CHECK(snprintf(buf, sizeof buf, " %.2f", u.d) != -1);
	}
}

ATF_TC(sprintf_zeropad);
ATF_TC_HEAD(sprintf_zeropad, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test output format zero padding (PR lib/44113)");
}

ATF_TC_BODY(sprintf_zeropad, tc)
{
	char str[1024];

	ATF_CHECK(sprintf(str, "%010f", 0.0) == 10);
	ATF_REQUIRE_STREQ(str, "000.000000");

	/* ieeefp */
#ifndef __vax__
	/* printf(3) should ignore zero padding for nan/inf */
	ATF_CHECK(sprintf(str, "%010f", NAN) == 10);
	ATF_REQUIRE_STREQ(str, "       nan");
	ATF_CHECK(sprintf(str, "%010f", INFINITY) == 10);
	ATF_REQUIRE_STREQ(str, "       inf");
#endif
}

ATF_TC(snprintf_double_a);
ATF_TC_HEAD(snprintf_double_a, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test printf a format");
}

ATF_TC_BODY(snprintf_double_a, tc)
{
	char buf[1000];

	snprintf(buf, sizeof buf, "%.3a", (double)10.6);
	ATF_CHECK_MSG((strcmp(buf, "0x1.533p+3") == 0 ||
		strcmp(buf, "0x2.a66p+2") == 0 ||
		strcmp(buf, "0x5.4cdp+1") == 0 ||
		strcmp(buf, "0xa.99ap+0") == 0),
	    "buf=%s", buf);

	snprintf(buf, sizeof buf, "%a", (double)0.125);
	ATF_CHECK_MSG((strcmp(buf, "0x1p-3") == 0 ||
		strcmp(buf, "0x2p-4") == 0 ||
		strcmp(buf, "0x4p-5") == 0 ||
		strcmp(buf, "0x8p-6") == 0),
	    "buf=%s", buf);
}

ATF_TC(snprintf_long_double_a);
ATF_TC_HEAD(snprintf_long_double_a, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test printf La format");
}

ATF_TC_BODY(snprintf_long_double_a, tc)
{
	char buf[1000];

	snprintf(buf, sizeof buf, "%.3La", 10.6L);
	ATF_CHECK_MSG((strcmp(buf, "0x1.533p+3") == 0 ||
		strcmp(buf, "0x2.a66p+2") == 0 ||
		strcmp(buf, "0x5.4cdp+1") == 0 ||
		strcmp(buf, "0xa.99ap+0") == 0),
	    "buf=%s", buf);

	snprintf(buf, sizeof buf, "%La", 0.125L);
	ATF_CHECK_MSG((strcmp(buf, "0x1p-3") == 0 ||
		strcmp(buf, "0x2p-4") == 0 ||
		strcmp(buf, "0x4p-5") == 0 ||
		strcmp(buf, "0x8p-6") == 0),
	    "buf=%s", buf);

	/*
	 * Test case adapted from:
	 *
	 * https://mail-index.netbsd.org/tech-userlevel/2020/04/11/msg012329.html
	 */
#if LDBL_MAX_EXP >= 16384 && LDBL_MANT_DIG >= 64
	snprintf(buf, sizeof buf, "%La", -0xc.ecececececececep+3788L);
	ATF_CHECK_MSG((strcmp(buf, "-0x1.9d9d9d9d9d9d9d9cp+3791") == 0 ||
		strcmp(buf, "-0x3.3b3b3b3b3b3b3b38p+3790") == 0 ||
		strcmp(buf, "-0x6.7676767676767674p+3789") == 0 ||
		strcmp(buf, "-0xc.ecececececececep+3788") == 0),
	    "buf=%s", buf);
#endif

#if LDBL_MAX_EXP >= 16384 && LDBL_MANT_DIG >= 113
	snprintf(buf, sizeof buf, "%La",
	    -0x1.cecececececececececececececep+3791L);
	ATF_CHECK_MSG((strcmp(buf,
		    "-0x1.cecececececececececececececep+3791") == 0 ||
		strcmp(buf, "-0x3.3333333333333338p+3790") == 0 ||
		strcmp(buf, "-0x6.767676767676767p+3789") == 0 ||
		strcmp(buf, "-0xc.ecececececececep+3788") == 0),
	    "buf=%s", buf);
#endif
}

/* is "long double" and "double" different? */
#if (__LDBL_MANT_DIG__ != __DBL_MANT_DIG__) || \
    (__LDBL_MAX_EXP__ != __DBL_MAX_EXP__)
#define WIDE_DOUBLE
#endif

#ifndef WIDE_DOUBLE
ATF_TC(pr57250_fix);
ATF_TC_HEAD(pr57250_fix, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test for PR 57250: dtoa mishandles infinite doubles on 32bit big endian machines");
}

ATF_TC_BODY(pr57250_fix, tc)
{
	char *eptr;
	char buf[1000];
	long double ld;

	errno = 0;
	ld = strtold("1e309", &eptr);
	ATF_CHECK(errno != 0);
	ld = (double)ld;
	ATF_CHECK(isfinite(ld) == 0);
	snprintf(buf, sizeof buf, "%Lf\n", ld);
#ifndef __vax__
	ATF_REQUIRE_STREQ(buf, "inf\n");
#endif
}
#endif


/*
 * A NaN prints in C's [-]nan style: the minus sign follows its sign
 * bit, and the + and space flags apply as for numbers.
 */
ATF_TC_WITHOUT_HEAD(nan_sign);
ATF_TC_BODY(nan_sign, tc)
{
	const double pn = __builtin_nan(""), nn = -__builtin_nan("");
	const long double npl = -__builtin_nanl("");
	char b[32];
	wchar_t wb[32];

#define	NANIS(want, ...)						\
	do {								\
		snprintf(b, sizeof(b), __VA_ARGS__);			\
		ATF_CHECK_MSG(strcmp(b, want) == 0,			\
		    "%s: got \"%s\", want \"%s\"", #__VA_ARGS__, b, want);\
	} while (0)

	ATF_REQUIRE(signbit(nn) && !signbit(pn));
	NANIS("nan", "%f", pn);
	NANIS("-nan", "%f", nn);
	NANIS("-NAN", "%F", nn);
	NANIS("-nan", "%e", nn);
	NANIS("-NAN", "%G", nn);
	NANIS("-nan", "%a", nn);
	NANIS("-NAN", "%A", nn);
	NANIS("-nan", "%Lf", npl);
	NANIS("-nan", "%La", npl);
	NANIS("+nan", "%+f", pn);
	NANIS(" nan", "% f", pn);
	NANIS("-nan", "%+f", nn);
	NANIS(" -nan", "%5f", nn);
	NANIS("-nan ", "%-5f", nn);
	NANIS(" -nan", "%05f", nn);
#undef	NANIS

	swprintf(wb, __arraycount(wb), L"%f|%+F", nn, pn);
	ATF_CHECK_MSG(wcscmp(wb, L"-nan|+NAN") == 0, "wide: got \"%ls\"",
	    wb);
}

/*
 * POSIX fprintf(): "[EOVERFLOW] The value to be returned is greater
 * than {INT_MAX}."  A width, precision or argument number that does
 * not fit in an int gives the same, without undefined behaviour.
 */
/*
 * Formats the compiler must not check: they are wrong on purpose.
 */
static int
snprintf_unchecked(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	int rv;

	va_start(ap, fmt);
	rv = vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return rv;
}

ATF_TC(printf_eoverflow);
ATF_TC_HEAD(printf_eoverflow, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "printf output or numbers beyond INT_MAX fail with EOVERFLOW");
}

ATF_TC_BODY(printf_eoverflow, tc)
{
	char buf[16];

	errno = 0;
	ATF_CHECK_EQ(snprintf_unchecked(NULL, 0, "%*d%*d", INT_MAX, 1, 2, 3), -1);
	ATF_CHECK_EQ_MSG(errno, EOVERFLOW, "long output: errno %d", errno);
	errno = 0;
	ATF_CHECK_EQ(snprintf_unchecked(buf, sizeof(buf), "%99999999999d", 1), -1);
	ATF_CHECK_EQ_MSG(errno, EOVERFLOW, "width digits: errno %d", errno);
	errno = 0;
	ATF_CHECK_EQ(snprintf_unchecked(buf, sizeof(buf), "%.99999999999d", 1), -1);
	ATF_CHECK_EQ_MSG(errno, EOVERFLOW, "precision digits: errno %d",
	    errno);
	errno = 0;
	ATF_CHECK_EQ(snprintf_unchecked(buf, sizeof(buf), "%*d", INT_MIN, 1), -1);
	ATF_CHECK_EQ_MSG(errno, EOVERFLOW, "width INT_MIN: errno %d", errno);
	errno = 0;
	ATF_CHECK_EQ(snprintf_unchecked(buf, sizeof(buf), "%99999999999$d", 1), -1);
	ATF_CHECK_EQ_MSG(errno, EOVERFLOW, "argument number: errno %d",
	    errno);
	errno = 0;
	ATF_CHECK_EQ(snprintf_unchecked(buf, sizeof(buf), "%1$d %99999999999$d", 1, 2),
	    -1);
	ATF_CHECK_EQ_MSG(errno, EOVERFLOW, "later argument number: errno %d",
	    errno);

	/* Positional arguments still work. */
	ATF_CHECK_EQ(snprintf_unchecked(buf, sizeof(buf), "%2$d%1$d", 1, 2), 2);
	ATF_CHECK_STREQ(buf, "21");
}

ATF_TC(percent_m);
ATF_TC_HEAD(percent_m, tc)
{

	atf_tc_set_md_var(tc, "descr", "%%m writes the message for errno");
}

/*
 * Not literals: the compiler may know %m only for syslog(3).  Those without
 * other conversions get an unused argument, for -Wformat-security.
 */
static const char *volatile m_plain = "<%m>";
static const char *volatile m_args = "%d %m %s";
static const char *volatile m_width = "[%60m][%-60m][%.3m]";
static const char *volatile m_pos = "%2$s %m %1$d";

ATF_TC_BODY(percent_m, tc)
{
	char got[512], want[512];
	const char *msg;
	int n;

	msg = strerror(ENOENT);
	errno = ENOENT;
	n = snprintf(got, sizeof(got), m_plain, 0);
	snprintf(want, sizeof(want), "<%s>", msg);
	ATF_CHECK_STREQ(got, want);
	ATF_CHECK_EQ(n, (int)strlen(want));

	errno = ENOENT;
	snprintf(got, sizeof(got), m_args, 7, "end");
	snprintf(want, sizeof(want), "%d %s %s", 7, msg, "end");
	ATF_CHECK_STREQ(got, want);

	errno = ENOENT;
	snprintf(got, sizeof(got), m_width, 0);
	snprintf(want, sizeof(want), "[%60s][%-60s][%.3s]", msg, msg, msg);
	ATF_CHECK_STREQ(got, want);

	errno = ENOENT;
	snprintf(got, sizeof(got), m_pos, 7, "first");
	snprintf(want, sizeof(want), "first %s 7", msg);
	ATF_CHECK_STREQ(got, want);

	errno = 12345;
	snprintf(got, sizeof(got), m_plain, 0);
	snprintf(want, sizeof(want), "<%s>", strerror(12345));
	ATF_CHECK_STREQ(got, want);
}

ATF_TC(percent_m_wide);
ATF_TC_HEAD(percent_m_wide, tc)
{

	atf_tc_set_md_var(tc, "descr", "%%m in the wide functions");
}

ATF_TC_BODY(percent_m_wide, tc)
{
	wchar_t got[256], want[256];

	errno = EACCES;
	ATF_REQUIRE(swprintf(got, __arraycount(got), L"%d <%m> %.4m", 7) > 0);
	ATF_REQUIRE(swprintf(want, __arraycount(want), L"%d <%s> %.4s", 7,
	    strerror(EACCES), strerror(EACCES)) > 0);
	ATF_CHECK(wcscmp(got, want) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, snprintf_c99);
	ATF_TP_ADD_TC(tp, snprintf_dotzero);
	ATF_TP_ADD_TC(tp, snprintf_posarg);
	ATF_TP_ADD_TC(tp, snprintf_posarg_width);
	ATF_TP_ADD_TC(tp, snprintf_posarg_error);
	ATF_TP_ADD_TC(tp, snprintf_huge_n);
	ATF_TP_ADD_TC(tp, snprintf_float);
	ATF_TP_ADD_TC(tp, sprintf_zeropad);
	ATF_TP_ADD_TC(tp, snprintf_double_a);
	ATF_TP_ADD_TC(tp, snprintf_long_double_a);
#ifndef WIDE_DOUBLE
	ATF_TP_ADD_TC(tp, pr57250_fix);
#endif

	ATF_TP_ADD_TC(tp, nan_sign);
	ATF_TP_ADD_TC(tp, percent_m);
	ATF_TP_ADD_TC(tp, percent_m_wide);
	ATF_TP_ADD_TC(tp, printf_eoverflow);

	return atf_no_error();
}
