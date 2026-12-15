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
 * i386: the double functions libm builds three times (lib/libm/arch/
 * i387/libm_dispatch.c) - with hardware fused multiply-add, with SSE2
 * arithmetic, and for the 486, called with the x87 precision set to 53
 * bits - must agree.  The first two round correctly, so bit for bit;
 * the x87 build may differ only where the result is subnormal, by one
 * unit there (the x87 rounds such results twice, like any double
 * arithmetic on a processor without SSE2), and those cases are counted.
 * The CORE-MATH float functions' x87 builds may be one ulp off anywhere
 * (some round float arithmetic at 53 bits); also counted.  fma(3) is
 * checked against its exact table (fma_cases.h), the CORE-MATH
 * functions against each other on random inputs.  Linked
 * statically, so the test can call the hidden builds and the resolvers
 * run from the startup code.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fma_cases.h"

typedef double d1_t(double);
typedef double d2_t(double, double);
typedef double d3_t(double, double, double);

d3_t __fma_fma, __fma_sse2, __fma_x87;

#define	DECL(n)	d1_t __cm_##n##_fma, __cm_##n##_sse2, __cm_##n##_x87
DECL(acospi); DECL(asinpi); DECL(atanpi); DECL(exp10); DECL(exp10m1);
DECL(exp2m1); DECL(log10p1); DECL(log2p1); DECL(rsqrt);
d2_t __cm_atan2pi_fma, __cm_atan2pi_sse2, __cm_atan2pi_x87;

#define	D1(n)	{ #n, n, __cm_##n##_fma, __cm_##n##_sse2, __cm_##n##_x87, \
		  NULL, NULL, NULL, NULL }
#define	D2(n)	{ #n, NULL, NULL, NULL, NULL, \
		  n, __cm_##n##_fma, __cm_##n##_sse2, __cm_##n##_x87 }

static const struct {
	const char *name;
	d1_t *pub1, *fma1, *sse1, *x871;
	d2_t *pub2, *fma2, *sse2, *x872;
} dfns[] = {
	D1(acospi), D1(asinpi), D1(atanpi), D2(atan2pi), D1(exp10),
	D1(exp10m1), D1(exp2m1), D1(log10p1), D1(log2p1), D1(rsqrt),
};


/* The CORE-MATH float functions; NULL where there is no FMA build. */
typedef float f1_t(float);
typedef float f2_t(float, float);
typedef void sc_t(float, float *, float *);
sc_t __cm_sincosf_fma, __cm_sincosf_sse2, __cm_sincosf_x87;
f1_t __cm_acosf_sse2, __cm_acosf_x87;
f1_t __cm_acoshf_sse2, __cm_acoshf_x87;
f1_t __cm_asinf_sse2, __cm_asinf_x87;
f1_t __cm_asinhf_sse2, __cm_asinhf_x87;
f1_t __cm_atanf_sse2, __cm_atanf_x87;
f2_t __cm_atan2f_sse2, __cm_atan2f_x87, __cm_atan2f_fma;
f1_t __cm_atanhf_sse2, __cm_atanhf_x87;
f1_t __cm_cbrtf_sse2, __cm_cbrtf_x87;
f1_t __cm_cosf_sse2, __cm_cosf_x87;
f1_t __cm_coshf_sse2, __cm_coshf_x87, __cm_coshf_fma;
f1_t __cm_erff_sse2, __cm_erff_x87;
f1_t __cm_erfcf_sse2, __cm_erfcf_x87, __cm_erfcf_fma;
f1_t __cm_expf_sse2, __cm_expf_x87;
f1_t __cm_exp2f_sse2, __cm_exp2f_x87;
f1_t __cm_expm1f_sse2, __cm_expm1f_x87;
f2_t __cm_hypotf_sse2, __cm_hypotf_x87;
f1_t __cm_lgammaf_sse2, __cm_lgammaf_x87, __cm_lgammaf_fma;
f1_t __cm_logf_sse2, __cm_logf_x87;
f1_t __cm_log10f_sse2, __cm_log10f_x87;
f1_t __cm_log1pf_sse2, __cm_log1pf_x87;
f1_t __cm_log2f_sse2, __cm_log2f_x87;
f2_t __cm_powf_sse2, __cm_powf_x87, __cm_powf_fma;
f1_t __cm_sinf_sse2, __cm_sinf_x87;
f1_t __cm_sinhf_sse2, __cm_sinhf_x87;
f1_t __cm_tanf_sse2, __cm_tanf_x87;
f1_t __cm_tanhf_sse2, __cm_tanhf_x87;
f1_t __cm_tgammaf_sse2, __cm_tgammaf_x87, __cm_tgammaf_fma;
f1_t __cm_sinpif_sse2, __cm_sinpif_x87;
f1_t __cm_cospif_sse2, __cm_cospif_x87;
f1_t __cm_tanpif_sse2, __cm_tanpif_x87, __cm_tanpif_fma;
f1_t __cm_acospif_sse2, __cm_acospif_x87;
f1_t __cm_asinpif_sse2, __cm_asinpif_x87, __cm_asinpif_fma;
f1_t __cm_atanpif_sse2, __cm_atanpif_x87;
f2_t __cm_atan2pif_sse2, __cm_atan2pif_x87, __cm_atan2pif_fma;
f1_t __cm_exp10f_sse2, __cm_exp10f_x87, __cm_exp10f_fma;
f1_t __cm_exp10m1f_sse2, __cm_exp10m1f_x87;
f1_t __cm_exp2m1f_sse2, __cm_exp2m1f_x87;
f1_t __cm_log10p1f_sse2, __cm_log10p1f_x87;
f1_t __cm_log2p1f_sse2, __cm_log2p1f_x87, __cm_log2p1f_fma;
f1_t __cm_rsqrtf_sse2, __cm_rsqrtf_x87;

