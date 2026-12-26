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
 * x86-64: the CORE-MATH float functions built twice (baseline and
 * x86-64-v3 with FMA) and chosen by an indirect function must give the
 * same results bit for bit, since both are correctly rounded.  Linked
 * statically, which also exercises indirect-function resolution in a
 * static program, and lets the test call both builds directly (they are
 * hidden in the shared library).  The v3 build runs only where the
 * processor has v3; the baseline build always runs.
 */

#include <atf-c.h>
#include <fenv.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define	N	300000		/* random inputs per function and mode */

typedef float f1_t(float);
typedef float f2_t(float, float);
typedef void sc_t(float, float *, float *);

f1_t __cm_acosf_base, __cm_acosf_fma;
f1_t __cm_acoshf_base, __cm_acoshf_fma;
f1_t __cm_acospif_base, __cm_acospif_fma;
f1_t __cm_asinf_base, __cm_asinf_fma;
f1_t __cm_asinhf_base, __cm_asinhf_fma;
f1_t __cm_asinpif_base, __cm_asinpif_fma;
f1_t __cm_atanf_base, __cm_atanf_fma;
f1_t __cm_atanhf_base, __cm_atanhf_fma;
f1_t __cm_atanpif_base, __cm_atanpif_fma;
f1_t __cm_cbrtf_base, __cm_cbrtf_fma;
f1_t __cm_cosf_base, __cm_cosf_fma;
f1_t __cm_coshf_base, __cm_coshf_fma;
f1_t __cm_erff_base, __cm_erff_fma;
f1_t __cm_erfcf_base, __cm_erfcf_fma;
f1_t __cm_exp10f_base, __cm_exp10f_fma;
f1_t __cm_exp10m1f_base, __cm_exp10m1f_fma;
f1_t __cm_exp2m1f_base, __cm_exp2m1f_fma;
f1_t __cm_expm1f_base, __cm_expm1f_fma;
f1_t __cm_lgammaf_base, __cm_lgammaf_fma;
f1_t __cm_log10p1f_base, __cm_log10p1f_fma;
f1_t __cm_log1pf_base, __cm_log1pf_fma;
f1_t __cm_sinf_base, __cm_sinf_fma;
f1_t __cm_sinhf_base, __cm_sinhf_fma;
f1_t __cm_tanf_base, __cm_tanf_fma;
f1_t __cm_tanhf_base, __cm_tanhf_fma;
f1_t __cm_tanpif_base, __cm_tanpif_fma;
f1_t __cm_tgammaf_base, __cm_tgammaf_fma;
f2_t __cm_atan2f_base, __cm_atan2f_fma, __cm_atan2pif_base;
f2_t __cm_atan2pif_fma, __cm_powf_base, __cm_powf_fma;
sc_t __cm_sincosf_base, __cm_sincosf_fma;

#define	F1(n)	{ #n, n, __cm_##n##_base, __cm_##n##_fma, NULL, NULL, NULL }
#define	F2(n)	{ #n, NULL, NULL, NULL, n, __cm_##n##_base, __cm_##n##_fma }

static const struct {
	const char *name;
	f1_t *pub1, *base1, *fma1;
	f2_t *pub2, *base2, *fma2;
} fns[] = {
	F1(acosf), F1(acoshf), F1(acospif), F1(asinf), F1(asinhf),
	F1(asinpif), F1(atanf), F1(atanhf), F1(atanpif), F1(cbrtf),
	F1(cosf), F1(coshf), F1(erff), F1(erfcf), F1(exp10f),
	F1(exp10m1f), F1(exp2m1f), F1(expm1f), F1(lgammaf), F1(log10p1f),
	F1(log1pf), F1(sinf), F1(sinhf), F1(tanf), F1(tanhf),
	F1(tanpif), F1(tgammaf),
	F2(atan2f), F2(atan2pif), F2(powf),
};

/* The C23 double functions, all dispatched. */
typedef double d1_t(double);
typedef double d2_t(double, double);

d1_t __cm_acospi_base, __cm_acospi_fma, __cm_asinpi_base, __cm_asinpi_fma;
d1_t __cm_atanpi_base, __cm_atanpi_fma, __cm_exp10_base, __cm_exp10_fma;
d1_t __cm_exp10m1_base, __cm_exp10m1_fma, __cm_exp2m1_base;
d1_t __cm_exp2m1_fma, __cm_log10p1_base, __cm_log10p1_fma;
d1_t __cm_log2p1_base, __cm_log2p1_fma, __cm_rsqrt_base, __cm_rsqrt_fma;
d2_t __cm_atan2pi_base, __cm_atan2pi_fma;

#define	D1(n)	{ #n, n, __cm_##n##_base, __cm_##n##_fma, NULL, NULL, NULL }
#define	D2(n)	{ #n, NULL, NULL, NULL, n, __cm_##n##_base, __cm_##n##_fma }

static const struct {
	const char *name;
	d1_t *pub1, *base1, *fma1;
	d2_t *pub2, *base2, *fma2;
} dfns[] = {
	D1(acospi), D1(asinpi), D1(atanpi), D2(atan2pi), D1(exp10),
	D1(exp10m1), D1(exp2m1), D1(log10p1), D1(log2p1), D1(rsqrt),
};

#define	ND	30000		/* the baseline builds are slow */

static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };

static void
cpuid(unsigned leaf, unsigned sub, unsigned r[4])
{

	__asm volatile("cpuid"
	    : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3])
	    : "a"(leaf), "c"(sub));
}

