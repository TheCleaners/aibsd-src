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
 * lib/libm/src/c23_fallback.c: the asinpi, atan2pi, log10p1, log2p1 and
 * rsqrt that ports whose compiler lacks a 128-bit integer type build
 * instead of CORE-MATH's.  Compiled into this test under other names
 * and compared with libm's correctly rounded versions, on a port that
 * has those: within the claimed 2 ulps in round-to-nearest for random
 * inputs, and the same results, flags aside, for the special values of
 * C23 F.10 in every rounding mode.
 */

#define	C23FB(name)	fb_##name
double fb_asinpi(double), fb_atan2pi(double, double), fb_log2p1(double);
double fb_log10p1(double), fb_rsqrt(double);
#include "../../../lib/libm/src/c23_fallback.c"

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define	N	200000		/* random inputs per function */
#define	BOUND	2		/* claimed error in ulps, round-to-nearest */

/* Distance in representable values (same sign assumed or zero crossed). */
static uint64_t
ulps(double a, double b)
{
	int64_t ia, ib;

	memcpy(&ia, &a, sizeof(a));
	memcpy(&ib, &b, sizeof(b));
	if (ia < 0)
		ia = INT64_MIN - ia;
	if (ib < 0)
		ib = INT64_MIN - ib;
	return ia > ib ? (uint64_t)ia - (uint64_t)ib : (uint64_t)ib - (uint64_t)ia;
}

static bool
same(double a, double b)
{

	if (isnan(a) || isnan(b))
		return isnan(a) && isnan(b);
	return memcmp(&a, &b, sizeof(a)) == 0;
}

/* log-uniform magnitude in [2^lo, 2^hi), random sign if neg */
static double
rnd(int lo, int hi, bool neg)
{
	double v = ldexp(1 + drand48(), lo + (int)(drand48() * (hi - lo)));

	return neg && drand48() < 0.5 ? -v : v;
}

typedef double d1_t(double);

static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };

/*
 * Whether the correctly rounded result is exact: then it is the same in
 * every rounding mode, and the fallback must give it exactly too.
 */
static bool
exact1(d1_t *cr, double x)
{
	double r[4];

	for (int m = 0; m < 4; m++) {
		fesetround(modes[m]);
		r[m] = cr(x);
	}
	fesetround(FE_TONEAREST);
	return same(r[0], r[1]) && same(r[0], r[2]) && same(r[0], r[3]);
}

static bool
exact2(double y, double x)
{
	double r[4];

	for (int m = 0; m < 4; m++) {
		fesetround(modes[m]);
		r[m] = atan2pi(y, x);
	}
	fesetround(FE_TONEAREST);
	return same(r[0], r[1]) && same(r[0], r[2]) && same(r[0], r[3]);
}

static const double specials[] = {
	0.0, -0.0, INFINITY, -INFINITY, NAN, 1, -1, 0.5, -0.5, 2, -2,
	3, 7, 9, 99, 1023, 1e22 - 1, 0x1p-1074, -0x1p-1074, 0x1p-1022,
	DBL_MAX, -DBL_MAX, -0.75, 1e300,
};


static int
check1(const char *name, d1_t *fb, d1_t *cr, int lo, int hi, bool neg,
    double dmin, double dmax)
{
	uint64_t worst = 0;
	double wx = 0;
	int bad = 0;

	for (size_t m = 0; m < __arraycount(modes); m++) {
		for (size_t i = 0; i < __arraycount(specials); i++) {
			double x = specials[i], a, b;
			bool ex = exact1(cr, x);

			fesetround(modes[m]);
			a = fb(x);
			b = cr(x);
			if (!same(a, b) && (ex ||
			    (modes[m] == FE_TONEAREST && ulps(a, b) > BOUND))) {
				if (bad++ < 10)
					printf("%s(%a) mode %zu: %a, want %a\n",
					    name, x, m, a, b);
			}
		}
	}
	fesetround(FE_TONEAREST);
	srand48(1);
	for (int n = 0; n < N; n++) {
		double x = rnd(lo, hi, neg);
		uint64_t u;

		if (x < dmin || x > dmax)
			continue;
		u = ulps(fb(x), cr(x));
		if (u > worst) {
			worst = u;
			wx = x;
		}
	}
	printf("%s: at most %ju ulps (at %a)\n", name, (uintmax_t)worst, wx);
	if (worst > BOUND) {
		printf("%s: %ju ulps exceeds %d\n", name, (uintmax_t)worst,
		    BOUND);
		bad++;
	}
	return bad;
}

ATF_TC(fallback);
ATF_TC_HEAD(fallback, tc)
{
	atf_tc_set_md_var(tc, "descr", "c23_fallback.c within its claim "
	    "of the correctly rounded versions");
}
ATF_TC_BODY(fallback, tc)
{
	uint64_t worst = 0;
	double wy = 0, wx = 0;
	int bad = 0;

#if !LIBM_HAVE_INT128
	atf_tc_skip("libm itself uses c23_fallback.c on this port");
#endif
	bad += check1("asinpi", fb_asinpi, asinpi, -60, 0, true, -1, 1);
	bad += check1("log2p1", fb_log2p1, log2p1, -60, 1023, true, -1, DBL_MAX);
	bad += check1("log10p1", fb_log10p1, log10p1, -60, 1023, true, -1,
	    DBL_MAX);
	bad += check1("rsqrt", fb_rsqrt, rsqrt, -1074, 1023, false, 0, DBL_MAX);

	/* atan2pi: specials in pairs, then random pairs */
	for (size_t m = 0; m < __arraycount(modes); m++) {
		for (size_t i = 0; i < __arraycount(specials); i++)
			for (size_t j = 0; j < __arraycount(specials); j++) {
				double y = specials[i], x = specials[j], a, b;
				bool ex = exact2(y, x);

				fesetround(modes[m]);
				a = fb_atan2pi(y, x);
				b = atan2pi(y, x);
				if (!same(a, b) && (ex ||
				    (modes[m] == FE_TONEAREST &&
				    ulps(a, b) > BOUND))) {
					if (bad++ < 10)
						printf("atan2pi(%a, %a) mode "
						    "%zu: %a, want %a\n", y, x,
						    m, a, b);
				}
			}
	}
	fesetround(FE_TONEAREST);
	for (int n = 0; n < N; n++) {
		double y = rnd(-1074, 1023, true), x = rnd(-1074, 1023, true);
		uint64_t u = ulps(fb_atan2pi(y, x), atan2pi(y, x));

		if (u > worst) {
			worst = u;
			wy = y;
			wx = x;
		}
	}
	printf("atan2pi: at most %ju ulps (at %a, %a)\n", (uintmax_t)worst,
	    wy, wx);
	if (worst > BOUND)
		bad++;
	if (bad)
		atf_tc_fail("%d failures; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, fallback);
	return atf_no_error();
}
