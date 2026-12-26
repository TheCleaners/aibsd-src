/*	$NetBSD: math.h,v 1.72 2024/09/09 15:06:29 riastradh Exp $	*/

/*
 * ====================================================
 * Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
 *
 * Developed at SunPro, a Sun Microsystems, Inc. business.
 * Permission to use, copy, modify, and distribute this
 * software is freely granted, provided that this notice
 * is preserved.
 * ====================================================
 */

/*
 * @(#)fdlibm.h 5.1 93/09/24
 */

#ifndef _MATH_H_
#define _MATH_H_

#include <sys/cdefs.h>
#include <sys/featuretest.h>

union __float_u {
	unsigned char __dummy[sizeof(float)];
	float __val;
};

union __double_u {
	unsigned char __dummy[sizeof(double)];
	double __val;
};

union __long_double_u {
	unsigned char __dummy[sizeof(long double)];
	long double __val;
};

#include <machine/math.h>		/* may use __float_u, __double_u,
					   or __long_double_u */
#if defined(_NETBSD_SOURCE)
#include <limits.h>
#endif

#if (!defined(_ANSI_SOURCE) && !defined(_POSIX_C_SOURCE) && \
    !defined(_XOPEN_SOURCE)) || ((_POSIX_C_SOURCE - 0) >= 200809L || \
     defined(_ISOC99_SOURCE) || (__STDC_VERSION__ - 0) >= 199901L || \
     (__cplusplus - 0) >= 201103L || defined(_NETBSD_SOURCE))
#define __MATH_C99_FEATURES
#endif

#ifdef __MATH_C99_FEATURES
#  if defined(__FLT_EVAL_METHOD__) && (__FLT_EVAL_METHOD__ - 0) == 0
typedef double double_t;
typedef float float_t;
#  elif (__FLT_EVAL_METHOD__ - 0) == 1
typedef double double_t;
typedef double float_t;
#  elif (__FLT_EVAL_METHOD__ - 0) == 2
typedef long double double_t;
typedef long double float_t;
#  endif
#endif

