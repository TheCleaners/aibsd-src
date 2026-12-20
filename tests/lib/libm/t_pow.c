/* $NetBSD: t_pow.c,v 1.6 2024/06/09 16:53:25 riastradh Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jukka Ruohonen.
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
#include <sys/cdefs.h>
__RCSID("$NetBSD: t_pow.c,v 1.6 2024/06/09 16:53:25 riastradh Exp $");

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>

/*
 * pow(3)
 */
ATF_TC(pow_nan_x);
ATF_TC_HEAD(pow_nan_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(NaN, y) == NaN");
}

ATF_TC_BODY(pow_nan_x, tc)
{
	const volatile double x = 0.0 / 0.0;
	const double z = pow(x, 2.0);

	ATF_CHECK_MSG(isnan(z), "z=%a", z);
}

ATF_TC(pow_nan_y);
ATF_TC_HEAD(pow_nan_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(x, NaN) == NaN");
}

ATF_TC_BODY(pow_nan_y, tc)
{
	const volatile double y = 0.0 / 0.0;
	const double z = pow(2.0, y);

	ATF_CHECK_MSG(isnan(z), "z=%a", z);
}

ATF_TC(pow_inf_neg_x);
ATF_TC_HEAD(pow_inf_neg_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(-Inf, y) == +-Inf || +-0.0");
}

