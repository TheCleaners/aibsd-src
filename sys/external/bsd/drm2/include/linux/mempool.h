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

#ifndef _LINUX_MEMPOOL_H_
#define _LINUX_MEMPOOL_H_

#include <sys/types.h>

#include <linux/gfp.h>

/*
 * Memory pools: a reserve of min_nr preallocated elements, so that
 * allocation can succeed when memory is short (on error paths, in
 * reclaim).  mempool_alloc tries the allocator first, then the
 * reserve; mempool_alloc_preallocated takes from the reserve only;
 * mempool_free refills the reserve before freeing.  Only kmalloc'ed
 * elements (mempool_create_kmalloc_pool).
 */
typedef struct linux_mempool mempool_t;

#define	mempool_create_kmalloc_pool	linux_mempool_create_kmalloc_pool
#define	mempool_destroy			linux_mempool_destroy
#define	mempool_alloc			linux_mempool_alloc
#define	mempool_alloc_preallocated	linux_mempool_alloc_preallocated
#define	mempool_free			linux_mempool_free

mempool_t *	mempool_create_kmalloc_pool(int, size_t);
void		mempool_destroy(mempool_t *);
void *		mempool_alloc(mempool_t *, gfp_t);
void *		mempool_alloc_preallocated(mempool_t *);
void		mempool_free(void *, mempool_t *);

#endif	/* _LINUX_MEMPOOL_H_ */
