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
 * roundeven, roundevenf, roundevenl (C23 7.12.9.8, F.10.6.8): exact
 * values including halfway cases and signed zeros, the same results in
 * every rounding mode, and no exception flags raised.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * The exceptions C defines; the x87's denormal-operand flag (in i386's
 * FE_ALL_EXCEPT), raised by loading a subnormal, is none of them.
 */
#define	STD_EXCEPT	(FE_DIVBYZERO | FE_INEXACT | FE_INVALID | \
			 FE_OVERFLOW | FE_UNDERFLOW)

static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };
static const char *const modename[] = { "nearest", "towardzero", "upward",
    "downward" };

/* x, roundeven(x); exact in float, so usable for all three types */
static const struct { double x, want; } cases[] = {
	{ 0.0, 0.0 }, { 0.25, 0.0 }, { 0.5, 0.0 }, { 0.5000001, 1.0 },
	{ 0.75, 1.0 }, { 0.99999994, 1.0 }, { 1.0, 1.0 }, { 1.25, 1.0 },
	{ 1.5, 2.0 }, { 1.75, 2.0 }, { 2.5, 2.0 }, { 3.5, 4.0 },
	{ 4.5, 4.0 }, { 5.5, 6.0 }, { 6.5, 6.0 }, { 7.5, 8.0 },
	{ 1023.5, 1024.0 }, { 1024.5, 1024.0 }, { 0x1p-149, 0.0 },
	{ 0x1p-126, 0.0 }, { 0x1.8p22, 0x1.8p22 }, { 0x1.000002p22, 0x1p22 },
	{ 0x1.000006p22, 0x1.000008p22 }, { 0x1.fffffep22, 0x1p23 },
	{ 0x1.fffffcp22, 0x1.fffffcp22 }, { 0x1.fffffep23, 0x1.fffffep23 },
	{ 0x1p24, 0x1p24 }, { 0x1p100, 0x1p100 },
};

/* double-only: around the 2^52 boundary */
static const struct { double x, want; } dcases[] = {
	{ 0x1.0000000000001p51, 0x1p51 },	/* 2^51 + 0.5 */
	{ 0x1.0000000000003p51, 0x1.0000000000004p51 }, /* 2^51 + 1.5 */
	{ 0x1.fffffffffffffp51, 0x1p52 },	/* 2^52 - 0.5 */
	{ 0x1.fffffffffffffp52, 0x1.fffffffffffffp52 },
	{ 0x1.fffffffffffffp-2, 0.0 },	/* just below 1/2 */
	{ 0x1.0000000000001p-1, 1.0 },	/* just above 1/2 */
	{ 0x1p-1074, 0.0 }, { DBL_MAX, DBL_MAX },
};

static int
same_d(double a, double b)
{
	return a == b && signbit(a) == signbit(b);
}

ATF_TC(values);
ATF_TC_HEAD(values, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "roundeven{,f,l}: values, halfway cases, signed zeros, "
	    "infinities and NaN in every rounding mode, no flags raised");
}
ATF_TC_BODY(values, tc)
{
	size_t i, m;
	int s, bad = 0;

	for (m = 0; m < __arraycount(modes); m++) {
		for (i = 0; i < __arraycount(cases); i++) {
			for (s = 1; s >= -1; s -= 2) {
				volatile double x = s * cases[i].x;
				double want = s * cases[i].want;
				volatile float xf = (float)x;
				volatile long double xl = x;
				double rd;
				float rf;
				long double rl;

				ATF_REQUIRE(fesetround(modes[m]) == 0);
				feclearexcept(STD_EXCEPT);
				rd = roundeven(x);
				rf = roundevenf(xf);
				rl = roundevenl(xl);
				if (fetestexcept(STD_EXCEPT) != 0) {
					fesetround(FE_TONEAREST);
					printf("%s: %a raised 0x%x\n",
					    modename[m], (double)x,
					    fetestexcept(STD_EXCEPT));
					bad++;
				}
				fesetround(FE_TONEAREST);
				if (!same_d(rd, want) ||
				    !same_d((double)rf, want) ||
				    !same_d((double)rl, want)) {
					printf("%s: x=%a want %a got d=%a "
					    "f=%a l=%La\n", modename[m],
					    (double)x, want, rd, (double)rf,
					    rl);
					bad++;
				}
			}
		}
		for (i = 0; i < __arraycount(dcases); i++) {
			for (s = 1; s >= -1; s -= 2) {
				volatile double x = s * dcases[i].x;
				volatile long double xl = x;
				double want = s * dcases[i].want, rd;
				long double rl;

				fesetround(modes[m]);
				rd = roundeven(x);
				rl = roundevenl(xl);
				fesetround(FE_TONEAREST);
				if (!same_d(rd, want) || !same_d((double)rl,
				    want)) {
					printf("%s: x=%a want %a got d=%a "
					    "l=%La\n", modename[m], (double)x,
					    want, rd, rl);
					bad++;
				}
			}
		}
		/* infinities and NaN */
		fesetround(modes[m]);
		feclearexcept(STD_EXCEPT);
		if (roundeven(INFINITY) != INFINITY ||
		    roundeven(-INFINITY) != -INFINITY ||
		    roundevenf(INFINITY) != INFINITY ||
		    roundevenl(-INFINITY) != -INFINITY ||
		    !isnan(roundeven(NAN)) || !isnan(roundevenf(NAN)) ||
		    !isnan(roundevenl(NAN)))
			bad++;
		if (fetestexcept(STD_EXCEPT) != 0) {
			printf("%s: inf/quiet NaN raised 0x%x\n",
			    modename[m], fetestexcept(STD_EXCEPT));
			bad++;
		}
		fesetround(FE_TONEAREST);
	}
	if (bad)
		atf_tc_fail("%d wrong results or flags; see output", bad);
}

ATF_TC(sweep);
ATF_TC_HEAD(sweep, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "roundeven{,f,l} agree with nearbyint in round-to-nearest "
	    "over random values of every magnitude");
}
ATF_TC_BODY(sweep, tc)
{
	unsigned long n;
	int bad = 0;

	srand48(58246);
	for (n = 0; n < 2000000 && bad < 10; n++) {
		/* random sign, exponent -4..60, random significand */
		double x = ldexp(1.0 + drand48(), (int)(lrand48() % 65) - 4);
		double d, ref;
		float f, reff, xf;
		long double l, refl;

		if (lrand48() & 1)
			x = -x;
		if ((n & 7) == 0)	/* exact halfway values */
			x = nearbyint(ldexp(x, 1)) / 2;
		/* the float argument once, before the mode changes */
		xf = (float)x;
		ref = nearbyint(x);
		reff = nearbyintf(xf);
		refl = nearbyintl((long double)x * 0.75L);
		fesetround(modes[n % 4]);
		d = roundeven(x);
		f = roundevenf(xf);
		l = roundevenl((long double)x * 0.75L);
		fesetround(FE_TONEAREST);
		if (!same_d(d, ref) || !same_d((double)f, (double)reff) ||
		    l != refl) {
			printf("x=%a: d=%a/%a f=%a/%a l=%La/%La\n", x, d, ref,
			    (double)f, (double)reff, l, refl);
			bad++;
		}
	}
	if (bad)
		atf_tc_fail("%d mismatches; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, values);
	ATF_TP_ADD_TC(tp, sweep);
	return atf_no_error();
}
