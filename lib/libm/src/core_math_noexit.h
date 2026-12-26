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

#ifndef _LIBM_CORE_MATH_NOEXIT_H_
#define _LIBM_CORE_MATH_NOEXIT_H_

/*
 * CORE-MATH's binary64 atan2pi (tint.h, tint_tod) prints a message
 * and calls exit(1) when its 192-bit result is too close to a rounding
 * boundary to round, an input it believes cannot exist.  A library
 * must not end the program: with these the case falls through to
 * rounding the 192-bit value, which is then at worst a half-ulp off.
 * stdio.h and stdlib.h come first, so the macros apply only to the
 * code after them.
 */
#include <stdio.h>
#include <stdlib.h>

#define	printf(...)	((void)0)
#ifdef CM_NOEXIT_POW
/*
 * pow does the same, and has nothing after it: round the 256-bit value,
 * whose sign is still missing.
 */
#define	exit(status)	return (qZ.sgn = s == -1.0, qint_tod(&qZ))
#else
#define	exit(status)	((void)(status))
#endif

#endif /* _LIBM_CORE_MATH_NOEXIT_H_ */
