/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * illumos <sys/debug.h> for userland: VERIFY always checks; ASSERT
 * only in DEBUG builds, as in illumos.
 */
#ifndef _ILLUMOS_CTF_SYS_DEBUG_H
#define	_ILLUMOS_CTF_SYS_DEBUG_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static inline int
assfail(const char *a, const char *f, int l)
{
	(void) fprintf(stderr, "assertion failed: %s, file: %s, line: %d\n",
	    a, f, l);
	abort();
	/* NOTREACHED */
	return (0);
}

#define	VERIFY(x)	((void)((x) || assfail(#x, __FILE__, __LINE__)))
#define	VERIFY0(x)	VERIFY((x) == 0)
#define	VERIFY3U(a, op, b)	VERIFY((uint64_t)(a) op (uint64_t)(b))
#define	VERIFY3S(a, op, b)	VERIFY((int64_t)(a) op (int64_t)(b))
#define	VERIFY3P(a, op, b)	VERIFY((uintptr_t)(a) op (uintptr_t)(b))

#ifdef DEBUG
#define	ASSERT(x)	VERIFY(x)
#else
#define	ASSERT(x)	((void)0)
#endif
#define	ASSERT0(x)	ASSERT((x) == 0)
#define	ASSERT3U(a, op, b)	ASSERT((uint64_t)(a) op (uint64_t)(b))
#define	ASSERT3S(a, op, b)	ASSERT((int64_t)(a) op (int64_t)(b))
#define	ASSERT3P(a, op, b)	ASSERT((uintptr_t)(a) op (uintptr_t)(b))
#define	IMPLY(a, b)	ASSERT(!(a) || (b))
#define	EQUIV(a, b)	ASSERT(!(a) == !(b))
#define	CTASSERT(x)	_Static_assert((x), #x)

#endif /* _ILLUMOS_CTF_SYS_DEBUG_H */
