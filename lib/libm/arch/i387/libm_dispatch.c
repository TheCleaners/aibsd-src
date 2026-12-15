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
 * i386: double functions that must round correctly, built three times.
 *
 * The x87 unit evaluates in extended precision (the control word the
 * kernel gives a process, __INITIAL_NPXCW__, selects 64-bit
 * significands), so each double operation in C rounds twice, first to
 * 64 bits and then to 53 when stored.  Error-free transformations
 * (Dekker's product, two-sum) stop being exact, and the software fma
 * and CORE-MATH's double functions, which are built on them, return
 * wrong results: fma in about half the cases of tests/lib/libm/t_fma,
 * CORE-MATH by up to 4 ulps.
 *
 * __cm_<name>_fma (__fma_fma for fma itself)
 *		built for x86-64-v3 (fused multiply-add in hardware,
 *		SSE arithmetic), for processors that have it;
 * __cm_<name>_sse2	built with -msse2 -mfpmath=sse: double arithmetic in
 *		SSE registers rounds once, as on every other port;
 * __cm_<name>_base	the 486 build, called with the x87 precision control
 *		set to 53 bits.  Every operation then rounds once,
 *		except where its result falls in the subnormal range:
 *		the x87 exponent is wider, so the value is rounded to 53
 *		bits first and denormalized when stored.  That double
 *		rounding is the x87's, shared by any double arithmetic on
 *		such a processor (one without SSE2, the Pentium III and
 *		older); it can cost such results one ulp.  The wrapper
 *		that sets the precision is __cm_<name>_x87.
 *
 * All three are hidden; the public name is an indirect function whose
 * resolver picks the first the processor supports.  The resolvers run
 * while the library is relocated (or, in a static program, from the
 * startup code): they use no relocated data and call nothing but CPUID
 * and XGETBV.
 */

#include <sys/cdefs.h>

#include "x86_dispatch.h"

typedef double d1_t(double);
typedef double d2_t(double, double);
typedef double d3_t(double, double, double);

/* x87 control word: precision control (bits 8-9) 10 = 53 bits. */
#define	X87_PC_MASK	0x0300
#define	X87_PC_53	0x0200

#define	X87_PC53_ENTER(cw) do {						\
	unsigned short __n;						\
	__asm volatile("fnstcw %0" : "=m"(cw));				\
	__n = (unsigned short)(((cw) & ~X87_PC_MASK) | X87_PC_53);	\
	__asm volatile("fldcw %0" : : "m"(__n) : "memory");			\
} while (0)
/*
 * The result is stored to memory (and so denormalized if it is tiny)
 * while the precision is still 53 bits; it is exact after that.
 */
#define	X87_PC53_LEAVE(cw, r) do {					\
	volatile double __v = (r);					\
	(r) = __v;							\
	__asm volatile("fldcw %0" : : "m"(cw) : "memory");		\
} while (0)

#define	X87_PC53_LEAVE_F(cw, r) do {					\
	volatile float __v = (r);					\
	(r) = __v;							\
	__asm volatile("fldcw %0" : : "m"(cw) : "memory");		\
} while (0)

#define	DISPATCH1(name)							\
__dso_hidden d1_t __cm_##name##_fma, __cm_##name##_sse2,		\
    __cm_##name##_base, __cm_##name##_x87;				\
