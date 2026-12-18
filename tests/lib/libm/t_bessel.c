/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Bessel functions: the special cases in the RETURN VALUE sections of
 * j0() and y0() in POSIX.1-2024 (XSI), double and float.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>

#ifdef FE_DIVBYZERO
#define	CLEAR()		feclearexcept(FE_ALL_EXCEPT)
#define	RAISED(e)	(fetestexcept(e) != 0)
#else
#define	CLEAR()		((void)0)
#define	RAISED(e)	1
#define	FE_DIVBYZERO	0
#define	FE_INVALID	0
#define	FE_OVERFLOW	0
#endif

static volatile double zero = 0.0, one = 1.0, tiny = 1e-300;
static volatile float zerof = 0.0f, onef = 1.0f;

/* For x < 0: NaN, or the value at x = 0 (see y0()) */
#define	NEG_OK(r, atzero)	(isnan(r) || (r) == (atzero))

ATF_TC_WITHOUT_HEAD(nan_inf);
ATF_TC_BODY(nan_inf, tc)
{
	const double n = NAN, i = INFINITY;
	const float nf = NAN, inff = INFINITY;

	ATF_CHECK(isnan(j0(n)) && isnan(j1(n)) && isnan(jn(3, n)));
	ATF_CHECK(isnan(y0(n)) && isnan(y1(n)) && isnan(yn(3, n)));
	ATF_CHECK(isnan(j0f(nf)) && isnan(j1f(nf)) && isnan(jnf(3, nf)));
	ATF_CHECK(isnan(y0f(nf)) && isnan(y1f(nf)) && isnan(ynf(3, nf)));

	/* +Inf gives +0 */
	ATF_CHECK(j0(i) == 0 && !signbit(j0(i)));
	ATF_CHECK(j1(i) == 0 && !signbit(j1(i)));
	ATF_CHECK(jn(4, i) == 0 && !signbit(jn(4, i)));
	ATF_CHECK(y0(i) == 0 && !signbit(y0(i)));
	ATF_CHECK(y1(i) == 0 && !signbit(y1(i)));
	ATF_CHECK(yn(4, i) == 0 && !signbit(yn(4, i)));
	ATF_CHECK(j0f(inff) == 0 && !signbit(j0f(inff)));
	ATF_CHECK(y0f(inff) == 0 && !signbit(y0f(inff)));
	ATF_CHECK(ynf(4, inff) == 0 && !signbit(ynf(4, inff)));
}

ATF_TC_WITHOUT_HEAD(pole);
ATF_TC_BODY(pole, tc)
{
	static const int ns[] = { -4, -3, -2, -1, 0, 1, 2, 3, 4 };
	double r, want;
	float rf;
	size_t k;

	CLEAR();
	ATF_CHECK_EQ(y0(zero), -HUGE_VAL);
	ATF_CHECK(RAISED(FE_DIVBYZERO));
	ATF_CHECK_EQ(y0(-zero), -HUGE_VAL);
	ATF_CHECK_EQ(y1(zero), -HUGE_VAL);
	ATF_CHECK_EQ(y0f(zerof), -HUGE_VALF);
	ATF_CHECK_EQ(y1f(zerof), -HUGE_VALF);

	/* yn: -HUGE_VAL, but +HUGE_VAL for n negative and odd */
	for (k = 0; k < __arraycount(ns); k++) {
		want = (ns[k] < 0 && (ns[k] & 1)) ? HUGE_VAL : -HUGE_VAL;
		CLEAR();
		r = yn(ns[k], zero);
		ATF_CHECK_MSG(r == want, "yn(%d, 0) = %g", ns[k], r);
		ATF_CHECK_MSG(RAISED(FE_DIVBYZERO), "yn(%d, 0) no pole", ns[k]);
		rf = ynf(ns[k], zerof);
		ATF_CHECK_MSG(rf == (float)want, "ynf(%d, 0) = %g", ns[k],
		    (double)rf);
	}
}

ATF_TC_WITHOUT_HEAD(negative);
ATF_TC_BODY(negative, tc)
{
	static const int ns[] = { -3, -2, 2, 3 };
	double r, atzero;
	size_t k;

	CLEAR();
	r = y0(-one);
	ATF_CHECK_MSG(NEG_OK(r, -HUGE_VAL), "y0(-1) = %g", r);
	ATF_CHECK(RAISED(FE_INVALID));
	r = y1(-one);
	ATF_CHECK_MSG(NEG_OK(r, -HUGE_VAL), "y1(-1) = %g", r);
	r = y0f(-onef);
	ATF_CHECK_MSG(NEG_OK(r, -HUGE_VAL), "y0f(-1) = %g", r);

	for (k = 0; k < __arraycount(ns); k++) {
		atzero = (ns[k] < 0 && (ns[k] & 1)) ? HUGE_VAL : -HUGE_VAL;
		CLEAR();
		r = yn(ns[k], -one);
		ATF_CHECK_MSG(NEG_OK(r, atzero), "yn(%d, -1) = %g", ns[k], r);
		ATF_CHECK_MSG(RAISED(FE_INVALID), "yn(%d, -1) no domain error",
		    ns[k]);
		r = ynf(ns[k], -onef);
		ATF_CHECK_MSG(NEG_OK(r, (float)atzero), "ynf(%d, -1) = %g",
		    ns[k], r);
	}
}

ATF_TC_WITHOUT_HEAD(overflow);
ATF_TC_BODY(overflow, tc)
{
	double r;

	/* Y(-n,x) = (-1)^n Y(n,x) */
	CLEAR();
	r = yn(5, tiny);
	ATF_CHECK_EQ(r, -HUGE_VAL);
	ATF_CHECK(RAISED(FE_OVERFLOW));
	r = yn(-5, tiny);
	ATF_CHECK_EQ(r, HUGE_VAL);
	r = yn(-4, tiny);
	ATF_CHECK_EQ(r, -HUGE_VAL);
	ATF_CHECK(yn(-3, 2.0) == -yn(3, 2.0));
	ATF_CHECK(yn(-2, 2.0) == yn(2, 2.0));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, nan_inf);
	ATF_TP_ADD_TC(tp, pole);
	ATF_TP_ADD_TC(tp, negative);
	ATF_TP_ADD_TC(tp, overflow);
	return atf_no_error();
}
