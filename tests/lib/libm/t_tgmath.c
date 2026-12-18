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
 * <tgmath.h> (C23 7.27): which function each macro calls, told by the
 * type of the result and, where two candidates return the same type,
 * by a value only the right one gives.
 */

#include <atf-c.h>
#include <float.h>
#include <tgmath.h>

#define	TN(e)	_Generic((e),						\
	float: "float", double: "double", long double: "long double",	\
	float _Complex: "float complex",				\
	double _Complex: "double complex",				\
	long double _Complex: "long double complex",			\
	int: "int", long: "long", long long: "long long",		\
	unsigned int: "unsigned int", unsigned long: "unsigned long",	\
	unsigned long long: "unsigned long long",			\
	default: "other")
#define	T(e, t)	ATF_CHECK_STREQ_MSG(TN(e), t, "%s", #e)

static float f = 1;
static double d = 1;
static long double ld = 1;
static float _Complex fc = 1;
static double _Complex dc = 1;
static long double _Complex ldc = 1;
static int n = 1;

ATF_TC(one_generic);
ATF_TC_HEAD(one_generic, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Single-argument macros: float, double, long double, integer");
}
ATF_TC_BODY(one_generic, tc)
{
	int e;

	T(sin(f), "float");
	T(sin(d), "double");
	T(sin(ld), "long double");
	T(sin(n), "double");
	T(sin(1u), "double");
	T(sin((char)1), "double");
	T(cbrt(f), "float");
	T(cbrt(ld), "long double");
	T(cbrt(n), "double");
	T(trunc(ld), "long double");
	T(lgamma(f), "float");
	T(llrint(f), "long long");
	T(ilogb(ld), "int");
	T(frexp(f, &e), "float");
	T(frexp(ld, &e), "long double");
	T(ldexp(n, 2), "double");
	T(scalbn(f, 2), "float");
	T(scalbln(ld, 2L), "long double");
	T(fabs(f), "float");
	T(fabs(n), "double");
	T(fabs(ld), "long double");
}

ATF_TC(two_generic);
ATF_TC_HEAD(two_generic, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Two and three generic arguments: usual arithmetic conversions,"
	    " integers as double");
}
ATF_TC_BODY(two_generic, tc)
{
	int q;

	T(pow(f, f), "float");
	T(pow(f, n), "double");
	T(pow(n, n), "double");
	T(pow(f, d), "double");
	T(pow(d, ld), "long double");
	T(atan2(f, f), "float");
	T(atan2(n, ld), "long double");
	T(copysign(n, ld), "long double");	/* the standard's example */
	T(nextafter(d, f), "double");		/* the standard's example */
	T(remquo(f, f, &q), "float");
	T(remquo(f, ld, &q), "long double");
	T(fma(f, f, f), "float");
	T(fma(f, f, n), "double");
	T(fma(f, d, ld), "long double");
	T(fmax(f, f), "float");
	T(hypot(ld, f), "long double");
}

ATF_TC(nexttoward);
ATF_TC_HEAD(nexttoward, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "nexttoward's second parameter is long double, not generic");
}
ATF_TC_BODY(nexttoward, tc)
{
	volatile float one = 1;

	T(nexttoward(f, ld), "float");		/* the standard's example */
	T(nexttoward(d, ld), "double");
	T(nexttoward(ld, ld), "long double");
	ATF_CHECK_EQ(nexttoward(one, 2.0L), 1 + FLT_EPSILON);
}

ATF_TC(complex);
ATF_TC_HEAD(complex, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Complex arguments pick the c-prefixed functions");
}
ATF_TC_BODY(complex, tc)
{

	T(sin(fc), "float complex");
	T(exp(dc), "double complex");
	T(log(ldc), "long double complex");
	T(sqrt(fc), "float complex");
	T(pow(fc, f), "float complex");
	T(pow(fc, d), "double complex");
	T(pow(ldc, f), "long double complex");	/* the standard's example */
	T(pow(n, fc), "double complex");
	T(fabs(fc), "float");			/* cabsf */
	T(fabs(ldc), "long double");
	T(carg(n), "double");			/* the standard's example */
	T(carg(dc), "double");
	T(cproj(f), "float complex");
	T(cproj(ldc), "long double complex");
	T(creal(d), "double");
	T(cimag(ld), "long double");
	T(conj(f), "float complex");
	ATF_CHECK_EQ(fabs(CMPLXF(3, 4)), 5);
	ATF_CHECK_EQ(creal(conj(CMPLX(1, 2))), 1);
	ATF_CHECK_EQ(cimag(conj(CMPLX(1, 2))), -2);
	/* the operands above are not evaluated; these are */
	ATF_CHECK_EQ(creal(fc + dc + ldc) + f + d + ld + n, 7);
}