ATF_TC_BODY(pow_inf_neg_x, tc)
{
	const volatile double x = -1.0 / 0.0;
	double z;

	/*
	 * If y is odd, y > 0, and x is -Inf, -Inf is returned.
	 * If y is even, y > 0, and x is -Inf, +Inf is returned.
	 */
	z = pow(x, 3.0);
	ATF_CHECK_MSG(isinf(z), "x=%a z=%s=%a", x, "pow(x, 3.0)", z);
	ATF_CHECK_MSG(signbit(z) != 0, "x=%a z=%s=%a", x, "pow(x, 3.0)", z);

	z = pow(x, 4.0);
	ATF_CHECK_MSG(isinf(z), "x=%a z=%s=%a", x, "pow(x, 4.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "pow(x, 4.0)", z);

	/*
	 * If y is odd, y < 0, and x is -Inf, -0.0 is returned.
	 * If y is even, y < 0, and x is -Inf, +0.0 is returned.
	 */
	z = pow(x, -3.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "x=%a z=%s=%a", x, "pow(x, -3.0)", z);
	ATF_CHECK_MSG(signbit(z) != 0, "x=%a z=%s=%a", x, "pow(x, -3.0)", z);

	z = pow(x, -4.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "x=%a z=%s=%a", x, "pow(x, -4.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "pow(x, -4.0)", z);
}

ATF_TC(pow_inf_neg_y);
ATF_TC_HEAD(pow_inf_neg_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(x, -Inf) == +Inf || +0.0");
}

ATF_TC_BODY(pow_inf_neg_y, tc)
{
	const volatile double y = -1.0 / 0.0;
	double z;

	/*
	 * If |x| < 1 and y is -Inf, +Inf is returned.
	 * If |x| > 1 and y is -Inf, +0.0 is returned.
	 */
	z = pow(0.1, y);
	ATF_CHECK_MSG(isinf(z), "y=%a z=%s=%a", y, "pow(0.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "pow(0.1, y)", z);

	z = pow(1.1, y);
	ATF_CHECK_MSG(fabs(z) == 0.0, "y=%a z=%s=%a", y, "pow(1.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "pow(1.1, y)", z);
}

ATF_TC(pow_inf_pos_x);
ATF_TC_HEAD(pow_inf_pos_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(+Inf, y) == +Inf || +0.0");
}

ATF_TC_BODY(pow_inf_pos_x, tc)
{
	const volatile double x = 1.0 / 0.0;
	double z;

	/*
	 * For y < 0, if x is +Inf, +0.0 is returned.
	 * For y > 0, if x is +Inf, +Inf is returned.
	 */
	z = pow(x, -2.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "x=%a z=%s=%a", x, "pow(x, -2.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "pow(x, -2.0)", z);

	z = pow(x, 2.0);
	ATF_CHECK_MSG(isinf(z), "x=%a z=%s=%a", x, "pow(x, 2.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "pow(x, 2.0)", z);
}

ATF_TC(pow_inf_pos_y);
ATF_TC_HEAD(pow_inf_pos_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(x, +Inf) == +Inf || +0.0");
}

ATF_TC_BODY(pow_inf_pos_y, tc)
{
	const volatile double y = 1.0 / 0.0;
	double z;

	/*
	 * If |x| < 1 and y is +Inf, +0.0 is returned.
	 * If |x| > 1 and y is +Inf, +Inf is returned.
	 */
	z = pow(0.1, y);
	ATF_CHECK_MSG(fabs(z) == 0, "y=%a z=%s=%a", y, "pow(0.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "pow(0.1, y)", z);

	z = pow(1.1, y);
	ATF_CHECK_MSG(isinf(z), "y=%a z=%s=%a", y, "pow(1.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "pow(1.1, y)", z);
}

ATF_TC(pow_one_neg_x);
ATF_TC_HEAD(pow_one_neg_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(-1.0, +-Inf) == 1.0");
}

ATF_TC_BODY(pow_one_neg_x, tc)
{
	const volatile double infp = 1.0 / 0.0;
	const volatile double infn = -1.0 / 0.0;
	double z;

	/*
	 * If x is -1.0, and y is +-Inf, 1.0 shall be returned.
	 */
	ATF_REQUIRE_MSG(isinf(infp), "infp=%a", infp);
	ATF_REQUIRE_MSG(isinf(infn), "infn=%a", infn);

	ATF_CHECK_EQ_MSG((z = pow(-1.0, infp)), 1.0, "z=%a", z);
	ATF_CHECK_EQ_MSG((z = pow(-1.0, infn)), 1.0, "z=%a", z);
}

ATF_TC(pow_one_pos_x);
ATF_TC_HEAD(pow_one_pos_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(1.0, y) == 1.0");
}

ATF_TC_BODY(pow_one_pos_x, tc)
{
	const volatile double y[] =
	    { 0.0, 0.1, 2.0, -3.0, 99.0, 99.99, 9999999.9 };
	const volatile double z = 0.0 / 0.0;
	size_t i;

	/*
	 * For any value of y (including NaN),
	 * if x is 1.0, 1.0 shall be returned.
	 */
	ATF_CHECK_EQ_MSG(pow(1.0, z), 1.0, "z=%a pow(1.0, z)=%a",
	    z, pow(1.0, z));

	for (i = 0; i < __arraycount(y); i++) {
		ATF_CHECK_EQ_MSG(pow(1.0, y[i]), 1.0,
		    "i=%zu y[i]=%a pow(1.0, y[i])=%a",
		    i, y[i], pow(1.0, y[i]));
	}
}

ATF_TC(pow_zero_x);
ATF_TC_HEAD(pow_zero_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(+-0.0, y) == +-0.0 || HUGE");
}

ATF_TC_BODY(pow_zero_x, tc)
{
	double z;

	/*
	 * If x is +0.0 or -0.0, y > 0, and y
	 * is an odd integer, x is returned.
	 */
	z = pow(+0.0, 3.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) == 0, "z=%a", z);

	z = pow(-0.0, 3.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) != 0, "z=%a", z);

	/*
	 * If y > 0 and not an odd integer,
	 * if x is +0.0 or -0.0, +0.0 is returned.
	 */
	z = pow(+0.0, 4.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) == 0, "z=%a", z);

	z = pow(-0.0, 4.0);
	ATF_CHECK_MSG(fabs(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) == 0, "z=%a", z);

	/*
	 * If y < 0 and x is +0.0 or -0.0, either +-HUGE_VAL,
	 * +-HUGE_VALF, or +-HUGE_VALL shall be returned.
	 */
	z = pow(+0.0, -4.0);
	ATF_CHECK_EQ_MSG(z, HUGE_VAL, "z=%a", z);

	z = pow(-0.0, -4.0);
	ATF_CHECK_EQ_MSG(z, HUGE_VAL, "z=%a", z);

	z = pow(+0.0, -5.0);
	ATF_CHECK_EQ_MSG(z, HUGE_VAL, "z=%a", z);

	z = pow(-0.0, -5.0);
	ATF_CHECK_EQ_MSG(z, -HUGE_VAL, "z=%a", z);
}

ATF_TC(pow_zero_y);
ATF_TC_HEAD(pow_zero_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test pow(x, +-0.0) == 1.0");
}

ATF_TC_BODY(pow_zero_y, tc)
{
	const volatile double x[] =  { 0.1, -3.0, 77.0, 99.99, 101.0000001 };
	const volatile double z = 0.0 / 0.0;
	size_t i;

	/*
	 * For any value of x (including NaN),
	 * if y is +0.0 or -0.0, 1.0 is returned.
	 */
	ATF_CHECK_EQ_MSG(pow(z, +0.0), 1.0, "z=%a pow(z, +0.0)=%a",
	    z, pow(z, +0.0));
	ATF_CHECK_EQ_MSG(pow(z, -0.0), 1.0, "z=%a pow(z, -0.0)=%a",
	    z, pow(z, -0.0));

	for (i = 0; i < __arraycount(x); i++) {
		ATF_CHECK_EQ_MSG(pow(x[i], +0.0), 1.0,
		    "i=%zu pow(%a, +0.0)=%a", i, x[i], pow(x[i], +0.0));
		ATF_CHECK_EQ_MSG(pow(x[i], -0.0), 1.0,
		    "i=%zu pow(%a, -0.0)=%a", i, x[i], pow(x[i], -0.0));
	}
}

/*
 * powf(3)
 */
ATF_TC(powf_nan_x);
ATF_TC_HEAD(powf_nan_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(NaN, y) == NaN");
}

ATF_TC_BODY(powf_nan_x, tc)
{
	const volatile float x = 0.0f / 0.0f;
	const float z = powf(x, 2.0f);

	ATF_CHECK_MSG(isnanf(z), "z=%a", z);
}

ATF_TC(powf_nan_y);
ATF_TC_HEAD(powf_nan_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(x, NaN) == NaN");
}

ATF_TC_BODY(powf_nan_y, tc)
{
	const volatile float y = 0.0f / 0.0f;
	const float z = powf(2.0f, y);

	ATF_CHECK_MSG(isnanf(z), "z=%a", z);
}

ATF_TC(powf_inf_neg_x);
ATF_TC_HEAD(powf_inf_neg_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(-Inf, y) == +-Inf || +-0.0");
}

ATF_TC_BODY(powf_inf_neg_x, tc)
{
	const volatile float x = -1.0f / 0.0f;
	float z;

	/*
	 * If y is odd, y > 0, and x is -Inf, -Inf is returned.
	 * If y is even, y > 0, and x is -Inf, +Inf is returned.
	 */
	z = powf(x, 3.0);
	ATF_CHECK_MSG(isinf(z), "x=%a z=%s=%a", x, "powf(x, 3.0)", z);
	ATF_CHECK_MSG(signbit(z) != 0, "x=%a z=%s=%a", x, "powf(x, 3.0)", z);

	z = powf(x, 4.0);
	ATF_CHECK_MSG(isinf(z), "x=%a z=%s=%a", x, "powf(x, 4.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "powf(x, 4.0)", z);

	/*
	 * If y is odd, y < 0, and x is -Inf, -0.0 is returned.
	 * If y is even, y < 0, and x is -Inf, +0.0 is returned.
	 */
	z = powf(x, -3.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "x=%a z=%s=%a", x, "powf(x, -3.0)", z);
	ATF_CHECK_MSG(signbit(z) != 0, "x=%a z=%s=%a", x, "powf(x, -3.0)", z);

	z = powf(x, -4.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "x=%a z=%s=%a", x, "powf(x, -4.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "powf(x, -4.0)", z);
}

ATF_TC(powf_inf_neg_y);
ATF_TC_HEAD(powf_inf_neg_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(x, -Inf) == +Inf || +0.0");
}

ATF_TC_BODY(powf_inf_neg_y, tc)
{
	const volatile float y = -1.0f / 0.0f;
	float z;

	/*
	 * If |x| < 1 and y is -Inf, +Inf is returned.
	 * If |x| > 1 and y is -Inf, +0.0 is returned.
	 */
	z = powf(0.1, y);
	ATF_CHECK_MSG(isinf(z), "y=%a z=%s=%a", y, "powf(0.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "powf(0.1, y)", z);

	z = powf(1.1, y);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "y=%a z=%s=%a", y, "powf(1.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "powf(1.1, y)", z);
}

ATF_TC(powf_inf_pos_x);
ATF_TC_HEAD(powf_inf_pos_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(+Inf, y) == +Inf || +0.0");
}

ATF_TC_BODY(powf_inf_pos_x, tc)
{
	const volatile float x = 1.0f / 0.0f;
	float z;

	/*
	 * For y < 0, if x is +Inf, +0.0 is returned.
	 * For y > 0, if x is +Inf, +Inf is returned.
	 */
	z = powf(x, -2.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "x=%a z=%s=%a", x, "powf(x, -2.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "powf(x, -2.0)", z);

	z = powf(x, 2.0);
	ATF_CHECK_MSG(isinf(z), "x=%a z=%s=%a", x, "powf(x, 2.0)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "x=%a z=%s=%a", x, "powf(x, 2.0)", z);
}

ATF_TC(powf_inf_pos_y);
ATF_TC_HEAD(powf_inf_pos_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(x, +Inf) == +Inf || +0.0");
}

ATF_TC_BODY(powf_inf_pos_y, tc)
{
	const float y = 1.0L / 0.0L;
	float z;

	/*
	 * If |x| < 1 and y is +Inf, +0.0 is returned.
	 * If |x| > 1 and y is +Inf, +Inf is returned.
	 */
	z = powf(0.1, y);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "y=%a z=%s=%a", y, "powf(0.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "powf(0.1, y)", z);

	z = powf(1.1, y);
	ATF_CHECK_MSG(isinf(z), "y=%a z=%s=%a", y, "powf(1.1, y)", z);
	ATF_CHECK_MSG(signbit(z) == 0, "y=%a z=%s=%a", y, "powf(1.1, y)", z);
}

ATF_TC(powf_one_neg_x);
ATF_TC_HEAD(powf_one_neg_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(-1.0, +-Inf) == 1.0");
}

ATF_TC_BODY(powf_one_neg_x, tc)
{
	const volatile float infp = 1.0f / 0.0f;
	const volatile float infn = -1.0f / 0.0f;
	double z;

	/*
	 * If x is -1.0, and y is +-Inf, 1.0 shall be returned.
	 */
	ATF_REQUIRE_MSG(isinf(infp), "infp=%a", infp);
	ATF_REQUIRE_MSG(isinf(infn), "infn=%a", infn);

	ATF_CHECK_EQ_MSG((z = powf(-1.0, infp)), 1.0, "z=%a", z);
	ATF_CHECK_EQ_MSG((z = powf(-1.0, infn)), 1.0, "z=%a", z);
}

ATF_TC(powf_one_pos_x);
ATF_TC_HEAD(powf_one_pos_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(1.0, y) == 1.0");
}

ATF_TC_BODY(powf_one_pos_x, tc)
{
	const volatile float y[] =
	    { 0.0, 0.1, 2.0, -3.0, 99.0, 99.99, 9999999.9 };
	const volatile float z = 0.0f / 0.0f;
	size_t i;

	/*
	 * For any value of y (including NaN),
	 * if x is 1.0, 1.0 shall be returned.
	 */
	ATF_CHECK_EQ_MSG(powf(1.0, z), 1.0, "z=%a powf(1.0, z)=%a",
	    z, powf(1.0, z));

	for (i = 0; i < __arraycount(y); i++) {
		ATF_CHECK_EQ_MSG(powf(1.0, y[i]), 1.0,
		    "i=%zu y[i]=%a powf(1.0, y[i])=%a",
		    i, y[i], powf(1.0, y[i]));
	}
}

ATF_TC(powf_zero_x);
ATF_TC_HEAD(powf_zero_x, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(+-0.0, y) == +-0.0 || HUGE");
}

ATF_TC_BODY(powf_zero_x, tc)
{
	float z;

	/*
	 * If x is +0.0 or -0.0, y > 0, and y
	 * is an odd integer, x is returned.
	 */
	z = powf(+0.0, 3.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) == 0, "z=%a", z);

	z = powf(-0.0, 3.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) != 0, "z=%a", z);

	/*
	 * If y > 0 and not an odd integer,
	 * if x is +0.0 or -0.0, +0.0 is returned.
	 */
	z = powf(+0.0, 4.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) == 0, "z=%a", z);

	z = powf(-0.0, 4.0);
	ATF_CHECK_MSG(fabsf(z) == 0.0, "z=%a", z);
	ATF_CHECK_MSG(signbit(z) == 0, "z=%a", z);

	/*
	 * If y < 0 and x is +0.0 or -0.0, either +-HUGE_VAL,
	 * +-HUGE_VALF, or +-HUGE_VALL shall be returned.
	 */
	z = powf(+0.0, -4.0);
	ATF_CHECK_EQ_MSG(z, HUGE_VALF, "z=%a", z);

	z = powf(-0.0, -4.0);
	ATF_CHECK_EQ_MSG(z, HUGE_VALF, "z=%a", z);

	z = powf(+0.0, -5.0);
	ATF_CHECK_EQ_MSG(z, HUGE_VALF, "z=%a", z);

	z = powf(-0.0, -5.0);
	ATF_CHECK_EQ_MSG(z, -HUGE_VALF, "z=%a", z);
}

ATF_TC(powf_zero_y);
ATF_TC_HEAD(powf_zero_y, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test powf(x, +-0.0) == 1.0");
}

ATF_TC_BODY(powf_zero_y, tc)
{
	const volatile float x[] =  { 0.1, -3.0, 77.0, 99.99, 101.0000001 };
	const volatile float z = 0.0f / 0.0f;
	size_t i;

	/*
	 * For any value of x (including NaN),
	 * if y is +0.0 or -0.0, 1.0 is returned.
	 */
	ATF_CHECK_EQ_MSG(powf(z, +0.0), 1.0, "z=%a powf(z, +0.0)=%a",
	    z, powf(z, +0.0));
	ATF_CHECK_EQ_MSG(powf(z, -0.0), 1.0, "z=%a powf(z, -0.0)=%a",
	    z, powf(z, -0.0));

	for (i = 0; i < __arraycount(x); i++) {
		ATF_CHECK_EQ_MSG(powf(x[i], +0.0), 1.0,
		    "i=%zu powf(%a, +0.0)=%a", i, x[i], powf(x[i], +0.0));
		ATF_CHECK_EQ_MSG(powf(x[i], -0.0), 1.0,
		    "i=%zu powf(%a, -0.0)=%a", i, x[i], powf(x[i], -0.0));
	}
}

/*
 * A negative base to an odd power keeps its sign when the result
 * overflows or underflows: powl's out-of-range exits once returned
 * +inf and +0 there, for odd y below 32768 and above, and the pow and
 * powf wrappers +0 for every underflow.
 */
ATF_TC(pow_odd_sign_range);
ATF_TC_HEAD(pow_odd_sign_range, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "(-x)^odd keeps its sign on overflow and underflow");
}

#define	CHECK_NEG(expr, wantinf) do {					\
	long double _r = (expr);					\
	ATF_CHECK_MSG(signbit(_r) && (wantinf ? isinf(_r) : _r == 0),	\
	    "%s = %Lg, want %s", #expr, _r, wantinf ? "-inf" : "-0");	\
} while (0)

ATF_TC_BODY(pow_odd_sign_range, tc)
{
	volatile long double m2 = -2, mh = -0.5L;

	CHECK_NEG(powf(-2.0f, 129.0f), 1);
	CHECK_NEG(pow(-2.0, 1025.0), 1);
	CHECK_NEG(powf(-2.0f, -151.0f), 0);
	CHECK_NEG(pow(-2.0, -1075.0), 0);
	CHECK_NEG(powl(m2, 16385.0L), 1);	/* 16385 < 32768 */
	CHECK_NEG(powl(m2, -16501.0L), 0);	/* below binary80 and binary128 */
	CHECK_NEG(powl(m2, 40001.0L), 1);
	CHECK_NEG(powl(m2, -40001.0L), 0);
	CHECK_NEG(powl(mh, 40001.0L), 0);
	CHECK_NEG(powl(m2, 2147483649.0L), 1);	/* 2^31 + 1 */
	CHECK_NEG(powl(mh, -2147483649.0L), 1);
#if LDBL_MANT_DIG >= 64
	CHECK_NEG(powl(m2, 0x1p53L + 1), 1);
	CHECK_NEG(powl(m2, -0x1p53L - 1), 0);
	CHECK_NEG(powl(m2, 0x1p63L + 1), 1);
#endif
}

/*
 * The long double C23 functions evaluate in round-to-nearest; at the
 * range ends their results still follow the caller's mode: an overflow
 * rounded toward zero is the largest finite number, an underflow
 * rounded away from zero the smallest subnormal.  Exact infinities
 * (a pole) stay infinite, and the flags reach the caller; powl's own
 * pole raises divide-by-zero (Annex F).
 */
ATF_TC(c23l_directed_range_ends);
ATF_TC_HEAD(c23l_directed_range_ends, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "long double C23 functions: overflow and underflow per rounding mode");
}

#define	CHECK_MODE(mode, expr, want, flag) do {				\
	long double _r;							\
	int _f;								\
	feclearexcept(FE_ALL_EXCEPT);					\
	fesetround(mode);						\
	_r = (expr);							\
	_f = fetestexcept(flag);					\
	fesetround(FE_TONEAREST);					\
	ATF_CHECK_MSG(_r == (want) && signbit(_r) == signbit(want),	\
	    "%s in %s = %La, want %La", #expr, #mode, _r,		\
	    (long double)(want));					\
	ATF_CHECK_MSG(_f == (flag), "%s in %s: %s not raised", #expr,	\
	    #mode, #flag);						\
} while (0)

ATF_TC_BODY(c23l_directed_range_ends, tc)
{
	volatile long double two = 2, big = 100000, tiny = -100000;
	const long double inf = INFINITY, z = 0;

	CHECK_MODE(FE_TOWARDZERO, pownl(two, 100000), LDBL_MAX, FE_OVERFLOW);
	CHECK_MODE(FE_DOWNWARD, pownl(two, 100000), LDBL_MAX, FE_OVERFLOW);
	CHECK_MODE(FE_UPWARD, pownl(two, 100000), inf, FE_OVERFLOW);
	CHECK_MODE(FE_TOWARDZERO, pownl(-two, 100001), -LDBL_MAX,
	    FE_OVERFLOW);
	CHECK_MODE(FE_DOWNWARD, pownl(-two, 100001), -inf, FE_OVERFLOW);
	CHECK_MODE(FE_UPWARD, pownl(two, -100000), LDBL_TRUE_MIN,
	    FE_UNDERFLOW);
	CHECK_MODE(FE_TOWARDZERO, pownl(two, -100000), z, FE_UNDERFLOW);
	CHECK_MODE(FE_DOWNWARD, pownl(-two, -100001), -LDBL_TRUE_MIN,
	    FE_UNDERFLOW);
	CHECK_MODE(FE_DOWNWARD, exp10l(big), LDBL_MAX, FE_OVERFLOW);
	CHECK_MODE(FE_UPWARD, exp10l(tiny), LDBL_TRUE_MIN, FE_UNDERFLOW);
	CHECK_MODE(FE_TOWARDZERO, compoundnl(two, 100000), LDBL_MAX,
	    FE_OVERFLOW);
	/* A pole is an exact infinity in every mode. */
	CHECK_MODE(FE_TOWARDZERO, pownl(z, -1), inf, FE_DIVBYZERO);
	CHECK_MODE(FE_DOWNWARD, rootnl(z, -3), inf, FE_DIVBYZERO);
	CHECK_MODE(FE_TONEAREST, powl(z, -3), inf, FE_DIVBYZERO);
	CHECK_MODE(FE_TONEAREST, powl(-z, -3), -inf, FE_DIVBYZERO);
	CHECK_MODE(FE_TONEAREST, powl(-z, -2), inf, FE_DIVBYZERO);
}

/*
 * A quiet NaN goes through the round-to-nearest wrappers in every mode
 * without raising invalid (C23 F.3).
 */
ATF_TC(c23_qnan_quiet_modes);
ATF_TC_HEAD(c23_qnan_quiet_modes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pown, rootn, compoundn: a quiet NaN raises no flag in any mode");
}

ATF_TC_BODY(c23_qnan_quiet_modes, tc)
{
	static const int modes[] = {
		FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO,
	};
	volatile double d = NAN;
	volatile float f = NAN;
#ifdef __HAVE_LONG_DOUBLE
	volatile long double l = NAN;
#endif
	size_t i;

#define	QUIET(expr) do {						\
	feclearexcept(FE_ALL_EXCEPT);					\
	ATF_CHECK_MSG(isnan(expr), "%s: not NaN", #expr);		\
	ATF_CHECK_MSG(!fetestexcept(FE_INVALID),			\
	    "%s in mode %d raised invalid", #expr, modes[i]);		\
} while (0)

	for (i = 0; i < __arraycount(modes); i++) {
		ATF_REQUIRE_EQ(fesetround(modes[i]), 0);
		QUIET(pown(d, -1));
		QUIET(pown(d, 3LL << 60));
		QUIET(pownf(f, 5));
		QUIET(rootn(d, 5));
		QUIET(compoundn(d, 7));
		QUIET(compoundnf(f, 7));
#ifdef __HAVE_LONG_DOUBLE
		QUIET(pownl(l, -1));
		QUIET(rootnl(l, 5));
		QUIET(compoundnl(l, 7));
		QUIET(exp10l(l));
		QUIET(exp10m1l(l));
		QUIET(exp2m1l(l));
		QUIET(rsqrtl(l));
#endif
	}
	fesetround(FE_TONEAREST);
#undef	QUIET
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pow_nan_x);
	ATF_TP_ADD_TC(tp, c23l_directed_range_ends);
	ATF_TP_ADD_TC(tp, c23_qnan_quiet_modes);
	ATF_TP_ADD_TC(tp, pow_odd_sign_range);
	ATF_TP_ADD_TC(tp, pow_nan_y);
	ATF_TP_ADD_TC(tp, pow_inf_neg_x);
	ATF_TP_ADD_TC(tp, pow_inf_neg_y);
	ATF_TP_ADD_TC(tp, pow_inf_pos_x);
	ATF_TP_ADD_TC(tp, pow_inf_pos_y);
	ATF_TP_ADD_TC(tp, pow_one_neg_x);
	ATF_TP_ADD_TC(tp, pow_one_pos_x);
	ATF_TP_ADD_TC(tp, pow_zero_x);
	ATF_TP_ADD_TC(tp, pow_zero_y);

	ATF_TP_ADD_TC(tp, powf_nan_x);
	ATF_TP_ADD_TC(tp, powf_nan_y);
	ATF_TP_ADD_TC(tp, powf_inf_neg_x);
	ATF_TP_ADD_TC(tp, powf_inf_neg_y);
	ATF_TP_ADD_TC(tp, powf_inf_pos_x);
	ATF_TP_ADD_TC(tp, powf_inf_pos_y);
	ATF_TP_ADD_TC(tp, powf_one_neg_x);
	ATF_TP_ADD_TC(tp, powf_one_pos_x);
	ATF_TP_ADD_TC(tp, powf_zero_x);
	ATF_TP_ADD_TC(tp, powf_zero_y);

	return atf_no_error();
}