/* The same test as the resolver's (lib/libm/arch/x86_64). */
static bool
have_v3(void)
{
	unsigned r[4], lo, hi;

	cpuid(0, 0, r);
	if (r[0] < 7)
		return false;
	cpuid(1, 0, r);
	if ((r[2] & (1U << 12 | 1U << 22 | 1U << 27 | 1U << 28 | 1U << 29))
	    != (1U << 12 | 1U << 22 | 1U << 27 | 1U << 28 | 1U << 29))
		return false;
	__asm volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
	if ((lo & 6) != 6)
		return false;
	cpuid(7, 0, r);
	if ((r[1] & (1U << 3 | 1U << 5 | 1U << 8)) !=
	    (1U << 3 | 1U << 5 | 1U << 8))
		return false;
	cpuid(0x80000000, 0, r);
	if (r[0] < 0x80000001)
		return false;
	cpuid(0x80000001, 0, r);
	return (r[2] & (1U << 5)) != 0;
}

static uint32_t
bits(float x)
{
	uint32_t u;

	memcpy(&u, &x, sizeof(u));
	return u;
}

static bool
same(float a, float b)
{

	return (isnan(a) && isnan(b)) || bits(a) == bits(b);
}

static float
rnd(void)
{
	uint32_t u = (uint32_t)lrand48() << 16 ^ (uint32_t)lrand48();
	float x;

	memcpy(&x, &u, sizeof(x));
	return x;
}

ATF_TC(variants);
ATF_TC_HEAD(variants, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the baseline and FMA builds of the dispatched CORE-MATH float "
	    "functions and the public names agree bit for bit");
}
ATF_TC_BODY(variants, tc)
{
	bool v3 = have_v3();
	size_t i, m;
	long n;
	int bad = 0;

	printf("x86-64-v3: %s\n", v3 ? "yes, both builds compared" :
	    "no, baseline build only");
	srand48(5418);
	for (i = 0; i < __arraycount(fns); i++) {
		for (m = 0; m < __arraycount(modes); m++) {
			for (n = 0; n < N && bad < 20; n++) {
				float x = rnd(), y = rnd(), p, b, f;

				fesetround(modes[m]);
				if (fns[i].pub1 != NULL) {
					p = fns[i].pub1(x);
					b = fns[i].base1(x);
					f = v3 ? fns[i].fma1(x) : b;
				} else {
					p = fns[i].pub2(x, y);
					b = fns[i].base2(x, y);
					f = v3 ? fns[i].fma2(x, y) : b;
				}
				fesetround(FE_TONEAREST);
				if (!same(p, b) || !same(b, f)) {
					printf("%s(%a, %a) mode %zu: public %a "
					    "base %a fma %a\n", fns[i].name,
					    (double)x, (double)y, m, (double)p,
					    (double)b, (double)f);
					bad++;
				}
			}
		}
	}
	/* sincosf: two results */
	for (m = 0; m < __arraycount(modes); m++) {
		for (n = 0; n < N && bad < 20; n++) {
			float x = rnd(), ps, pc, bs, bc, fs, fc;

			fesetround(modes[m]);
			sincosf(x, &ps, &pc);
			__cm_sincosf_base(x, &bs, &bc);
			if (v3)
				__cm_sincosf_fma(x, &fs, &fc);
			else
				fs = bs, fc = bc;
			fesetround(FE_TONEAREST);
			if (!same(ps, bs) || !same(pc, bc) || !same(bs, fs) ||
			    !same(bc, fc)) {
				printf("sincosf(%a) mode %zu differs\n",
				    (double)x, m);
				bad++;
			}
		}
	}
	if (bad)
		atf_tc_fail("%d differences; see output", bad);
}

static bool
dsame(double a, double b)
{

	return (isnan(a) && isnan(b)) || memcmp(&a, &b, sizeof(a)) == 0;
}

/* random bits: every exponent equally likely */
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

ATF_TC(variants_d);
ATF_TC_HEAD(variants_d, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the baseline and FMA builds of the CORE-MATH C23 double "
	    "functions and the public names agree bit for bit");
}
ATF_TC_BODY(variants_d, tc)
{
	bool v3 = have_v3();
	size_t i, m;
	long n;
	int bad = 0;

	printf("x86-64-v3: %s\n", v3 ? "yes, both builds compared" :
	    "no, baseline build only");
	srand48(77);
	for (i = 0; i < __arraycount(dfns); i++) {
		for (m = 0; m < __arraycount(modes); m++) {
			for (n = 0; n < ND && bad < 20; n++) {
				double x = drnd(), y = drnd(), p, b, f;

				/* half of them in [2^-32, 2^32) */
				if ((n & 1) && isfinite(x) && x != 0)
					x = ldexp(x, -ilogb(x) + (int)(n % 64) - 32);
				fesetround(modes[m]);
				if (dfns[i].pub1 != NULL) {
					p = dfns[i].pub1(x);
					b = dfns[i].base1(x);
					f = v3 ? dfns[i].fma1(x) : b;
				} else {
					p = dfns[i].pub2(x, y);
					b = dfns[i].base2(x, y);
					f = v3 ? dfns[i].fma2(x, y) : b;
				}
				fesetround(FE_TONEAREST);
				if (!dsame(p, b) || !dsame(b, f)) {
					printf("%s(%a, %a) mode %zu: public %a "
					    "base %a fma %a\n", dfns[i].name,
					    x, y, m, p, b, f);
					bad++;
				}
			}
		}
	}
	if (bad)
		atf_tc_fail("%d differences; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, variants);
	ATF_TP_ADD_TC(tp, variants_d);
	return atf_no_error();
}
