/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The sign of gamma(x), which lgamma(3) and gamma(3) leave in signgam and
 * lgamma_r(3) and gamma_r(3) store where they are told.  t_ulp and
 * t_errhandling have the values and the errors.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <math.h>
#include <string.h>

/* gamma's sign at x: known at the zeros, else by the unit interval. */
static const struct {
	double x;
	int sign;
} cases[] = {
	{ 0.0, 1 }, { -0.0, -1 },
	{ 0x1p-1022, 1 }, { -0x1p-1022, -1 },
	{ 0x1p-60, 1 }, { -0x1p-60, -1 },
	{ 0.5, 1 }, { 1, 1 }, { 1.5, 1 }, { 2, 1 }, { 3.25, 1 }, { 100, 1 },
	{ 1e10, 1 }, { 1e300, 1 },
	{ -0.5, -1 }, { -0.99, -1 }, { -1.01, 1 }, { -1.5, 1 }, { -1.99, 1 },
	{ -2.01, -1 }, { -2.5, -1 }, { -3.5, 1 }, { -4.5, -1 },
	{ -20.25, -1 }, { -21.25, 1 }, { -30.75, -1 }, { -101.5, 1 },
	{ -170.5, -1 }, { -171.5, 1 },
	{ -1048576.5, -1 }, { -1048577.5, 1 },
};

static int
same(double a, double b)
{

	return (isnan(a) && isnan(b)) || memcmp(&a, &b, sizeof(a)) == 0;
}

ATF_TC(sign);
ATF_TC_HEAD(sign, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "the sign that lgamma, gamma and the _r functions tell");
}
ATF_TC_BODY(sign, tc)
{

	for (size_t i = 0; i < __arraycount(cases); i++) {
		const double x = cases[i].x;
		const int want = cases[i].sign;
		double z, zr;
		int s;

		signgam = 0;
		z = lgamma(x);
		ATF_CHECK_EQ_MSG(signgam, want, "lgamma(%a): signgam %d",
		    x, signgam);
		signgam = 0;
		ATF_CHECK_MSG(same(gamma(x), z), "gamma(%a) isn't lgamma's %a",
		    x, z);
		ATF_CHECK_EQ_MSG(signgam, want, "gamma(%a): signgam %d",
		    x, signgam);

		/* These leave signgam alone. */
		signgam = 42;
		s = 0;
		zr = lgamma_r(x, &s);
		ATF_CHECK_MSG(same(zr, z), "lgamma_r(%a) = %a, lgamma %a",
		    x, zr, z);
		ATF_CHECK_EQ_MSG(s, want, "lgamma_r(%a): sign %d", x, s);
		s = 0;
		zr = gamma_r(x, &s);
		ATF_CHECK_MSG(same(zr, z), "gamma_r(%a) = %a, lgamma %a",
		    x, zr, z);
		ATF_CHECK_EQ_MSG(s, want, "gamma_r(%a): sign %d", x, s);
		ATF_CHECK_EQ_MSG(signgam, 42, "%a: signgam is now %d", x,
		    signgam);
	}
}

ATF_TC(signf);
ATF_TC_HEAD(signf, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "the sign that lgammaf and lgammaf_r tell");
}
ATF_TC_BODY(signf, tc)
{

	for (size_t i = 0; i < __arraycount(cases); i++) {
		const float x = cases[i].x;
		const int want = cases[i].sign;
		int s;

		if (x != cases[i].x)	/* not a float: rounds elsewhere */
			continue;
		signgam = 0;
		(void)lgammaf(x);
		ATF_CHECK_EQ_MSG(signgam, want, "lgammaf(%a): signgam %d",
		    x, signgam);
		signgam = 42;
		s = 0;
		(void)lgammaf_r(x, &s);
		ATF_CHECK_EQ_MSG(s, want, "lgammaf_r(%a): sign %d", x, s);
		ATF_CHECK_EQ_MSG(signgam, 42, "%a: signgam is now %d", x,
		    signgam);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, sign);
	ATF_TP_ADD_TC(tp, signf);

	return atf_no_error();
}
