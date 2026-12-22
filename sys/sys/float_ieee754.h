/*	$NetBSD: float_ieee754.h,v 1.12 2026/12/01 16:37:45 riastradh Exp $	*/

/*
 * Copyright (c) 1992, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)float.h	8.1 (Berkeley) 6/10/93
 */

/*
 * NOTICE: This is not a standalone file.  To use it, #include it in
 * your port's float.h header.
 */

#ifndef _SYS_FLOAT_IEEE754_H_
#define _SYS_FLOAT_IEEE754_H_

#include <sys/cdefs.h>
#include <sys/featuretest.h>

/* C23 */
#if defined(_NETBSD_SOURCE) || defined(_ISOC23_SOURCE) || \
    (__STDC_VERSION__ - 0) >= 202311L
#define	__STDC_VERSION_FLOAT_H__	202311L
#endif

/*
 * feature macro to test for IEEE754
 */
#define _FLOAT_IEEE754	1

#if !defined(__ASSEMBLER__) && !defined(FLT_ROUNDS)
__BEGIN_DECLS
extern int __flt_rounds(void);
__END_DECLS
#define FLT_ROUNDS	__flt_rounds()
#endif

#if ((__STDC_VERSION__ - 0) >= 199901L) || \
    ((_POSIX_C_SOURCE - 0) >= 200112L) || \
    defined(_ISOC99_SOURCE) || defined(_NETBSD_SOURCE)
#ifndef FLT_EVAL_METHOD
#if __GNUC_PREREQ__(3, 3)
#define FLT_EVAL_METHOD	__FLT_EVAL_METHOD__
#endif /* GCC >= 3.3 */
#endif /* defined(FLT_EVAL_METHOD) */
#endif /* C99 || POSIX.1-2001 || _NETBSD_SOURCE */

#if __GNUC_PREREQ__(3, 3)
/*
 * GCC 3,3 and later provide builtins for the FLT, DBL, and LDBL constants.
 */
#define FLT_RADIX	__FLT_RADIX__

#define FLT_MANT_DIG	__FLT_MANT_DIG__
#define FLT_EPSILON	__FLT_EPSILON__
#define FLT_DIG		__FLT_DIG__
#define FLT_MIN_EXP	__FLT_MIN_EXP__
#define FLT_MIN		__FLT_MIN__
#define FLT_MIN_10_EXP	__FLT_MIN_10_EXP__
#define FLT_MAX_EXP	__FLT_MAX_EXP__
#define FLT_MAX		__FLT_MAX__
#define FLT_MAX_10_EXP	__FLT_MAX_10_EXP__

#define DBL_MANT_DIG	__DBL_MANT_DIG__
#define DBL_EPSILON	__DBL_EPSILON__
#define DBL_DIG		__DBL_DIG__
#define DBL_MIN_EXP	__DBL_MIN_EXP__
#define DBL_MIN		__DBL_MIN__
#define DBL_MIN_10_EXP	__DBL_MIN_10_EXP__
#define DBL_MAX_EXP	__DBL_MAX_EXP__
#define DBL_MAX		__DBL_MAX__
#define DBL_MAX_10_EXP	__DBL_MAX_10_EXP__
#else /* GCC < 3.3 */
#define FLT_RADIX	2		/* b */

#define FLT_MANT_DIG	24		/* p */
#define FLT_DIG		6		/* floor((p-1)*log10(b))+(b == 10) */
#define FLT_MIN_EXP	(-125)		/* emin */
#define FLT_MIN_10_EXP	(-37)		/* ceil(log10(b**(emin-1))) */
#define FLT_MAX_EXP	128		/* emax */
#define FLT_MAX_10_EXP	38		/* floor(log10((1-b**(-p))*b**emax)) */
#if __STDC_VERSION__ >= 199901L
#define FLT_EPSILON	0x1.0p-23F
#define FLT_MIN		0x1.0p-126F
#define FLT_MAX		0x1.fffffep+127F
#else
#define FLT_EPSILON	1.19209290E-7F	/* b**(1-p) */
#define FLT_MIN		1.17549435E-38F	/* b**(emin-1) */
#define FLT_MAX		3.40282347E+38F	/* (1-b**(-p))*b**emax */
#endif

#define DBL_MANT_DIG	53
#define DBL_DIG		15
#define DBL_MIN_EXP	(-1021)
#define DBL_MIN_10_EXP	(-307)
#define DBL_MAX_EXP	1024
#define DBL_MAX_10_EXP	308

