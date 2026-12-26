/*-
 * Copyright (c) 2005 David Schultz <das@FreeBSD.ORG>
 * All rights reserved.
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

#include "namespace.h"

#include <sys/cdefs.h>
#include <sys/types.h>
#include <fenv.h>
#include <limits.h>
#include <math.h>
#include <string.h>

#include "lrint_insn.h"

#ifndef stype
#ifdef __FreeBSD__
__FBSDID("$FreeBSD: head/lib/msun/src/s_lrint.c 140088 2005-01-11 23:12:55Z das $");
#else
__RCSID("$NetBSD: s_lrint.c,v 1.1 2017/05/06 18:03:24 christos Exp $");
#endif
#define stype		double
#define	roundit		rint
#define dtype		long
#define	fn		lrint
#endif

/*
 * What is far from the ends of the range fits in every rounding mode.
 *
 * C99 says we should not raise a spurious inexact exception when an
 * invalid exception is raised.  Unfortunately, the set of inputs
 * that overflows depends on the rounding mode when 'dtype' has more
 * significant bits than 'stype'.  Hence, we bend over backwards for the
 * sake of correctness near the ends.  The conversion may be a function
 * that knows no exceptions: look at the value, too.
 */
#define	DTYPE_MIN	(sizeof(dtype) == sizeof(int) ? INT_MIN : LLONG_MIN)
dtype
fn(stype x)
{
	fenv_t env;
	dtype d;

	if (LRINT_INSN(d, x))
		return d;

	if (isless(x, -(stype)(DTYPE_MIN / 2)) &&
	    isgreater(x, (stype)(DTYPE_MIN / 2)))
		return (dtype)roundit(x);

	feholdexcept(&env);
	x = roundit(x);
	if (isgreaterequal(x, (stype)DTYPE_MIN) &&
	    isless(x, -(stype)DTYPE_MIN)) {
		d = (dtype)x;
	} else {
		feclearexcept(FE_ALL_EXCEPT);
		feraiseexcept(FE_INVALID);
		d = signbit(x) ? (dtype)DTYPE_MIN : (dtype)~(dtype)DTYPE_MIN;
	}
	feupdateenv(&env);
	return (d);
}
