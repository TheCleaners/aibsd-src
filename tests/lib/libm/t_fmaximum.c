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
 * C23 fmaximum, fminimum and their _mag, _num and _mag_num forms
 * (7.12.12.4-7.12.12.11, F.10.9.4, F.10.9.5), every pair from a list
 * of values in ascending order, for double, float and long double.
 * The expected result comes from the list itself: its index order is
 * the value order (-0 before +0), and a second table gives each
 * value's magnitude rank; NaN rules from F.10.9.  Checked bit for bit
 * (so the sign of zero counts), NaN results must be quiet, and
 * "invalid" must be raised exactly when an argument is a signaling
 * NaN, with no other exception.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define	EXC	(FE_DIVBYZERO | FE_INEXACT | FE_INVALID | FE_OVERFLOW | \
		 FE_UNDERFLOW)

enum op { MAX, MIN, MAXMAG, MINMAG, MAXN, MINN, MAXMAGN, MINMAGN, NOPS };
static const char *const opname[NOPS] = { "fmaximum", "fminimum",
    "fmaximum_mag", "fminimum_mag", "fmaximum_num", "fminimum_num",
    "fmaximum_mag_num", "fminimum_mag_num" };

#define	NV	12		/* ascending; then qNaN, sNaN */
#define	NNUM	10
static const int magrank[NNUM] = { 5, 4, 3, 2, 1, 1, 2, 3, 4, 5 };

/*
 * Expected index into the value list (or -1 for a quiet NaN) of
 * op(v[i], v[j]).
 */
static int
expect(enum op op, int i, int j)
{
	bool ni = i >= NNUM, nj = j >= NNUM;
	bool mag = op == MAXMAG || op == MINMAG || op == MAXMAGN ||
	    op == MINMAGN;
	bool max = op == MAX || op == MAXMAG || op == MAXN || op == MAXMAGN;
	bool num = op >= MAXN;

	if (ni && nj)
		return -1;
	if (ni || nj)
		return num ? (ni ? j : i) : -1;
	if (mag && magrank[i] != magrank[j])
		return (magrank[i] > magrank[j]) == max ? i : j;
	return (i > j) == max ? i : j;
}

static bool
want_invalid(int i, int j)
{

	return i == NV - 1 || j == NV - 1;
}

#define	BODY(T, S, QUIET, ...)						\
	typedef T fn_t(T, T);						\
	static fn_t *const fns[NOPS] = { fmaximum##S, fminimum##S,	\
	    fmaximum_mag##S, fminimum_mag##S, fmaximum_num##S,		\
	    fminimum_num##S, fmaximum_mag_num##S, fminimum_mag_num##S };\
	const T v[NV] = { __VA_ARGS__ };						\
	int bad = 0, lost = 0;						\
									\
	for (int op = 0; op < NOPS; op++) {				\
		for (int i = 0; i < NV; i++) {				\
			for (int j = 0; j < NV; j++) {			\
				volatile T x = v[i], y = v[j];		\
				T r;					\
				int e = expect(op, i, j), ex;		\
				bool ok;				\
									\
				if (SNAN_LOST(T) && want_invalid(i, j)) {\
					lost++;				\
					continue;			\
				}					\
				feclearexcept(EXC);			\
				r = fns[op](x, y);			\
				ex = fetestexcept(EXC);			\
				if (e < 0)				\
					ok = isnan(r) && QUIET(r);	\
				else					\
					ok = memcmp(&r, &v[e],		\
					    VALBYTES(T)) == 0;		\
				if (ex != (want_invalid(i, j) ?		\
				    FE_INVALID : 0))			\
					ok = false;			\
				if (!ok && bad++ < 20)			\
					printf("%s" #S "(%La, %La) = "	\
					    "%La, flags %#x; want %s, "	\
					    "%s\n", opname[op],		\
					    (long double)v[i],		\
					    (long double)v[j],		\
					    (long double)r, ex,		\
					    e < 0 ? "quiet NaN" :	\
					    "list value",		\
					    want_invalid(i, j) ?	\
					    "invalid" : "no flags");	\
			}						\
		}							\
	}								\
	if (lost)							\
		printf("%d cases with a signaling NaN skipped: it "	\
		    "cannot reach the function here\n", lost);		\
	if (bad)							\
		atf_tc_fail("%d wrong; see output", bad)

/*
 * i386 passes double and float arguments through the x87, whose loads
 * quiet a signaling NaN (raising "invalid") before the call: those
 * cases cannot be tested there.
 */
#ifdef __i386__
#define	SNAN_LOST(T)	(sizeof(T) < sizeof(long double))
#else
#define	SNAN_LOST(T)	0
#endif

/* The bytes holding the value (x87 long double has 6 of padding). */
#if LDBL_MANT_DIG == 64
#define	VALBYTES(T)	(sizeof(T) == sizeof(long double) ? 10 : sizeof(T))
#else
#define	VALBYTES(T)	sizeof(T)
#endif

static bool
dquiet(double x)
{
	uint64_t u;

	memcpy(&u, &x, sizeof(u));
	return (u & 0x0008000000000000ULL) != 0;
}

static bool
fquiet(float x)
{
	uint32_t u;

	memcpy(&u, &x, sizeof(u));
	return (u & 0x00400000U) != 0;
}

/* long double: the quiet bit is format-specific; NaN is enough. */
#define	LQUIET(x)	((void)(x), 1)

ATF_TC(double);
ATF_TC_HEAD(double, tc)
{
	atf_tc_set_md_var(tc, "descr", "the double forms");
}
ATF_TC_BODY(double, tc)
{
	BODY(double, , dquiet, -INFINITY, -1.5, -1, -DBL_TRUE_MIN, -0.0,
	    0.0, DBL_TRUE_MIN, 1, 1.5, INFINITY, __builtin_nan(""),
	    __builtin_nans(""));
}

ATF_TC(float);
ATF_TC_HEAD(float, tc)
{
	atf_tc_set_md_var(tc, "descr", "the float forms");
}
ATF_TC_BODY(float, tc)
{
	BODY(float, f, fquiet, -INFINITY, -1.5f, -1, -FLT_TRUE_MIN, -0.0f,
	    0.0f, FLT_TRUE_MIN, 1, 1.5f, INFINITY, __builtin_nanf(""),
	    __builtin_nansf(""));
}

ATF_TC(long_double);
ATF_TC_HEAD(long_double, tc)
{
	atf_tc_set_md_var(tc, "descr", "the long double forms");
}
ATF_TC_BODY(long_double, tc)
{
	BODY(long double, l, LQUIET, -INFINITY, -1.5L, -1, -LDBL_TRUE_MIN,
	    -0.0L, 0.0L, LDBL_TRUE_MIN, 1, 1.5L, INFINITY, __builtin_nanl(""),
	    __builtin_nansl(""));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, double);
	ATF_TP_ADD_TC(tp, float);
	ATF_TP_ADD_TC(tp, long_double);
	return atf_no_error();
}