static const struct {
	const char *name;
	f1_t *pub1, *fma1, *sse1, *x871;
	f2_t *pub2, *fma2, *sse2, *x872;
} ffns[] = {
	{ "acosf", acosf, NULL, __cm_acosf_sse2, __cm_acosf_x87, NULL, NULL, NULL, NULL },
	{ "acoshf", acoshf, NULL, __cm_acoshf_sse2, __cm_acoshf_x87, NULL, NULL, NULL, NULL },
	{ "asinf", asinf, NULL, __cm_asinf_sse2, __cm_asinf_x87, NULL, NULL, NULL, NULL },
	{ "asinhf", asinhf, NULL, __cm_asinhf_sse2, __cm_asinhf_x87, NULL, NULL, NULL, NULL },
	{ "atanf", atanf, NULL, __cm_atanf_sse2, __cm_atanf_x87, NULL, NULL, NULL, NULL },
	{ "atan2f", NULL, NULL, NULL, NULL, atan2f, __cm_atan2f_fma, __cm_atan2f_sse2, __cm_atan2f_x87 },
	{ "atanhf", atanhf, NULL, __cm_atanhf_sse2, __cm_atanhf_x87, NULL, NULL, NULL, NULL },
	{ "cbrtf", cbrtf, NULL, __cm_cbrtf_sse2, __cm_cbrtf_x87, NULL, NULL, NULL, NULL },
	{ "cosf", cosf, NULL, __cm_cosf_sse2, __cm_cosf_x87, NULL, NULL, NULL, NULL },
	{ "coshf", coshf, __cm_coshf_fma, __cm_coshf_sse2, __cm_coshf_x87, NULL, NULL, NULL, NULL },
	{ "erff", erff, NULL, __cm_erff_sse2, __cm_erff_x87, NULL, NULL, NULL, NULL },
	{ "erfcf", erfcf, __cm_erfcf_fma, __cm_erfcf_sse2, __cm_erfcf_x87, NULL, NULL, NULL, NULL },
	{ "expf", expf, NULL, __cm_expf_sse2, __cm_expf_x87, NULL, NULL, NULL, NULL },
	{ "exp2f", exp2f, NULL, __cm_exp2f_sse2, __cm_exp2f_x87, NULL, NULL, NULL, NULL },
	{ "expm1f", expm1f, NULL, __cm_expm1f_sse2, __cm_expm1f_x87, NULL, NULL, NULL, NULL },
	{ "hypotf", NULL, NULL, NULL, NULL, hypotf, NULL, __cm_hypotf_sse2, __cm_hypotf_x87 },
	{ "lgammaf", lgammaf, __cm_lgammaf_fma, __cm_lgammaf_sse2, __cm_lgammaf_x87, NULL, NULL, NULL, NULL },
	{ "logf", logf, NULL, __cm_logf_sse2, __cm_logf_x87, NULL, NULL, NULL, NULL },
	{ "log10f", log10f, NULL, __cm_log10f_sse2, __cm_log10f_x87, NULL, NULL, NULL, NULL },
	{ "log1pf", log1pf, NULL, __cm_log1pf_sse2, __cm_log1pf_x87, NULL, NULL, NULL, NULL },
	{ "log2f", log2f, NULL, __cm_log2f_sse2, __cm_log2f_x87, NULL, NULL, NULL, NULL },
	{ "powf", NULL, NULL, NULL, NULL, powf, __cm_powf_fma, __cm_powf_sse2, __cm_powf_x87 },
	{ "sinf", sinf, NULL, __cm_sinf_sse2, __cm_sinf_x87, NULL, NULL, NULL, NULL },
	{ "sinhf", sinhf, NULL, __cm_sinhf_sse2, __cm_sinhf_x87, NULL, NULL, NULL, NULL },
	{ "tanf", tanf, NULL, __cm_tanf_sse2, __cm_tanf_x87, NULL, NULL, NULL, NULL },
	{ "tanhf", tanhf, NULL, __cm_tanhf_sse2, __cm_tanhf_x87, NULL, NULL, NULL, NULL },
	{ "tgammaf", tgammaf, __cm_tgammaf_fma, __cm_tgammaf_sse2, __cm_tgammaf_x87, NULL, NULL, NULL, NULL },
	{ "sinpif", sinpif, NULL, __cm_sinpif_sse2, __cm_sinpif_x87, NULL, NULL, NULL, NULL },
	{ "cospif", cospif, NULL, __cm_cospif_sse2, __cm_cospif_x87, NULL, NULL, NULL, NULL },
	{ "tanpif", tanpif, __cm_tanpif_fma, __cm_tanpif_sse2, __cm_tanpif_x87, NULL, NULL, NULL, NULL },
	{ "acospif", acospif, NULL, __cm_acospif_sse2, __cm_acospif_x87, NULL, NULL, NULL, NULL },
	{ "asinpif", asinpif, __cm_asinpif_fma, __cm_asinpif_sse2, __cm_asinpif_x87, NULL, NULL, NULL, NULL },
	{ "atanpif", atanpif, NULL, __cm_atanpif_sse2, __cm_atanpif_x87, NULL, NULL, NULL, NULL },
	{ "atan2pif", NULL, NULL, NULL, NULL, atan2pif, __cm_atan2pif_fma, __cm_atan2pif_sse2, __cm_atan2pif_x87 },
	{ "exp10f", exp10f, __cm_exp10f_fma, __cm_exp10f_sse2, __cm_exp10f_x87, NULL, NULL, NULL, NULL },
	{ "exp10m1f", exp10m1f, NULL, __cm_exp10m1f_sse2, __cm_exp10m1f_x87, NULL, NULL, NULL, NULL },
	{ "exp2m1f", exp2m1f, NULL, __cm_exp2m1f_sse2, __cm_exp2m1f_x87, NULL, NULL, NULL, NULL },
	{ "log10p1f", log10p1f, NULL, __cm_log10p1f_sse2, __cm_log10p1f_x87, NULL, NULL, NULL, NULL },
	{ "log2p1f", log2p1f, __cm_log2p1f_fma, __cm_log2p1f_sse2, __cm_log2p1f_x87, NULL, NULL, NULL, NULL },
	{ "rsqrtf", rsqrtf, NULL, __cm_rsqrtf_sse2, __cm_rsqrtf_x87, NULL, NULL, NULL, NULL },
};

