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

#ifndef _LINUX_IO_64_NONATOMIC_LO_HI_H_
#define _LINUX_IO_64_NONATOMIC_LO_HI_H_

/*
 * 64-bit register access as two 32-bit ones, the low word first, for
 * devices that accept that.  A driver includes this where the machine
 * may have no 64-bit access: there readq and writeq become these.
 */

#include <linux/io.h>

static inline uint64_t
lo_hi_readq(const volatile void __iomem *addr)
{
	const volatile uint32_t __iomem *p = addr;
	uint32_t lo, hi;

	lo = readl(p);
	hi = readl(p + 1);
	return lo | ((uint64_t)hi << 32);
}

static inline void
lo_hi_writeq(uint64_t v, volatile void __iomem *addr)
{
	volatile uint32_t __iomem *p = addr;

	writel((uint32_t)v, p);
	writel((uint32_t)(v >> 32), p + 1);
}

#ifndef _LP64
#define	readq	lo_hi_readq
#define	writeq	lo_hi_writeq
#endif

#endif	/* _LINUX_IO_64_NONATOMIC_LO_HI_H_ */
