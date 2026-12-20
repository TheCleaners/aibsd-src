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
 * C23 7.12: long double forms of acospi, asinpi, atanpi, atan2pi,
 * exp10, exp10m1, exp2m1, log10p1, log2p1 and rsqrt.
 *
 * Each is the long double function it rests on (acosl, expm1l, log1pl,
 * ...) times a constant held in two parts, the product formed with
 * fmal so that the constant adds no error of its own; the results are
 * within 2 ulps in round-to-nearest (checked against MPFR by
 * tests/lib/libm/t_ulp), not correctly rounded.  Exact cases are
 * exact: the half and quarter turns of the pi functions, exp10 of a
 * small integer, log2p1 and log10p1 where x + 1 is a power of the base.
 * Where long double is double they are the double functions.
 */

#include <sys/cdefs.h>

#include <float.h>
#include <math.h>

#include "round_nearest.h"

#ifdef __HAVE_LONG_DOUBLE

#if LDBL_MANT_DIG == 64
#define	PI_INV_HI	0x1.45f306dc9c882a54p-2L
#define	PI_INV_LO	-0x1.ec54170565911f92p-72L
#define	LN2_HI		0x1.62e42fefa39ef358p-1L
#define	LN2_LO		-0x1.b0e2633fe0684a86p-67L
#define	LN10_HI		0x1.26bb1bbb5551582ep+1L
#define	LN10_LO		-0x1.5a929d47d2cf5d72p-66L
#define	LOG2E_HI	0x1.71547652b82fe178p+0L
#define	LOG2E_LO	-0x1.05e004be5b8b05dcp-65L
#define	LOG10E_HI	0x1.bcb7b1526e50e32ap-2L
#define	LOG10E_LO	0x1.aadd557d699ee192p-68L
#define	POW10_EXACT	27	/* 5^27 < 2^64 */
#elif LDBL_MANT_DIG == 113
#define	PI_INV_HI	0x1.45f306dc9c882a53f84eafa3ea6ap-2L
#define	PI_INV_LO	-0x1.11f924eb53361de37df00d74e2a1p-116L
#define	LN2_HI		0x1.62e42fefa39ef35793c7673007e6p-1L
#define	LN2_LO		-0x1.2a17e1979b31ace93a4ebe5d148fp-117L
#define	LN10_HI		0x1.26bb1bbb5551582dd4adac5705a6p+1L
#define	LN10_LO		0x1.451c51fd9f3b4bbf21d078c3d04p-115L
#define	LOG2E_HI	0x1.71547652b82fe1777d0ffda0d23ap+0L
#define	LOG2E_LO	0x1.f4475abbd546eb4ad2c45928b367p-114L
#define	LOG10E_HI	0x1.bcb7b1526e50e32a6ab7555f5a68p-2L
#define	LOG10E_LO	-0x1.1e6e08e5cfedd1b2efee2e0695d8p-116L
#define	POW10_EXACT	48	/* 5^48 < 2^113 */
#else
#error "unsupported long double format"
#endif

/* y * (hi + lo), the constant adding no rounding of its own. */
static inline long double
mulc(long double y, long double hi, long double lo)
{

	if (!isfinite(y))	/* inf * lo could meet inf of the other sign */
		return y * hi;
	return fmal(y, hi, y * lo);
}

static __noinline long double
acospil_rn(long double x)
{

	if (x == 0)
		return 0.5L;
	if (x == -1)
		return 1;
	return mulc(acosl(x), PI_INV_HI, PI_INV_LO);
}

static __noinline long double
asinpil_rn(long double x)
{

	if (x == 1 || x == -1)
		return x * 0.5L;
	return mulc(asinl(x), PI_INV_HI, PI_INV_LO);
}

static __noinline long double
atanpil_rn(long double x)
{

	if (isinf(x))
		return copysignl(0.5L, x);
	if (x == 1 || x == -1)
		return x * 0.25L;
	return mulc(atanl(x), PI_INV_HI, PI_INV_LO);
}

static __noinline long double
atan2pil_rn(long double y, long double x)
{
	long double ay = fabsl(y), ax = fabsl(x);

	if (isnan(x) || isnan(y))
		return x + y;
	/* The exact turns: axes, diagonals, infinities. */
	if (y == 0 || x == 0 || ay == ax || (isinf(ax) && isinf(ay))) {
		long double t;

		if (y == 0)	/* 0 or 1, by the sign of x */
			t = signbit(x) ? 1 : 0;
		else if (x == 0)
			t = 0.5L;
		else		/* |y| == |x|, both finite or both infinite */
			t = signbit(x) ? 0.75L : 0.25L;
		return copysignl(t, y);
	}
	if (isinf(ay))
		return copysignl(0.5L, y);
	if (isinf(ax))		/* y finite, nonzero */
		return copysignl(signbit(x) ? 1 : 0, y);
	return mulc(atan2l(y, x), PI_INV_HI, PI_INV_LO);
}

/* 10^n for 0 <= n <= POW10_EXACT, exactly. */
static long double
pow10_exact(int n)
{
	long double r = 1, b = 10;

	for (; n != 0; n >>= 1, b *= b)
		if (n & 1)
			r *= b;
	return r;
}

