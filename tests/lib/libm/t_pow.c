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
#include <stdbool.h>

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

/*
 * Correct rounding.  The exact powers here are within 2^-9 (some 2^-6) of
 * an ulp, for float within 2^-14, of a point where the rounding changes.
 * Computed with 160 bits by mpmath.
 */
static const struct {
	double x, y, near, down, up;
} hard[] = {
	{ 0x1.059a81ca48ccfp-5, 0x1.351bcd7e245c3p+3, 0x1.00a09a1f6059fp-48,
	  0x1.00a09a1f6059fp-48, 0x1.00a09a1f605a0p-48 },
	{ 0x1.8624e2c6b06eap-6, 0x1.f41ebd8802aadp+3, 0x1.a7ea108cc64a5p-85,
	  0x1.a7ea108cc64a4p-85, 0x1.a7ea108cc64a5p-85 },
	{ 0x1.003fb7eaca061p+14, -0x1.8e45d268383fep+4, 0x1.642d6af352786p-349,
	  0x1.642d6af352786p-349, 0x1.642d6af352787p-349 },
	{ 0x1.e852a4dd7bee7p+4, 0x1.8310a455b8106p+1, 0x1.e2179d8c23c20p+14,
	  0x1.e2179d8c23c20p+14, 0x1.e2179d8c23c21p+14 },
	{ 0x1.f431a89e6fad0p-10, -0x1.0449a3bc932acp+3, 0x1.64f8781ea4413p+73,
	  0x1.64f8781ea4412p+73, 0x1.64f8781ea4413p+73 },
	{ 0x1.3a5f34e034903p-12, -0x1.44730cba3e0a8p+4, 0x1.415e5a6514498p+237,
	  0x1.415e5a6514498p+237, 0x1.415e5a6514499p+237 },
	{ 0x1.0035d57c04881p+11, 0x1.1efe8c014cd2ep+3, 0x1.95e24190aa17cp+98,
	  0x1.95e24190aa17cp+98, 0x1.95e24190aa17dp+98 },
	{ 0x1.22c19cbe1a2a0p-11, -0x1.d9f9730f68124p+1, 0x1.0968a551fb5a1p+40,
	  0x1.0968a551fb5a0p+40, 0x1.0968a551fb5a1p+40 },
	{ 0x1.09e0cccf14058p+10, 0x1.15a9e69ad7af5p+4, 0x1.66f6a884d18fdp+174,
	  0x1.66f6a884d18fcp+174, 0x1.66f6a884d18fdp+174 },
	{ 0x1.a1e6adbaec9dfp+9, -0x1.de10360cc6020p-1, 0x1.e9ea4d3d18806p-10,
	  0x1.e9ea4d3d18805p-10, 0x1.e9ea4d3d18806p-10 },
	{ 0x1.23bf48960302ap+4, -0x1.04e22db5573aap+4, 0x1.a12232acc79bcp-69,
	  0x1.a12232acc79bbp-69, 0x1.a12232acc79bcp-69 },
	{ 0x1.aeca865d8150ap+4, -0x1.32133fa62ff3ap+3, 0x1.791f0cbcd5654p-46,
	  0x1.791f0cbcd5653p-46, 0x1.791f0cbcd5654p-46 },
	{ 0x1.de98e709bca75p-7, -0x1.149bd905a66b5p+4, 0x1.545f1ba31a7a1p+105,
	  0x1.545f1ba31a7a1p+105, 0x1.545f1ba31a7a2p+105 },
	{ 0x1.10aa95d5a465ap-6, -0x1.193c043f5a856p+4, 0x1.d1c8e815527fbp+103,
	  0x1.d1c8e815527fap+103, 0x1.d1c8e815527fbp+103 },
	{ 0x1.8d581488111f4p+3, -0x1.9a740b7c48acap+2, 0x1.9dae85794847dp-24,
	  0x1.9dae85794847cp-24, 0x1.9dae85794847dp-24 },
	{ 0x1.4d689f384af0bp+10, 0x1.0f07642939312p+2, 0x1.f2d034ea67147p+43,
	  0x1.f2d034ea67146p+43, 0x1.f2d034ea67147p+43 },
	{ 0x1.005ba186ac89fp+0, 0x1.04228c8e58166p+12, 0x1.4f6a9f65bcd56p+8,
	  0x1.4f6a9f65bcd56p+8, 0x1.4f6a9f65bcd57p+8 },
	{ 0x1.00514f29009ccp+0, 0x1.322e4a8867c50p+13, 0x1.70ba80410fff1p+17,
	  0x1.70ba80410fff0p+17, 0x1.70ba80410fff1p+17 },
	{ 0x1.ff9e563079fe7p-1, -0x1.d43dd0aad9e5bp+14, 0x1.2b6f9d6a3c904p+32,
	  0x1.2b6f9d6a3c904p+32, 0x1.2b6f9d6a3c905p+32 },
	{ 0x1.ffb41cef3f29fp-1, -0x1.6640a1e16ca99p+14, 0x1.1d6ccc3e80edep+19,
	  0x1.1d6ccc3e80eddp+19, 0x1.1d6ccc3e80edep+19 },
	{ 0x1.ff195194d0990p-1, 0x1.1bfcac34cfe70p+14, 0x1.c1276e4e86de3p-47,
	  0x1.c1276e4e86de3p-47, 0x1.c1276e4e86de4p-47 },
	{ 0x1.ffa2fb0477e2fp-1, -0x1.0799615d40ec8p+14, 0x1.3699d9fc81448p+17,
	  0x1.3699d9fc81447p+17, 0x1.3699d9fc81448p+17 },
	{ 0x1.ff9bd61229ee8p-1, -0x1.c03f859b03a7ap+13, 0x1.c3fb5b7fcbd2cp+15,
	  0x1.c3fb5b7fcbd2bp+15, 0x1.c3fb5b7fcbd2cp+15 },
	{ 0x1.004bae4576aafp+0, -0x1.0e92b11ac7c24p+12, 0x1.bb28ef99732d9p-8,
	  0x1.bb28ef99732d9p-8, 0x1.bb28ef99732dap-8 },
	{ 0x1.00bb36bd53c99p+0, -0x1.6ff3c1c03d904p+14, 0x1.0fd152bf38232p-97,
	  0x1.0fd152bf38232p-97, 0x1.0fd152bf38233p-97 },
	{ 0x1.00eec37e5cd79p+0, 0x1.3cc9b533223f4p+13, 0x1.23151a1cc64a5p+53,
	  0x1.23151a1cc64a5p+53, 0x1.23151a1cc64a6p+53 },
	{ 0x1.fe663dd6d2bdap-1, -0x1.02cdd35fb5f40p+14, 0x1.c43df0f21cbc2p+74,
	  0x1.c43df0f21cbc1p+74, 0x1.c43df0f21cbc2p+74 },
	{ 0x1.ff6415ced97f0p-1, -0x1.40bd7f7776ef3p+13, 0x1.8aa2dafe619d1p+17,
	  0x1.8aa2dafe619d0p+17, 0x1.8aa2dafe619d1p+17 },
	{ 0x1.fe3a6cf5e26a9p-1, -0x1.a2ab6c8e463e4p+11, 0x1.aeae25be88da6p+16,
	  0x1.aeae25be88da5p+16, 0x1.aeae25be88da6p+16 },
	{ 0x1.001b0d5943827p+0, -0x1.1d77a1b0e82f1p+14, 0x1.169e855852fe6p-11,
	  0x1.169e855852fe5p-11, 0x1.169e855852fe6p-11 },
	{ 0x1.00d66bfeaf2a9p+0, -0x1.13ef35075344fp+14, 0x1.b6dea0381aecdp-84,
	  0x1.b6dea0381aeccp-84, 0x1.b6dea0381aecdp-84 },
	{ 0x1.fea05c31a9ff5p-1, -0x1.d5f5d245295c1p+12, 0x1.1a9478711b77ep+29,
	  0x1.1a9478711b77dp+29, 0x1.1a9478711b77ep+29 },
};

