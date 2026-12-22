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
 * ceil, floor, trunc, round and roundeven in all three precisions bind
 * to the ISO/IEC 60559 roundToIntegral operations (C23 F.3), which do
 * not signal inexact: the results are exact (F.10.6) and no exception
 * flag may be raised, in any rounding mode.  The expected values come
 * from nearbyint in the matching rounding direction (round: half away
 * from zero from the truncation), compared bit for bit so that the sign
 * of zero counts.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
    FE_DOWNWARD };
static const char *const modename[] = { "RN", "RZ", "RU", "RD" };

enum { CEIL, FLOOR, TRUNC, ROUND, ROUNDEVEN, NFUNC };
static const char *const fname[] = { "ceil", "floor", "trunc", "round",
    "roundeven" };
static const int fdir[] = { FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO,
    FE_TOWARDZERO, FE_TONEAREST };

#define	NRANDOM	20000

/* One test case per precision: T is the type, S the function suffix. */
#define	EXACT_TC(T, S, NAME)						\
/* the value bytes: binary80 long double has six bytes of padding */	\
static const size_t NAME##_bytes = sizeof(T) == sizeof(long double) &&	\
    LDBL_MANT_DIG == 64 ? 10 : sizeof(T);				\
									\
static T								\
NAME##_call(int f, T x)							\
{									\
	switch (f) {							\
	case CEIL:	return ceil##S(x);				\
	case FLOOR:	return floor##S(x);				\
	case TRUNC:	return trunc##S(x);				\
	case ROUND:	return round##S(x);				\
	default:	return roundeven##S(x);				\
	}								\
}									\
									\
static T								\
NAME##_want(int f, T x)							\
{									\
	T r, t;								\
									\
	fesetround(fdir[f]);						\
	r = nearbyint##S(x);						\
	fesetround(FE_TONEAREST);					\
	if (f == ROUND) {						\
		t = r;			/* trunc */			\
		if (fabs##S(x - t) >= (T)0.5)	/* x - t is exact */	\
			r = t + copysign##S((T)1, x);			\
	}								\
	return r;							\
}									\
									\
static int								\
NAME##_check(T x)							\
{									\
	volatile T vx = x;						\
	int bad = 0;							\
									\
	for (int f = 0; f < NFUNC; f++) {				\
		T want = NAME##_want(f, x);				\
		for (size_t m = 0; m < __arraycount(modes); m++) {	\
			T got;						\
			int ex;						\
									\
			fesetround(modes[m]);				\
			feclearexcept(FE_ALL_EXCEPT);			\
			got = NAME##_call(f, vx);			\
			ex = fetestexcept(FE_ALL_EXCEPT);		\
			fesetround(FE_TONEAREST);			\
			if (memcmp(&got, &want, NAME##_bytes) != 0 ||	\
			    ex != 0) {					\
				if (bad++ < 5)				\
					printf("%s" #S "(%La) %s: got %La, "	\
					    "want %La, flags %#x\n",	\
					    fname[f], (long double)x,	\
					    modename[m],		\
					    (long double)got,		\
					    (long double)want, ex);	\
			}						\
		}							\
	}								\
	return bad;							\
}									\
									\
ATF_TC(NAME);								\
ATF_TC_HEAD(NAME, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", "ceil" #S ", floor" #S ", trunc"	\
	    #S ", round" #S " and roundeven" #S ": exact, no flags, "	\
	    "every rounding mode");					\
}									\
ATF_TC_BODY(NAME, tc)							\
{									\
	static const T fixed[] = {					\
		0, (T)0.25, (T)0.5, (T)0.75, 1, (T)1.5, 2, (T)2.5,	\
		(T)3.5, (T)-0.0, (T)1e-30, (T)123456.75,		\
		/* rintf (float) and rint (double) lost a bit here */	\
		(T)2773618.25, (T)2773618.75, (T)393216.25,		\
		(T)393216.0009765625, (T)393216.5009765625,		\
		(T)(1ULL << 20) + (T)0.5,				\
	};								\
	const int mant = sizeof(T) == sizeof(float) ? FLT_MANT_DIG :	\
	    sizeof(T) == sizeof(double) ? DBL_MANT_DIG : LDBL_MANT_DIG;	\
	int bad = 0;							\
	long n;								\
									\
	for (size_t i = 0; i < __arraycount(fixed); i++) {		\
		bad += NAME##_check(fixed[i]);				\
		bad += NAME##_check(-fixed[i]);				\
	}								\
	/* around 2^(mant-1) and 2^mant: last fractional bits */	\
	for (int e = mant - 3; e <= mant + 1; e++)			\
		for (int d = -3; d <= 3; d++) {				\
			T v = ldexp##S((T)1, e) + (T)d / 2;		\
			bad += NAME##_check(v) + NAME##_check(-v);	\
		}							\
	bad += NAME##_check((T)INFINITY) + NAME##_check(-(T)INFINITY);	\
	/* random magnitudes from 2^-10 to 2^(mant+2) */		\
	srand48(77);							\
	for (n = 0; n < NRANDOM && bad < 50; n++) {			\
		T v = ldexp##S((T)drand48() + 1,			\
		    (int)(drand48() * (mant + 12)) - 10);		\
		bad += NAME##_check(drand48() < 0.5 ? v : -v);		\
	}								\
	if (bad)							\
		atf_tc_fail("%d mismatches or flags; see output", bad);	\
}

EXACT_TC(double, , exact_d)
EXACT_TC(float, f, exact_f)
EXACT_TC(long double, l, exact_l)

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, exact_d);
	ATF_TP_ADD_TC(tp, exact_f);
	ATF_TP_ADD_TC(tp, exact_l);
	return atf_no_error();
}
