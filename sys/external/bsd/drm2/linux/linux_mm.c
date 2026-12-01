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
 * Linux memory-management entry points that need NetBSD's VM.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/mm.h>

/*
 * unmap_mapping_range(mapping, holebegin, holelen, even_cows)
 *
 *	Linux: remove every user mapping of the given range of the
 *	address space.  For DRM the address space is the device's mmap
 *	offset space, and this revokes mappings of a buffer before TTM
 *	moves it or the shmem helper purges it.
 *
 *	XXX Not yet implemented: on NetBSD this means finding the pages
 *	behind the offset range and removing them from every pmap
 *	(pmap_page_protect(pg, VM_PROT_NONE)), which comes with the GEM
 *	backing-storage work.  Until then, stop loudly: stale mappings of
 *	moved memory would corrupt it silently.
 */
void
unmap_mapping_range(struct address_space *mapping, loff_t holebegin,
    loff_t holelen, int even_cows)
{

	panic("%s: not yet implemented (mapping %p, offset %jd, length %jd)",
	    __func__, mapping, (intmax_t)holebegin, (intmax_t)holelen);
}
