/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LIBM_CORE_MATH_HYPOTF_FAST_H_
#define _LIBM_CORE_MATH_HYPOTF_FAST_H_

/*
 * A shorter way in front of CORE-MATH's hypotf, which calls fmaxf(3),
 * fminf(3) and fegetround(3).  This file is included before hypotf.c and
 * renames its function.
 *
 * The squares of floats are exact as doubles.  So is the square of every
 * number where the float result changes: a float or the point halfway
 * between two, 25 bits.  Rounding is monotonic, in whatever direction, so
 * neither the sum nor the root gets past such a number, and rounding r
 * gives the correctly rounded result unless r is one.  Then CORE-MATH's
 * function decides.  Exact results are such numbers, so "inexact" is
 * raised by the right ones only.
 */
#include <math.h>
#include <stdint.h>

float	cr_hypotf(float, float);
static float cm_hypotf_full(float, float) __noinline;

float
cr_hypotf(float x, float y)
{
	const double xd = x, yd = y;
	const union { double f; uint64_t u; } r = {
		.f = __builtin_sqrt(xd * xd + yd * yd)
	};

	/*
	 * From 2^-126 to 2^127: no underflow, overflow, infinity or NaN.
	 * Floats, and the points halfway between them, are the doubles
	 * that end in 28 zero bits.
	 */
	if (__predict_false(r.u - 0x3810000000000000 >= 0x0fd0000000000000 ||
	    (r.u & 0xfffffff) == 0))
		return cm_hypotf_full(x, y);
	return (float)r.f;
}

#undef	cr_hypotf
#define	cr_hypotf	cm_hypotf_full

#endif /* _LIBM_CORE_MATH_HYPOTF_FAST_H_ */
