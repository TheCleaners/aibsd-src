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
 * roundeven, roundevenf: round to the nearest integer, halfway cases to
 * the even one, whatever the current rounding direction (C23 7.12.9.8).
 * The result is exact, so no floating-point exception is raised (F.10.6.8
 * describes it as nearbyint in round-to-nearest); only a signaling NaN
 * raises invalid.  Done on the bits: no arithmetic, no flags.
 */

#include <sys/cdefs.h>

#include <math.h>
#include <stdint.h>

#include "math_private.h"

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(roundevenl, roundeven)
#endif

double
roundeven(double x)
{
	uint64_t u, frac, mask, half, odd;
	int e;

	EXTRACT_WORD64(u, x);
	e = (int)((u >> 52) & 0x7ff) - 0x3ff;	/* unbiased exponent */

	if (e >= 52) {			/* integer, infinity or NaN */
		if (e == 0x400)
			return x + x;	/* NaN: quiet a signaling one */
		return x;
	}
	if (e < 0) {			/* |x| < 1 */
		if (e == -1 && (u & 0x000fffffffffffffULL) != 0)
			/* 1/2 < |x| < 1: +-1 */
			u = (u & 0x8000000000000000ULL) | 0x3ff0000000000000ULL;
		else			/* |x| <= 1/2: +-0 */
			u &= 0x8000000000000000ULL;
		INSERT_WORD64(x, u);
		return x;
	}

	/* 1 <= |x| < 2^52: the low 52 - e bits are the fraction. */
	mask = 0x000fffffffffffffULL >> e;
	frac = u & mask;
	if (frac == 0)
		return x;
	half = (mask >> 1) + 1;
	/* Parity of the integer part; for e == 0 it is the hidden 1. */
	odd = e == 0 ? 1 : (u >> (52 - e)) & 1;
	u &= ~mask;
	if (frac > half || (frac == half && odd))
		u += mask + 1;		/* may carry into the exponent */
	INSERT_WORD64(x, u);
	return x;
}

float
roundevenf(float x)
{
	uint32_t u, frac, mask, half, odd;
	int e;

	GET_FLOAT_WORD(u, x);
	e = (int)((u >> 23) & 0xff) - 0x7f;

	if (e >= 23) {
		if (e == 0x80)
			return x + x;
		return x;
	}
	if (e < 0) {
		if (e == -1 && (u & 0x007fffff) != 0)
			u = (u & 0x80000000) | 0x3f800000;
		else
			u &= 0x80000000;
		SET_FLOAT_WORD(x, u);
		return x;
	}

	mask = 0x007fffff >> e;
	frac = u & mask;
	if (frac == 0)
		return x;
	half = (mask >> 1) + 1;
	odd = e == 0 ? 1 : (u >> (23 - e)) & 1;
	u &= ~mask;
	if (frac > half || (frac == half && odd))
		u += mask + 1;
	SET_FLOAT_WORD(x, u);
	return x;
}
