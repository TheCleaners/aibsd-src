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
 * C23 7.12.7: compoundn, pown, powr and rootn, with Annex F's special
 * cases.  None has a correctly rounded source to take (CORE-MATH has
 * none of them); they rest on pow, exp and the root functions:
 *
 * powr(x, y) is pow(x, y) once powr's own special cases are out of the
 * way (its domain is x >= 0, as e^(y log x)).  7.12.7.7's synopsis
 * names the parameters (y, x); Annex F, IEEE 754 and the other C
 * libraries take the base first, and so does this one.
 *
 * pown(x, n) is pow(x, n) while n converts exactly.  A larger |n| has a
 * result neither 0, 1 nor infinite only for x within 2^-30 of +-1;
 * there n log(1 + d), d = |x| - 1 exactly, is formed in two parts
 * (pow1p) and its exponential taken.  compoundn(x, n) = (1 + x)^n is
 * the same for |x| < 2^-30; otherwise 1 + x = hi + lo exactly and
 * hi^n is corrected by (1 + lo/hi)^n.
 *
 * rootn(x, n) is pow(|x|, 1/n), whose 1/n rounding costs about
 * log2|log x| bits, followed by one Newton step on r^n = a, a being
 * |x| scaled by 2^(n s) so that r^n stays clear of the subnormals.
 * For large |n| no scaling is needed (r is near 1 and r^n is |x|).
 *
 * Accuracy: float forms within 1 ulp (pownf and powrf correctly rounded
 * where they reduce to powf), double and long double forms within 2
 * ulps, in round-to-nearest; tests/lib/libm/t_ulp checks the claims
 * against MPFR.
 */

#include <sys/cdefs.h>

#include <float.h>
#include <math.h>

#include "round_nearest.h"

#if defined(__i386__) && !defined(__SSE2_MATH__)
#include "x87_pc53.h"
#define	EXACT(call)	X87_PC53(call)
#else
#define	EXACT(call)	call
#endif

/* A NaN from an invalid operation, raising FE_INVALID. */
static double
invalid(void)
{
	volatile double z = 0;

	return z / z;
}

/*
 * Fast2Sum on the larger magnitude first: in round-to-nearest,
 * s + *t = a + b exactly, barring overflow.  In a directed mode s - a is
 * still exact, but the error of s may need more bits than a double has,
 * so *t is only close to it; callers need the sum to a few ulps, not
 * exactly.
 */
static double
two_sum(double a, double b, double *t)
{
	double s, z;

	if (fabs(a) < fabs(b)) {
		s = a;
		a = b;
		b = s;
	}
	s = a + b;
	z = s - a;
	*t = b - z;
	return s;
}

/*
 * (1 + d)^n for |d| < 2^-30: e^t, t = n log1p(d) = n (d + c) with
 * c = -d^2/2 + d^3/3 (the next term is 2^-90 of d).  n = nh + nl splits
 * n exactly into doubles, and t = th + tl with |tl| below an ulp of th,
 * so that e^tl = 1 + tl.
 */
static __noinline void
log1p_n(double d, long long n, double *th, double *tl)
{
	long long r = n % 4096;
	double nh = (double)(n - r), nl = (double)r;
	double c = d * d * (d * (1.0 / 3) - 0.5);
	double p1 = nh * d, e1 = fma(nh, d, -p1);
	double p2 = nl * d, e2 = fma(nl, d, -p2);
	double h, t1, t2;

	h = two_sum(p1, p2, &t1);
	*th = two_sum(h, (nh + nl) * c, &t2);
	*tl = t1 + t2 + e1 + e2;
}

static double
pow1p(double d, long long n)
{
	double th, tl, e;

	EXACT(log1p_n(d, n, &th, &tl));
	e = exp(th);
	if (e == 0 || isinf(e))
		return e;
	return fma(e, tl, e);
}

/* hi + *lo = 1 + x exactly */
static __noinline void
one_plus(double x, double *hi, double *lo)
{

	if (x > 0x1p54) {
		*hi = x;			/* 1 + x would overflow */
		*lo = 1;			/* in round-upward */
	} else
		*hi = two_sum(1.0, x, lo);
}

/*
 * (hi + lo)^n given p = hi^n out of range (0 or infinite): the
 * correction by (1 + lo/hi)^n may bring it back in, so take the power
 * in halves that stay in range and apply the correction before the
 * last product overflows or underflows.  |n lo/hi| is small: hi^n is at
 * the edge of the range only for |n| < 2^43 here, and |lo/hi| < 2^-53.
 */
