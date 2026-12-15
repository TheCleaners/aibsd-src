/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 7.24.1.3 strfromd, strfromf, strfroml: expected strings for each
 * conversion, the snprintf size rules (n == 0, truncation), special
 * values, the type each function converts, the locale decimal point,
 * and the formats that must be refused.
 */

#include <atf-c.h>
#include <errno.h>
#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define	CHECK_D(fmt, v, want) check_str(strfromd(buf, sizeof(buf), fmt, v), \
	buf, want, "strfromd", fmt)
#define	CHECK_F(fmt, v, want) check_str(strfromf(buf, sizeof(buf), fmt, v), \
	buf, want, "strfromf", fmt)
#define	CHECK_L(fmt, v, want) check_str(strfroml(buf, sizeof(buf), fmt, v), \
	buf, want, "strfroml", fmt)

static char buf[512];

static void
check_str(int ret, const char *got, const char *want, const char *fn,
    const char *fmt)
{
	ATF_CHECK_MSG(strcmp(got, want) == 0, "%s(\"%s\"): got \"%s\", want "
	    "\"%s\"", fn, fmt, got, want);
	ATF_CHECK_MSG(ret == (int)strlen(want), "%s(\"%s\"): returned %d, "
	    "want %zu", fn, fmt, ret, strlen(want));
}

ATF_TC_WITHOUT_HEAD(conversions);
ATF_TC_BODY(conversions, tc)
{
	CHECK_D("%f", 1.5, "1.500000");
	CHECK_D("%F", 1.5, "1.500000");
	CHECK_D("%.2f", 2.675, "2.67");		/* 2.67499999... */
	CHECK_D("%.0f", 0.5, "0");		/* to even */
	CHECK_D("%.0f", 1.5, "2");
	CHECK_D("%.f", 2.5, "2");		/* "." alone: precision 0 */
	CHECK_D("%e", 12345.678, "1.234568e+04");
	CHECK_D("%E", 1e-300, "1.000000E-300");
	CHECK_D("%.3e", 0.0, "0.000e+00");
	CHECK_D("%g", 100000.0, "100000");
	CHECK_D("%g", 1000000.0, "1e+06");
	CHECK_D("%G", 1e-5, "1E-05");
	CHECK_D("%.0g", 123.0, "1e+02");	/* precision 0 is 1 */
	CHECK_D("%.17g", 0.1, "0.10000000000000001");
	CHECK_D("%a", 1.0, "0x1p+0");
	CHECK_D("%A", 0.5, "0X1P-1");
	CHECK_D("%.3a", 1.0, "0x1.000p+0");
	CHECK_D("%a", -0x1.23456789abcdep+100, "-0x1.23456789abcdep+100");
	CHECK_D("%.40f", 1.0, "1.0000000000000000000000000000000000000000");
}

ATF_TC_WITHOUT_HEAD(special);
ATF_TC_BODY(special, tc)
{
	CHECK_D("%f", INFINITY, "inf");
	CHECK_D("%F", -INFINITY, "-INF");
	CHECK_D("%e", NAN, "nan");
	CHECK_D("%G", NAN, "NAN");
	CHECK_D("%a", INFINITY, "inf");
	CHECK_D("%f", -0.0, "-0.000000");
	CHECK_D("%g", -0.0, "-0");
	CHECK_D("%a", -0.0, "-0x0p+0");
	CHECK_D("%a", 0x1p-1074, "0x1p-1074");		/* subnormal */
	CHECK_D("%a", DBL_MAX, "0x1.fffffffffffffp+1023");
	CHECK_D("%.3e", DBL_TRUE_MIN, "4.941e-324");
}

ATF_TC_WITHOUT_HEAD(types);
ATF_TC_BODY(types, tc)
{
	/* strfromf converts the float, not a double near it */
	CHECK_F("%.27f", 0.1f, "0.100000001490116119384765625");
	CHECK_F("%a", 0x1.fffffep+127f, "0x1.fffffep+127");
	CHECK_F("%g", 1e-45f, "1.4013e-45");
}

ATF_TC_WITHOUT_HEAD(long_double);
ATF_TC_BODY(long_double, tc)
{
	char d[64];
	long double third = 1.0L / 3;

	CHECK_L("%.3f", 1.0L, "1.000");
	CHECK_L("%g", 1e100L, "1e+100");
	CHECK_L("%f", -INFINITY, "-inf");
	ATF_REQUIRE(snprintf(d, sizeof(d), "%.30Lg", third) > 0);
	CHECK_L("%.30g", third, d);
	ATF_REQUIRE(snprintf(d, sizeof(d), "%La", LDBL_MAX) > 0);
	CHECK_L("%a", LDBL_MAX, d);
#if LDBL_MANT_DIG > DBL_MANT_DIG
	/* a value only a long double holds must survive */
	char dd[64];

	ATF_REQUIRE(snprintf(dd, sizeof(dd), "%.30g", (double)third) > 0);
	ATF_CHECK(strcmp(d, dd) != 0);
	ATF_REQUIRE(strfroml(buf, sizeof(buf), "%.30g", third) > 0);
	ATF_CHECK_MSG(strcmp(buf, dd) != 0, "strfroml rounded to double: %s",
	    buf);
#endif
#if LDBL_MAX_EXP > DBL_MAX_EXP
	CHECK_L("%.2e", 1e4000L, "1.00e+4000");
#endif
}

