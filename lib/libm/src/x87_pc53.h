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

#ifndef _LIBM_X87_PC53_H_
#define _LIBM_X87_PC53_H_

/*
 * i386 without SSE2 arithmetic: run double code at the x87's 53-bit
 * precision.  The control word a process starts with selects 64-bit
 * significands, so every double operation rounds twice (to 64 bits,
 * then to 53 when stored) and error-free transformations (two-sum,
 * Dekker's product) are no longer exact.  At 53 bits each operation
 * rounds once, except for results in the subnormal range (the x87
 * exponent is wider), which do not occur in the code run this way.
 *
 * Code run between ENTER and the matching restore must be out of the
 * compiler's reach: a call to a __noinline function that returns its
 * results through memory, as the X87_PC53 macro below does.
 */

/* x87 control word: precision control (bits 8-9) 10 = 53 bits. */
#define	X87_PC_MASK	0x0300
#define	X87_PC_53	0x0200

#define	X87_PC53_ENTER(cw) do {						\
	unsigned short __n;						\
	__asm volatile("fnstcw %0" : "=m"(cw));				\
	__n = (unsigned short)(((cw) & ~X87_PC_MASK) | X87_PC_53);	\
	__asm volatile("fldcw %0" : : "m"(__n) : "memory");		\
} while (0)

#define	X87_PC_RESTORE(cw)						\
	__asm volatile("fldcw %0" : : "m"(cw) : "memory")

/*
 * The result is stored to memory (and so denormalized if it is tiny)
 * while the precision is still 53 bits; it is exact after that.
 */
#define	X87_PC53_LEAVE(cw, r) do {					\
	volatile double __v = (r);					\
	(r) = __v;							\
	X87_PC_RESTORE(cw);						\
} while (0)

#define	X87_PC53_LEAVE_F(cw, r) do {					\
	volatile float __v = (r);					\
	(r) = __v;							\
	X87_PC_RESTORE(cw);						\
} while (0)

/* Make a call (to a __noinline function) at 53 bits. */
#define	X87_PC53(call) do {						\
	unsigned short __cw;						\
									\
	X87_PC53_ENTER(__cw);						\
	call;								\
	X87_PC_RESTORE(__cw);						\
} while (0)

#endif /* !_LIBM_X87_PC53_H_ */