double									\
__cm_##name##_x87(double x)						\
{									\
	unsigned short cw;						\
	double r;							\
									\
	X87_PC53_ENTER(cw);						\
	r = __cm_##name##_base(x);						\
	X87_PC53_LEAVE(cw, r);						\
	return r;							\
}									\
static d1_t *name##_resolve(void) __used;				\
static d1_t *								\
name##_resolve(void)							\
{									\
	if (cm_have_fma())						\
		return __cm_##name##_fma;					\
	return cm_have_sse2() ? __cm_##name##_sse2 : __cm_##name##_x87;	\
}									\
__ifunc(name, name##_resolve)

#define	DISPATCH2(name)							\
__dso_hidden d2_t __cm_##name##_fma, __cm_##name##_sse2,		\
    __cm_##name##_base, __cm_##name##_x87;				\
double									\
__cm_##name##_x87(double x, double y)					\
{									\
	unsigned short cw;						\
	double r;							\
									\
	X87_PC53_ENTER(cw);						\
	r = __cm_##name##_base(x, y);					\
	X87_PC53_LEAVE(cw, r);						\
	return r;							\
}									\
static d2_t *name##_resolve(void) __used;				\
static d2_t *								\
name##_resolve(void)							\
{									\
	if (cm_have_fma())						\
		return __cm_##name##_fma;					\
	return cm_have_sse2() ? __cm_##name##_sse2 : __cm_##name##_x87;	\
}									\
__ifunc(name, name##_resolve)

/* fma(3): s_fma.c (_base, _sse2) and s_fma_hw.c (_fma). */
/* Hidden here makes them hidden in the library (the strictest wins). */
__dso_hidden d3_t __fma_fma, __fma_sse2, __fma_base, __fma_x87;
double
__fma_x87(double x, double y, double z)
{
	unsigned short cw;
	double r;

	X87_PC53_ENTER(cw);
	r = __fma_base(x, y, z);
	X87_PC53_LEAVE(cw, r);
	return r;
}
static d3_t *fma_resolve(void) __used;
static d3_t *
fma_resolve(void)
{
	if (cm_have_fma())
		return __fma_fma;
	return cm_have_sse2() ? __fma_sse2 : __fma_x87;
}
__ifunc(fma, fma_resolve);

/* The CORE-MATH C23 double functions (Makefile, CORE_MATH_D). */
DISPATCH1(acospi);
DISPATCH1(asinpi);
DISPATCH1(atanpi);
DISPATCH2(atan2pi);
DISPATCH1(exp10);
DISPATCH1(exp10m1);
DISPATCH1(exp2m1);
DISPATCH1(log10p1);
DISPATCH1(log2p1);
DISPATCH1(rsqrt);

/*
 * The CORE-MATH float functions (Makefile, CORE_MATH_F): x87, SSE2 and,
 * for those in CORE_MATH_FMA, x86-64-v3 builds.  At 53 bits they compute
 * in double as written, which fixes exp2f's rounding of x to a multiple
 * of 1/64; a few still round float arithmetic at 53 bits instead of 24,
 * so the x87 build can be one ulp off (log1pf, once in tens of
 * thousands of cases in tests/lib/libm/t_x87_tiers).
 */
typedef float f1_t(float);
typedef float f2_t(float, float);
typedef void sc_t(float, float *, float *);

#define	X87F(name, type, params, args)					\
__dso_hidden type __cm_##name##_base, __cm_##name##_x87;		\
float									\
__cm_##name##_x87 params						\
{									\
	unsigned short cw;						\
	float r;							\
									\
	X87_PC53_ENTER(cw);						\
	r = __cm_##name##_base args;					\
	X87_PC53_LEAVE_F(cw, r);					\
	return r;							\
}

#define	RESOLVE_FMA(name, type)						\
__dso_hidden type __cm_##name##_fma, __cm_##name##_sse2;		\
static type *name##_resolve(void) __used;				\
static type *								\
name##_resolve(void)							\
{									\
	if (cm_have_fma())						\
		return __cm_##name##_fma;				\
	return cm_have_sse2() ? __cm_##name##_sse2 : __cm_##name##_x87;	\
}									\
__ifunc(name, name##_resolve)

#define	RESOLVE(name, type)						\
__dso_hidden type __cm_##name##_sse2;					\
static type *name##_resolve(void) __used;				\
static type *								\
name##_resolve(void)							\
{									\
	return cm_have_sse2() ? __cm_##name##_sse2 : __cm_##name##_x87;	\
}									\
__ifunc(name, name##_resolve)

/* sincosf stores its results itself, at 53 bits. */
__dso_hidden sc_t __cm_sincosf_base, __cm_sincosf_x87;
void
__cm_sincosf_x87(float x, float *s, float *c)
{
	unsigned short cw;

	X87_PC53_ENTER(cw);
	__cm_sincosf_base(x, s, c);
	__asm volatile("fldcw %0" : : "m"(cw) : "memory");
}

X87F(acosf, f1_t, (float x), (x))
RESOLVE(acosf, f1_t);
X87F(acoshf, f1_t, (float x), (x))
RESOLVE(acoshf, f1_t);
X87F(asinf, f1_t, (float x), (x))
RESOLVE(asinf, f1_t);
X87F(asinhf, f1_t, (float x), (x))
RESOLVE(asinhf, f1_t);
X87F(atanf, f1_t, (float x), (x))
RESOLVE(atanf, f1_t);
X87F(atan2f, f2_t, (float x, float y), (x, y))
RESOLVE_FMA(atan2f, f2_t);
X87F(atanhf, f1_t, (float x), (x))
RESOLVE(atanhf, f1_t);
X87F(cbrtf, f1_t, (float x), (x))
RESOLVE(cbrtf, f1_t);
X87F(cosf, f1_t, (float x), (x))
RESOLVE(cosf, f1_t);
X87F(coshf, f1_t, (float x), (x))
RESOLVE_FMA(coshf, f1_t);
X87F(erff, f1_t, (float x), (x))
RESOLVE(erff, f1_t);
X87F(erfcf, f1_t, (float x), (x))
RESOLVE_FMA(erfcf, f1_t);
X87F(expf, f1_t, (float x), (x))
RESOLVE(expf, f1_t);
X87F(exp2f, f1_t, (float x), (x))
RESOLVE(exp2f, f1_t);
X87F(expm1f, f1_t, (float x), (x))
RESOLVE(expm1f, f1_t);
X87F(hypotf, f2_t, (float x, float y), (x, y))
RESOLVE(hypotf, f2_t);
X87F(lgammaf, f1_t, (float x), (x))
RESOLVE_FMA(lgammaf, f1_t);
X87F(logf, f1_t, (float x), (x))
RESOLVE(logf, f1_t);
X87F(log10f, f1_t, (float x), (x))
RESOLVE(log10f, f1_t);
X87F(log1pf, f1_t, (float x), (x))
RESOLVE(log1pf, f1_t);
X87F(log2f, f1_t, (float x), (x))
RESOLVE(log2f, f1_t);
X87F(powf, f2_t, (float x, float y), (x, y))
RESOLVE_FMA(powf, f2_t);
X87F(sinf, f1_t, (float x), (x))
RESOLVE(sinf, f1_t);
RESOLVE_FMA(sincosf, sc_t);
X87F(sinhf, f1_t, (float x), (x))
RESOLVE(sinhf, f1_t);
X87F(tanf, f1_t, (float x), (x))
RESOLVE(tanf, f1_t);
X87F(tanhf, f1_t, (float x), (x))
RESOLVE(tanhf, f1_t);
X87F(tgammaf, f1_t, (float x), (x))
RESOLVE_FMA(tgammaf, f1_t);
X87F(sinpif, f1_t, (float x), (x))
RESOLVE(sinpif, f1_t);
X87F(cospif, f1_t, (float x), (x))
RESOLVE(cospif, f1_t);
X87F(tanpif, f1_t, (float x), (x))
RESOLVE_FMA(tanpif, f1_t);
X87F(acospif, f1_t, (float x), (x))
RESOLVE(acospif, f1_t);
X87F(asinpif, f1_t, (float x), (x))
RESOLVE_FMA(asinpif, f1_t);
X87F(atanpif, f1_t, (float x), (x))
RESOLVE(atanpif, f1_t);
X87F(atan2pif, f2_t, (float x, float y), (x, y))
RESOLVE_FMA(atan2pif, f2_t);
X87F(exp10f, f1_t, (float x), (x))
RESOLVE_FMA(exp10f, f1_t);
X87F(exp10m1f, f1_t, (float x), (x))
RESOLVE(exp10m1f, f1_t);
X87F(exp2m1f, f1_t, (float x), (x))
RESOLVE(exp2m1f, f1_t);
X87F(log10p1f, f1_t, (float x), (x))
RESOLVE(log10p1f, f1_t);
X87F(log2p1f, f1_t, (float x), (x))
RESOLVE_FMA(log2p1f, f1_t);
X87F(rsqrtf, f1_t, (float x), (x))
RESOLVE(rsqrtf, f1_t);

/* The _<name> symbols libm has always exported, and C23's logp1f. */
__weak_alias(_acosf, acosf)
__weak_alias(_asinf, asinf)
__weak_alias(_atanf, atanf)
__weak_alias(_atan2f, atan2f)
__weak_alias(_cosf, cosf)
__weak_alias(_coshf, coshf)
__weak_alias(_expf, expf)
__weak_alias(_hypotf, hypotf)
__weak_alias(_logf, logf)
__weak_alias(_log10f, log10f)
__weak_alias(_log1pf, log1pf)
__weak_alias(_log2f, log2f)
__weak_alias(_sinf, sinf)
__weak_alias(_sincosf, sincosf)
__weak_alias(_sinhf, sinhf)
__weak_alias(_tanf, tanf)
__weak_alias(_sinpif, sinpif)
__weak_alias(_cospif, cospif)
__weak_alias(_tanpif, tanpif)
__weak_alias(logp1f, log1pf)
