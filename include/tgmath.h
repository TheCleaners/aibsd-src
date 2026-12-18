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
 * <tgmath.h>, C23 7.27: type-generic macros for the <math.h> and
 * <complex.h> functions.  The compilers' own copies of this header are
 * not installed (GCC) or replaced by this one (clang's resource
 * directory), since which functions exist is libm's business.
 *
 * Each macro picks its function with _Generic on __tg_t(x), a zero of
 * the type the argument selects: integers count as double (7.27p7),
 * and for two or three generic arguments the sum of their zeros has
 * the type the usual arithmetic conversions give, complex if any
 * argument is.  An argument appears once in an evaluated position and
 * once more in the unevaluated selector, so nested calls grow the
 * expansion only twofold per level.  A complex argument to a
 * real-only macro has no match and does not compile.
 */

#ifndef _TGMATH_H_
#define	_TGMATH_H_

#include <math.h>
#include <complex.h>

#ifndef __cplusplus	/* C++ has <cmath> overloads and its own header */

#define	__tg_t(x)	_Generic((x),					\
	float:			0.0F,					\
	long double:		0.0L,					\
	float _Complex:		(float _Complex)0,			\
	double _Complex:	(double _Complex)0,			\
	long double _Complex:	(long double _Complex)0,		\
	default:		0.0)
#define	__tg_t2(x, y)		(__tg_t(x) + __tg_t(y))
#define	__tg_t3(x, y, z)	(__tg_t(x) + __tg_t(y) + __tg_t(z))

/* real-only functions */
#define	__TG_R(t, fn)	_Generic((t),					\
	float: fn##f, double: fn, long double: fn##l)
/* functions with a c-prefixed <complex.h> counterpart */
#define	__TG_RC(t, fn, cfn)	_Generic((t),				\
	float: fn##f, double: fn, long double: fn##l,			\
	float _Complex: cfn##f, double _Complex: cfn,			\
	long double _Complex: cfn##l)
/* <complex.h>-only functions; a real argument is a complex one */
#define	__TG_C(t, cfn)	__TG_RC(t, cfn, cfn)

#define	__TG_R1(fn, x)		__TG_R(__tg_t(x), fn)(x)
#define	__TG_R2(fn, x, y)	__TG_R(__tg_t2(x, y), fn)((x), (y))
#define	__TG_RC1(fn, x)		__TG_RC(__tg_t(x), fn, c##fn)(x)

/* 7.27p8: functions with a c-prefixed counterpart in <complex.h> */
#define	acos(x)		__TG_RC1(acos, x)
#define	asin(x)		__TG_RC1(asin, x)
#define	atan(x)		__TG_RC1(atan, x)
#define	acosh(x)	__TG_RC1(acosh, x)
#define	asinh(x)	__TG_RC1(asinh, x)
#define	atanh(x)	__TG_RC1(atanh, x)
#define	cos(x)		__TG_RC1(cos, x)
#define	sin(x)		__TG_RC1(sin, x)
#define	tan(x)		__TG_RC1(tan, x)
#define	cosh(x)		__TG_RC1(cosh, x)
#define	sinh(x)		__TG_RC1(sinh, x)
#define	tanh(x)		__TG_RC1(tanh, x)
#define	exp(x)		__TG_RC1(exp, x)
#define	log(x)		__TG_RC1(log, x)
#define	pow(x, y)	__TG_RC(__tg_t2(x, y), pow, cpow)((x), (y))
#define	sqrt(x)		__TG_RC1(sqrt, x)
/* the conversion made explicit: clang warns of fabs on an integer */
#define	fabs(x)		__TG_RC(__tg_t(x), fabs, cabs)((__typeof__(__tg_t(x)))(x))

/* real-only functions, one generic parameter */
#define	cbrt(x)		__TG_R1(cbrt, x)
#define	ceil(x)		__TG_R1(ceil, x)
#define	erf(x)		__TG_R1(erf, x)
#define	erfc(x)		__TG_R1(erfc, x)
#define	exp2(x)		__TG_R1(exp2, x)
#define	expm1(x)	__TG_R1(expm1, x)
#define	floor(x)	__TG_R1(floor, x)
#define	ilogb(x)	__TG_R1(ilogb, x)
#define	lgamma(x)	__TG_R1(lgamma, x)
#define	llrint(x)	__TG_R1(llrint, x)
#define	llround(x)	__TG_R1(llround, x)
#define	log10(x)	__TG_R1(log10, x)
#define	log1p(x)	__TG_R1(log1p, x)
#define	log2(x)		__TG_R1(log2, x)
#define	logb(x)		__TG_R1(logb, x)
#define	lrint(x)	__TG_R1(lrint, x)
#define	lround(x)	__TG_R1(lround, x)
#define	nearbyint(x)	__TG_R1(nearbyint, x)
#define	rint(x)		__TG_R1(rint, x)
#define	round(x)	__TG_R1(round, x)
#define	tgamma(x)	__TG_R1(tgamma, x)
#define	trunc(x)	__TG_R1(trunc, x)

/* real-only, two or three generic parameters */
#define	atan2(x, y)	__TG_R2(atan2, x, y)
#define	copysign(x, y)	__TG_R2(copysign, x, y)
#define	fdim(x, y)	__TG_R2(fdim, x, y)
#define	fmax(x, y)	__TG_R2(fmax, x, y)
#define	fmin(x, y)	__TG_R2(fmin, x, y)
#define	fmod(x, y)	__TG_R2(fmod, x, y)
#define	hypot(x, y)	__TG_R2(hypot, x, y)
#define	nextafter(x, y)	__TG_R2(nextafter, x, y)
#define	remainder(x, y)	__TG_R2(remainder, x, y)
#define	remquo(x, y, q)	__TG_R(__tg_t2(x, y), remquo)((x), (y), (q))
#define	fma(x, y, z)	__TG_R(__tg_t3(x, y, z), fma)((x), (y), (z))

