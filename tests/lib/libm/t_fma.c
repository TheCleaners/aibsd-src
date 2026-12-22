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
 * fma and fmaf (C23 7.12.13.1): x*y+z rounded once, in every rounding
 * mode, against a table computed exactly (gen_fma_cases.py): random
 * operands, near-total cancellation, exact zeros and their signs,
 * subnormal and overflowing results.  Bit for bit, so the sign of zero
 * counts.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fma_cases.h"

static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };
static const char *const modename[] = { "RN", "RZ", "RU", "RD" };

ATF_TC(fma_d);
ATF_TC_HEAD(fma_d, tc)
{
	atf_tc_set_md_var(tc, "descr", "fma rounds once, every mode");
}
ATF_TC_BODY(fma_d, tc)
{
	int bad = 0;

	for (size_t i = 0; i < __arraycount(fma_cases_d); i++) {
		const double *in = fma_cases_d[i].in;

		for (size_t m = 0; m < __arraycount(modes); m++) {
			volatile double x = in[0], y = in[1], z = in[2];
			double r, want = fma_cases_d[i].out[m];

			fesetround(modes[m]);
			r = fma(x, y, z);
			fesetround(FE_TONEAREST);
			if (memcmp(&r, &want, sizeof(r)) != 0 && bad++ < 10)
				printf("fma(%a, %a, %a) %s = %a, want %a\n",
				    in[0], in[1], in[2], modename[m], r, want);
		}
	}
	if (bad)
		atf_tc_fail("%d of %zu results wrong; see output", bad,
		    4 * __arraycount(fma_cases_d));
}

ATF_TC(fma_f);
ATF_TC_HEAD(fma_f, tc)
{
	atf_tc_set_md_var(tc, "descr", "fmaf rounds once, every mode");
}
ATF_TC_BODY(fma_f, tc)
{
	int bad = 0;

	for (size_t i = 0; i < __arraycount(fma_cases_f); i++) {
		const float *in = fma_cases_f[i].in;

		for (size_t m = 0; m < __arraycount(modes); m++) {
			volatile float x = in[0], y = in[1], z = in[2];
			float r, want = fma_cases_f[i].out[m];

			fesetround(modes[m]);
			r = fmaf(x, y, z);
			fesetround(FE_TONEAREST);
			if (memcmp(&r, &want, sizeof(r)) != 0 && bad++ < 10)
				printf("fmaf(%a, %a, %a) %s = %a, want %a\n",
				    (double)in[0], (double)in[1],
				    (double)in[2], modename[m], (double)r,
				    (double)want);
		}
	}
	if (bad)
		atf_tc_fail("%d of %zu results wrong; see output", bad,
		    4 * __arraycount(fma_cases_f));
}

ATF_TC(fmal_subnormal);
ATF_TC_HEAD(fmal_subnormal, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "fmal keeps results too small for a normal number");
}
ATF_TC_BODY(fmal_subnormal, tc)
{
	/* D is the smallest number, N the smallest normal one. */
	const long double D = LDBL_TRUE_MIN, N = LDBL_MIN;
	const struct { long double x, y, z, want; } c[] = {
		{ D, 1, D, 2 * D },
		{ D, 3, -D, 2 * D },
		{ -D, 1, -D, -2 * D },
		{ N, 0.5L, D, N / 2 + D },
		{ N, 0.5L, -D, N / 2 - D },
		{ sqrtl(N) , 0, D, D },
		{ N, 1, -D, N - D },
		/* 1.5 D + D is halfway between 2 D and 3 D: to even */
		{ N * 1.5L, D / N, D, 2 * D },
		/* 1.25 D + D rounds down, 1.75 D + D up */
		{ N * 1.25L, D / N, D, 2 * D },
		{ N * 1.75L, D / N, D, 3 * D },
	};

	for (size_t i = 0; i < __arraycount(c); i++) {
		volatile long double x = c[i].x, y = c[i].y, z = c[i].z;
		long double r = fmal(x, y, z);

		ATF_CHECK_MSG(r == c[i].want, "fmal(%La, %La, %La) = %La, "
		    "want %La", c[i].x, c[i].y, c[i].z, r, c[i].want);
	}
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, fma_d);
	ATF_TP_ADD_TC(tp, fma_f);
	ATF_TP_ADD_TC(tp, fmal_subnormal);
	return atf_no_error();
}
