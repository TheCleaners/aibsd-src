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
 * fmax and fmin (C 7.12.12.2-3, F.10.9.2-3): one NaN argument gives the
 * other argument, two NaNs give a NaN.  Machine versions must use the
 * "number" instructions (aarch64 FMAXNM, not FMAX, which returns NaN).
 */

#include <atf-c.h>
#include <float.h>
#include <math.h>

#define	CHECK_FAMILY(T, MAX, MIN, SUF)					\
do {									\
	volatile T n = (T)NAN, a = (T)1.5, b = (T)-2.5, i = (T)INFINITY;\
									\
	ATF_CHECK_MSG(MAX(n, a) == a, #MAX "(NaN, 1.5)");		\
	ATF_CHECK_MSG(MAX(a, n) == a, #MAX "(1.5, NaN)");		\
	ATF_CHECK_MSG(MIN(n, b) == b, #MIN "(NaN, -2.5)");		\
	ATF_CHECK_MSG(MIN(b, n) == b, #MIN "(-2.5, NaN)");		\
	ATF_CHECK_MSG(MAX(n, -i) == -i, #MAX "(NaN, -Inf)");		\
	ATF_CHECK_MSG(MIN(i, n) == i, #MIN "(Inf, NaN)");		\
	ATF_CHECK_MSG(isnan(MAX(n, n)), #MAX "(NaN, NaN)");		\
	ATF_CHECK_MSG(isnan(MIN(n, n)), #MIN "(NaN, NaN)");		\
	ATF_CHECK_MSG(MAX(a, b) == a && MAX(b, a) == a, #MAX);		\
	ATF_CHECK_MSG(MIN(a, b) == b && MIN(b, a) == b, #MIN);		\
	ATF_CHECK_MSG(MAX(-i, i) == i && MIN(-i, i) == -i, #MAX "/" #MIN " inf"); \
} while (0)

ATF_TC_WITHOUT_HEAD(fmax_fmin_double);
ATF_TC_BODY(fmax_fmin_double, tc)
{
	CHECK_FAMILY(double, fmax, fmin, );
}

ATF_TC_WITHOUT_HEAD(fmax_fmin_float);
ATF_TC_BODY(fmax_fmin_float, tc)
{
	CHECK_FAMILY(float, fmaxf, fminf, f);
}

ATF_TC_WITHOUT_HEAD(fmax_fmin_long_double);
ATF_TC_BODY(fmax_fmin_long_double, tc)
{
	CHECK_FAMILY(long double, fmaxl, fminl, l);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, fmax_fmin_double);
	ATF_TP_ADD_TC(tp, fmax_fmin_float);
	ATF_TP_ADD_TC(tp, fmax_fmin_long_double);
	return atf_no_error();
}