#define	NF	4000		/* random inputs per function and mode */

#define	ND	20000		/* random inputs per function and mode */

static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };

static void
cpuid(unsigned leaf, unsigned r[4])
{

	__asm volatile("cpuid"
	    : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3])
	    : "a"(leaf), "c"(0));
}

/* The resolvers' tests (lib/libm/arch/i387/x86_dispatch.h). */
static bool
have_sse2(void)
{
	unsigned r[4];

	cpuid(1, r);
	return (r[3] & (1U << 26 | 1U << 24)) == (1U << 26 | 1U << 24);
}

static bool
have_fma(void)
{
	unsigned r[4], lo, hi;

	cpuid(1, r);
	if ((r[2] & (1U << 12 | 1U << 27 | 1U << 28)) !=
	    (1U << 12 | 1U << 27 | 1U << 28))
		return false;
	__asm volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
	return (lo & 6) == 6;
}

static bool
dsame(double a, double b)
{

	return (isnan(a) && isnan(b)) || memcmp(&a, &b, sizeof(a)) == 0;
}

/*
 * The x87 build's allowance: a subnormal (or zero) result one unit
 * from the correctly rounded one, which is subnormal (or zero) too.
 */
static bool
x87_tiny(double got, double want)
{

	return fabs(want) < DBL_MIN && fabs(got) < DBL_MIN &&
	    fabs(got - want) <= DBL_TRUE_MIN && signbit(got) == signbit(want);
}