static const struct {
	float x, y, near, down, up;
} hardf[] = {
	{ 0x1.ecdfd40000000p-4f, -0x1.304a240000000p+3f, 0x1.08ec200000000p+29f,
	  0x1.08ec200000000p+29f, 0x1.08ec220000000p+29f },
	{ 0x1.f8346c0000000p+2f, -0x1.3134940000000p-2f, 0x1.14c00e0000000p-1f,
	  0x1.14c00e0000000p-1f, 0x1.14c0100000000p-1f },
	{ 0x1.e4a59c0000000p+0f, 0x1.4382f00000000p+1f, 0x1.412df40000000p+2f,
	  0x1.412df20000000p+2f, 0x1.412df40000000p+2f },
	{ 0x1.1dcee20000000p-1f, 0x1.8aff4c0000000p+1f, 0x1.52d62a0000000p-3f,
	  0x1.52d6280000000p-3f, 0x1.52d62a0000000p-3f },
	{ 0x1.6ad6c40000000p+0f, -0x1.39aa880000000p+3f, 0x1.0c4eae0000000p-5f,
	  0x1.0c4eac0000000p-5f, 0x1.0c4eae0000000p-5f },
	{ 0x1.3bf0580000000p+3f, -0x1.4d146a0000000p+1f, 0x1.52a7ea0000000p-9f,
	  0x1.52a7e80000000p-9f, 0x1.52a7ea0000000p-9f },
	{ 0x1.760db00000000p+1f, -0x1.bc96700000000p+2f, 0x1.3106640000000p-11f,
	  0x1.3106620000000p-11f, 0x1.3106640000000p-11f },
	{ 0x1.69a51a0000000p-6f, 0x1.d4ae0a0000000p+2f, 0x1.a326ea0000000p-41f,
	  0x1.a326e80000000p-41f, 0x1.a326ea0000000p-41f },
	{ 0x1.a4efe00000000p-1f, 0x1.139f160000000p+3f, 0x1.7b19f20000000p-3f,
	  0x1.7b19f20000000p-3f, 0x1.7b19f40000000p-3f },
	{ 0x1.d0897c0000000p+3f, -0x1.6328160000000p+1f, 0x1.392a540000000p-11f,
	  0x1.392a540000000p-11f, 0x1.392a560000000p-11f },
	{ 0x1.5b403e0000000p-5f, -0x1.21ca3c0000000p+1f, 0x1.407dce0000000p+10f,
	  0x1.407dce0000000p+10f, 0x1.407dd00000000p+10f },
	{ 0x1.c600680000000p-6f, -0x1.8df0ec0000000p+1f, 0x1.0f4fa80000000p+16f,
	  0x1.0f4fa60000000p+16f, 0x1.0f4fa80000000p+16f },
	{ 0x1.e814e60000000p-1f, 0x1.4400e80000000p+2f, 0x1.91de0c0000000p-1f,
	  0x1.91de0a0000000p-1f, 0x1.91de0c0000000p-1f },
	{ 0x1.fc30da0000000p+2f, 0x1.1e30ce0000000p+3f, 0x1.a9cbee0000000p+26f,
	  0x1.a9cbee0000000p+26f, 0x1.a9cbf00000000p+26f },
	{ 0x1.aadf860000000p-5f, -0x1.228dce0000000p+2f, 0x1.466c820000000p+19f,
	  0x1.466c820000000p+19f, 0x1.466c840000000p+19f },
	{ 0x1.af86040000000p+0f, -0x1.e8122a0000000p+2f, 0x1.318e120000000p-6f,
	  0x1.318e100000000p-6f, 0x1.318e120000000p-6f },
	{ 0x1.8d36500000000p-2f, 0x1.7984f40000000p+0f, 0x1.fac96e0000000p-3f,
	  0x1.fac96e0000000p-3f, 0x1.fac9700000000p-3f },
	{ 0x1.9346200000000p+0f, -0x1.3269260000000p+1f, 0x1.5906ca0000000p-2f,
	  0x1.5906c80000000p-2f, 0x1.5906ca0000000p-2f },
	{ 0x1.61754e0000000p-1f, 0x1.72ef520000000p-2f, 0x1.bfafb20000000p-1f,
	  0x1.bfafb20000000p-1f, 0x1.bfafb40000000p-1f },
	{ 0x1.c142920000000p-4f, -0x1.7aeaae0000000p+2f, 0x1.d694d20000000p+18f,
	  0x1.d694d00000000p+18f, 0x1.d694d20000000p+18f },
	{ 0x1.083c000000000p+1f, 0x1.2d5ad60000000p+2f, 0x1.e5a3140000000p+4f,
	  0x1.e5a3120000000p+4f, 0x1.e5a3140000000p+4f },
	{ 0x1.2ae90e0000000p+2f, -0x1.79b4300000000p+1f, 0x1.5af84e0000000p-7f,
	  0x1.5af84e0000000p-7f, 0x1.5af8500000000p-7f },
	{ 0x1.c8f62c0000000p+1f, -0x1.416dba0000000p+1f, 0x1.4f63420000000p-5f,
	  0x1.4f63420000000p-5f, 0x1.4f63440000000p-5f },
	{ 0x1.a1b10a0000000p+0f, 0x1.6db8ac0000000p+2f, 0x1.067a020000000p+4f,
	  0x1.067a000000000p+4f, 0x1.067a020000000p+4f },
};

