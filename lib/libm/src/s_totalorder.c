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
 * C23 F.10.12: totalorder and totalordermag, the IEEE 754 totalOrder
 * and totalOrderMag predicates.  They read the encodings and raise no
 * exception, not even for a signaling NaN.
 *
 * NaNs order by sign, then above infinity, signaling below quiet, then
 * by payload.  On the 80-bit extended format a pseudo-denormal orders
 * as the number it stands for; an encoding with no value (unnormal,
 * pseudo-infinity, pseudo-NaN) orders by its exponent and fraction,
 * just below the canonical encoding with the same fields.
 */

#include <sys/cdefs.h>

#include <math.h>

#include "fpbits.h"

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(totalorderl, totalorder)
__weak_alias(totalordermagl, totalordermag)
#endif

#define	TOTALORDER(T, S, SUF)						\
static inline int							\
magcmp##S(const T *x, const T *y, struct fpb *a, struct fpb *b)		\
{									\
	int c;								\
									\
	fpb_get_##S(x, a);						\
	fpb_get_##S(y, b);						\
	c = fpb_cmpmag(a, b);						\
	if (c == 0)							\
		c = a->ibit - b->ibit;					\
	return c;							\
}									\
									\
int									\
totalorder##SUF(const T *x, const T *y)					\
{									\
	struct fpb a, b;						\
	int c;								\
									\
	c = magcmp##S(x, y, &a, &b);					\
	if (a.sign != b.sign)						\
		return a.sign;						\
	return a.sign ? c >= 0 : c <= 0;				\
}									\
									\
int									\
totalordermag##SUF(const T *x, const T *y)				\
{									\
	struct fpb a, b;						\
									\
	return magcmp##S(x, y, &a, &b) <= 0;				\
}

TOTALORDER(double, d, )
TOTALORDER(float, f, f)
#ifdef __HAVE_LONG_DOUBLE
TOTALORDER(long double, l, l)
#endif