static bool
fsame(float a, float b)
{

	return (isnan(a) && isnan(b)) || memcmp(&a, &b, sizeof(a)) == 0;
}

/* Adjacent floats of the same sign (or the same value). */
static bool
f1ulp(float a, float b)
{
	uint32_t ua, ub;

	if (isnan(a) || isnan(b) || signbit(a) != signbit(b))
		return false;
	memcpy(&ua, &a, sizeof(ua));
	memcpy(&ub, &b, sizeof(ub));
	return ua - ub + 1 <= 2;
}

static float
frnd(long n)
{
	uint32_t u = (uint32_t)lrand48() ^ (uint32_t)lrand48() << 16;
	float x;

	memcpy(&x, &u, sizeof(x));
	/* half of them in [2^-8, 2^8) */
	if ((n & 1) && isfinite(x) && x != 0)
		x = ldexpf(x, -ilogbf(x) + (int)(n % 16) - 8);
	return x;
}

static double
drnd(void)
{
	uint64_t u = (uint64_t)lrand48() << 42 ^ (uint64_t)lrand48() << 21 ^
	    (uint64_t)lrand48();
	double x;

	u ^= (uint64_t)lrand48() << 63;
	memcpy(&x, &u, sizeof(x));
	return x;
}

ATF_TC(fma_tiers);
ATF_TC_HEAD(fma_tiers, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the FMA, SSE2 and x87 builds of fma against the exact table");
}
ATF_TC_BODY(fma_tiers, tc)
{
	bool hf = have_fma(), hs = have_sse2();
	int bad = 0, tiny = 0;

	printf("FMA: %s, SSE2: %s\n", hf ? "yes" : "no", hs ? "yes" : "no");
	for (size_t i = 0; i < __arraycount(fma_cases_d); i++) {
		const double *in = fma_cases_d[i].in;

		for (size_t m = 0; m < __arraycount(modes); m++) {
			double want = fma_cases_d[i].out[m], p, f, s, x;

			fesetround(modes[m]);
			p = fma(in[0], in[1], in[2]);
			f = hf ? __fma_fma(in[0], in[1], in[2]) : want;
			s = hs ? __fma_sse2(in[0], in[1], in[2]) : want;
			x = __fma_x87(in[0], in[1], in[2]);
			fesetround(FE_TONEAREST);
			if (!dsame(x, want) && x87_tiny(x, want))
				tiny++;
			else if (!dsame(p, want) || !dsame(f, want) ||
			    !dsame(s, want) || !dsame(x, want)) {
				if (bad++ < 10)
					printf("fma(%a, %a, %a) mode %zu: "
					    "public %a fma %a sse2 %a "
					    "x87 %a, want %a\n", in[0],
					    in[1], in[2], m, p, f, s, x, want);
			}
		}
	}
	printf("x87 build: %d subnormal results one unit off\n", tiny);
	if (bad)
		atf_tc_fail("%d wrong; see output", bad);
}