/* pow is CORE-MATH's where there is a fused multiply-add. */
static bool
pow_correct(void)
{
#if defined(__x86_64__)
	return __builtin_cpu_supports("fma") && __builtin_cpu_supports("avx2");
#elif defined(__aarch64__)
	return true;
#else
	return false;
#endif
}

static const struct {
	int mode;
	const char *name;
} modes[] = {
	{ FE_TONEAREST, "to nearest" },
	{ FE_DOWNWARD, "down" },
	{ FE_UPWARD, "up" },
	{ FE_TOWARDZERO, "to zero" },
};

ATF_TC(pow_hard);
ATF_TC_HEAD(pow_hard, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test how pow(3) and powf(3) round "
	    "in hard cases, in every mode");
}

ATF_TC_BODY(pow_hard, tc)
{

	for (size_t m = 0; m < __arraycount(modes); m++) {
		const int mode = modes[m].mode;

		ATF_REQUIRE_EQ(fesetround(mode), 0);
		for (size_t i = 0; i < __arraycount(hardf); i++) {
			volatile float x = hardf[i].x, y = hardf[i].y;
			const float r = powf(x, y);
			const float want = mode == FE_TONEAREST ?
			    hardf[i].near : mode == FE_UPWARD ?
			    hardf[i].up : hardf[i].down;

			ATF_CHECK_MSG(r == want,
			    "%s: powf(%a, %a) = %a, not %a",
			    modes[m].name, x, y, r, want);
		}
		for (size_t i = 0; pow_correct() && i < __arraycount(hard);
		    i++) {
			volatile double x = hard[i].x, y = hard[i].y;
			const double r = pow(x, y);
			const double want = mode == FE_TONEAREST ?
			    hard[i].near : mode == FE_UPWARD ?
			    hard[i].up : hard[i].down;

			ATF_CHECK_MSG(r == want,
			    "%s: pow(%a, %a) = %a, not %a",
			    modes[m].name, x, y, r, want);
		}
	}
}

