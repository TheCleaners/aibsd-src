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
 * x86-64: CORE-MATH float functions that gain from fused multiply-add
 * are built twice (Makefile, CORE_MATH_FMA): __cm_<name>_base for the
 * x86-64 baseline and __cm_<name>_fma for x86-64-v3, both hidden.  The
 * public name is an indirect function whose resolver picks the v3 build
 * where the processor and the system support it.  Without FMA the
 * compiler turns CORE-MATH's fused multiply-adds into calls to fma(3),
 * which costs a full powf a factor of five; both builds give the same,
 * correctly rounded results.
 *
 * The functions here are those whose v3 build was at least 15% faster
 * (ns per call, baseline -> v3, on a Zen 4 class processor; a call
 * costs at least about 3.9 ns in the loop measured): powf 9.3 -> 6.4,
 * asinpif 20.9 -> 3.9, exp10f 9.3 -> 3.9, coshf 7.5 -> 3.9,
 * tanpif 7.0 -> 3.9, lgammaf 10.8 -> 7.5, tgammaf 12.3 -> 8.8,
 * log2p1f 5.3 -> 3.9, atan2f 6.1 -> 4.7, erfcf 6.2 -> 4.8,
 * sincosf 4.8 -> 3.9, atan2pif 6.1 -> 4.9.  The rest gain less than
 * that, and acoshf, asinhf and log1pf lose 35-60%.
 *
 * The C23 double functions use fused multiply-add throughout and are
 * all here: acospi 269 -> 4.4, asinpi 45 -> 15, atanpi 78 -> 7.2,
 * atan2pi 540 -> 8.8, exp10 33 -> 3.2, exp10m1 380 -> 4.6,
 * exp2m1 256 -> 3.5, log10p1 369 -> 6.8, log2p1 370 -> 6.3,
 * rsqrt 61 -> 2.8.
 *
 * The resolvers run while the library is relocated (or, in a static
 * program, from the startup code): they use no relocated data and call
 * nothing but CPUID and XGETBV.  They are referenced from the
 * assembler only, hence __used.
 */

#include "../i387/x86_dispatch.h"

typedef float cm_f1_t(float);
typedef float cm_f2_t(float, float);
typedef void cm_sc_t(float, float *, float *);
typedef double cm_d1_t(double);
typedef double cm_d2_t(double, double);

#define	CM_DISPATCH(name, type)						\
type __cm_##name##_base, __cm_##name##_fma;				\
static type *name##_resolve(void) __used;				\
static type *								\
name##_resolve(void)							\
{									\
	return cm_have_v3() ? __cm_##name##_fma : __cm_##name##_base;	\
}									\
__ifunc(name, name##_resolve)

CM_DISPATCH(asinpif, cm_f1_t);
CM_DISPATCH(atan2f, cm_f2_t);
CM_DISPATCH(atan2pif, cm_f2_t);
CM_DISPATCH(coshf, cm_f1_t);
CM_DISPATCH(erfcf, cm_f1_t);
CM_DISPATCH(exp10f, cm_f1_t);
CM_DISPATCH(lgammaf, cm_f1_t);
CM_DISPATCH(log2p1f, cm_f1_t);
CM_DISPATCH(powf, cm_f2_t);
CM_DISPATCH(sincosf, cm_sc_t);
CM_DISPATCH(tanpif, cm_f1_t);
CM_DISPATCH(tgammaf, cm_f1_t);

/* The C23 double functions (Makefile, CORE_MATH_D_FMA): all of them. */
CM_DISPATCH(acospi, cm_d1_t);
CM_DISPATCH(asinpi, cm_d1_t);
CM_DISPATCH(atanpi, cm_d1_t);
CM_DISPATCH(atan2pi, cm_d2_t);
CM_DISPATCH(exp10, cm_d1_t);
CM_DISPATCH(exp10m1, cm_d1_t);
CM_DISPATCH(exp2m1, cm_d1_t);
CM_DISPATCH(log10p1, cm_d1_t);
CM_DISPATCH(log2p1, cm_d1_t);
CM_DISPATCH(rsqrt, cm_d1_t);

/* The _<name> symbols libm has always exported. */
__weak_alias(_atan2f, atan2f)
__weak_alias(_coshf, coshf)
__weak_alias(_sincosf, sincosf)
__weak_alias(_tanpif, tanpif)
