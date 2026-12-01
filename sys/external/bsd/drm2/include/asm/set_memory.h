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

#ifndef	_ASM_SET_MEMORY_H_
#define	_ASM_SET_MEMORY_H_

/*
 * Changing the memory type (cache mode) of pages, x86 only, as in Linux:
 * TTM makes pages write-combining or uncached before mapping them that
 * way.  Built on the pmap's per-page cache attributes
 * (pmap_page_set_cacheattr), which also change the pages' direct-map
 * alias and make every later mapping use the mode.  "uc" is
 * uncached-minus, as in Linux.  Return 0 or a negative errno (-EBUSY:
 * the page is mapped, or in another non-write-back mode).
 */

#include <sys/types.h>

#include <uvm/uvm_pmap.h>

struct page;

#ifdef __HAVE_PMAP_CACHEATTR

#define	set_memory_uc		linux_set_memory_uc
#define	set_memory_wb		linux_set_memory_wb
#define	set_memory_wc		linux_set_memory_wc
#define	set_pages_array_uc	linux_set_pages_array_uc
#define	set_pages_array_wb	linux_set_pages_array_wb
#define	set_pages_array_wc	linux_set_pages_array_wc
#define	set_pages_uc		linux_set_pages_uc
#define	set_pages_wb		linux_set_pages_wb

int	set_memory_uc(unsigned long, int);
int	set_memory_wb(unsigned long, int);
int	set_memory_wc(unsigned long, int);
int	set_pages_array_uc(struct page **, int);
int	set_pages_array_wb(struct page **, int);
int	set_pages_array_wc(struct page **, int);
int	set_pages_uc(struct page *, int);
int	set_pages_wb(struct page *, int);

#endif	/* __HAVE_PMAP_CACHEATTR */

#endif	/* _ASM_SET_MEMORY_H_ */