ATF_TC(pow_exact);
ATF_TC_HEAD(pow_exact, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test that exact results of pow(3) "
	    "and powf(3) are exact, and don't say otherwise");
}

ATF_TC_BODY(pow_exact, tc)
{
	static const struct {
		float x, y, r;
	} t[] = {
		{ 3, 2, 9 }, { 4095, 2, 16769025 }, { 1.5, 3, 3.375 },
		{ -5, 3, -125 }, { 2, 10, 1024 }, { 2, -10, 0x1p-10 },
		{ 3, 15, 14348907 }, { 0x1p-20, 3, 0x1p-60 },
		{ 9, 0.5, 3 }, { 9, 1.5, 27 }, { 81, 0.75, 27 },
		{ 65536, 0.0625, 2 }, { 16, -0.25, 0.5 }, { 7, 1, 7 },
		{ 1, 0.3f, 1 }, { 1, -1000.1f, 1 }, { 5, 0, 1 },
	};
	const int flags = FE_INEXACT | FE_UNDERFLOW | FE_OVERFLOW |
	    FE_INVALID | FE_DIVBYZERO;

	for (size_t m = 0; m < __arraycount(modes); m++) {
		ATF_REQUIRE_EQ(fesetround(modes[m].mode), 0);
		for (size_t i = 0; i < __arraycount(t); i++) {
			volatile float x = t[i].x, y = t[i].y, r;
			volatile double dx = t[i].x, dy = t[i].y, dr;

			feclearexcept(flags);
			r = powf(x, y);
			ATF_CHECK_MSG(r == t[i].r && !fetestexcept(flags),
			    "%s: powf(%g, %g) = %a, flags %#x",
			    modes[m].name, x, y, r, fetestexcept(flags));
			if (!pow_correct())
				continue;
			feclearexcept(flags);
			dr = pow(dx, dy);
			ATF_CHECK_MSG(dr == t[i].r && !fetestexcept(flags),
			    "%s: pow(%g, %g) = %a, flags %#x",
			    modes[m].name, dx, dy, dr, fetestexcept(flags));
		}
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pow_nan_x);
	ATF_TP_ADD_TC(tp, pow_hard);
	ATF_TP_ADD_TC(tp, pow_exact);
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
