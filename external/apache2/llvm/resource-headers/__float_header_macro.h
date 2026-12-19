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
 * clang includes this file from <float.h> exactly when the whole header
 * is asked for (not for the __need_infinity_nan subset).  It replaces
 * clang's __float_header_macro.h at install time to add what C23 asks
 * of <float.h> and clang 23 does not define: __STDC_VERSION_FLOAT_H__
 * (7.7p2) and FLT/DBL/LDBL_IS_IEC_60559 (5.3.5.3.3p24).  Drop it once
 * clang's own header has them.
 */

#ifndef __CLANG_FLOAT_H
#define __CLANG_FLOAT_H
#endif

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L
#ifndef __STDC_VERSION_FLOAT_H__
#define __STDC_VERSION_FLOAT_H__	202311L
#endif
#endif

/*
 * 1 when the type has the base, precision and exponent range of an
 * ISO/IEC 60559 format: binary16, binary32, binary64, binary128, or the
 * binary64 extended format of x87 and m68k (64 bits, as GCC counts it).
 * IBM double-double and VAX formats get 0.
 */
#define __IEC_60559_FMT(m, e) \
	(__FLT_RADIX__ == 2 && (((m) == 11 && (e) == 16) || \
	((m) == 24 && (e) == 128) || ((m) == 53 && (e) == 1024) || \
	((m) == 64 && (e) == 16384) || ((m) == 113 && (e) == 16384)))

#if (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L) || \
    !defined(__STRICT_ANSI__)
#ifndef FLT_IS_IEC_60559
#if __IEC_60559_FMT(__FLT_MANT_DIG__, __FLT_MAX_EXP__)
#define FLT_IS_IEC_60559	1
#else
#define FLT_IS_IEC_60559	0
#endif
#endif
#ifndef DBL_IS_IEC_60559
#if __IEC_60559_FMT(__DBL_MANT_DIG__, __DBL_MAX_EXP__)
#define DBL_IS_IEC_60559	1
#else
#define DBL_IS_IEC_60559	0
#endif
#endif
#ifndef LDBL_IS_IEC_60559
#if __IEC_60559_FMT(__LDBL_MANT_DIG__, __LDBL_MAX_EXP__)
#define LDBL_IS_IEC_60559	1
#else
#define LDBL_IS_IEC_60559	0
#endif
#endif
#endif

#undef __IEC_60559_FMT
