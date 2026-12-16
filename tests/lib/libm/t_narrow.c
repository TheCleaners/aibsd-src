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
 * C23 narrowing operations (7.12.14): fadd, fsub, fmul, fdiv, ffma,
 * fsqrt and their l forms, against narrow_cases.h, whose results were
 * computed exactly and rounded once (gen_narrow_cases.py).  The cases
 * sit at, just above and just below midpoints between two values of
 * the narrow type, where computing in the wide type and converting
 * would round twice.  Each case runs in all four rounding modes:
 * result bit for bit, "inexact" exactly when the table says so, no
 * "invalid" or "divide by zero".  Special operands are checked
 * separately.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "narrow_cases.h"

/* The C exceptions; the x87 adds a denormal-operand flag. */
#define	EXC	(FE_DIVBYZERO | FE_INEXACT | FE_INVALID | FE_OVERFLOW | \
		 FE_UNDERFLOW)

static const int modes[4] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };
static const char *const opname[6] = { "add", "sub", "mul", "div", "fma",
    "sqrt" };

#define	RUN(TAB, W, N, NF, P, L)					\
do {									\
	size_t i_;							\
	int m_, bad_ = 0, f_;						\
	N r_;								\
									\
	for (i_ = 0; i_ < __arraycount(TAB); i_++) {			\
		const W *a_ = TAB[i_].in;				\
		for (m_ = 0; m_ < 4; m_++) {				\
			fesetround(modes[m_]);				\
			feclearexcept(EXC);				\
			switch (TAB[i_].op) {				\
			case 0: r_ = P##add##L(a_[0], a_[1]); break;	\
			case 1: r_ = P##sub##L(a_[0], a_[1]); break;	\
			case 2: r_ = P##mul##L(a_[0], a_[1]); break;	\
			case 3: r_ = P##div##L(a_[0], a_[1]); break;	\
			case 4: r_ = P##fma##L(a_[0], a_[1], a_[2]);	\
				break;					\
			default: r_ = P##sqrt##L(a_[0]); break;		\
			}						\
			f_ = fetestexcept(FE_INEXACT | FE_INVALID |	\
			    FE_DIVBYZERO);				\
			fesetround(FE_TONEAREST);			\
			if (memcmp(&r_, &TAB[i_].out[m_], sizeof(N)) != 0 ||\
			    f_ != ((TAB[i_].inexact >> m_ & 1) ?	\
			    FE_INEXACT : 0)) {				\
				if (bad_++ < 20)			\
					printf(#P "%s" #L "(%La, %La, %La)"\
					    " mode %d = %a flags %#x, want "\
					    "%a inexact %d\n",		\
					    opname[TAB[i_].op],		\
					    (long double)a_[0],		\
					    (long double)a_[1],		\
					    (long double)a_[2], m_,	\
					    (double)r_, f_,		\
					    (double)TAB[i_].out[m_],	\
					    TAB[i_].inexact >> m_ & 1);	\
			}						\
		}							\
	}								\
	printf("%s: %zu cases x 4 modes, %d wrong\n", #TAB,		\
	    __arraycount(TAB), bad_);					\
	if (bad_)							\
		atf_tc_fail("%s: %d wrong; see output", #TAB, bad_);	\
} while (0)

ATF_TC(float_from_double);
ATF_TC_HEAD(float_from_double, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "fadd, fsub, fmul, fdiv, ffma, fsqrt round once");
}
ATF_TC_BODY(float_from_double, tc)
{
	RUN(narrow_fd, double, float, f, f, );
}

ATF_TC(float_from_long_double);
ATF_TC_HEAD(float_from_long_double, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "faddl, fsubl, fmull, fdivl, ffmal, fsqrtl round once");
}
ATF_TC_BODY(float_from_long_double, tc)
{
#if LDBL_MANT_DIG >= 64
	RUN(narrow_fl, long double, float, f, f, l);
#else
	atf_tc_skip("long double is double");
#endif
}

ATF_TC(double_from_long_double);
ATF_TC_HEAD(double_from_long_double, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "daddl, dsubl, dmull, ddivl, dfmal, dsqrtl round once");
}
ATF_TC_BODY(double_from_long_double, tc)
{
#if LDBL_MANT_DIG >= 64
	RUN(narrow_dl, long double, double, d, d, l);
#else
	atf_tc_skip("long double is double");
#endif
}

#define	CHK(expr, want, flags) do {					\
	float r_;							\
	int f_;								\
									\
	feclearexcept(EXC);						\
	r_ = (expr);							\
	f_ = fetestexcept(EXC);						\
	if ((isnan(want) ? !isnan(r_) || issignaling(r_) :		\
	    memcmp(&r_, &(float){ want }, sizeof(r_)) != 0) ||		\
	    f_ != (flags)) {						\
		printf("%s = %a flags %#x, want %a flags %#x\n", #expr,	\
		    (double)r_, f_, (double)(want), flags);		\
		bad++;							\
	}								\
} while (0)

ATF_TC(special);
ATF_TC_HEAD(special, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "infinities, NaNs, zeros, division by zero");
}
ATF_TC_BODY(special, tc)
{
	volatile double inf = INFINITY, z = 0, nz = -0.0, one = 1;
	volatile long double linf = INFINITY, lz = 0;
	int bad = 0;

	CHK(fadd(inf, -inf), NAN, FE_INVALID);
	CHK(fsub(inf, inf), NAN, FE_INVALID);
	CHK(fmul(z, inf), NAN, FE_INVALID);
	CHK(fdiv(z, z), NAN, FE_INVALID);
	CHK(fdiv(inf, inf), NAN, FE_INVALID);
	CHK(ffma(inf, z, one), NAN, FE_INVALID);
	CHK(fsqrt(-one), NAN, FE_INVALID);
	CHK(fdiv(one, z), INFINITY, FE_DIVBYZERO);
	CHK(fdiv(-one, z), -INFINITY, FE_DIVBYZERO);
	CHK(fadd(inf, one), INFINITY, 0);
	CHK(fsqrt(inf), INFINITY, 0);
	CHK(fsqrt(nz), -0.0f, 0);
	CHK(fadd(nz, nz), -0.0f, 0);
	CHK(fadd(z, nz), 0.0f, 0);
	CHK(fadd(__builtin_nan(""), one), NAN, 0);
	CHK(fmul(DBL_MAX, 2), INFINITY, FE_OVERFLOW | FE_INEXACT);
	CHK(fadd(DBL_MAX, 0), INFINITY, FE_OVERFLOW | FE_INEXACT);
	CHK(fmul(DBL_MIN, 0.5), 0.0f, FE_UNDERFLOW | FE_INEXACT);
	CHK(faddl(linf, -linf), NAN, FE_INVALID);
	CHK(fdivl(1, lz), INFINITY, FE_DIVBYZERO);
	CHK((float)ddivl(-1, lz), -INFINITY, FE_DIVBYZERO);
	CHK((float)dsqrtl(-1), NAN, FE_INVALID);
	fesetround(FE_DOWNWARD);
	CHK(fadd(z, nz), -0.0f, 0);
	CHK(fsub(one, one), -0.0f, 0);
	fesetround(FE_TONEAREST);
	if (bad)
		atf_tc_fail("%d wrong; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, float_from_double);
	ATF_TP_ADD_TC(tp, float_from_long_double);
	ATF_TP_ADD_TC(tp, double_from_long_double);
	ATF_TP_ADD_TC(tp, special);
	return atf_no_error();
}