/* real-only, the first parameter generic */
#define	frexp(x, e)	__TG_R(__tg_t(x), frexp)((x), (e))
#define	ldexp(x, e)	__TG_R(__tg_t(x), ldexp)((x), (e))
#define	nexttoward(x, y) __TG_R(__tg_t(x), nexttoward)((x), (y))
#define	scalbn(x, n)	__TG_R(__tg_t(x), scalbn)((x), (n))
#define	scalbln(x, n)	__TG_R(__tg_t(x), scalbln)((x), (n))

/* <complex.h>-only */
#define	carg(z)		__TG_C(__tg_t(z), carg)(z)
#define	cimag(z)	__TG_C(__tg_t(z), cimag)(z)
#define	conj(z)		__TG_C(__tg_t(z), conj)(z)
#define	cproj(z)	__TG_C(__tg_t(z), cproj)(z)
#define	creal(z)	__TG_C(__tg_t(z), creal)(z)

#if (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L) || \
    defined(_ISOC23_SOURCE) || defined(_NETBSD_SOURCE)
/* C23 additions */
#define	acospi(x)	__TG_R1(acospi, x)
#define	asinpi(x)	__TG_R1(asinpi, x)
#define	atanpi(x)	__TG_R1(atanpi, x)
#define	cospi(x)	__TG_R1(cospi, x)
#define	sinpi(x)	__TG_R1(sinpi, x)
#define	tanpi(x)	__TG_R1(tanpi, x)
#define	exp10(x)	__TG_R1(exp10, x)
#define	exp10m1(x)	__TG_R1(exp10m1, x)
#define	exp2m1(x)	__TG_R1(exp2m1, x)
#define	log10p1(x)	__TG_R1(log10p1, x)
#define	log2p1(x)	__TG_R1(log2p1, x)
#define	logp1(x)	__TG_R1(logp1, x)
#define	rsqrt(x)	__TG_R1(rsqrt, x)
#define	roundeven(x)	__TG_R1(roundeven, x)
#define	nextup(x)	__TG_R1(nextup, x)
#define	nextdown(x)	__TG_R1(nextdown, x)
#define	llogb(x)	__TG_R1(llogb, x)
#define	compoundn(x, n)	__TG_R(__tg_t(x), compoundn)((x), (n))
#define	pown(x, n)	__TG_R(__tg_t(x), pown)((x), (n))
#define	rootn(x, n)	__TG_R(__tg_t(x), rootn)((x), (n))

#define	atan2pi(x, y)	__TG_R2(atan2pi, x, y)
#define	powr(x, y)	__TG_R2(powr, x, y)
#define	fmaximum(x, y)	__TG_R2(fmaximum, x, y)
#define	fminimum(x, y)	__TG_R2(fminimum, x, y)
#define	fmaximum_mag(x, y)	__TG_R2(fmaximum_mag, x, y)
#define	fminimum_mag(x, y)	__TG_R2(fminimum_mag, x, y)
#define	fmaximum_num(x, y)	__TG_R2(fmaximum_num, x, y)
#define	fminimum_num(x, y)	__TG_R2(fminimum_num, x, y)
#define	fmaximum_mag_num(x, y)	__TG_R2(fmaximum_mag_num, x, y)
#define	fminimum_mag_num(x, y)	__TG_R2(fminimum_mag_num, x, y)

#define	fromfp(x, r, w)	__TG_R(__tg_t(x), fromfp)((x), (r), (w))
#define	fromfpx(x, r, w) __TG_R(__tg_t(x), fromfpx)((x), (r), (w))
#define	ufromfp(x, r, w) __TG_R(__tg_t(x), ufromfp)((x), (r), (w))
#define	ufromfpx(x, r, w) __TG_R(__tg_t(x), ufromfpx)((x), (r), (w))

/*
 * 7.27p11: the functions that round to a narrower type.  The f-prefix
 * macros take the long double function if any argument is long
 * double, else the double one; the d-prefix ones always the long
 * double one.
 */
#define	__TG_N(t, fn)	_Generic((t), long double: fn##l, default: fn)
#define	fadd(x, y)	__TG_N(__tg_t2(x, y), fadd)((x), (y))
#define	fsub(x, y)	__TG_N(__tg_t2(x, y), fsub)((x), (y))
#define	fmul(x, y)	__TG_N(__tg_t2(x, y), fmul)((x), (y))
#define	fdiv(x, y)	__TG_N(__tg_t2(x, y), fdiv)((x), (y))
#define	ffma(x, y, z)	__TG_N(__tg_t3(x, y, z), ffma)((x), (y), (z))
#define	fsqrt(x)	__TG_N(__tg_t(x), fsqrt)(x)
#define	dadd(x, y)	daddl((x), (y))
#define	dsub(x, y)	dsubl((x), (y))
#define	dmul(x, y)	dmull((x), (y))
#define	ddiv(x, y)	ddivl((x), (y))
#define	dfma(x, y, z)	dfmal((x), (y), (z))
#define	dsqrt(x)	dsqrtl(x)
#endif /* C23 */

#endif /* !__cplusplus */

#endif /* !_TGMATH_H_ */