#ifdef __HAVE_LONG_DOUBLE
#define	__fpmacro_unary_floating(__name, __arg0)			\
	/* LINTED */							\
	((sizeof (__arg0) == sizeof (float))				\
	?	__ ## __name ## f (__arg0)				\
	: (sizeof (__arg0) == sizeof (double))				\
	?	__ ## __name ## d (__arg0)				\
	:	__ ## __name ## l (__arg0))
#else
#define	__fpmacro_unary_floating(__name, __arg0)			\
	/* LINTED */							\
	((sizeof (__arg0) == sizeof (float))				\
	?	__ ## __name ## f (__arg0)				\
	:	__ ## __name ## d (__arg0))
#endif /* __HAVE_LONG_DOUBLE */

/*
 * ANSI/POSIX
 */
/* 7.12#3 HUGE_VAL, HUGELF, HUGE_VALL */
#if __GNUC_PREREQ__(3, 3)
#define HUGE_VAL	__builtin_huge_val()
#else
extern const union __double_u __infinity;
#define HUGE_VAL	__infinity.__val
#endif

/*
 * ISO C99
 */
#if defined(__MATH_C99_FEATURES) || \
    (_POSIX_C_SOURCE - 0) >= 200112L || (_XOPEN_SOURCE  - 0) >= 600
/* 7.12#3 HUGE_VAL, HUGELF, HUGE_VALL */
#if __GNUC_PREREQ__(3, 3)
#define	HUGE_VALF	__builtin_huge_valf()
#define	HUGE_VALL	__builtin_huge_vall()
#else
extern const union __float_u __infinityf;
#define	HUGE_VALF	__infinityf.__val

extern const union __long_double_u __infinityl;
#define	HUGE_VALL	__infinityl.__val
#endif

/* 7.12#4 INFINITY, also in C23's <float.h> */
#undef INFINITY
#if defined(__INFINITY)
#define	INFINITY	__INFINITY	/* float constant which overflows */
#elif __GNUC_PREREQ__(3, 3)
#define	INFINITY	__builtin_inff()
#else
#define	INFINITY	HUGE_VALF	/* positive infinity */
#endif /* __INFINITY */

/* 7.12#5 NAN: a quiet NaN, if supported; also in C23's <float.h> */
#undef NAN
#ifdef __HAVE_NANF
#if __GNUC_PREREQ__(3,3)
#define	NAN	__builtin_nanf("")
#else
extern const union __float_u __nanf;
#define	NAN		__nanf.__val
#endif
#endif /* __HAVE_NANF */

/* 7.12#6 number classification macros */
#define	FP_INFINITE	0x00
#define	FP_NAN		0x01
#define	FP_NORMAL	0x02
#define	FP_SUBNORMAL	0x03
#define	FP_ZERO		0x04
/* NetBSD extensions */
#define	_FP_LOMD	0x80		/* range for machine-specific classes */
#define	_FP_HIMD	0xff

/* 7.12#7 fast fma(3) feature test macros */
#if __GNUC_PREREQ__(4, 4)
#  ifdef __FP_FAST_FMA
#    define	FP_FAST_FMA	1
#  endif
#  ifdef __FP_FAST_FMAF
#    define	FP_FAST_FMAF	1
#  endif
#  ifdef __FP_FAST_FMAL
#    define	FP_FAST_FMAL	1
#  endif
#endif

/* 7.12#8 ilogb exceptional input result value macros */
#define	FP_ILOGB0	(-__INT_MAX__ - 1)	/* INT_MIN, without <limits.h> */
#define	FP_ILOGBNAN	__INT_MAX__

/* 7.12#9 error handling (__math_errhandling from machine/math.h) */
#define	MATH_ERRNO		1
#define	MATH_ERREXCEPT		2
#ifdef __vax__			/* XXX !__HAVE_FENV */
#define	math_errhandling	MATH_ERRNO
#else
#define	math_errhandling	MATH_ERREXCEPT
#endif

#endif /* C99 || _XOPEN_SOURCE >= 600 */

/*
 * Mathematical constants (XSI; POSIX.1-2024 adds names and the long
 * double forms, but keeps them XSI).
 * Where FLT_EVAL_METHOD is 2 (x87), a bare decimal constant would be
 * evaluated in long double, so each double constant is cast to drop
 * the excess precision.  The digits suffice for binary128 and round
 * correctly, directly or by way of binary80, in every long double
 * format.
 */
#if defined(_XOPEN_SOURCE) || defined(_NETBSD_SOURCE)
#define	M_E		((double)2.718281828459045235360287471352662497757)
#define	M_EGAMMA	((double)0.5772156649015328606065120900824024310422)
#define	M_LOG2E		((double)1.442695040888963407359924681001892137427)
#define	M_LOG10E	((double)0.4342944819032518276511289189166050822944)
#define	M_LN2		((double)0.6931471805599453094172321214581765680755)
#define	M_LN10		((double)2.302585092994045684017991454684364207601)
#define	M_PHI		((double)1.618033988749894848204586834365638117720)
#define	M_PI		((double)3.141592653589793238462643383279502884197)
#define	M_PI_2		((double)1.570796326794896619231321691639751442099)
#define	M_PI_4		((double)0.7853981633974483096156608458198757210493)
#define	M_1_PI		((double)0.3183098861837906715377675267450287240689)
#define	M_1_SQRTPI	((double)0.5641895835477562869480794515607725858441)
#define	M_2_PI		((double)0.6366197723675813430755350534900574481378)
#define	M_2_SQRTPI	((double)1.128379167095512573896158903121545171688)
#define	M_SQRT2		((double)1.414213562373095048801688724209698078570)
#define	M_SQRT3		((double)1.732050807568877293527446341505872366943)
#define	M_SQRT1_2	((double)0.7071067811865475244008443621048490392848)
#define	M_SQRT1_3	((double)0.5773502691896257645091487805019574556476)

#define	M_El		2.718281828459045235360287471352662497757L
#define	M_EGAMMAl	0.5772156649015328606065120900824024310422L
#define	M_LOG2El	1.442695040888963407359924681001892137427L
#define	M_LOG10El	0.4342944819032518276511289189166050822944L
#define	M_LN2l		0.6931471805599453094172321214581765680755L
#define	M_LN10l		2.302585092994045684017991454684364207601L
#define	M_PHIl		1.618033988749894848204586834365638117720L
#define	M_PIl		3.141592653589793238462643383279502884197L
#define	M_PI_2l		1.570796326794896619231321691639751442099L
#define	M_PI_4l		0.7853981633974483096156608458198757210493L
#define	M_1_PIl		0.3183098861837906715377675267450287240689L
#define	M_1_SQRTPIl	0.5641895835477562869480794515607725858441L
#define	M_2_PIl		0.6366197723675813430755350534900574481378L
#define	M_2_SQRTPIl	1.128379167095512573896158903121545171688L
#define	M_SQRT2l	1.414213562373095048801688724209698078570L
#define	M_SQRT3l	1.732050807568877293527446341505872366943L
#define	M_SQRT1_2l	0.7071067811865475244008443621048490392848L
#define	M_SQRT1_3l	0.5773502691896257645091487805019574556476L
#endif

/*
 * XOPEN/SVID
 */
#if defined(_XOPEN_SOURCE) || defined(_NETBSD_SOURCE)
extern int signgam;
#endif /* _XOPEN_SOURCE || _NETBSD_SOURCE */
#if defined(_NETBSD_SOURCE) || \
    (defined(_XOPEN_SOURCE) && (_XOPEN_SOURCE - 0) < 800)	/* removed in Issue 8 */
#define	MAXFLOAT	((float)3.40282346638528860e+38)
#endif

#if defined(_NETBSD_SOURCE)
enum fdversion {fdlibm_ieee = -1, fdlibm_svid, fdlibm_xopen, fdlibm_posix};

#define _LIB_VERSION_TYPE enum fdversion
#define _LIB_VERSION _fdlib_version

/* if global variable _LIB_VERSION is not desirable, one may
 * change the following to be a constant by:
 *	#define _LIB_VERSION_TYPE const enum version
 * In that case, after one initializes the value _LIB_VERSION (see
 * s_lib_version.c) during compile time, it cannot be modified
 * in the middle of a program
 */
extern  _LIB_VERSION_TYPE  _LIB_VERSION;

#define _IEEE_  fdlibm_ieee
#define _SVID_  fdlibm_svid
#define _XOPEN_ fdlibm_xopen
#define _POSIX_ fdlibm_posix

#ifndef __cplusplus
struct exception {
	int type;
	const char *name;
	double arg1;
	double arg2;
	double retval;
};
#endif

#define	HUGE		MAXFLOAT

/*
 * set X_TLOSS = pi*2**52, which is possibly defined in <values.h>
 * (one may replace the following line by "#include <values.h>")
 */

#define X_TLOSS		1.41484755040568800000e+16

#define	DOMAIN		1
#define	SING		2
#define	OVERFLOW	3
#define	UNDERFLOW	4
#define	TLOSS		5
#define	PLOSS		6

#endif /* _NETBSD_SOURCE */

__BEGIN_DECLS
/*
 * ANSI/POSIX
 */
double	acos(double);
double	asin(double);
double	atan(double);
double	atan2(double, double);
double	cos(double);
double	sin(double);
double	tan(double);

double	cosh(double);
double	sinh(double);
double	tanh(double);

double	exp(double);
double	exp2(double);
double	frexp(double, int *);
double	ldexp(double, int);
double	log(double);
double	log2(double);
double	log10(double);
double	modf(double, double *);

double	pow(double, double);
double	sqrt(double);

double	ceil(double);
double	fabs(double);
double	floor(double);
double	fmod(double, double);

#if defined(__MATH_C99_FEATURES) || defined(_XOPEN_SOURCE)
double	erf(double);
double	erfc(double);
double	hypot(double, double);
#endif

#if defined(_NETBSD_SOURCE) || \
    (defined(_XOPEN_SOURCE) && (_XOPEN_SOURCE - 0) < 600)
int	finite(double);		/* never POSIX; gamma() removed in Issue 6 */
double	gamma(double);
#endif
#if defined(_XOPEN_SOURCE) || defined(_NETBSD_SOURCE)
double	j0(double);
double	j1(double);
double	jn(int, double);
double	y0(double);
double	y1(double);
double	yn(int, double);

#if ((_XOPEN_SOURCE - 0) >= 500 && (_XOPEN_SOURCE - 0) < 700) || \
    defined(_NETBSD_SOURCE)
double	scalb(double, double);	/* removed in Issue 7 */
#endif
#endif /* _XOPEN_SOURCE || _NETBSD_SOURCE */

/*
 * ISO C99
 */
#if defined(__MATH_C99_FEATURES) || (_XOPEN_SOURCE - 0) >= 500
double	acosh(double);
double	asinh(double);
double	atanh(double);
double	cbrt(double);
double	expm1(double);
int	ilogb(double);
double	log1p(double);
double	logb(double);
double	nextafter(double, double);
double	remainder(double, double);
double	rint(double);
#endif

#if defined(__MATH_C99_FEATURES) || (_XOPEN_SOURCE - 0) >= 600 || \
    (_POSIX_C_SOURCE - 0) >= 200112L
/*
 * Classify float and double in place, by their bits: no exception, not even
 * for a signaling NaN (C23 F.3), and -ffast-math does not fold it away.
 */
#if (__GNUC_PREREQ__(4, 6) || defined(__clang__)) && \
    defined(__UINT64_TYPE__) && defined(__UINT32_TYPE__) && \
    !defined(__vax__) && !defined(__lint__)
#define	__MATH_CLASSIFY_INLINE

#define	__MATH_CLASSIFY(__f, __type, __utype, __bits, __fracbits)	\
static __inline __utype							\
__bits_of ## __f(__type __x)						\
{									\
	union { __type __d; __utype __u; } __v;				\
									\
	__v.__d = __x;							\
	return __v.__u;							\
}									\
									\
static __inline int							\
__bits_isnan ## __f(__type __x)					\
{									\
	return (__utype)(__bits_of ## __f(__x) << 1) >			\
	    (__utype)(~(__utype)0 << (__fracbits + 1));			\
}									\
									\
static __inline int							\
__bits_isinf ## __f(__type __x)					\
{									\
	return (__utype)(__bits_of ## __f(__x) << 1) ==			\
	    (__utype)(~(__utype)0 << (__fracbits + 1));			\
}									\
									\
static __inline int							\
__bits_isfinite ## __f(__type __x)					\
{									\
	return (__utype)(__bits_of ## __f(__x) << 1) <			\
	    (__utype)(~(__utype)0 << (__fracbits + 1));			\
}									\
									\
static __inline int							\
__bits_signbit ## __f(__type __x)					\
{									\
	return (int)(__bits_of ## __f(__x) >> (__bits - 1));		\
}									\
									\
static __inline int							\
__bits_fpclassify ## __f(__type __x)					\
{									\
	const __utype __w = (__utype)(__bits_of ## __f(__x) << 1);	\
	const __utype __inf = (__utype)(~(__utype)0 << (__fracbits + 1)); \
									\
	return __w > __inf ? FP_NAN : __w == __inf ? FP_INFINITE :	\
	    __w >> (__fracbits + 1) != 0 ? FP_NORMAL :			\
	    __w != 0 ? FP_SUBNORMAL : FP_ZERO;				\
}

__MATH_CLASSIFY(f, float, __UINT32_TYPE__, 32, 23)
__MATH_CLASSIFY(d, double, __UINT64_TYPE__, 64, 52)
#undef __MATH_CLASSIFY

#ifdef __HAVE_LONG_DOUBLE
#define	__fpmacro_classify(__name, __arg0)				\
	/* LINTED */							\
	((sizeof (__arg0) == sizeof (float))				\
	?	__bits_ ## __name ## f (__arg0)				\
	: (sizeof (__arg0) == sizeof (double))				\
	?	__bits_ ## __name ## d (__arg0)				\
	:	__ ## __name ## l (__arg0))
#else
#define	__fpmacro_classify(__name, __arg0)				\
	/* LINTED */							\
	((sizeof (__arg0) == sizeof (float))				\
	?	__bits_ ## __name ## f (__arg0)				\
	:	__bits_ ## __name ## d (__arg0))
#endif /* __HAVE_LONG_DOUBLE */
#else
#define	__fpmacro_classify	__fpmacro_unary_floating
#endif /* __MATH_CLASSIFY_INLINE */

/* 7.12.3.1 int fpclassify(real-floating x) */
#define	fpclassify(__x)	__fpmacro_classify(fpclassify, __x)

/* 7.12.3.2 int isfinite(real-floating x) */
#define	isfinite(__x)	__fpmacro_classify(isfinite, __x)

/* 7.12.3.5 int isnormal(real-floating x) */
#define	isnormal(__x)	(fpclassify(__x) == FP_NORMAL)

/* 7.12.3.6 int signbit(real-floating x) */
#define	signbit(__x)	__fpmacro_classify(signbit, __x)

/* 7.12.4 trigonometric */

float	acosf(float);
float	asinf(float);
float	atanf(float);
float	atan2f(float, float);
float	cosf(float);
float	sinf(float);
float	tanf(float);

long double	acosl(long double);
long double	asinl(long double);
long double	atanl(long double);
long double	atan2l(long double, long double);
long double	cosl(long double);
long double	sinl(long double);
long double	tanl(long double);

/* 7.12.5 hyperbolic */

float	acoshf(float);
float	asinhf(float);
float	atanhf(float);
float	coshf(float);
float	sinhf(float);
float	tanhf(float);
long double	acoshl(long double);
long double	asinhl(long double);
long double	atanhl(long double);
long double	coshl(long double);
long double	sinhl(long double);
long double	tanhl(long double);

/* 7.12.6 exp / log */
double	scalbn(double, int);
double	scalbln(double, long);

float	expf(float);
float	exp2f(float);
float	expm1f(float);
float	frexpf(float, int *);
int	ilogbf(float);
float	ldexpf(float, int);
float	logf(float);
float	log2f(float);
float	log10f(float);
float	log1pf(float);
float	logbf(float);
float	modff(float, float *);
float	scalbnf(float, int);
float	scalblnf(float, long);

long double	expl(long double);
long double	exp2l(long double);
long double	expm1l(long double);
long double	frexpl(long double, int *);
int		ilogbl(long double);
long double	ldexpl(long double, int);
long double	logl(long double);
long double	log2l(long double);
long double	log10l(long double);
long double	log1pl(long double);
long double	logbl(long double);
long double	modfl(long double, long double *);
long double	scalbnl(long double, int);
long double	scalblnl(long double, long);


/* 7.12.7 power / absolute */

float	cbrtf(float);
float	fabsf(float);
float	hypotf(float, float);
float	powf(float, float);
float	sqrtf(float);
long double	cbrtl(long double);
long double	fabsl(long double);
long double	hypotl(long double, long double);
long double	powl(long double, long double);
long double	sqrtl(long double);

/* 7.12.8 error / gamma */

double	lgamma(double);
double	tgamma(double);
float	erff(float);
float	erfcf(float);
float	lgammaf(float);
float	tgammaf(float);
long double	erfl(long double);
long double	erfcl(long double);
long double	lgammal(long double);
long double	tgammal(long double);

/* 7.12.9 nearest integer */

/* LONGLONG */
long long int	llrint(double);
long int	lround(double);
/* LONGLONG */
long long int	llround(double);
long int	lrint(double);
double	round(double);
double	trunc(double);

float	ceilf(float);
float	floorf(float);
/* LONGLONG */
long long int	llrintf(float);
long int	lroundf(float);
/* LONGLONG */
long long int	llroundf(float);
long int	lrintf(float);
float	rintf(float);
float	roundf(float);
float	truncf(float);
long double	ceill(long double);
long double	floorl(long double);
/* LONGLONG */
long long int	llrintl(long double);
long int	lroundl(long double);
/* LONGLONG */
long long int	llroundl(long double);
long int	lrintl(long double);
long double	rintl(long double);
long double	roundl(long double);
long double	truncl(long double);

/* 7.12.10 remainder */

float	fmodf(float, float);
float	remainderf(float, float);
long double	fmodl(long double, long double);
long double	remainderl(long double, long double);

/* 7.12.10.3 The remquo functions */
double	remquo(double, double, int *);
float	remquof(float, float, int *);
long double	remquol(long double, long double, int *);

/* 7.12.11 manipulation */

double	copysign(double, double);
double	nan(const char *);
double	nearbyint(double);
double	nexttoward(double, long double);
float	copysignf(float, float);
float	nanf(const char *);
float	nearbyintf(float);
float	nextafterf(float, float);
float	nexttowardf(float, long double);
long double	copysignl(long double, long double);
long double	nanl(const char *);
long double	nearbyintl(long double);
long double     nextafterl(long double, long double);
long double	nexttowardl(long double, long double);

/* 7.12.14 comparison */

#ifdef __MATH_CLASSIFY_INLINE
#define isunordered(x, y)	__builtin_isunordered(x, y)
#define isgreater(x, y)		__builtin_isgreater(x, y)
#define isgreaterequal(x, y)	__builtin_isgreaterequal(x, y)
#define isless(x, y)		__builtin_isless(x, y)
#define islessequal(x, y)	__builtin_islessequal(x, y)
#define islessgreater(x, y)	__builtin_islessgreater(x, y)
#else
#define isunordered(x, y)	(isnan(x) || isnan(y))
#define isgreater(x, y)		(!isunordered((x), (y)) && (x) > (y))
#define isgreaterequal(x, y)	(!isunordered((x), (y)) && (x) >= (y))
#define isless(x, y)		(!isunordered((x), (y)) && (x) < (y))
#define islessequal(x, y)	(!isunordered((x), (y)) && (x) <= (y))
#define islessgreater(x, y)	(!isunordered((x), (y)) && \
				 ((x) > (y) || (y) > (x)))
#endif
double	fdim(double, double);
double	fma(double, double, double);
double	fmax(double, double);
double	fmin(double, double);
float	fdimf(float, float);
float	fmaf(float, float, float);
float	fmaxf(float, float);
float	fminf(float, float);
long double fdiml(long double, long double);
long double fmal(long double, long double, long double);
long double fmaxl(long double, long double);
long double fminl(long double, long double);

#endif /* !_ANSI_SOURCE && ... */

#if defined(__MATH_C99_FEATURES) || (_POSIX_C_SOURCE - 0) >= 200112L
/* 7.12.3.3 int isinf(real-floating x) */
#if defined(__MATH_CLASSIFY_INLINE)
#define	isinf(__x)	__fpmacro_classify(isinf, __x)
#elif defined(__isinf) || defined(__HAVE_INLINE___ISINF)
#define	isinf(__x)	__isinf(__x)
#else
#define	isinf(__x)	__fpmacro_unary_floating(isinf, __x)
#endif

/* 7.12.3.4 int isnan(real-floating x) */
#if defined(__MATH_CLASSIFY_INLINE)
#define	isnan(__x)	__fpmacro_classify(isnan, __x)
#elif defined(__isnan) || defined(__HAVE_INLINE___ISNAN)
#define	isnan(__x)	__isnan(__x)
#else
#define	isnan(__x)	__fpmacro_unary_floating(isnan, __x)
#endif
#endif /* !_ANSI_SOURCE && ... */

/* C23 additions */
#if (__STDC_VERSION__ - 0 >= 202311L) || defined(_ISOC23_SOURCE) || \
    defined(_NETBSD_SOURCE)
/* 7.12.9.8 roundeven */
double		roundeven(double);
float		roundevenf(float);
long double	roundevenl(long double);

/* 7.12.12.4-7.12.12.11 */
double		fmaximum(double, double);
float		fmaximumf(float, float);
long double	fmaximuml(long double, long double);
double		fminimum(double, double);
float		fminimumf(float, float);
long double	fminimuml(long double, long double);
double		fmaximum_mag(double, double);
float		fmaximum_magf(float, float);
long double	fmaximum_magl(long double, long double);
double		fminimum_mag(double, double);
float		fminimum_magf(float, float);
long double	fminimum_magl(long double, long double);
double		fmaximum_num(double, double);
float		fmaximum_numf(float, float);
long double	fmaximum_numl(long double, long double);
double		fminimum_num(double, double);
float		fminimum_numf(float, float);
long double	fminimum_numl(long double, long double);
double		fmaximum_mag_num(double, double);
float		fmaximum_mag_numf(float, float);
long double	fmaximum_mag_numl(long double, long double);
double		fminimum_mag_num(double, double);
float		fminimum_mag_numf(float, float);
long double	fminimum_mag_numl(long double, long double);

/* 7.12#13: rounding directions for fromfp and friends */
#define	FP_INT_UPWARD			0
#define	FP_INT_DOWNWARD			1
#define	FP_INT_TOWARDZERO		2
#define	FP_INT_TONEARESTFROMZERO	3
#define	FP_INT_TONEAREST		4

/* 7.12#19 llogb exceptional input result value macros */
#define	FP_LLOGB0	(-__LONG_MAX__ - 1L)	/* LONG_MIN */
#define	FP_LLOGBNAN	__LONG_MAX__

/* 7.12.3.3 int iscanonical(real-floating x) */
#ifdef __HAVE_LONG_DOUBLE
#define	iscanonical(__x)						\
	((sizeof (__x) == sizeof (long double))				\
	?	__iscanonicall(__x)					\
	:	((void)(__x), 1))
#else
#define	iscanonical(__x)	((void)(__x), 1)
#endif

/* 7.12.3.8 int issignaling(real-floating x) */
#if defined(__has_builtin)
#if __has_builtin(__builtin_issignaling)
#define	issignaling(__x)	__builtin_issignaling(__x)
#endif
#endif
#ifndef issignaling
#define	issignaling(__x)	__fpmacro_unary_floating(issignaling, __x)
#endif

/* 7.12.3.9 int issubnormal(real-floating x) */
#define	issubnormal(__x)	(fpclassify(__x) == FP_SUBNORMAL)

/* 7.12.3.10 int iszero(real-floating x) */
#define	iszero(__x)		(fpclassify(__x) == FP_ZERO)

/* 7.12.17.7 int iseqsig(real-floating x, real-floating y) */
#ifdef __HAVE_LONG_DOUBLE
#define	iseqsig(__x, __y)						\
	((sizeof ((__x) + (__y)) == sizeof (float))			\
	?	__iseqsigf((__x), (__y))				\
	: (sizeof ((__x) + (__y)) == sizeof (double))			\
	?	__iseqsigd((__x), (__y))				\
	:	__iseqsigl((__x), (__y)))
#else
#define	iseqsig(__x, __y)						\
	((sizeof ((__x) + (__y)) == sizeof (float))			\
	?	__iseqsigf((__x), (__y))				\
	:	__iseqsigd((__x), (__y)))
#endif

int		__iscanonicall(long double);
int		__issignalingf(float);
int		__issignalingd(double);
int		__issignalingl(long double);
int		__iseqsigf(float, float);
int		__iseqsigd(double, double);
int		__iseqsigl(long double, long double);

/* 7.12.6.10 */
long		llogb(double);
long		llogbf(float);
long		llogbl(long double);

/* 7.12.9.10, 7.12.9.11 */
double		fromfp(double, int, unsigned int);
float		fromfpf(float, int, unsigned int);
long double	fromfpl(long double, int, unsigned int);
double		ufromfp(double, int, unsigned int);
float		ufromfpf(float, int, unsigned int);
long double	ufromfpl(long double, int, unsigned int);
double		fromfpx(double, int, unsigned int);
float		fromfpxf(float, int, unsigned int);
long double	fromfpxl(long double, int, unsigned int);
double		ufromfpx(double, int, unsigned int);
float		ufromfpxf(float, int, unsigned int);
long double	ufromfpxl(long double, int, unsigned int);

/* 7.12.11.5 - 7.12.11.7 */
double		nextup(double);
float		nextupf(float);
long double	nextupl(long double);
double		nextdown(double);
float		nextdownf(float);
long double	nextdownl(long double);
int		canonicalize(double *, const double *);
int		canonicalizef(float *, const float *);
int		canonicalizel(long double *, const long double *);

/* 7.12.14 narrowing operations */
float		fadd(double, double);
float		faddl(long double, long double);
double		daddl(long double, long double);
float		fsub(double, double);
float		fsubl(long double, long double);
double		dsubl(long double, long double);
float		fmul(double, double);
float		fmull(long double, long double);
double		dmull(long double, long double);
float		fdiv(double, double);
float		fdivl(long double, long double);
double		ddivl(long double, long double);
float		ffma(double, double, double);
float		ffmal(long double, long double, long double);
double		dfmal(long double, long double, long double);
float		fsqrt(double);
float		fsqrtl(long double);
double		dsqrtl(long double);

/* F.10.12, F.10.13 (IEC 60559 extensions) */
#if defined(__STDC_WANT_IEC_60559_EXT__) || defined(_NETBSD_SOURCE)
int		totalorder(const double *, const double *);
int		totalorderf(const float *, const float *);
int		totalorderl(const long double *, const long double *);
int		totalordermag(const double *, const double *);
int		totalordermagf(const float *, const float *);
int		totalordermagl(const long double *, const long double *);
double		getpayload(const double *);
float		getpayloadf(const float *);
long double	getpayloadl(const long double *);
int		setpayload(double *, double);
int		setpayloadf(float *, float);
int		setpayloadl(long double *, long double);
int		setpayloadsig(double *, double);
int		setpayloadsigf(float *, float);
int		setpayloadsigl(long double *, long double);
#endif

/* 7.12.4.12, 7.12.4.13, 7.12.4.14 */
double		cospi(double);
float		cospif(float);
long double	cospil(long double);
double		sinpi(double);
float		sinpif(float);
long double	sinpil(long double);
double		tanpi(double);
float		tanpif(float);
long double	tanpil(long double);

/* 7.12.4, 7.12.6, 7.12.7: new forms */
double		acospi(double);
float		acospif(float);
long double	acospil(long double);
double		asinpi(double);
float		asinpif(float);
long double	asinpil(long double);
double		atanpi(double);
float		atanpif(float);
long double	atanpil(long double);
double		atan2pi(double, double);
float		atan2pif(float, float);
long double	atan2pil(long double, long double);
double		exp10(double);
float		exp10f(float);
long double	exp10l(long double);
double		exp10m1(double);
float		exp10m1f(float);
long double	exp10m1l(long double);
double		exp2m1(double);
float		exp2m1f(float);
long double	exp2m1l(long double);
double		log10p1(double);
float		log10p1f(float);
long double	log10p1l(long double);
double		log2p1(double);
float		log2p1f(float);
long double	log2p1l(long double);
double		logp1(double);
float		logp1f(float);
long double	logp1l(long double);
double		rsqrt(double);
float		rsqrtf(float);
long double	rsqrtl(long double);
double		compoundn(double, long long int);
float		compoundnf(float, long long int);
long double	compoundnl(long double, long long int);
double		pown(double, long long int);
float		pownf(float, long long int);
long double	pownl(long double, long long int);
double		powr(double, double);
float		powrf(float, float);
long double	powrl(long double, long double);
double		rootn(double, long long int);
float		rootnf(float, long long int);
long double	rootnl(long double, long long int);
#endif /* C23 */

#if defined(_NETBSD_SOURCE)

#ifndef __cplusplus
int	matherr(struct exception *);
#endif

/*
 * IEEE Test Vector
 */
double	significand(double);

/*
 * BSD math library entry points
 */
double	drem(double, double);

void		sincos(double, double *, double *);
void		sincosf(float, float *, float *);
void		sincosl(long double, long double *, long double *);

#endif /* _NETBSD_SOURCE */

#if defined(_NETBSD_SOURCE)	/* not POSIX; _REENTRANT comes with any POSIX build */
/*
 * Reentrant version of gamma & lgamma; passes signgam back by reference
 * as the second argument; user must allocate space for signgam.
 */
double	gamma_r(double, int *);
double	lgamma_r(double, int *);
long double	lgammal_r(long double, int *);
#endif /* _NETBSD_SOURCE || _REENTRANT */

#if defined(_NETBSD_SOURCE)

/* float versions of ANSI/POSIX functions */

float	gammaf(float);
int	isinff(float);
int	isnanf(float);
int	finitef(float);
float	j0f(float);
float	j1f(float);
float	jnf(int, float);
float	y0f(float);
float	y1f(float);
float	ynf(int, float);

float	scalbf(float, float);

/*
 * float version of IEEE Test Vector
 */
float	significandf(float);

/*
 * float versions of BSD math library entry points
 */
float	dremf(float, float);
#endif /* _NETBSD_SOURCE */

#if defined(_NETBSD_SOURCE)	/* not POSIX; _REENTRANT comes with any POSIX build */
/*
 * Float versions of reentrant version of gamma & lgamma; passes
 * signgam back by reference as the second argument; user must
 * allocate space for signgam.
 */
float	gammaf_r(float, int *);
float	lgammaf_r(float, int *);
#endif /* !... || _REENTRANT */

/*
 * Library implementation
 */
int	__fpclassifyf(float);
int	__fpclassifyd(double);
int	__isfinitef(float);
int	__isfinited(double);
int	__isinff(float);
int	__isinfd(double);
int	__isnanf(float);
int	__isnand(double);
int	__signbitf(float);
int	__signbitd(double);

#ifdef __HAVE_LONG_DOUBLE
int	__fpclassifyl(long double);
int	__isfinitel(long double);
int	__isinfl(long double);
int	__isnanl(long double);
int	__signbitl(long double);
#endif

__END_DECLS

#endif /* _MATH_H_ */
