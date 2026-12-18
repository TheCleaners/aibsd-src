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
 * SoftFloat's platform header for libc: byte order from the target,
 * GCC/clang builtins for leading zeros and 128-bit products, and its
 * rounding mode and exception flags per thread (initial-exec TLS: libc
 * is always loaded at startup).
 */

#ifndef _LIBC_SOFTFLOAT3_PLATFORM_H_
#define _LIBC_SOFTFLOAT3_PLATFORM_H_

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define	LITTLEENDIAN	1
#endif

#define	INLINE		static inline
#define	THREAD_LOCAL	__thread __attribute__((__tls_model__("initial-exec")))

#define	SOFTFLOAT_BUILTIN_CLZ		1
#define	SOFTFLOAT_INTRINSIC_INT128	1
#include "opts-GCC.h"

#endif /* !_LIBC_SOFTFLOAT3_PLATFORM_H_ */