static double
pow_edge(double hi, double lo, long long n)
{
	long long h = n / 2;
	double q = pow(hi, (double)h), t;

	/* far out of range the half power saturates too: so does p */
	if (q == 0 || isinf(q))
		return q * q;
	/* the odd factor first, so the last product rounds only once */
	t = n == 2 * h ? q : (n > 0 ? q * hi : q / hi);
	return fma(t, expm1((double)n * (lo / hi)), t) * q;
}

/*
 * pown and compoundn are evaluated in round-to-nearest, where their
 * saturation tests and corrections hold, and the end of the range is
 * then moved to the caller's mode (round_nearest.h).
 */
static __noinline double
pown_rn(double x, long long n)
{
	double ax, r;

	if (n >= -(1LL << 53) && n <= (1LL << 53))
		return pow(x, (double)n);
	/* |n| > 2^53: the parity of n, not of (double)n, gives the sign */
	if (isnan(x))
		return x + x;
	ax = fabs(x);
	if (ax == 1)
		r = 1;
	else if (ax == 0)
		r = n > 0 ? 0 : 1 / ax;			/* +inf, divide by zero */
	else if (isinf(ax))
		r = n > 0 ? ax : 0;
	else if (fabs(ax - 1) < 0x1p-30)
		r = pow1p(ax - 1, n);			/* ax - 1 exact */
	else
		r = pow(ax, (double)n);			/* overflow or underflow */
	return signbit(x) && (n & 1) ? -r : r;
}

double
powr(double x, double y)
{

	if (isnan(x) || isnan(y))
		return x + y;
	if (x < 0)
		return invalid();
	if (x == 0) {
		if (y == 0)
			return invalid();
		if (y < 0)
			return isinf(y) ? HUGE_VAL : 1 / fabs(x);
		return 0;
	}
	if (isinf(x)) {
		if (y == 0)
			return invalid();
		return y > 0 ? x : 0;
	}
	if (x == 1)
		return isinf(y) ? invalid() : 1;
	if (y == 0)
		return 1;
	return pow(x, y);
}

double
rootn(double x, long long n)
{
	unsigned long long an;
	double ax, a, r, e;
	int k, s, odd = (int)(n & 1);

	if (n == 0)
		return invalid();
	if (isnan(x))
		return x + x;
	if (signbit(x) && x != 0 && !odd)
		return invalid();
	if (x == 0)
		return n > 0 ? (odd ? x : 0) : 1 / (odd ? x : 0.0);
	if (isinf(x))
		return n > 0 ? x : (odd ? 1 / x : 0);
	switch (n) {
	case 1:
		return x;
	case -1:
		return 1 / x;
	case 2:
		return sqrt(x);
	case -2:
		return rsqrt(x);
	case 3:
		return cbrt(x);
	}
	ax = fabs(x);
	an = n < 0 ? 0 - (unsigned long long)n : (unsigned long long)n;
	if (an >= 1024) {
		/* r is within 2^-10 of 1 */
		r = pow(ax, 1 / (double)n);
		if (isnormal(ax)) {
			e = pown(r, n) / ax - 1;
			if (fabs(e) < 0x1p-20)	/* else r is as near as */
				r = fma(-r, e / (double)n, r); /* it gets */
		}
	} else {
		/* ax = a 2^(an s), 1 <= a < 2^an */
		k = ilogb(ax);
		s = k >= 0 ? k / (int)an : -((-k + (int)an - 1) / (int)an);
		a = scalbn(ax, -(int)an * s);
		r = pow(a, 1 / (double)n);
		e = pow(r, (double)n) / a - 1;
		if (fabs(e) < 0x1p-20)
			r = fma(-r, e / (double)n, r);
		r = scalbn(r, n > 0 ? s : -s);
	}
	return signbit(x) ? -r : r;
}

static __noinline double
compoundn_rn(double x, long long n)
{
	double hi, lo, p;

	if (isless(x, -1))
		return invalid();
	if (n == 0)
		return 1;
	if (isnan(x))
		return x + x;
	if (x == -1)
		return n < 0 ? 1 / (x + 1) : 0;		/* +inf, divide by zero */
	if (isinf(x))
		return n > 0 ? x : 0;
	if (fabs(x) < 0x1p-30)
		return pow1p(x, n);
	EXACT(one_plus(x, &hi, &lo));
	p = pow(hi, (double)n);
	if (lo == 0)
		return p;
	if (p == 0 || isinf(p))
		return fabs((double)n) < 0x1p43 ? pow_edge(hi, lo, n) : p;
	/* a finite p has |n| < 2^42, so |n lo/hi| < 2^-11 */
	return fma(p, expm1((double)n * (lo / hi)), p);
}

