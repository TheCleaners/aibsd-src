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
 * C23 bit-level <math.h> operations: nextup, nextdown (7.12.11.5-6,
 * F.10.8.5-6), canonicalize (7.12.11.7, F.10.8.7), totalorder and
 * totalordermag (F.10.12), getpayload, setpayload, setpayloadsig
 * (F.10.13), llogb (7.12.6.10), fromfp, ufromfp, fromfpx, ufromfpx
 * (7.12.9.10-11), and the iscanonical, issignaling, issubnormal,
 * iszero and iseqsig macros, for double, float and long double.
 *
 * The expected values come from outside the code under test:
 * nextafter for nextup and nextdown, the compiler's NaN builtins for
 * payloads, list order for totalorder, literal tables for fromfp.
 * Results are compared bit for bit and the floating-point exceptions
 * raised must match exactly.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define	EXC	(FE_DIVBYZERO | FE_INEXACT | FE_INVALID | FE_OVERFLOW | \
		 FE_UNDERFLOW)

/* Bytes holding the value: the 80-bit format pads to 12 or 16. */
#if LDBL_MANT_DIG == 64
#define	VALBYTES(T)	(sizeof(T) == sizeof(long double) ? 10 : sizeof(T))
#else
#define	VALBYTES(T)	sizeof(T)
#endif

/*
 * i386 passes double and float arguments through the x87, whose loads
 * quiet a signaling NaN (raising "invalid") before the callee runs.
 */
#ifdef __i386__
#define	SNAN_LOST(T)	(sizeof(T) < sizeof(long double))
#else
#define	SNAN_LOST(T)	0
#endif

static int fails;

#define	BAD(...)	do { printf(__VA_ARGS__); fails++; } while (0)

#define	CHECK_FLAGS(what, want) do {					\
	int f_ = fetestexcept(EXC);					\
	if (f_ != (want))						\
		BAD("%s: exceptions %#x, want %#x\n", what, f_, want);	\
} while (0)

#define	DONE() do {							\
	if (fails)							\
		atf_tc_fail("%d wrong; see output", fails);		\
} while (0)

/*
 * One set of checks per type.  T: the type; S: function suffix; P:
 * constant prefix (FLT, DBL, LDBL).
 */
#define	DEFTESTS(T, S, P)						\
static int								\
same##S(T a, T b)							\
{									\
	return memcmp(&a, &b, VALBYTES(T)) == 0;			\
}									\
									\
static int								\
samep##S(const T *a, const T *b)					\
{									\
	return memcmp(a, b, VALBYTES(T)) == 0;				\
}									\
									\