#if __STDC_VERSION__ >= 199901L
#define DBL_EPSILON	0x1.0p-52
#define DBL_MIN		0x1.0p-1022
#define DBL_MAX		0x1.fffffffffffffp+1023
#else
#define DBL_EPSILON	2.2204460492503131E-16
#define DBL_MIN		2.2250738585072014E-308
#define DBL_MAX		1.7976931348623157E+308
#endif
#endif /* GCC < 3.3 */
/*
 * If no extended-precision type is defined by the machine-dependent
 * header including this, default to `long double' being double-precision.
 */
#ifndef LDBL_MANT_DIG
#define LDBL_MANT_DIG	DBL_MANT_DIG
#define LDBL_EPSILON	((long double)DBL_EPSILON)
#define LDBL_DIG	DBL_DIG
#define LDBL_MIN_EXP	DBL_MIN_EXP
#define LDBL_MIN	((long double)DBL_MIN)
#define LDBL_MIN_10_EXP	DBL_MIN_10_EXP
#define LDBL_MAX_EXP	DBL_MAX_EXP
#define LDBL_MAX	((long double)DBL_MAX)
#define LDBL_MAX_10_EXP	DBL_MAX_10_EXP
#if ((__STDC_VERSION__ - 0) >= 199901L) || \
    ((_POSIX_C_SOURCE - 0) >= 200112L) || \
    defined(_ISOC99_SOURCE) || defined(_NETBSD_SOURCE)
#if __GNUC_PREREQ__(3, 3)
#define DECIMAL_DIG	__DECIMAL_DIG__
#else
#define DECIMAL_DIG	17		/* ceil((1+p*log10(b))-(b==10) */
#endif
#endif	/* C99 || POSIX.1-2001 || _NETSD_SOURCE */
#endif /* LDBL_MANT_DIG */

/* C11 and POSIX.1-2024 additions */
#if ((__STDC_VERSION__ - 0) >= 201112L) || \
    ((_POSIX_C_SOURCE - 0) >= 202405L) || \
    defined(_ISOC11_SOURCE) || defined(_NETBSD_SOURCE)
#define	FLT_DECIMAL_DIG		__FLT_DECIMAL_DIG__
#define	DBL_DECIMAL_DIG		__DBL_DECIMAL_DIG__
#define	LDBL_DECIMAL_DIG	__LDBL_DECIMAL_DIG__
#define	FLT_TRUE_MIN		__FLT_DENORM_MIN__
#define	DBL_TRUE_MIN		__DBL_DENORM_MIN__
#define	LDBL_TRUE_MIN		__LDBL_DENORM_MIN__
#ifdef __FLT_HAS_DENORM__
#define	FLT_HAS_SUBNORM		__FLT_HAS_DENORM__
#define	DBL_HAS_SUBNORM		__DBL_HAS_DENORM__
#define	LDBL_HAS_SUBNORM	__LDBL_HAS_DENORM__
#endif
#endif	/* C11 || POSIX.1-2024 || _NETBSD_SOURCE */

/* C23 additions */
#if ((__STDC_VERSION__ - 0) >= 202311L) || \
    defined(_ISOC23_SOURCE) || defined(_NETBSD_SOURCE)
#ifdef __FLT_IS_IEC_60559__
#define	FLT_IS_IEC_60559	__FLT_IS_IEC_60559__
#define	DBL_IS_IEC_60559	__DBL_IS_IEC_60559__
#define	LDBL_IS_IEC_60559	__LDBL_IS_IEC_60559__
#endif
#ifdef __FLT_NORM_MAX__
#define	FLT_NORM_MAX		__FLT_NORM_MAX__
#define	DBL_NORM_MAX		__DBL_NORM_MAX__
#define	LDBL_NORM_MAX		__LDBL_NORM_MAX__
#endif
#define	FLT_SNAN		__builtin_nansf("")
#define	DBL_SNAN		__builtin_nans("")
#define	LDBL_SNAN		__builtin_nansl("")
#endif	/* C23 || _NETBSD_SOURCE */

/*
 * Also in <math.h>, with the same definitions.  Here only for C23: older
 * programs may have their own after including this header alone.
 */
#if ((__STDC_VERSION__ - 0) >= 202311L) || defined(_ISOC23_SOURCE)
#ifndef INFINITY
#define	INFINITY	__builtin_inff()
#endif
#ifndef NAN
#define	NAN	__builtin_nanf("")
#endif
#endif	/* C23 */

#endif	/* _SYS_FLOAT_IEEE754_H_ */
