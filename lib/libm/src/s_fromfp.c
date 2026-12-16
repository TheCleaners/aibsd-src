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
 * C23 7.12.9.10, 7.12.9.11: fromfp, ufromfp, fromfpx, ufromfpx.
 *
 * Round with the given direction (ceil, floor, trunc, round and
 * roundeven raise no "inexact"), then check the result against the
 * width by its exponent, which is exact for any width.  Out of range,
 * width 0, infinity and NaN are domain errors: "invalid" and a NaN.
 * The x forms raise "inexact" when an in-range result differs from x.
 * An rnd that is none of the FP_INT_ macros rounds to nearest even.
 */

#include <sys/cdefs.h>

#include <fenv.h>
#include <math.h>

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(fromfpl, fromfp)
__weak_alias(ufromfpl, ufromfp)
__weak_alias(fromfpxl, fromfpx)
__weak_alias(ufromfpxl, ufromfpx)
#endif

#define	FROMFP(T, SUF)							\
static T								\
fromfp_common##SUF(T x, int rnd, unsigned int width, int usgn,		\
    int exact)								\
{									\
	T r;								\
	unsigned int e;							\
									\
	if (width == 0 || !isfinite(x))					\
		goto domain;						\
	switch (rnd) {							\
	case FP_INT_UPWARD:						\
		r = ceil##SUF(x);					\
		break;							\
	case FP_INT_DOWNWARD:						\
		r = floor##SUF(x);					\
		break;							\
	case FP_INT_TOWARDZERO:						\
		r = trunc##SUF(x);					\
		break;							\
	case FP_INT_TONEARESTFROMZERO:					\
		r = round##SUF(x);					\
		break;							\
	default:							\
		r = roundeven##SUF(x);					\
		break;							\
	}								\
	if (r != 0) {							\
		e = (unsigned int)ilogb##SUF(r);	/* r >= 1 */	\
		if (usgn) {						\
			if (r < 0 || e >= width)			\
				goto domain;				\
		} else if (e >= width - 1 &&				\
		    !(r < 0 && e == width - 1 &&			\
		    r == -scalbn##SUF(1, (int)e)))			\
			goto domain;					\
	}								\
	if (exact && r != x)						\
		feraiseexcept(FE_INEXACT);				\
	return r;							\
domain:									\
	feraiseexcept(FE_INVALID);					\
	return (T)NAN;							\
}									\
									\
T									\
fromfp##SUF(T x, int rnd, unsigned int width)				\
{									\
	return fromfp_common##SUF(x, rnd, width, 0, 0);			\
}									\
									\
T									\
ufromfp##SUF(T x, int rnd, unsigned int width)				\
{									\
	return fromfp_common##SUF(x, rnd, width, 1, 0);			\
}									\
									\
T									\
fromfpx##SUF(T x, int rnd, unsigned int width)				\
{									\
	return fromfp_common##SUF(x, rnd, width, 0, 1);			\
}									\
									\
T									\
ufromfpx##SUF(T x, int rnd, unsigned int width)				\
{									\
	return fromfp_common##SUF(x, rnd, width, 1, 1);			\
}

FROMFP(double, )
FROMFP(float, f)
#ifdef __HAVE_LONG_DOUBLE
FROMFP(long double, l)
#endif