ATF_TC_WITHOUT_HEAD(sizes);
ATF_TC_BODY(sizes, tc)
{
	char s[8];

	/* n == 0: nothing written, s may be NULL, full length returned */
	ATF_CHECK_EQ(strfromd(NULL, 0, "%f", 3.25), 8);
	memset(s, 'x', sizeof(s));
	ATF_CHECK_EQ(strfromd(s, 0, "%f", 3.25), 8);
	ATF_CHECK_EQ(s[0], 'x');

	/* truncation keeps n - 1 characters and the NUL */
	memset(s, 'x', sizeof(s));
	ATF_CHECK_EQ(strfromd(s, 5, "%f", 3.25), 8);
	ATF_CHECK_STREQ(s, "3.25");
	ATF_CHECK_EQ(s[5], 'x');
	ATF_CHECK_EQ(strfromd(s, 1, "%e", 1.0), 12);
	ATF_CHECK_STREQ(s, "");
	ATF_CHECK_EQ(strfromf(s, sizeof(s), "%g", 1.0f), 1);
	ATF_CHECK_STREQ(s, "1");
}

ATF_TC(locale_point);
ATF_TC_HEAD(locale_point, tc)
{
	atf_tc_set_md_var(tc, "descr", "decimal point from LC_NUMERIC");
}
ATF_TC_BODY(locale_point, tc)
{
	if (setlocale(LC_NUMERIC, "de_DE.UTF-8") == NULL)
		atf_tc_skip("no de_DE.UTF-8 locale");
	CHECK_D("%.2f", 1.5, "1,50");
	CHECK_F("%e", 2.0f, "2,000000e+00");
	CHECK_L("%g", 0.25L, "0,25");
	CHECK_D("%a", 1.5, "0x1,8p+0");
	ATF_REQUIRE(setlocale(LC_NUMERIC, "C") != NULL);
	CHECK_D("%.2f", 1.5, "1.50");
}

ATF_TC_WITHOUT_HEAD(bad_format);
ATF_TC_BODY(bad_format, tc)
{
	static const char *const bad[] = {
		"", "%", "f", "%d", "%x", "%s", "%Lf", "%lf", "%5f", "%+f",
		"%#f", "%-f", "% f", "%0f", "%.*f", "%*f", "%.-1f", "%f ",
		"x%f", "%ff", "%%", "%.2", "%.f%f", "%hf", "%Df", "%1$f",
	};
	char s[16];

	for (size_t i = 0; i < __arraycount(bad); i++) {
		memset(s, 'x', sizeof(s));
		errno = 0;
		ATF_CHECK_MSG(strfromd(s, sizeof(s), bad[i], 1.0) == -1 &&
		    errno == EINVAL && s[0] == '\0',
		    "strfromd accepted \"%s\" (s=\"%.15s\", errno %d)",
		    bad[i], s, errno);
		errno = 0;
		ATF_CHECK_MSG(strfromf(s, sizeof(s), bad[i], 1.0f) == -1 &&
		    errno == EINVAL, "strfromf accepted \"%s\"", bad[i]);
		errno = 0;
		ATF_CHECK_MSG(strfroml(s, sizeof(s), bad[i], 1.0L) == -1 &&
		    errno == EINVAL, "strfroml accepted \"%s\"", bad[i]);
	}
	/* an invalid format with n == 0 writes nothing */
	errno = 0;
	ATF_CHECK_EQ(strfromd(NULL, 0, "%d", 1.0), -1);
	ATF_CHECK_EQ(errno, EINVAL);

	/* a precision past INT_MAX */
	errno = 0;
	ATF_CHECK_EQ(strfromd(s, sizeof(s), "%.2147483648f", 1.0), -1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
	errno = 0;
	ATF_CHECK_EQ(strfromd(s, sizeof(s), "%.99999999999999999999f", 1.0),
	    -1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, conversions);
	ATF_TP_ADD_TC(tp, special);
	ATF_TP_ADD_TC(tp, types);
	ATF_TP_ADD_TC(tp, long_double);
	ATF_TP_ADD_TC(tp, sizes);
	ATF_TP_ADD_TC(tp, locale_point);
	ATF_TP_ADD_TC(tp, bad_format);

	return atf_no_error();
}