ATF_TC(core_math_tiers);
ATF_TC_HEAD(core_math_tiers, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the FMA, SSE2 and x87 builds of the CORE-MATH C23 double "
	    "functions and the public names agree");
}
ATF_TC_BODY(core_math_tiers, tc)
{
	bool hf = have_fma();
	int bad = 0, tiny = 0;

	if (!have_sse2())
		atf_tc_skip("no SSE2: no correctly rounded build to compare "
		    "with");
	printf("FMA: %s\n", hf ? "yes, compared" : "no");
	srand48(78);
	for (size_t i = 0; i < __arraycount(dfns); i++) {
		for (size_t m = 0; m < __arraycount(modes); m++) {
			for (long n = 0; n < ND && bad < 20; n++) {
				double x = drnd(), y = drnd(), p, f, s, e;

				/* half of them in [2^-32, 2^32) */
				if ((n & 1) && isfinite(x) && x != 0)
					x = ldexp(x, -ilogb(x) +
					    (int)(n % 64) - 32);
				fesetround(modes[m]);
				if (dfns[i].pub1 != NULL) {
					p = dfns[i].pub1(x);
					s = dfns[i].sse1(x);
					f = hf ? dfns[i].fma1(x) : s;
					e = dfns[i].x871(x);
				} else {
					p = dfns[i].pub2(x, y);
					s = dfns[i].sse2(x, y);
					f = hf ? dfns[i].fma2(x, y) : s;
					e = dfns[i].x872(x, y);
				}
				fesetround(FE_TONEAREST);
				if (!dsame(e, s) && x87_tiny(e, s))
					tiny++;
				else if (!dsame(p, s) || !dsame(f, s) ||
				    !dsame(e, s)) {
					printf("%s(%a, %a) mode %zu: public "
					    "%a fma %a sse2 %a x87 %a\n",
					    dfns[i].name, x, y, m, p, f, s, e);
					bad++;
				}
			}
		}
	}
	printf("x87 builds: %d subnormal results one unit off\n", tiny);
	if (bad)
		atf_tc_fail("%d differences; see output", bad);
}

ATF_TC(core_math_tiers_f);
ATF_TC_HEAD(core_math_tiers_f, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the FMA, SSE2 and x87 builds of the CORE-MATH float functions "
	    "and the public names agree");
}
ATF_TC_BODY(core_math_tiers_f, tc)
{
	bool hf = have_fma();
	int bad = 0, off = 0;

	if (!have_sse2())
		atf_tc_skip("no SSE2: no correctly rounded build to compare "
		    "with");
	srand48(79);
	for (size_t i = 0; i <= __arraycount(ffns); i++) {
		for (size_t m = 0; m < __arraycount(modes); m++) {
			for (long n = 0; n < NF && bad < 20; n++) {
				float x = frnd(n), y = frnd(n + 1), p, f, s, e;

				fesetround(modes[m]);
				if (i == __arraycount(ffns)) {
					float s2, c2, s3, c3, s4, c4;

					/* sincosf: compare both results */
					sincosf(x, &p, &y);
					__cm_sincosf_sse2(x, &s, &c2);
					if (hf)
						__cm_sincosf_fma(x, &f, &c3);
					else
						f = s, c3 = c2;
					__cm_sincosf_x87(x, &e, &c4);
					s2 = s, s3 = f, s4 = e;
					fesetround(FE_TONEAREST);
					if (!fsame(p, s2) || !fsame(y, c2) ||
					    !fsame(s3, s2) || !fsame(c3, c2) ||
					    !((fsame(s4, s2) || f1ulp(s4, s2)) &&
					    (fsame(c4, c2) || f1ulp(c4, c2)))) {
						printf("sincosf(%a) mode %zu\n",
						    (double)x, m);
						bad++;
					} else if (!fsame(s4, s2) ||
					    !fsame(c4, c2))
						off++;
					continue;
				}
				if (ffns[i].pub1 != NULL) {
					p = ffns[i].pub1(x);
					s = ffns[i].sse1(x);
					f = hf && ffns[i].fma1 != NULL ?
					    ffns[i].fma1(x) : s;
					e = ffns[i].x871(x);
				} else {
					p = ffns[i].pub2(x, y);
					s = ffns[i].sse2(x, y);
					f = hf && ffns[i].fma2 != NULL ?
					    ffns[i].fma2(x, y) : s;
					e = ffns[i].x872(x, y);
				}
				fesetround(FE_TONEAREST);
				if (!fsame(e, s) && f1ulp(e, s))
					off++;
				else if (!fsame(p, s) || !fsame(f, s) ||
				    !fsame(e, s)) {
					printf("%s(%a, %a) mode %zu: public "
					    "%a fma %a sse2 %a x87 %a\n",
					    ffns[i].name, (double)x,
					    (double)y, m, (double)p,
					    (double)f, (double)s, (double)e);
					bad++;
				}
			}
		}
	}
	printf("x87 builds: %d results one ulp off\n", off);
	if (bad)
		atf_tc_fail("%d differences; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, fma_tiers);
	ATF_TP_ADD_TC(tp, core_math_tiers);
	ATF_TP_ADD_TC(tp, core_math_tiers_f);
	return atf_no_error();
}
