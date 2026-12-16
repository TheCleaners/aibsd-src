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
 * C23 7.12.14: the narrowing operations fadd, fsub, fmul, fdiv, ffma,
 * fsqrt (double to float) and their l forms (long double to float and
 * to double).  The result is the exact one rounded once to the
 * narrower type.
 *
 * Rounding to odd: the operation runs in the wider type rounding
 * toward zero, and an inexact result gets its last bit set.  The
 * wider type has at least two more bits than the narrower one, so the
 * conversion that follows, in the caller's rounding mode, rounds as
 * the exact value would; the set bit stands in for everything below
 * it, so no tie can be invented or lost; inexact, underflow and
 * overflow come from the conversion.  An exact wide result is
 * computed again in the caller's mode, which gives an exact zero its
 * sign (-0 rounding downward) and raises "invalid" or "divide by
 * zero" where due.  On i386 the double operations
 * run in the x87 at 64-bit precision and are rounded again when
 * stored, both times toward zero, which is the same as once.
 */

#include <sys/cdefs.h>

#include <fenv.h>
#include <math.h>

#include "fpbits.h"

#define	ODD(W, S)							\
static inline W								\
odd##S(W r)								\
{									\
	struct fpb b;							\
									\
	fpb_get_##S(&r, &b);						\
	b.fl |= 1;							\
	fpb_put_##S(&r, &b);						\
	return r;							\
}

#define	NARROW(N, W, S, NAME, ARGS, EXPR)				\
N									\
NAME ARGS								\
{									\
	fenv_t env;							\
	volatile W r;							\
	volatile N n;							\
	int ex;								\
									\
	feholdexcept(&env);						\
	fesetround(FE_TOWARDZERO);					\
	r = EXPR;							\
	ex = fetestexcept(FE_INEXACT);					\
	fesetenv(&env);							\
	if (ex)								\
		r = odd##S(r);						\
	else								\
		r = EXPR;	/* exact: again, in the caller's mode */\
	n = r;								\
	return n;							\
}

/* volatile operands: the two evaluations must both happen. */
#define	FAMILY(N, W, S, P, L, FMA, SQRT)				\
NARROW(N, W, S, P##add##L, (volatile W x, volatile W y), x + y)		\
NARROW(N, W, S, P##sub##L, (volatile W x, volatile W y), x - y)		\
NARROW(N, W, S, P##mul##L, (volatile W x, volatile W y), x * y)		\
NARROW(N, W, S, P##div##L, (volatile W x, volatile W y), x / y)		\
NARROW(N, W, S, P##fma##L, (volatile W x, volatile W y, volatile W z),	\
    FMA(x, y, z))							\
NARROW(N, W, S, P##sqrt##L, (volatile W x), SQRT(x))

ODD(double, d)
FAMILY(float, double, d, f, , fma, sqrt)

#ifdef __HAVE_LONG_DOUBLE
ODD(long double, l)
FAMILY(float, long double, l, f, l, fmal, sqrtl)
FAMILY(double, long double, l, d, l, fmal, sqrtl)
#else
/* long double is double: the f..l forms are the f ones, d..l exact. */
__weak_alias(faddl, fadd)
__weak_alias(fsubl, fsub)
__weak_alias(fmull, fmul)
__weak_alias(fdivl, fdiv)
__weak_alias(ffmal, ffma)
__weak_alias(fsqrtl, fsqrt)

double daddl(long double x, long double y) { return x + y; }
double dsubl(long double x, long double y) { return x - y; }
double dmull(long double x, long double y) { return x * y; }
double ddivl(long double x, long double y) { return x / y; }
double dfmal(long double x, long double y, long double z)
{
	return fma(x, y, z);
}
double dsqrtl(long double x) { return sqrt(x); }
#endif
