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
 * C23 F.10.13: getpayload, setpayload and setpayloadsig.
 *
 * The payload is the fraction of a NaN below its quiet bit: 22 bits
 * for float, 51 for double, 62 for the 80-bit extended format and 111
 * for binary128.  setpayloadsig refuses payload 0, which would encode
 * an infinity.  No function raises an exception.
 */

#include <sys/cdefs.h>

#include <math.h>

#include "fpbits.h"

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(getpayloadl, getpayload)
__weak_alias(setpayloadl, setpayload)
__weak_alias(setpayloadsigl, setpayloadsig)
#endif

/*
 * The value of the nonnegative integer pl in the fraction field of b
 * (n fraction bits), or -1 if pl is not an integer below 2^(n-1).
 */
static inline int
payload_of(struct fpb *b, int k, int n, int bias, int emax)
{
	int e, sh;
	uint64_t lowh, lowl;

	if (k != FPB_CANON || b->exp == emax)
		return -1;
	if (b->exp == 0)
		return fpb_fzero(b) ? 0 : -1;	/* +-0 or subnormal */
	e = b->exp - bias;
	if (b->sign || e < 0 || e >= n - 1)
		return -1;
	fpb_fsetbit(b, n, 1);			/* the integer bit */
	sh = n - e;				/* 2 .. n */
	if (sh >= 64) {
		lowl = b->fl;
		lowh = sh > 64 ? b->fh & (~0ULL >> (128 - sh)) : 0;
		if ((lowh | lowl) != 0)
			return -1;
		b->fl = b->fh >> (sh - 64);
		b->fh = 0;
	} else {
		if ((b->fl & (~0ULL >> (64 - sh))) != 0)
			return -1;
		b->fl = b->fl >> sh | b->fh << (64 - sh);
		b->fh >>= sh;
	}
	return 0;
}

#define	PAYLOAD(T, S, SUF)						\
T									\
getpayload##SUF(const T *x)						\
{									\
	struct fpb b;							\
									\
	if (fpb_get_##S(x, &b) != FPB_CANON || !fpb_isnan(&b, S))	\
		return -1;						\
	fpb_fsetbit(&b, FPB_FRAC_##S - 1, 0);				\
	return (T)b.fh * (T)0x1p64 + (T)b.fl;				\
}									\
									\
static int								\
setpl##S(T *res, T pl, int quiet)					\
{									\
	struct fpb b;							\
	int k;								\
									\
	k = fpb_get_##S(&pl, &b);					\
	if (payload_of(&b, k, FPB_FRAC_##S, FPB_BIAS_##S,		\
	    FPB_EMAX_##S) != 0 || (!quiet && fpb_fzero(&b))) {		\
		memset(&b, 0, sizeof(b));				\
		fpb_put_##S(res, &b);					\
		return 1;						\
	}								\
	b.sign = 0;							\
	b.exp = FPB_EMAX_##S;						\
	fpb_fsetbit(&b, FPB_FRAC_##S - 1, quiet);			\
	fpb_put_##S(res, &b);						\
	return 0;							\
}									\
									\
int									\
setpayload##SUF(T *res, T pl)						\
{									\
									\
	return setpl##S(res, pl, 1);					\
}									\
									\
int									\
setpayloadsig##SUF(T *res, T pl)					\
{									\
									\
	return setpl##S(res, pl, 0);					\
}

PAYLOAD(double, d, )
PAYLOAD(float, f, f)
#ifdef __HAVE_LONG_DOUBLE
PAYLOAD(long double, l, l)
#endif
