/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pow, for almost all arguments.  CORE-MATH's fast phase computes x^y as
 * the sum of two doubles, and answers if the error it may have can't change
 * how the sum rounds.  This does the same in half the time: exp(r) is a
 * product of two table entries and exp(z), |z| < 2^-12.9, and exp(z) - 1 is
 * small enough for plain double arithmetic; the floating-point environment
 * isn't read or written, as only arguments get here that can't overflow,
 * underflow or be exact.  Whenever the rounding stays open, which is about
 * one time in 300, and for everything else CORE-MATH's pow answers, whose
 * source follows this file (-include in the Makefile), renamed.  So the
 * results are its own, correctly rounded in every rounding mode.
 *
 * log(x) is computed by the steps of CORE-MATH's log_1(), with its tables,
 * so that its proven error bound holds.
 */

#include <errno.h>
#include <fenv.h>
#include <stdint.h>

#include "../../../external/mit/core-math/dist/binary64/pow/pow.h"

static double cm_pow_full(double, double) __noinline;
static int is_exact(double, double);

double
cr_pow(double x, double y)
{
	const union { double f; uint64_t u; } ux = { .f = x }, uy = { .f = y };

	/* x: positive, finite and normal; 2^-255 <= |y| < 2^257. */
	if (__predict_false(ux.u - (1ULL << 52) >= 0x7feULL << 52 ||
	    ((uy.u >> 52) & 0x7ff) - 0x300 >= 0x200))
		return cm_pow_full(x, y);

	/*
	 * Where the result may be exact, nothing here may raise "inexact"
	 * before that is known; y has to be a small number of 32nds then,
	 * or x = 1.  From y = 2 on x can't have more than 27 bits, for y < 0
	 * it has to be a power of two.
	 */
	if ((uy.u << 22) == 0 || ux.u == 0x3ffULL << 52) {
		if (y == 2 && ux.u - (0x20fULL << 52) < 0x3e0ULL << 52)
			return x * x;	/* 2^-496 <= x < 2^496 */
		if (y >= 2 ? (ux.u & 0x3ffffff) == 0 :
		    y < 0 ? (ux.u << 12) == 0 : is_exact(x, y))
			return cm_pow_full(x, y);
	}

	/* x = 2^e t, sqrt(1/2) < t < sqrt(2) */
	const uint64_t d = ux.u - 0x3fe6a09e667f3bcd;
	const int64_t e = (int64_t)d >> 52;
	const union { uint64_t u; double f; } t =
	    { .u = ux.u - (d & 0xfffULL << 52) };
	const int i = (int)(t.f * 256) - 181;

	/*
	 * hi + lo = log(x) = e log(2) - log(1/c) + log(1 + z), z = t/c - 1.
	 * The relative error is less than 2^-73.52, or 2^-67.05 for e = 0:
	 * lemma 4 of the paper that pow.c is based on.
	 */
	const double z = __builtin_fma(_INVERSE[i], t.f, -1.0);
	const double th = __builtin_fma((double)e, 0x1.62e42fefa38p-1,
	    _LOG_INV[i][0]);
	const double tl = __builtin_fma((double)e, 0x1.ef35793c7673p-45,
	    _LOG_INV[i][1]);
	const double wh = z * z;
	const double wl = __builtin_fma(z, z, -wh);
	const double p = __builtin_fma(
	    __builtin_fma(__builtin_fma(P_1[5], z, P_1[4]), wh,
	    __builtin_fma(P_1[3], z, P_1[2])), wh,
	    __builtin_fma(P_1[1], z, P_1[0]));
	const double ph = -0.5 * wh;
	const double pl = __builtin_fma(p * wh, z, -0.5 * wl);
	const double a = th + z;
	const double al = (z - (a - th)) + tl;
	const double b = a + ph;
	const double bl = (ph - (b - a)) + (al + pl);
	const double hi = b + bl;
	const double lo = bl - (hi - b);

	/* rh + rl = y log(x); below 600 all that follows is normal. */
	const double rh = y * hi;
	const double rl = __builtin_fma(y, lo, __builtin_fma(y, hi, -rh));
	if (__predict_false(!(__builtin_fabs(rh) < 600)))
		return cm_pow_full(x, y);

	/* = k log(2)/4096 + f, |f| < 2^-12.9 */
	const double k = roundeven_finite(rh * 0x1.71547652b82fep+12);
	const double f = __builtin_fma(0x1.62e42fefa39efp-13, -k, rh) +
	    __builtin_fma(0x1.abc9e3b39803fp-68, -k, rl);
	const int64_t n = (int64_t)k;

	/* sh + sl = 2^((n mod 4096) / 4096), q = exp(f) - 1 */
	const double *t1 = T1[(n >> 6) & 63], *t2 = T2[n & 63];
	const double sh = t1[0] * t2[0];
	const double sl = __builtin_fma(t1[0], t2[0], -sh) +
	    (t1[0] * t2[1] + t2[0] * t1[1]);
	const double q = f + f * f * (0.5 + f * (0x1.5555555555555p-3 +
	    f * 0x1.5555555555555p-5));
	const double vl = __builtin_fma(sh, q, sl);

	/*
	 * How far off is sh + vl, as a part of sh?  In units of 2^-65, and
	 * with an ulp for every rounding, as in the directed modes: 1 for
	 * the sum f, 0.2 for its second term, 1 for the last sum of q, 1.1
	 * for vl, 1.1 for the sum below, less than 0.1 for all the rest:
	 * 2^-62.8.  The logarithm's error comes on top, times |y|, and
	 * a little for rl.
	 */
	const double err = sh * (0x1.4p-63 +
	    __builtin_fabs(rh) * (e == 0 ? 0x1p-67 : 0x1p-73));
	const double v = sh + (vl + err);
	if (__predict_false(v != sh + (vl - err)))
		return cm_pow_full(x, y);

	const union { uint64_t u; double f; } scale =
	    { .u = (uint64_t)((n >> 12) + 0x3ff) << 52 };
	return v * scale.f;
}

#undef	cr_pow
#define	cr_pow	cm_pow_full
