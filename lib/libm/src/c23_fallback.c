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
 * C23 binary64 functions whose CORE-MATH versions need a 128-bit
 * integer type (libm_int128.h), for the ports whose compiler has none:
 * asinpi, atan2pi, log10p1, log2p1 and rsqrt, built on the msun
 * functions.  Not correctly rounded: within 2 ulps in round-to-nearest
 * (t_c23_fallback measures it against the CORE-MATH versions), with the
 * special cases of C23 F.10 exact.  errno as the CORE-MATH versions set
 * it for domain and pole errors.
 *
 * C23FB(name) names the functions; t_c23_fallback includes this file
 * to test it on a port that builds CORE-MATH.
 */

#include <sys/cdefs.h>

#ifndef C23FB
#include "namespace.h"
#endif
#include <errno.h>
#include <float.h>
#include <math.h>

#include "libm_int128.h"

#if !LIBM_HAVE_INT128 || defined(C23FB)

#ifndef C23FB
#define	C23FB(name)	name
#endif

/* 1/pi, 1/log(2) and 1/log(10) as sums of two doubles */
static const double
inv_pi_hi = 0x1.45f306dc9c883p-2, inv_pi_lo = -0x1.6b01ec5417056p-56,
inv_ln2_hi = 0x1.71547652b82fep+0, inv_ln2_lo = 0x1.777d0ffda0d24p-56,
inv_ln10_hi = 0x1.bcb7b1526e50ep-2, inv_ln10_lo = 0x1.95355baaafad3p-57;

/*
 * r times the constant hi + lo.  Near the subnormal range r * lo adds
 * nothing but, in the directed modes, a stray least subnormal of the
 * wrong sign (and -0 * lo turns into +0): there r * hi alone.
 */
static inline double
c23fb_mul(double r, double hi, double lo)
{

	if (fabs(r) < 0x1p-1000)
		return r * hi;
#ifdef FP_FAST_FMA
	return fma(r, hi, r * lo);
#else
	return r * hi + r * lo;
#endif
}

double
C23FB(asinpi)(double x)
{

	if (isnan(x))
		return x + x;
	if (fabs(x) > 1) {
		errno = EDOM;
		return (x - x) / (x - x);
	}
	if (fabs(x) == 1)
		return copysign(0.5, x);
	return c23fb_mul(asin(x), inv_pi_hi, inv_pi_lo);
}

double
C23FB(atan2pi)(double y, double x)
{

	if (isnan(x) || isnan(y))
		return x + y;
	if (y == 0)		/* F.10.1.5: +-0 toward +x, +-1 toward -x */
		return signbit(x) ? copysign(1.0, y) : y;
	if (isinf(y)) {
		if (isinf(x))
			return copysign(signbit(x) ? 0.75 : 0.25, y);
		return copysign(0.5, y);
	}
	if (x == 0)
		return copysign(0.5, y);
	if (isinf(x))
		return signbit(x) ? copysign(1.0, y) : copysign(0.0, y);
	if (fabs(x) == fabs(y))
		return copysign(signbit(x) ? 0.75 : 0.25, y);
	return c23fb_mul(atan2(y, x), inv_pi_hi, inv_pi_lo);
}

/*
 * +0, read at run time: the pole is -1 / +0 in every rounding mode,
 * where x - x is -0 when rounding downward.
 */
static volatile double c23fb_zero = 0.0;

/*
 * log1p(x) times hi + lo, for log2p1 and log10p1: the domain and pole
 * errors, and the exact integer results (when x + 1 is exactly 2^k,
 * resp. 10^k, the result is k) are the callers'.
 */
static double
c23fb_logp1(double x, double hi, double lo)
{

	if (isnan(x))
		return x + x;
	if (x < -1) {
		errno = EDOM;
		return (x - x) / (x - x);
	}
	if (x == -1) {
		errno = ERANGE;
		return -1 / c23fb_zero;	/* -inf, divide-by-zero */
	}
	return c23fb_mul(log1p(x), hi, lo);
}

double
C23FB(log2p1)(double x)
{
	double t = x + 1;
	int e;

	/* x + 1 exactly a power of 2: the result is an exact integer */
	if (x > -1 && x != 0 && !isinf(x) && t - 1 == x &&
	    frexp(t, &e) == 0.5)
		return e - 1;
	return c23fb_logp1(x, inv_ln2_hi, inv_ln2_lo);
}

double
C23FB(log10p1)(double x)
{
	double t = x + 1, p = 10;

	/* x + 1 exactly 10^k: 10^22 is the largest exact power */
	if (x >= 9 && x < 1e23 && t - 1 == x && t == rint(t)) {
		for (int k = 1; k <= 22; k++, p *= 10)
			if (t == p)
				return k;
	}
	return c23fb_logp1(x, inv_ln10_hi, inv_ln10_lo);
}

double
C23FB(rsqrt)(double x)
{

	if (isnan(x))
		return x + x;
	if (x < 0) {
		errno = EDOM;
		return (x - x) / (x - x);
	}
	if (x == 0) {
		errno = ERANGE;
		return 1 / x;		/* +-inf, divide-by-zero */
	}
	return 1 / sqrt(x);
}

#endif /* !LIBM_HAVE_INT128 || C23FB */
