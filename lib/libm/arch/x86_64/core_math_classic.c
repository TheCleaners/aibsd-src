/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * x86-64: the double functions that C has always had, where the
 * CORE-MATH versions (external/mit/core-math) are faster than ours.
 *
 * CORE-MATH uses fused multiply-add throughout, so its version, built
 * for x86-64-v3, is taken where the processor has that.  Elsewhere each
 * one would be a call of the software fma(3), and the older functions
 * win: x87 instructions for most, msun's for cosh, expm1, pow and sinh.
 * They lack errno, which is added here.
 *
 * Measured on a Zen 4 processor, ns per call, old -> v3: acos 61 -> 5.6,
 * asin 61 -> 5.6, atan 50 -> 10, atan2 56 -> 13, cosh 17 -> 5.8,
 * exp 13 -> 3.2, expm1 5.1 -> 4.0, log 36 -> 4.1, log10 35 -> 4.4,
 * log1p 22 -> 4.9, log2 35 -> 4.6, pow 39 -> 12, sinh 9.6 -> 5.7.
 * CORE-MATH's cbrt, cos, exp2, hypot, sin, tan and tanh are slower than
 * ours, which are off by less than an ulp, and are not used.
 *
 * The Makefile compiles this file once for each function, with
 * CM_<name> defined: a static program gets the tables of those that it
 * calls, no others.
 *
 * The functions are _<name>, with a weak <name>: programs have their own
 * log(), and a static one must link all the same.  The resolvers follow
 * the rules in core_math_fma.c.
 */

#include <sys/cdefs.h>

#include <errno.h>

#include "math.h"
#include "math_private.h"

/* core_math_fma.c has the check for the whole library. */
#define	CM_NO_RTLD_CHECK
#include "../i387/x86_dispatch.h"

typedef double cm_d1_t(double);
typedef double cm_d2_t(double, double);

#define	CM_DISPATCH(name, public, type)					\
type __cm_##name##_fma __dso_hidden;					\
static type *name##_resolve(void) __used;				\
static type *								\
name##_resolve(void)							\
{									\
	return cm_have_v3() ? __cm_##name##_fma : __cm_##name##_base;	\
}									\
__ifunc(public, name##_resolve)

/* The results for the baseline, with errno: */

/* x is outside the domain. */
static inline double __unused
cm_domain(double z)
{

	errno = EDOM;
	return z;
}

/* A pole, an overflow or an underflow. */
static inline double __unused
cm_range(double z)
{

	errno = ERANGE;
	return z;
}

/* log and its kin have a pole at "pole" and no value below it. */
static inline double __unused
cm_logarithm(double x, double pole, double z)
{

	if (__predict_false(x == pole))
		return cm_range(z);
	if (__predict_false(x < pole))
		return cm_domain(z);
	return z;
}

#ifdef CM_acos
static double
__cm_acos_base(double x)
{
	const double z = __ieee754_acos(x);

	return __predict_false(fabs(x) > 1) ? cm_domain(z) : z;
}
CM_DISPATCH(acos, _acos, cm_d1_t);
__weak_alias(acos, _acos)
#endif

#ifdef CM_asin
static double
__cm_asin_base(double x)
{
	const double z = __ieee754_asin(x);

	return __predict_false(fabs(x) > 1) ? cm_domain(z) : z;
}
CM_DISPATCH(asin, _asin, cm_d1_t);
__weak_alias(asin, _asin)
#endif

#ifdef CM_atan
static double
__cm_atan_base(double x)
{

	/* The same instruction as an atan of its own would use. */
	return __ieee754_atan2(x, 1);
}
CM_DISPATCH(atan, _atan, cm_d1_t);
__weak_alias(atan, _atan)
#endif

#ifdef CM_atan2
static double
__cm_atan2_base(double y, double x)
{

	return __ieee754_atan2(y, x);
}
CM_DISPATCH(atan2, _atan2, cm_d2_t);
__weak_alias(atan2, _atan2)
#endif

#ifdef CM_cosh
static double
__cm_cosh_base(double x)
{
	const double z = __ieee754_cosh(x);

	return __predict_false(isinf(z)) && !isinf(x) ? cm_range(z) : z;
}
CM_DISPATCH(cosh, _cosh, cm_d1_t);
__weak_alias(cosh, _cosh)
#endif

#ifdef CM_exp
static double
__cm_exp_base(double x)
{
	const double z = __ieee754_exp(x);

	if (__predict_false(isinf(z) || z == 0) && !isinf(x))
		return cm_range(z);
	return z;
}
CM_DISPATCH(exp, _exp, cm_d1_t);
__weak_alias(exp, _exp)
#endif

#ifdef CM_expm1
/* s_expm1.c, renamed by the Makefile. */
cm_d1_t __cm_expm1_base __dso_hidden;
CM_DISPATCH(expm1, expm1, cm_d1_t);
#endif

#ifdef CM_log
static double
__cm_log_base(double x)
{

	return cm_logarithm(x, 0, __ieee754_log(x));
}
CM_DISPATCH(log, _log, cm_d1_t);
__weak_alias(log, _log)
#endif

#ifdef CM_log10
static double
__cm_log10_base(double x)
{

	return cm_logarithm(x, 0, __ieee754_log10(x));
}
CM_DISPATCH(log10, _log10, cm_d1_t);
__weak_alias(log10, _log10)
#endif

#ifdef CM_log1p
cm_d1_t __log1p_x87 __dso_hidden;		/* s_log1p.S */

static double
__cm_log1p_base(double x)
{

	return cm_logarithm(x, -1, __log1p_x87(x));
}
CM_DISPATCH(log1p, _log1p, cm_d1_t);
__weak_alias(log1p, _log1p)
__weak_alias(logp1, _log1p)
#endif

#ifdef CM_log2
static double
__cm_log2_base(double x)
{

	return cm_logarithm(x, 0, __ieee754_log2(x));
}
CM_DISPATCH(log2, _log2, cm_d1_t);
__weak_alias(log2, _log2)
#endif

#ifdef CM_pow
static double
__cm_pow_base(double x, double y)
{
	const double z = __ieee754_pow(x, y);

	if (__predict_true(isnormal(z)) || !isfinite(x) || !isfinite(y))
		return z;
	if (isnan(z))
		return cm_domain(z);
	if (isinf(z) || (z == 0 && x != 0))
		return cm_range(z);
	return z;
}
CM_DISPATCH(pow, pow, cm_d2_t);
#endif

#ifdef CM_sinh
static double
__cm_sinh_base(double x)
{
	const double z = __ieee754_sinh(x);

	return __predict_false(isinf(z)) && !isinf(x) ? cm_range(z) : z;
}
CM_DISPATCH(sinh, _sinh, cm_d1_t);
__weak_alias(sinh, _sinh)
#endif
