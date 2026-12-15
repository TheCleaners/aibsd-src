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

#ifndef _LIBM_INT128_H_
#define _LIBM_INT128_H_

/*
 * Whether the compiler has a 128-bit integer type: some CORE-MATH
 * binary64 functions need one, and use _BitInt(128) where the compiler
 * has it (clang 14 and later, GCC where __BITINT_MAXWIDTH__ allows) and
 * __int128 otherwise (64-bit targets).  The same test as theirs; where
 * it fails (32-bit ports with a GCC without _BitInt) libm builds
 * c23_fallback.c instead.
 */
#if (defined(__clang__) && __clang_major__ >= 14) || \
    (defined(__BITINT_MAXWIDTH__) && __BITINT_MAXWIDTH__ >= 128) || \
    defined(__SIZEOF_INT128__)
#define	LIBM_HAVE_INT128	1
#else
#define	LIBM_HAVE_INT128	0
#endif

#endif /* _LIBM_INT128_H_ */
