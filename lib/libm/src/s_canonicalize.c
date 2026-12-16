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
 * C23 7.12.11.7, F.10.8.7: canonicalize; the helpers behind the
 * iscanonical and (for compilers without __builtin_issignaling)
 * issignaling macros.
 *
 * Every float, double and binary128 encoding is canonical.  The 80-bit
 * extended format has an explicit integer bit: a pseudo-denormal is
 * stored as the same number with its canonical encoding; an unnormal,
 * pseudo-infinity or pseudo-NaN encodes no value, so canonicalize
 * leaves *cx alone and returns nonzero.  A signaling NaN becomes the
 * quiet NaN with the same payload and raises "invalid".
 */

#include <sys/cdefs.h>

#include <fenv.h>
#include <math.h>

#include "fpbits.h"

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(canonicalizel, canonicalize)
__weak_alias(__issignalingl, __issignalingd)
#endif

#define	CANON(T, S, SUF)						\
int									\
canonicalize##SUF(T *cx, const T *x)					\
{									\
	struct fpb b;							\
									\
	if (fpb_get_##S(x, &b) == FPB_UNSUPPORTED)			\
		return 1;						\
	if (fpb_isnan(&b, S) && !fpb_isquiet(&b, S)) {			\
		fpb_fsetbit(&b, FPB_FRAC_##S - 1, 1);			\
		feraiseexcept(FE_INVALID);				\
	}								\
	fpb_put_##S(cx, &b);						\
	return 0;							\
}									\
									\
int									\
__issignaling##S(T x)							\
{									\
	struct fpb b;							\
									\
	return fpb_get_##S(&x, &b) != FPB_UNSUPPORTED &&		\
	    fpb_isnan(&b, S) && !fpb_isquiet(&b, S);			\
}

CANON(double, d, )
CANON(float, f, f)
#ifdef __HAVE_LONG_DOUBLE
CANON(long double, l, l)
#endif

int
__iscanonicall(long double x)
{
#ifdef __HAVE_LONG_DOUBLE
	struct fpb b;

	return fpb_get_l(&x, &b) == FPB_CANON;
#else
	return 1;
#endif
}
