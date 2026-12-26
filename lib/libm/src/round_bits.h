/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LIBM_SRC_ROUND_BITS_H_
#define	_LIBM_SRC_ROUND_BITS_H_

#include <sys/cdefs.h>
#include <sys/ieee754.h>
#include <sys/types.h>

#include "math_private.h"

/*
 * Halfway cases away from zero, with integers only: no exception, whatever
 * the rounding mode is.  The carry out of the fraction goes to the exponent,
 * where it belongs.
 */
#define	ROUND_BITS(name, utype, fracbits, expbits)			\
static __inline utype							\
name(utype u)								\
{									\
	const utype one = 1;						\
	const int bias = (1 << (expbits - 1)) - 1;			\
	const int e = (int)(u >> fracbits & ((1 << expbits) - 1)) - bias; \
	const utype sign = u & one << (fracbits + expbits);		\
	utype half;							\
									\
	if (__predict_false(e >= fracbits))	/* integral, inf, NaN */ \
		return u;						\
	if (__predict_false(e < 0))		/* 0, or 1 from 0.5 on */ \
		return e == -1 ? sign | (utype)bias << fracbits : sign;	\
	half = one << (fracbits - 1) >> e;				\
	return (u + half) & ~(2 * half - 1);				\
}

ROUND_BITS(round_bits, uint64_t, 52, 11)
ROUND_BITS(roundf_bits, uint32_t, 23, 8)
#undef ROUND_BITS

static __inline double
round_inline(double x)
{
	uint64_t u;

	EXTRACT_WORD64(u, x);
	INSERT_WORD64(x, round_bits(u));
	return x;
}

static __inline float
roundf_inline(float x)
{
	uint32_t u;

	GET_FLOAT_WORD(u, x);
	SET_FLOAT_WORD(x, roundf_bits(u));
	return x;
}

#endif /* _LIBM_SRC_ROUND_BITS_H_ */