static __noinline long double
exp10l_rn(long double x)
{
	long double hi, lo, e;

	/* NaN first: an ordered compare would raise invalid for it */
	if (isnan(x))
		return x + x;
	if (x == truncl(x) && x >= 0 && x <= POW10_EXACT)
		return pow10_exact((int)x);
	/*
	 * Beyond +-5000, 10^x overflows or underflows to zero in every
	 * long double format, and so does e^(4x) (4 < ln 10): expl
	 * reports that with the right rounding.
	 */
	if (fabsl(x) > 5000)
		return expl(x * 4);
	/* x ln 10 = hi + lo, then e^hi (1 + lo) */
	hi = x * LN10_HI;
	lo = fmal(x, LN10_HI, -hi) + x * LN10_LO;
	/*
	 * Near the top of the range e^hi itself may overflow while
	 * e^(hi+lo) does not, or the reverse: take e^(hi - k ln 2) for
	 * the integer k nearest hi / ln 2 and scale by 2^k once at the
	 * end, so the edge rounds once.
	 */
	if (fabsl(hi) > 11000) {
		long double k = rintl(hi * LOG2E_HI);

		e = expl(fmal(-k, LN2_HI, hi) - k * LN2_LO);
		e = ldexpl(fmal(e, lo, e), (int)k);
		/* never exact: tiny is underflow even if ldexpl was exact */
		if (e != 0 && fabsl(e) < LDBL_MIN)
			feraiseexcept(FE_UNDERFLOW | FE_INEXACT);
		return e;
	}
	e = expl(hi);
	return fmal(e, lo, e);
}

static __noinline long double
exp2m1l_rn(long double x)
{
	long double hi, lo, e;

	/*
	 * Outside 2^x in [1/4, 4], 2^x - 1 loses no accuracy against
	 * 2^x: the subtraction is exact or the result no smaller.
	 */
	if (isnan(x))
		return x + x;
	if (fabsl(x) >= 2)		/* infinities, |x| >= 2 */
		return exp2l(x) - 1;
	if (x == 0)
		return x;
	hi = x * LN2_HI;
	lo = fmal(x, LN2_HI, -hi) + x * LN2_LO;
	/* e^(hi+lo) - 1 = (e^hi - 1) + e^hi lo */
	e = expm1l(hi);
	return e + fmal(e, lo, lo);
}

static __noinline long double
exp10m1l_rn(long double x)
{
	long double hi, lo, e;

	if (isnan(x))
		return x + x;
	if (fabsl(x) >= 0.6L)		/* 10^x outside [1/4, 4] */
		return exp10l(x) - 1;
	if (x == 0)
		return x;
	hi = x * LN10_HI;
	lo = fmal(x, LN10_HI, -hi) + x * LN10_LO;
	e = expm1l(hi);
	return e + fmal(e, lo, lo);
}

static __noinline long double
log2p1l_rn(long double x)
{
	long double u = 1 + x;
	int e;

	/* x + 1 an exact power of 2: the result is exact */
	if (u - 1 == x && isfinite(u) && u > 0 &&
	    frexpl(u, &e) == 0.5L)
		return e - 1;
	return mulc(log1pl(x), LOG2E_HI, LOG2E_LO);
}

static __noinline long double
log10p1l_rn(long double x)
{
	long double u = 1 + x, l;
	int n;

	/* x + 1 an exact power of 10: the result is exact */
	if (u - 1 == x && u >= 1 && u <= pow10_exact(POW10_EXACT) &&
	    u == truncl(u)) {
		l = log10l(u);
		n = (int)rintl(l);
		if (pow10_exact(n) == u)
			return n;
	}
	return mulc(log1pl(x), LOG10E_HI, LOG10E_LO);
}

static __noinline long double
rsqrtl_rn(long double x)
{
	long double s, r;

	if (isnan(x))
		return x + x;
	if (x == 0)
		return 1 / x;		/* +-inf, divide by zero */
	if (x < 0 || isinf(x))
		return 1 / sqrtl(x);	/* invalid, or +0 */
	s = sqrtl(x);
	r = 1 / s;
	/* One Newton step on r s = 1, s being correctly rounded. */
	return fmal(r, fmal(-r, s, 1), r);
}


/* Public entry points: see round_nearest.h. */
RN_WRAP(long double, acospil, (long double x), (x))
RN_WRAP(long double, asinpil, (long double x), (x))
RN_WRAP(long double, atanpil, (long double x), (x))
RN_WRAP(long double, atan2pil, (long double y, long double x), (y, x))
RN_WRAP(long double, exp10l, (long double x), (x))
RN_WRAP(long double, exp2m1l, (long double x), (x))
RN_WRAP(long double, exp10m1l, (long double x), (x))
RN_WRAP(long double, log2p1l, (long double x), (x))
RN_WRAP(long double, log10p1l, (long double x), (x))
RN_WRAP(long double, rsqrtl, (long double x), (x))

#else /* !__HAVE_LONG_DOUBLE */

long double acospil(long double x) { return acospi(x); }
long double asinpil(long double x) { return asinpi(x); }
long double atanpil(long double x) { return atanpi(x); }
long double atan2pil(long double y, long double x) { return atan2pi(y, x); }
long double exp10l(long double x) { return exp10(x); }
long double exp10m1l(long double x) { return exp10m1(x); }
long double exp2m1l(long double x) { return exp2m1(x); }
long double log10p1l(long double x) { return log10p1(x); }
long double log2p1l(long double x) { return log2p1(x); }
long double rsqrtl(long double x) { return rsqrt(x); }

#endif /* __HAVE_LONG_DOUBLE */
