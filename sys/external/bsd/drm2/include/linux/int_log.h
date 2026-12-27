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

#ifndef _LINUX_INT_LOG_H_
#define _LINUX_INT_LOG_H_

#include <sys/types.h>

/*
 * Logarithms of integers as fixed-point numbers with 24 fractional
 * bits: intlog2(v) is log2(v) * 2^24 and intlog10(v) is
 * log10(v) * 2^24; both are 0 for v == 0.
 */
static inline unsigned int
intlog2(uint32_t value)
{
	unsigned int msb, result;
	uint64_t x;
	int i;

	if (value == 0)
		return 0;
	msb = 31 - __builtin_clz(value);
	result = msb << 24;
	/* x = value / 2^msb in [1, 2), with 31 fractional bits.  */
	x = (uint64_t)value << (31 - msb);
	for (i = 23; i >= 0; i--) {
		x = (x * x) >> 31;
		if (x >= ((uint64_t)1 << 32)) {
			x >>= 1;
			result |= 1u << i;
		}
	}
	return result;
}

static inline unsigned int
intlog10(uint32_t value)
{

	/* log10(2) * 2^32 = 1292913986.4 */
	return ((uint64_t)intlog2(value) * 1292913986u) >> 32;
}

#endif	/* _LINUX_INT_LOG_H_ */
