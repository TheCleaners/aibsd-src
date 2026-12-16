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
 * Field access for the bit-level C23 functions (nextup, totalorder,
 * payloads, canonicalize, ...).
 *
 * Every type is seen as sign, biased exponent and fraction, the
 * fraction as a 128-bit pair fh:fl without any integer bit.  For the
 * formats with an explicit integer bit (x87 and m68k extended) the bit
 * is implied by the exponent, as in the IEEE interchange formats:
 * fpb_get() reports a set bit at exponent 0 (pseudo-denormal) as
 * FPB_NONCANON and reads it as exponent 1, the value it has; a clear
 * bit at a nonzero exponent (unnormal, pseudo-infinity, pseudo-NaN) as
 * FPB_UNSUPPORTED.  fpb_put() always writes the canonical encoding.
 * Under this view the pair (exponent, fraction) orders magnitudes and
 * steps by one unit in the last place, in every format.
 */

#ifndef _LIBM_FPBITS_H_
#define	_LIBM_FPBITS_H_

#include <sys/types.h>
#include <float.h>
#include <math.h>
#include <string.h>
#include <machine/ieee.h>

struct fpb {
	int		sign;
	int		exp;		/* biased */
	uint64_t	fh, fl;		/* fraction, no integer bit */
	int		ibit;		/* explicit integer bit as stored */
};

#define	FPB_CANON	0
#define	FPB_NONCANON	1	/* pseudo-denormal, read as its value */
#define	FPB_UNSUPPORTED	2	/* encodes no value */

/* Per type: fraction bits, all-ones exponent, bias. */
#define	FPB_FRAC_f	23
#define	FPB_EMAX_f	0xff
#define	FPB_BIAS_f	127
#define	FPB_FRAC_d	52
#define	FPB_EMAX_d	0x7ff
#define	FPB_BIAS_d	1023

static inline int
fpb_get_f(const float *p, struct fpb *b)
{
	uint32_t u;

	memcpy(&u, p, sizeof(u));
	b->sign = u >> 31;
	b->exp = (u >> 23) & 0xff;
	b->fh = 0;
	b->fl = u & 0x7fffff;
	b->ibit = 0;
	return FPB_CANON;
}

static inline void
fpb_put_f(float *p, const struct fpb *b)
{
	uint32_t u;

	u = (uint32_t)b->sign << 31 | (uint32_t)b->exp << 23 |
	    (uint32_t)b->fl;
	memcpy(p, &u, sizeof(u));
}

static inline int
fpb_get_d(const double *p, struct fpb *b)
{
	uint64_t u;

	memcpy(&u, p, sizeof(u));
	b->sign = (int)(u >> 63);
	b->exp = (int)(u >> 52) & 0x7ff;
	b->fh = 0;
	b->fl = u & 0xfffffffffffffULL;
	b->ibit = 0;
	return FPB_CANON;
}

static inline void
fpb_put_d(double *p, const struct fpb *b)
{
	uint64_t u;

	u = (uint64_t)b->sign << 63 | (uint64_t)b->exp << 52 | b->fl;
	memcpy(p, &u, sizeof(u));
}

#ifdef __HAVE_LONG_DOUBLE
#define	FPB_EMAX_l	EXT_EXP_INFNAN
#define	FPB_BIAS_l	EXT_EXP_BIAS

#ifdef LDBL_NBIT
/* 80-bit extended: 63 fraction bits below the explicit integer bit. */
#define	FPB_FRAC_l	63

static inline int
fpb_get_l(const long double *p, struct fpb *b)
{
	union ieee_ext_u u;

	memcpy(&u.extu_ld, p, sizeof(u.extu_ld));
	b->sign = u.extu_sign;
	b->exp = u.extu_exp;
	b->fh = 0;
	b->fl = (uint64_t)(u.extu_frach & ~LDBL_NBIT) << 32 | u.extu_fracl;
	b->ibit = (u.extu_frach & LDBL_NBIT) != 0;
	if (b->exp == 0 && b->ibit) {
		b->exp = 1;
		return FPB_NONCANON;
	}
	if (b->exp != 0 && !b->ibit)
		return FPB_UNSUPPORTED;
	return FPB_CANON;
}