RN_WRAP_DBL(double, pown, (double x, long long n), (x, n))
RN_WRAP_DBL(double, compoundn, (double x, long long n), (x, n))

/*
 * float: powf is correctly rounded, so pownf and powrf use it where
 * they reduce to it; the rest go through double.
 */
float
pownf(float x, long long n)
{

	if (n >= -(1LL << 24) && n <= (1LL << 24))
		return powf(x, (float)n);
	return (float)pown(x, n);
}

float
powrf(float x, float y)
{

	/* isgreater: a quiet NaN x raises nothing */
	if (isgreater(x, 0) && x != 1 && !isinf(x) && !isnan(y) && y != 0)
		return powf(x, y);
	return (float)powr(x, y);
}

float
rootnf(float x, long long n)
{

	return (float)rootn(x, n);
}

float
compoundnf(float x, long long n)
{

	return (float)compoundn(x, n);
}

#ifdef __HAVE_LONG_DOUBLE

#if LDBL_MANT_DIG < 64
#error "long long does not convert exactly to this long double"
#endif

/*
 * long double: every long long converts exactly, so pow1pl needs no
 * split of n; binary128 takes the log1p series to d^5.
 */
static long double
two_suml(long double a, long double b, long double *t)
{
	long double s, z;

	if (fabsl(a) < fabsl(b)) {
		s = a;
		a = b;
		b = s;
	}
	s = a + b;
	z = s - a;
	*t = b - z;
	return s;
}

static long double
pow1pl(long double d, long long n)
{
	long double c = d * d * (-0.5L + d * (1.0L / 3 + d * (-0.25L +
	    d * (1.0L / 5))));
	long double ln = (long double)n;
	long double p1 = ln * d, e1 = fmal(ln, d, -p1);
	long double th, t, e;

	th = two_suml(p1, ln * c, &t);
	e = expl(th);
	if (e == 0 || isinf(e))
		return e;
	return fmal(e, t + e1, e);
}

/* (*h + *l) *= (bh + bl), *h being the rounded sum */
static void
dw_mul(long double *h, long double *l, long double bh, long double bl)
{
	long double p = *h * bh;
	long double e = fmal(*h, bh, -p) + (*h * bl + *l * bh);

	*h = p + e;
	*l = e - (*h - p);
}

/* h + l = m 2^e, 1/2 <= |m| < 1 */
static void
dw_norm(long double *h, long double *l, long long *e)
{
	int k;

	*h = frexpl(*h, &k);
	*l = ldexpl(*l, -k);
	*e += k;
}

/*
 * pownl: |x|^|n| by binary powering in double-word arithmetic (about
 * 2 LDBL_MANT_DIG bits), the exponents kept apart so that nothing
 * overflows before the final scaling, which rounds once.  The relative
 * error of each squaring doubles with each later one: 2^-2p |n| in all,
 * far below an ulp for every |n| that leaves the result in range.
 */
static __noinline long double
pownl_rn(long double x, long long n)
{
	unsigned long long u;
	long double ax, wh, wl, yh, yl, q, r;
	long long we, ye;
	int k;

	ax = fabsl(x);
	if (n == 0 || !isfinite(x) || x == 0 ||
	    fabsl((long double)n * log2l(ax)) > LDBL_MAX_EXP + LDBL_MANT_DIG)
		return powl(x, (long double)n);	/* special or out of range */
	if ((n > (1LL << 24) || n < -(1LL << 24)) && fabsl(ax - 1) < 0x1p-30L)
		r = pow1pl(ax - 1, n);
	else {
		u = n < 0 ? 0 - (unsigned long long)n : (unsigned long long)n;
		wh = frexpl(ax, &k);
		wl = 0;
		we = k;
		yh = 1;
		yl = 0;
		ye = 0;
		for (;;) {
			if (u & 1) {
				dw_mul(&yh, &yl, wh, wl);
				ye += we;
				dw_norm(&yh, &yl, &ye);
			}
			if ((u >>= 1) == 0)
				break;
			dw_mul(&wh, &wl, wh, wl);
			we *= 2;
			dw_norm(&wh, &wl, &we);
		}
		if (n > 0)
			r = yh + yl;
		else {
			q = 1 / yh;			/* 1/(yh + yl) */
			r = fmal(-q, yh, 1) - q * yl;
			r = fmal(q, r, q);
			ye = -ye;
		}
		r = ldexpl(r, (int)ye);
	}
	return signbit(x) && (n & 1) ? -r : r;
}

