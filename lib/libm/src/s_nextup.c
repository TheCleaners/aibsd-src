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
 * C23 7.12.11.5, 7.12.11.6 and F.10.8.5, F.10.8.6: nextup and
 * nextdown.  Bit operations only, so no exception except "invalid"
 * for a signaling NaN, in any rounding mode.
 */

#include <sys/cdefs.h>

#include <math.h>

#include "fpbits.h"

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(nextupl, nextup)
__weak_alias(nextdownl, nextdown)
#endif

#define	NEXT(T, S, SUF)							\
T									\
nextup##SUF(T x)							\
{									\
	struct fpb b;							\
									\
	if (fpb_get_##S(&x, &b) == FPB_UNSUPPORTED ||			\
	    fpb_isnan(&b, S))						\
		return x + x;						\
	if (b.sign) {							\
		if (b.exp == 0 && fpb_fzero(&b)) {			\
			b.sign = 0;	/* -0: least subnormal */	\
			b.fl = 1;					\
		} else							\
			fpb_dec(&b, FPB_FRAC_##S);			\
	} else if (b.exp != FPB_EMAX_##S)				\
		fpb_inc(&b, FPB_FRAC_##S);				\
	fpb_put_##S(&x, &b);						\
	return x;							\
}									\
									\
T									\
nextdown##SUF(T x)							\
{									\
									\
	return -nextup##SUF(-x);					\
}

NEXT(double, d, )
NEXT(float, f, f)
#ifdef __HAVE_LONG_DOUBLE
NEXT(long double, l, l)
#endif