static inline void
fpb_put_l(long double *p, const struct fpb *b)
{
	union ieee_ext_u u;

	memset(&u, 0, sizeof(u));
	u.extu_sign = b->sign;
	u.extu_exp = b->exp;
	u.extu_frach = (uint32_t)(b->fl >> 32) |
	    (b->exp != 0 ? LDBL_NBIT : 0);
	u.extu_fracl = (uint32_t)b->fl;
	memcpy(p, &u.extu_ld, sizeof(u.extu_ld));
}
#else
/* binary128: 112 fraction bits, 48 in fh. */
#define	FPB_FRAC_l	112

static inline int
fpb_get_l(const long double *p, struct fpb *b)
{
	union ieee_ext_u u;

	memcpy(&u.extu_ld, p, sizeof(u.extu_ld));
	b->sign = u.extu_sign;
	b->exp = u.extu_exp;
	b->fh = u.extu_frach;
	b->fl = u.extu_fracl;
	b->ibit = 0;
	return FPB_CANON;
}

static inline void
fpb_put_l(long double *p, const struct fpb *b)
{
	union ieee_ext_u u;

	memset(&u, 0, sizeof(u));
	u.extu_sign = b->sign;
	u.extu_exp = b->exp;
	u.extu_frach = b->fh;
	u.extu_fracl = b->fl;
	memcpy(p, &u.extu_ld, sizeof(u.extu_ld));
}
#endif /* LDBL_NBIT */
#endif /* __HAVE_LONG_DOUBLE */

/* 128-bit helpers on fh:fl. */
static inline int
fpb_fzero(const struct fpb *b)
{
	return (b->fh | b->fl) == 0;
}

/* Fraction all ones in n bits? */
static inline int
fpb_fones(const struct fpb *b, int n)
{
	if (n > 64)
		return b->fl == ~0ULL && b->fh == (~0ULL >> (128 - n));
	return b->fl == (~0ULL >> (64 - n));
}

/* Bit k of the fraction (0 = lowest). */
static inline int
fpb_fbit(const struct fpb *b, int k)
{
	return (int)((k >= 64 ? b->fh >> (k - 64) : b->fl >> k) & 1);
}

static inline void
fpb_fsetbit(struct fpb *b, int k, int v)
{
	uint64_t *w = k >= 64 ? &b->fh : &b->fl;
	uint64_t m = 1ULL << (k & 63);

	*w = v ? *w | m : *w & ~m;
}

/* Is the encoding a NaN (all-ones exponent, nonzero fraction)? */
#define	fpb_isnan(b, T)	\
	((b)->exp == FPB_EMAX_##T && !fpb_fzero(b))

/* Quiet bit: the highest fraction bit. */
#define	fpb_isquiet(b, T)	fpb_fbit(b, FPB_FRAC_##T - 1)

/* Next magnitude up (an all-ones fraction carries into the exponent). */
static inline void
fpb_inc(struct fpb *b, int n)
{
	if (fpb_fones(b, n)) {
		b->fh = b->fl = 0;
		b->exp++;
	} else if (++b->fl == 0)
		b->fh++;
}

/* Next magnitude down; the magnitude must not be zero. */
static inline void
fpb_dec(struct fpb *b, int n)
{
	if (fpb_fzero(b)) {
		b->fl = ~0ULL >> (n >= 64 ? 0 : 64 - n);
		b->fh = n > 64 ? ~0ULL >> (128 - n) : 0;
		b->exp--;
	} else if (b->fl-- == 0)
		b->fh--;
}

/* Compare magnitudes: -1, 0, 1. */
static inline int
fpb_cmpmag(const struct fpb *a, const struct fpb *b)
{
	if (a->exp != b->exp)
		return a->exp < b->exp ? -1 : 1;
	if (a->fh != b->fh)
		return a->fh < b->fh ? -1 : 1;
	if (a->fl != b->fl)
		return a->fl < b->fl ? -1 : 1;
	return 0;
}

#endif /* _LIBM_FPBITS_H_ */