static void								\
t_next##S(void)								\
{									\
	static const T v[] = { -INFINITY, -P##_MAX, -(T)1.5, -1,	\
	    -P##_MIN, -(P##_MIN - P##_TRUE_MIN), -2 * P##_TRUE_MIN,	\
	    -P##_TRUE_MIN, -(T)0.0, 0, P##_TRUE_MIN, 2 * P##_TRUE_MIN,	\
	    P##_MIN - P##_TRUE_MIN, P##_MIN, 1, (T)1.5, P##_MAX,	\
	    INFINITY };							\
	size_t i;							\
	T up, dn, r;							\
									\
	for (i = 0; i < __arraycount(v); i++) {				\
		up = nextafter##S(v[i], INFINITY);			\
		dn = nextafter##S(v[i], -INFINITY);			\
		feclearexcept(EXC);					\
		r = nextup##S(v[i]);					\
		CHECK_FLAGS("nextup", 0);				\
		if (!same##S(r, up))					\
			BAD("nextup%s(%La) = %La, want %La\n", #S,	\
			    (long double)v[i], (long double)r,		\
			    (long double)up);				\
		feclearexcept(EXC);					\
		r = nextdown##S(v[i]);					\
		CHECK_FLAGS("nextdown", 0);				\
		if (!same##S(r, dn))					\
			BAD("nextdown%s(%La) = %La, want %La\n", #S,	\
			    (long double)v[i], (long double)r,		\
			    (long double)dn);				\
	}								\
	feclearexcept(EXC);						\
	r = nextup##S(__builtin_nan##S(""));				\
	CHECK_FLAGS("nextup(qNaN)", 0);					\
	if (!isnan(r))							\
		BAD("nextup%s(qNaN) not a NaN\n", #S);			\
	if (!SNAN_LOST(T)) {						\
		feclearexcept(EXC);					\
		r = nextdown##S(__builtin_nans##S(""));			\
		CHECK_FLAGS("nextdown(sNaN)", FE_INVALID);		\
		if (!isnan(r) || issignaling(r))			\
			BAD("nextdown%s(sNaN) not a quiet NaN\n", #S);	\
	}								\
}									\
									\
static void								\
t_totalorder##S(void)							\
{									\
	/* Ascending in the total order; rank = magnitude order. */	\
	static const T v[] = {						\
	    -__builtin_nan##S("2"), -__builtin_nan##S("1"),		\
	    -__builtin_nans##S("2"), -__builtin_nans##S("1"),		\
	    -INFINITY, -P##_MAX, -1, -P##_MIN, -P##_TRUE_MIN, -(T)0.0,	\
	    0, P##_TRUE_MIN, P##_MIN, 1, P##_MAX, INFINITY,		\
	    __builtin_nans##S("1"), __builtin_nans##S("2"),		\
	    __builtin_nan##S("1"), __builtin_nan##S("2") };		\
	static const int rank[] = { 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,	\
	    0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };				\
	size_t i, j;							\
	int r, m;							\
									\
	feclearexcept(EXC);						\
	for (i = 0; i < __arraycount(v); i++)				\
		for (j = 0; j < __arraycount(v); j++) {			\
			r = totalorder##S(&v[i], &v[j]);		\
			m = totalordermag##S(&v[i], &v[j]);		\
			if (!r != !(i <= j))				\
				BAD("totalorder%s([%zu], [%zu]) = %d\n",\
				    #S, i, j, r);			\
			if (!m != !(rank[i] <= rank[j]))		\
				BAD("totalordermag%s([%zu], [%zu]) = "	\
				    "%d\n", #S, i, j, m);		\
		}							\
	CHECK_FLAGS("totalorder", 0);					\
}									\
									\
static void								\
t_payload##S(void)							\
{									\
	/* static: a copy through the x87 would quiet sn5 */		\
	static const T qn5 = __builtin_nan##S("5");			\
	static const T sn5 = __builtin_nans##S("5");			\
	static const T qn0 = __builtin_nan##S("");			\
	static const T mq6 = -__builtin_nan##S("6");			\
	static const T one = 1, inf = INFINITY, zero = 0;		\
	const T maxp = ldexp##S(1, P##_MANT_DIG - 2) - 1;		\
	const T bad[] = { -1, (T)0.5, (T)2.5, INFINITY, -INFINITY,	\
	    __builtin_nan##S(""), P##_TRUE_MIN, maxp + 1, P##_MAX };	\
	size_t i;							\
	T r, g;								\
	int k;								\
									\
	feclearexcept(EXC);						\
	if ((g = getpayload##S(&qn5)) != 5)				\
		BAD("getpayload%s(qNaN 5) = %La\n", #S, (long double)g);\
	if ((g = getpayload##S(&sn5)) != 5)				\
		BAD("getpayload%s(sNaN 5) = %La\n", #S, (long double)g);\
	if ((g = getpayload##S(&mq6)) != 6)				\
		BAD("getpayload%s(-qNaN 6) = %La\n", #S, (long double)g);\
	if (getpayload##S(&one) != -1 || getpayload##S(&inf) != -1 ||	\
	    getpayload##S(&zero) != -1)					\
		BAD("getpayload%s of a number is not -1\n", #S);	\
	if (setpayload##S(&r, 5) != 0 || !samep##S(&r, &qn5))		\
		BAD("setpayload%s(5) wrong\n", #S);			\
	if (setpayloadsig##S(&r, 5) != 0 || !samep##S(&r, &sn5))	\
		BAD("setpayloadsig%s(5) wrong\n", #S);			\
	if (setpayload##S(&r, -(T)0.0) != 0 || !samep##S(&r, &qn0))	\
		BAD("setpayload%s(-0) wrong\n", #S);			\
	if (setpayload##S(&r, maxp) != 0 ||				\
	    getpayload##S(&r) != maxp)					\
		BAD("setpayload%s(max) wrong\n", #S);			\
	if (setpayloadsig##S(&r, maxp) != 0 ||				\
	    getpayload##S(&r) != maxp || !issignaling(r))		\
		BAD("setpayloadsig%s(max) wrong\n", #S);		\
	r = 1;								\
	if (setpayloadsig##S(&r, 0) == 0 || !samep##S(&r, &zero))	\
		BAD("setpayloadsig%s(0) accepted\n", #S);		\
	for (i = 0; i < __arraycount(bad); i++) {			\
		r = 1;							\
		k = setpayload##S(&r, bad[i]);				\
		if (k == 0 || !samep##S(&r, &zero))			\
			BAD("setpayload%s(%La) accepted\n", #S,		\
			    (long double)bad[i]);			\
		r = 1;							\
		k = setpayloadsig##S(&r, bad[i]);			\
		if (k == 0 || !samep##S(&r, &zero))			\
			BAD("setpayloadsig%s(%La) accepted\n", #S,	\
			    (long double)bad[i]);			\
	}								\
	CHECK_FLAGS("payload functions", 0);				\
}									\
									\
static void								\
t_canon##S(void)							\
{									\
	static const T v[] = { -INFINITY, -1, -P##_TRUE_MIN, -(T)0.0,	\
	    0, P##_MIN, P##_MAX, __builtin_nan##S("3"),			\
	    -__builtin_nan##S("4") };					\
	static const T sn = __builtin_nans##S("3");			\
	static const T qn = __builtin_nan##S("3");			\
	size_t i;							\
	T r;								\
									\
	for (i = 0; i < __arraycount(v); i++) {				\
		feclearexcept(EXC);					\
		if (canonicalize##S(&r, &v[i]) != 0 ||			\
		    !samep##S(&r, &v[i]))				\
			BAD("canonicalize%s(%La) wrong\n", #S,		\
			    (long double)v[i]);				\
		CHECK_FLAGS("canonicalize", 0);				\
		if (!iscanonical(v[i]))					\
			BAD("iscanonical(%La) false\n",			\
			    (long double)v[i]);				\
	}								\
	feclearexcept(EXC);						\
	memcpy(&r, &sn, sizeof(r));					\
	if (canonicalize##S(&r, &r) != 0 || !samep##S(&r, &qn))		\
		BAD("canonicalize%s(sNaN 3) is not qNaN 3\n", #S);	\
	CHECK_FLAGS("canonicalize(sNaN)", FE_INVALID);			\
}									\
									\
static void								\
t_class##S(void)							\
{									\
	volatile T sn = __builtin_nans##S(""), qn = __builtin_nan##S("");\
	volatile T tm = P##_TRUE_MIN, mn = P##_MIN, z = 0, nz = -(T)0.0;\
	volatile T one = 1, two = 2;					\
									\
	feclearexcept(EXC);						\
	if (issignaling(qn) || issignaling(one) || issignaling(z))	\
		BAD("issignaling true for a non-sNaN (%s)\n", #S);	\
	if (!issubnormal(tm) || issubnormal(mn) || issubnormal(z) ||	\
	    issubnormal(qn))						\
		BAD("issubnormal wrong (%s)\n", #S);			\
	if (!iszero(z) || !iszero(nz) || iszero(tm) || iszero(qn))	\
		BAD("iszero wrong (%s)\n", #S);				\
	if (!iseqsig(one, one) || iseqsig(one, two) || !iseqsig(z, nz))	\
		BAD("iseqsig wrong on numbers (%s)\n", #S);		\
	CHECK_FLAGS("classification", 0);				\
	if (!SNAN_LOST(T)) {						\
		feclearexcept(EXC);					\
		if (!issignaling(sn))					\
			BAD("issignaling(sNaN) false (%s)\n", #S);	\
		if (issubnormal(sn) || iszero(sn))			\
			BAD("sNaN classified as a number (%s)\n", #S);	\
		CHECK_FLAGS("classification of sNaN", 0);		\
	}								\
	feclearexcept(EXC);						\
	if (iseqsig(qn, one) || iseqsig(qn, qn))			\
		BAD("iseqsig true for a NaN (%s)\n", #S);		\
	CHECK_FLAGS("iseqsig(qNaN)", FE_INVALID);			\
}									\
									\
static void								\
t_llogb##S(void)							\
{									\
	if (llogb##S(1) != 0 || llogb##S((T)0.5) != -1 ||		\
	    llogb##S(-(T)3) != 1 ||					\
	    llogb##S(P##_MAX) != P##_MAX_EXP - 1 ||			\
	    llogb##S(P##_MIN) != P##_MIN_EXP - 1 ||			\
	    llogb##S(P##_TRUE_MIN) != P##_MIN_EXP - P##_MANT_DIG)	\
		BAD("llogb%s wrong on numbers\n", #S);			\
	if (llogb##S(0) != FP_LLOGB0 || llogb##S(-(T)0.0) != FP_LLOGB0)	\
		BAD("llogb%s(0) != FP_LLOGB0\n", #S);			\
	if (llogb##S(INFINITY) != LONG_MAX ||				\
	    llogb##S(-INFINITY) != LONG_MAX)				\
		BAD("llogb%s(inf) != LONG_MAX\n", #S);			\
	if (llogb##S(__builtin_nan##S("")) != FP_LLOGBNAN)		\
		BAD("llogb%s(NaN) != FP_LLOGBNAN\n", #S);		\
}									\
									\
static void								\
t_fromfp##S(void)							\
{									\
	static const struct {						\
		T x;							\
		int rnd;						\
		unsigned w;						\
		int usgn;						\
		int ok;							\
		T want;							\
	} c[] = {							\
		{ (T)2.5, FP_INT_UPWARD, 8, 0, 1, 3 },			\
		{ (T)2.5, FP_INT_DOWNWARD, 8, 0, 1, 2 },		\
		{ (T)2.5, FP_INT_TOWARDZERO, 8, 0, 1, 2 },		\
		{ (T)2.5, FP_INT_TONEARESTFROMZERO, 8, 0, 1, 3 },	\
		{ (T)2.5, FP_INT_TONEAREST, 8, 0, 1, 2 },		\
		{ -(T)2.5, FP_INT_UPWARD, 8, 0, 1, -2 },		\
		{ -(T)2.5, FP_INT_DOWNWARD, 8, 0, 1, -3 },		\
		{ -(T)2.5, FP_INT_TOWARDZERO, 8, 0, 1, -2 },		\
		{ -(T)2.5, FP_INT_TONEARESTFROMZERO, 8, 0, 1, -3 },	\
		{ -(T)2.5, FP_INT_TONEAREST, 8, 0, 1, -2 },		\
		{ (T)3.5, FP_INT_TONEAREST, 8, 0, 1, 4 },		\
		{ 4, FP_INT_TONEAREST, 8, 0, 1, 4 },			\
		{ 127, FP_INT_UPWARD, 8, 0, 1, 127 },			\
		{ (T)126.5, FP_INT_UPWARD, 8, 0, 1, 127 },		\
		{ (T)127.5, FP_INT_UPWARD, 8, 0, 0, 0 },		\
		{ (T)127.5, FP_INT_DOWNWARD, 8, 0, 1, 127 },		\
		{ -128, FP_INT_DOWNWARD, 8, 0, 1, -128 },		\
		{ -(T)128.5, FP_INT_UPWARD, 8, 0, 1, -128 },		\
		{ -(T)128.5, FP_INT_DOWNWARD, 8, 0, 0, 0 },		\
		{ -1, FP_INT_TONEAREST, 1, 0, 1, -1 },			\
		{ 1, FP_INT_TONEAREST, 1, 0, 0, 0 },			\
		{ 0, FP_INT_TONEAREST, 1, 0, 1, 0 },			\
		{ 255, FP_INT_TONEAREST, 8, 1, 1, 255 },		\
		{ (T)255.5, FP_INT_TONEAREST, 8, 1, 0, 0 },		\
		{ 256, FP_INT_TONEAREST, 8, 1, 0, 0 },			\
		{ -(T)0.5, FP_INT_UPWARD, 8, 1, 1, -(T)0.0 },		\
		{ -(T)0.5, FP_INT_DOWNWARD, 8, 1, 0, 0 },		\
		{ -1, FP_INT_TONEAREST, 8, 1, 0, 0 },			\
		{ 1, FP_INT_TONEAREST, 1, 1, 1, 1 },			\
		{ 2, FP_INT_TONEAREST, 1, 1, 0, 0 },			\
		{ 3, FP_INT_TONEAREST, 0, 0, 0, 0 },			\
		{ 0, FP_INT_TONEAREST, 0, 1, 0, 0 },			\
		{ P##_MAX, FP_INT_TONEAREST, UINT_MAX, 0, 1, P##_MAX },	\
		{ -P##_MAX, FP_INT_TONEAREST, UINT_MAX, 0, 1, -P##_MAX },\
		{ P##_MAX, FP_INT_TONEAREST, P##_MAX_EXP, 0, 0, 0 },	\
		{ P##_MAX, FP_INT_TONEAREST, P##_MAX_EXP, 1, 1, P##_MAX },\
		{ P##_TRUE_MIN, FP_INT_UPWARD, 2, 0, 1, 1 },		\
		{ P##_TRUE_MIN, FP_INT_DOWNWARD, 2, 0, 1, 0 },		\
		{ INFINITY, FP_INT_TONEAREST, UINT_MAX, 0, 0, 0 },	\
		{ -INFINITY, FP_INT_TONEAREST, UINT_MAX, 0, 0, 0 },	\
		{ __builtin_nan##S(""), FP_INT_TONEAREST, 8, 0, 0, 0 },	\
	};								\
	typedef T fn_t(T, int, unsigned);				\
	static fn_t *const fn[4] = { fromfp##S, ufromfp##S,		\
	    fromfpx##S, ufromfpx##S };					\
	static const char *const nm[4] = { "fromfp", "ufromfp",		\
	    "fromfpx", "ufromfpx" };					\
	size_t i;							\
	int x, f, want;							\
	T r;								\
									\
	for (i = 0; i < __arraycount(c); i++)				\
		for (x = 0; x < 2; x++) {				\
			int k = c[i].usgn + 2 * x;			\
			feclearexcept(EXC);				\
			r = fn[k](c[i].x, c[i].rnd, c[i].w);		\
			f = fetestexcept(EXC);				\
			want = !c[i].ok ? FE_INVALID :			\
			    x && c[i].want != c[i].x ? FE_INEXACT : 0;	\
			if (c[i].ok ? !same##S(r, c[i].want) : !isnan(r))\
				BAD("%s%s(%La, %d, %u) = %La\n", nm[k],	\
				    #S, (long double)c[i].x, c[i].rnd,	\
				    c[i].w, (long double)r);		\
			if (f != want)					\
				BAD("%s%s(%La, %d, %u): exceptions %#x,"\
				    " want %#x\n", nm[k], #S,		\
				    (long double)c[i].x, c[i].rnd,	\
				    c[i].w, f, want);			\
		}							\
}									\
									\
static void								\
t_all##S(void)								\
{									\
	t_next##S();							\
	t_totalorder##S();						\
	t_payload##S();							\
	t_canon##S();							\
	t_class##S();							\
	t_llogb##S();							\
	t_fromfp##S();							\
}

DEFTESTS(double, , DBL)
DEFTESTS(float, f, FLT)
DEFTESTS(long double, l, LDBL)

#if LDBL_MANT_DIG == 64 && (defined(__i386__) || defined(__x86_64__))
/* 80-bit encodings with the explicit integer bit disagreeing. */
static void
mkx87(long double *p, uint16_t se, uint64_t sig)
{
	unsigned char b[sizeof(long double)];

	memset(b, 0, sizeof(b));
	memcpy(b, &sig, 8);
	memcpy(b + 8, &se, 2);
	memcpy(p, b, sizeof(b));
}

static void
t_x87(void)
{
	long double pd, un, pn, mn = LDBL_MIN, r, s;

	mkx87(&pd, 0x0000, 0x8000000000000000ULL);	/* pseudo-denormal */
	mkx87(&un, 0x3fff, 0x4000000000000000ULL);	/* unnormal */
	mkx87(&pn, 0x7fff, 0x0000000000000001ULL);	/* pseudo-NaN */

	feclearexcept(EXC);
	if (canonicalizel(&r, &pd) != 0 || !samepl(&r, &mn))
		BAD("canonicalizel(pseudo-denormal) is not LDBL_MIN\n");
	CHECK_FLAGS("canonicalizel(pseudo-denormal)", 0);
	if (!totalorderl(&pd, &mn) || !totalorderl(&mn, &pd))
		BAD("pseudo-denormal does not order as LDBL_MIN\n");
	s = r = 7;
	if (canonicalizel(&r, &un) == 0 || !samepl(&r, &s))
		BAD("canonicalizel(unnormal) stored a result\n");
	if (canonicalizel(&r, &pn) == 0 || !samepl(&r, &s))
		BAD("canonicalizel(pseudo-NaN) stored a result\n");
	if (iscanonical(pd) || iscanonical(un) || iscanonical(pn))
		BAD("iscanonical true for a non-canonical encoding\n");
	if (getpayloadl(&pn) != -1)
		BAD("getpayloadl(pseudo-NaN) is not -1\n");
	CHECK_FLAGS("x87 encodings", 0);
	feclearexcept(EXC);
	r = nextupl(un);
	if (!isnan(r))
		BAD("nextupl(unnormal) is not a NaN\n");
	CHECK_FLAGS("nextupl(unnormal)", FE_INVALID);
}
#endif

#define	TC(name, descr, fn)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	fn();								\
	DONE();								\
}

TC(double, "the double forms", t_all)
TC(float, "the float forms", t_allf)
TC(long_double, "the long double forms", t_alll)
#if LDBL_MANT_DIG == 64 && (defined(__i386__) || defined(__x86_64__))
TC(x87_encodings, "80-bit encodings that are not canonical", t_x87)
#endif

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, double);
	ATF_TP_ADD_TC(tp, float);
	ATF_TP_ADD_TC(tp, long_double);
#if LDBL_MANT_DIG == 64 && (defined(__i386__) || defined(__x86_64__))
	ATF_TP_ADD_TC(tp, x87_encodings);
#endif
	return atf_no_error();
}