long double
powrl(long double x, long double y)
{

	if (isnan(x) || isnan(y))
		return x + y;
	if (x < 0)
		return invalid();
	if (x == 0) {
		if (y == 0)
			return invalid();
		if (y < 0)
			return isinf(y) ? HUGE_VALL : 1 / fabsl(x);
		return 0;
	}
	if (isinf(x)) {
		if (y == 0)
			return invalid();
		return y > 0 ? x : 0;
	}
	if (x == 1)
		return isinf(y) ? invalid() : 1;
	if (y == 0)
		return 1;
	return powl(x, y);
}

static __noinline long double
rootnl_rn(long double x, long long n)
{
	unsigned long long an;
	long double ax, a, r, e;
	int k, s, odd = (int)(n & 1);

	if (n == 0)
		return invalid();
	if (isnan(x))
		return x + x;
	if (signbit(x) && x != 0 && !odd)
		return invalid();
	if (x == 0)
		return n > 0 ? (odd ? x : 0) : 1 / (odd ? x : 0.0L);
	if (isinf(x))
		return n > 0 ? x : (odd ? 1 / x : 0);
	switch (n) {
	case 1:
		return x;
	case -1:
		return 1 / x;
	case 2:
		return sqrtl(x);
	case -2:
		return rsqrtl(x);
	case 3:
		return cbrtl(x);
	}
	ax = fabsl(x);
	an = n < 0 ? 0 - (unsigned long long)n : (unsigned long long)n;
	if (an >= 16384) {
		r = expl(logl(ax) / (long double)n);	/* near 1 */
		if (isnormal(ax)) {
			e = pownl(r, n) / ax - 1;
			if (fabsl(e) < 0x1p-20L)
				r = fmal(-r, e / (long double)n, r);
		}
	} else {
		k = ilogbl(ax);
		s = k >= 0 ? k / (int)an : -((-k + (int)an - 1) / (int)an);
		a = scalbnl(ax, -(int)an * s);
		r = powl(a, 1 / (long double)n);
		e = pownl(r, n) / a - 1;
		if (fabsl(e) < 0x1p-20L)
			r = fmal(-r, e / (long double)n, r);
		r = scalbnl(r, n > 0 ? s : -s);
	}
	return signbit(x) ? -r : r;
}

static __noinline long double
compoundnl_rn(long double x, long long n)
{
	long double hi, lo, p;

	if (isless(x, -1))
		return invalid();
	if (n == 0)
		return 1;
	if (isnan(x))
		return x + x;
	if (x == -1)
		return n < 0 ? 1 / (x + 1) : 0;
	if (isinf(x))
		return n > 0 ? x : 0;
	if (fabsl(x) < 0x1p-30L)
		return pow1pl(x, n);
	if (x > 0x1p120L) {
		hi = x;
		lo = 1;
	} else
		hi = two_suml(1.0L, x, &lo);
	p = pownl(hi, n);
	if (lo == 0)
		return p;
	if (p == 0 || isinf(p)) {
		/* as pow_edge: the power in halves, corrected before the end */
		long long h = n / 2;
		long double q, t;

		if (!(fabsl((long double)n) < 0x1p47L))
			return p;
		q = pownl(hi, h);
		if (q == 0 || isinf(q))
			return q * q;
		t = n == 2 * h ? q : (n > 0 ? q * hi : q / hi);
		return fmal(t, expm1l((long double)n * (lo / hi)), t) * q;
	}
	return fmal(p, expm1l((long double)n * (lo / hi)), p);
}


/* Public entry points: see round_nearest.h. */
RN_WRAP(long double, pownl, (long double x, long long n), (x, n))
RN_WRAP(long double, rootnl, (long double x, long long n), (x, n))
RN_WRAP(long double, compoundnl, (long double x, long long n), (x, n))

#else /* !__HAVE_LONG_DOUBLE */

long double pownl(long double x, long long n) { return pown(x, n); }
long double powrl(long double x, long double y) { return powr(x, y); }
long double rootnl(long double x, long long n) { return rootn(x, n); }
long double compoundnl(long double x, long long n) { return compoundn(x, n); }

#endif /* __HAVE_LONG_DOUBLE */
