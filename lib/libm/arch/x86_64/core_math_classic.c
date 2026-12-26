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
 * win: x87 instructions for most, msun's for the rest.  Those that lack
 * errno get it here.
 *
 * Measured on a Zen 4 processor, ns per call, old -> v3: acos 61 -> 5.0,
 * acosh 35 -> 4.1, asin 61 -> 5.2, asinh 33 -> 7.8, atan 50 -> 9.9,
 * atan2 56 -> 8.9, atanh 9.7 -> 6.8, cosh 17 -> 5.1, erf 28 -> 8.0,
 * erfc 28 -> 20, exp 13 -> 2.6, expm1 5.1 -> 3.2, lgamma 38 -> 9.9,
 * log 36 -> 3.3, log10 35 -> 3.8, log1p 22 -> 4.4, log2 35 -> 3.9,
 * pow 39 -> 12, sinh 9.6 -> 5.7, tgamma 63 -> 26.  cos and sin take 4.8
 * and sincos 9.2 for all arguments; the old ones took 2.3 to 3.4 up to
 * pi/4, 5.4 and 6.6 up to 3, 7.2 and 9.2 up to 1000 and more than 80 for
 * large ones.  CORE-MATH's cbrt, exp2, hypot, tan and tanh are slower
 * than ours, which are off by less than an ulp, and are not used.
 *
 * The Makefile compiles this file once for each function, with
 * CM_<name> defined: a static program gets the tables of those that it
 * calls, no others.
 *
 * Most functions are _<name>, with a weak <name>: programs have their own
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
#include "core_math_base.h"

typedef double cm_d1_t(double);
typedef double cm_d2_t(double, double);
typedef double cm_dr_t(double, int *);
typedef void cm_sc_t(double, double *, double *);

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

#ifdef CM_acosh
static double
__cm_acosh_base(double x)
{
	const double z = __ieee754_acosh(x);

	return __predict_false(x < 1) ? cm_domain(z) : z;
}
CM_DISPATCH(acosh, acosh, cm_d1_t);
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

#ifdef CM_asinh
/* s_asinh.c, renamed by the Makefile. */
cm_d1_t __cm_asinh_base __dso_hidden;
CM_DISPATCH(asinh, asinh, cm_d1_t);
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

#ifdef CM_atanh
static double
__cm_atanh_base(double x)
{
	const double z = __ieee754_atanh(x);

	if (__predict_false(fabs(x) >= 1))
		return fabs(x) == 1 ? cm_range(z) : cm_domain(z);
	return z;
}
CM_DISPATCH(atanh, atanh, cm_d1_t);
#endif

#ifdef CM_cos
CM_DISPATCH(cos, _cos, cm_d1_t);		/* s_cos.c */
__weak_alias(cos, _cos)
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

#ifdef CM_erf
/* s_erf.c, renamed by the Makefile. */
cm_d1_t __cm_erf_base __dso_hidden;
CM_DISPATCH(erf, erf, cm_d1_t);
#endif

#ifdef CM_erfc
/* s_erf.c, renamed by the Makefile. */
cm_d1_t __cm_erfc_base __dso_hidden;
CM_DISPATCH(erfc, erfc, cm_d1_t);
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

#ifdef CM_lgamma
static double
__cm_lgamma_base(double x, int *signgamp)
{
	const double z = __ieee754_lgamma_r(x, signgamp);

	/* A pole at zero and the negative integers, or an overflow. */
	return __predict_false(isinf(z)) && !isinf(x) ? cm_range(z) : z;
}
CM_DISPATCH(lgamma, lgamma_r, cm_dr_t);
__strong_alias(gamma_r, lgamma_r)

/*
 * One dispatch for each public name, none called from here: i386 calls a
 * hidden function without the PLT, which cannot reach an ifunc.
 */
static double
__cm_lgamma1_base(double x)
{

	return __cm_lgamma_base(x, &signgam);
}
CM_DISPATCH(lgamma1, lgamma, cm_d1_t);
__strong_alias(gamma, lgamma)

double
__cm_lgamma1_fma(double x)
{

	return __cm_lgamma_fma(x, &signgam);
}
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

#ifdef CM_sin
CM_DISPATCH(sin, _sin, cm_d1_t);		/* s_sin.c */
__weak_alias(sin, _sin)
#endif

#ifdef CM_sincos
CM_DISPATCH(sincos, _sincos, cm_sc_t);		/* s_sincos.c */
__weak_alias(sincos, _sincos)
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

#ifdef CM_tgamma
/* b_tgamma.c, renamed by the Makefile. */
cm_d1_t __cm_tgamma_base __dso_hidden;
CM_DISPATCH(tgamma, tgamma, cm_d1_t);
#endif
