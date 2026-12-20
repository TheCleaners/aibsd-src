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
 * C23 7.12.6.10: llogb, ilogb with a long result.  ilogb already
 * raises "invalid" for zero, infinity and NaN; its two special
 * results map to FP_LLOGB0 and FP_LLOGBNAN (LONG_MAX, which is also
 * the result for infinity).
 */

#include <sys/cdefs.h>

#include <limits.h>
#include <math.h>

#ifndef __HAVE_LONG_DOUBLE
__weak_alias(llogbl, llogb)
#endif

#define	LLOGB(T, SUF)							\
long									\
llogb##SUF(T x)								\
{									\
	int e;								\
									\
	if (isinf(x)) {							\
		(void)ilogb##SUF(x);	/* invalid, as ilogb */		\
		return LONG_MAX;					\
	}								\
	e = ilogb##SUF(x);						\
	if (e == FP_ILOGB0)						\
		return FP_LLOGB0;					\
	if (e == FP_ILOGBNAN)						\
		return FP_LLOGBNAN;					\
	return e;							\
}

LLOGB(double, )
LLOGB(float, f)
#ifdef __HAVE_LONG_DOUBLE
LLOGB(long double, l)
#endif
