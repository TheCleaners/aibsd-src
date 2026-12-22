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
 * sqrtl rounds correctly in every rounding mode and raises "inexact"
 * exactly when the root is not exact.  Random arguments and exact
 * squares (whose roots the estimate can miss by an ulp), each checked
 * with fmal residuals: rounding down, r*r <= x < (r+ulp)^2; upward
 * the mirror; to nearest, r is the root rounded down or up, whichever
 * the remainder x - rz*rz says is nearer (no ties for square roots).
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#define	EXC	(FE_DIVBYZERO | FE_INEXACT | FE_INVALID | FE_OVERFLOW | \
		 FE_UNDERFLOW)

static const int modes[4] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };

/* xorshift64*: deterministic, independent of libc's random(). */
static uint64_t
next(uint64_t *s)
{
	*s ^= *s >> 12;
	*s ^= *s << 25;
	*s ^= *s >> 27;
	return *s * 0x2545f4914f6cdd1dULL;
}

static int
check(long double x, int m, long double r, int inexact)
{
	long double rz, u, e;
	int exact;

	fesetround(FE_TOWARDZERO);
	rz = sqrtl(x);
	fesetround(FE_TONEAREST);
	e = fmal(-rz, rz, x);			/* x - rz^2 */
	u = nextafterl(rz, INFINITY) - rz;
	/* rz must be the root rounded down: e >= 0, (rz + u)^2 > x */
	if (e < 0 || fmal(rz + u, rz + u, -x) <= 0)
		return 0;
	exact = e == 0;
	if (inexact != !exact)
		return 0;
	switch (m) {
	case 1: case 3:
		return r == rz;
	case 2:
		return r == (exact ? rz : rz + u);
	default:
		return r == (e > rz * u ? rz + u : rz);
	}
}

ATF_TC(sqrtl_modes);
ATF_TC_HEAD(sqrtl_modes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sqrtl in all rounding modes, exact squares included");
}
ATF_TC_BODY(sqrtl_modes, tc)
{
	uint64_t s = 20261215;
	int i, m, bad = 0, f;
	long double x, mm;
	volatile long double r;
	const int half = (LDBL_MANT_DIG + 1) / 2;
	/* so that x and the remainder in check() are normal numbers */
	const int range = LDBL_MAX_EXP > 2100 ? 2000 : 900;

	for (i = 0; i < 20000; i++) {
		if (i % 2) {
			/* an exact square: root with at most half the bits */
			mm = ldexpl((long double)(next(&s) >> (64 - half) |
			    1ULL << (half - 1)), (int)(next(&s) % 400) - 200);
			x = mm * mm;
		} else
			x = ldexpl(1 + (long double)(next(&s) >> 11) * 0x1p-53L +
			    (long double)(next(&s) >> 11) * 0x1p-106L,
			    (int)(next(&s) % (2 * range)) - range);
		for (m = 0; m < 4; m++) {
			fesetround(modes[m]);
			feclearexcept(EXC);
			r = sqrtl(x);
			f = fetestexcept(EXC);
			fesetround(FE_TONEAREST);
			if ((f & ~FE_INEXACT) != 0 ||
			    !check(x, m, r, (f & FE_INEXACT) != 0)) {
				if (bad++ < 10)
					printf("mode %d sqrtl(%La) = %La, flags"
					    " %#x\n", m, x, (long double)r, f);
			}
		}
	}
	if (bad)
		atf_tc_fail("%d wrong; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, sqrtl_modes);
	return atf_no_error();
}
