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
 * C23 7.12.12.4-7.12.12.11, F.10.9.4, F.10.9.5 (IEEE 754-2019 9.6):
 * fmaximum, fminimum, fmaximum_mag, fminimum_mag and their _num forms,
 * for double, float and long double.
 *
 * +0 counts as greater than -0.  The plain forms return a NaN if
 * either argument is one; the _num forms return the number when just
 * one argument is a NaN, and a quiet NaN when both are.  A signaling
 * NaN raises "invalid" in every form: the NaN cases add the two
 * arguments, which does that and quiets the result.  Comparisons
 * happen only between numbers, so quiet NaNs raise nothing.
 */

#include <sys/cdefs.h>

#include <math.h>

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(fmaximuml, fmaximum)
__weak_alias(fminimuml, fminimum)
__weak_alias(fmaximum_magl, fmaximum_mag)
__weak_alias(fminimum_magl, fminimum_mag)
__weak_alias(fmaximum_numl, fmaximum_num)
__weak_alias(fminimum_numl, fminimum_num)
__weak_alias(fmaximum_mag_numl, fmaximum_mag_num)
__weak_alias(fminimum_mag_numl, fminimum_mag_num)
#endif

#define	FMAXMIN(T, S, FABS)						\
T									\
fmaximum##S(T x, T y)							\
{									\
									\
	if (isnan(x) || isnan(y))					\
		return x + y;						\
	if (x == y)		/* equal, or zeros of either sign */	\
		return signbit(x) ? y : x;				\
	return x > y ? x : y;						\
}									\
									\
T									\
fminimum##S(T x, T y)							\
{									\
									\
	if (isnan(x) || isnan(y))					\
		return x + y;						\
	if (x == y)							\
		return signbit(x) ? x : y;				\
	return x < y ? x : y;						\
}									\
									\
T									\
fmaximum_mag##S(T x, T y)						\
{									\
	T ax, ay;							\
									\
	if (isnan(x) || isnan(y))					\
		return x + y;						\
	ax = FABS(x);							\
	ay = FABS(y);							\
	if (ax != ay)							\
		return ax > ay ? x : y;					\
	return fmaximum##S(x, y);					\
}									\
									\
T									\
fminimum_mag##S(T x, T y)						\
{									\
	T ax, ay;							\
									\
	if (isnan(x) || isnan(y))					\
		return x + y;						\
	ax = FABS(x);							\
	ay = FABS(y);							\
	if (ax != ay)							\
		return ax < ay ? x : y;					\
	return fminimum##S(x, y);					\
}									\
									\
/* One NaN: raise "invalid" if it signals, return the number. */	\
static inline T								\
num_nan##S(T x, T y)							\
{									\
	volatile T t;							\
									\
	t = x + y;							\
	(void)t;							\
	return isnan(x) ? y : x;					\
}									\
									\
T									\
fmaximum_num##S(T x, T y)						\
{									\
									\
	if (isnan(x) && isnan(y))					\
		return x + y;						\
	if (isnan(x) || isnan(y))					\
		return num_nan##S(x, y);				\
	return fmaximum##S(x, y);					\
}									\
									\
T									\
fminimum_num##S(T x, T y)						\
{									\
									\
	if (isnan(x) && isnan(y))					\
		return x + y;						\
	if (isnan(x) || isnan(y))					\
		return num_nan##S(x, y);				\
	return fminimum##S(x, y);					\
}									\
									\
T									\
fmaximum_mag_num##S(T x, T y)						\
{									\
									\
	if (isnan(x) && isnan(y))					\
		return x + y;						\
	if (isnan(x) || isnan(y))					\
		return num_nan##S(x, y);				\
	return fmaximum_mag##S(x, y);					\
}									\
									\
T									\
fminimum_mag_num##S(T x, T y)						\
{									\
									\
	if (isnan(x) && isnan(y))					\
		return x + y;						\
	if (isnan(x) || isnan(y))					\
		return num_nan##S(x, y);				\
	return fminimum_mag##S(x, y);					\
}

FMAXMIN(double, , fabs)
FMAXMIN(float, f, fabsf)
#ifdef __HAVE_LONG_DOUBLE
FMAXMIN(long double, l, fabsl)
#endif