ATF_TC(c23);
ATF_TC_HEAD(c23, tc)
{
	atf_tc_set_md_var(tc, "descr", "C23's new type-generic macros");
}
ATF_TC_BODY(c23, tc)
{

	T(acospi(f), "float");
	T(asinpi(ld), "long double");
	T(atanpi(n), "double");
	T(atan2pi(f, ld), "long double");
	T(cospi(f), "float");
	T(sinpi(ld), "long double");
	T(tanpi(d), "double");
	T(exp10(f), "float");
	T(exp10m1(ld), "long double");
	T(exp2m1(f), "float");
	T(log10p1(ld), "long double");
	T(log2p1(f), "float");
	T(logp1(ld), "long double");
	T(rsqrt(f), "float");
	T(roundeven(ld), "long double");
	T(nextup(f), "float");
	T(nextdown(ld), "long double");
	T(llogb(f), "long");
	T(fmaximum(f, f), "float");
	T(fminimum(f, ld), "long double");
	T(fmaximum_mag(d, f), "double");
	T(fminimum_mag(f, f), "float");
	T(fmaximum_num(ld, ld), "long double");
	T(fminimum_num(n, f), "double");
	T(fmaximum_mag_num(f, f), "float");
	T(fminimum_mag_num(ld, n), "long double");
	T(fromfp(f, FP_INT_TONEAREST, 32), "float");
	T(ufromfpx(ld, FP_INT_TONEAREST, 32), "long double");
	T(pown(f, 3), "float");
	T(pown(n, 3LL), "double");
	T(rootn(ld, n), "long double");
	T(compoundn(f, d), "float");		/* n is no generic argument */
	T(powr(f, ld), "long double");
	T(powr(f, f), "float");
	ATF_CHECK_EQ(fromfp(2.5F, FP_INT_UPWARD, 8), 3);
	ATF_CHECK_EQ(exp10(2), 100);
	ATF_CHECK_EQ(pown(-2.0F, 3), -8);
	ATF_CHECK_EQ(rootn(-27.0L, 3), -3);
	ATF_CHECK_EQ(compoundn(1, 10), 1024);
	ATF_CHECK_EQ(powr(4.0F, 0.5F), 2);
	ATF_CHECK_EQ(nextup(1.0F), 1 + FLT_EPSILON);
	ATF_CHECK_EQ(nextup(1.0L), 1 + LDBL_EPSILON);
}

ATF_TC(narrowing);
ATF_TC_HEAD(narrowing, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "f-prefix macros take the long double function for a long double"
	    " argument, the double one otherwise; d-prefix always long"
	    " double");
}
ATF_TC_BODY(narrowing, tc)
{
	/* above the float halfway point only in long double's precision */
	volatile long double x = 1 + 0x1p-24L + 0x1p-60L;
	volatile double y = 1 + 0x1p-24;

	T(fadd(f, f), "float");
	T(fsub(d, n), "float");
	T(fmul(ld, f), "float");
	T(fdiv(d, n), "float");			/* fdiv, the function */
	T(ffma(f, d, ld), "float");
	T(fsqrt(n), "float");
	T(dadd(f, f), "double");		/* daddl */
	T(dsub(d, ld), "double");
	T(dmul(n, n), "double");
	T(ddiv(ld, d), "double");
	T(dfma(f, d, ld), "double");		/* the standard's example */
	T(dsqrt(f), "double");

	/* fadd(y, 0): the tie rounds to even */
	ATF_CHECK_EQ(fadd(y, 0), 1);
	if (LDBL_MANT_DIG >= 61) {
		/* faddl(x, 0) sees x above the tie; fadd would see y */
		ATF_CHECK_EQ(fadd(x, 0), 1 + FLT_EPSILON);
		ATF_CHECK_EQ(fsqrt(x * x), 1 + FLT_EPSILON);
		ATF_CHECK_EQ(ffma(x, 1, 0), 1 + FLT_EPSILON);
	}
}

ATF_TC(once);
ATF_TC_HEAD(once, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Each argument is evaluated once, nested calls too");
}
ATF_TC_BODY(once, tc)
{
	int i = 0, j = 0, k = 0;
	double r;

	r = sin(i++);
	ATF_CHECK_EQ(i, 1);
	ATF_CHECK_EQ(r, 0);
	r = fma(i++, j++, k++);			/* fma(1, 0, 0) */
	ATF_CHECK(i == 2 && j == 1 && k == 1);
	ATF_CHECK_EQ(r, 0);
	r = sqrt(fabs(pow(i++, cbrt(exp2(j++)))));
	ATF_CHECK(i == 3 && j == 2);
	ATF_CHECK_EQ(r, sqrt(pow(2.0, cbrt(2.0))));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, one_generic);
	ATF_TP_ADD_TC(tp, two_generic);
	ATF_TP_ADD_TC(tp, nexttoward);
	ATF_TP_ADD_TC(tp, complex);
	ATF_TP_ADD_TC(tp, c23);
	ATF_TP_ADD_TC(tp, narrowing);
	ATF_TP_ADD_TC(tp, once);
	return atf_no_error();
}
