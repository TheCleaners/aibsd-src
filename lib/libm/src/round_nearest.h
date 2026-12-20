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

#ifndef _LIBM_ROUND_NEAREST_H_
#define _LIBM_ROUND_NEAREST_H_

/*
 * Evaluate a long double function in round-to-nearest and restore the
 * caller's rounding mode.  For composite functions whose error terms
 * assume round-to-nearest: in the directed modes they would otherwise
 * drift by many ulps; this way every mode is within the
 * round-to-nearest bound plus one ulp, and the range ends follow the
 * caller's mode.
 *
 * The worker must be a __noinline function, so that its arithmetic
 * stays between the two mode changes; its result is stored (volatile)
 * before the caller's mode returns.
 */

#include <fenv.h>
#include <float.h>

#ifdef FE_TONEAREST
/*
 * The result r of a round-to-nearest evaluation, moved to the caller's
 * mode m where they differ at the ends of the range: an overflow to
 * infinity is the largest finite number in the modes that round toward
 * zero on its side, an underflow to zero the smallest subnormal in the
 * modes that round away from zero on its side.  True infinities and
 * zeros raise neither flag and stay.
 */
static __inline long double
__rn_to_mode(long double r, int m, int flags, long double max,
    long double tmin)
{

	if ((flags & FE_OVERFLOW) && __builtin_isinf(r)) {
		if (r > 0 && (m == FE_DOWNWARD || m == FE_TOWARDZERO))
			return max;
		if (r < 0 && (m == FE_UPWARD || m == FE_TOWARDZERO))
			return -max;
	}
	if ((flags & FE_UNDERFLOW) && r == 0) {
		if (!__builtin_signbit(r) && m == FE_UPWARD)
			return tmin;
		if (__builtin_signbit(r) && m == FE_DOWNWARD)
			return -tmin;
	}
	return r;
}

/* RN_WRAP for long double, RN_WRAP_DBL for double results */
#define	RN_WRAP(type, name, params, args)				\
	RN_WRAP_LIMITS(type, name, params, args, LDBL_MAX, LDBL_MIN, LDBL_TRUE_MIN)
#define	RN_WRAP_DBL(type, name, params, args)				\
	RN_WRAP_LIMITS(type, name, params, args, DBL_MAX, DBL_MIN, DBL_TRUE_MIN)

#define	RN_WRAP_LIMITS(type, name, params, args, max, nmin, tmin)	\
type									\
name params								\
{									\
	int __m = fegetround();						\
	fexcept_t __saved;						\
	volatile type __r;						\
	int __flags;							\
									\
	if (__m == FE_TONEAREST)					\
		return name##_rn args;					\
	fegetexceptflag(&__saved, FE_OVERFLOW | FE_UNDERFLOW);		\
	feclearexcept(FE_OVERFLOW | FE_UNDERFLOW);			\
	fesetround(FE_TONEAREST);					\
	__r = name##_rn args;						\
	fesetround(__m);						\
	__flags = fetestexcept(FE_OVERFLOW | FE_UNDERFLOW);		\
	fesetexceptflag(&__saved, FE_OVERFLOW | FE_UNDERFLOW);		\
	/* only what the result shows: no overflow for a finite one */	\
	if (!__builtin_isinf(__r))					\
		__flags &= ~FE_OVERFLOW;				\
	if (__builtin_isgreaterequal(__builtin_fabsl(__r), (nmin)))	\
		__flags &= ~FE_UNDERFLOW;				\
	feraiseexcept(__flags);						\
	return __rn_to_mode(__r, __m, __flags, max, tmin);		\
}
#else
#define	RN_WRAP_DBL(type, name, params, args)				\
	RN_WRAP(type, name, params, args)
#define	RN_WRAP(type, name, params, args)				\
type									\
name params								\
{									\
									\
	return name##_rn args;						\
}
#endif

#endif /* !_LIBM_ROUND_NEAREST_H_ */
