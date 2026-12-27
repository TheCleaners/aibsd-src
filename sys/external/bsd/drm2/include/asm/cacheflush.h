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

#ifndef _ASM_CACHEFLUSH_H_
#define _ASM_CACHEFLUSH_H_

#include <sys/param.h>
#include <sys/atomic.h>

#include <asm/cpufeature.h>
#include <asm/set_memory.h>

#if defined(__i386__) || defined(__x86_64__)
/*
 * Write the cache lines of [vaddr, vaddr + size) back to memory and
 * drop them, ordered against the stores before and after as Linux's
 * is.  The CPU must have CLFLUSH (callers test it).
 */
static inline void
clflush_cache_range(void *vaddr, unsigned int size)
{
	const size_t line = cache_line_size();
	const char *p = (const char *)((uintptr_t)vaddr & ~(line - 1));
	const char *const end = (const char *)vaddr + size;

	membar_sync();
	for (; p < end; p += line)
		clflush(p);
	membar_sync();
}
#endif

#endif	/* _ASM_CACHEFLUSH_H_ */
