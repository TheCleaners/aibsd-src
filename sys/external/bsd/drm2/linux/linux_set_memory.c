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
 * Linux's set_memory_* / set_pages_* on the pmap's per-page cache
 * attributes; see <asm/set_memory.h>.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kmem.h>

#include <uvm/uvm_extern.h>
#include <uvm/uvm_page.h>

#include <linux/mm_types.h>

#include <asm/set_memory.h>

#ifdef __HAVE_PMAP_CACHEATTR

static int
pages_array(struct page **pages, int n, u_int mode)
{
	struct vm_page **pgs;
	int i, error;

	if (n <= 0)
		return 0;
	pgs = kmem_alloc(n * sizeof(*pgs), KM_SLEEP);
	for (i = 0; i < n; i++)
		pgs[i] = &pages[i]->p_vmp;
	error = pmap_page_set_cacheattr(pgs, n, mode);
	kmem_free(pgs, n * sizeof(*pgs));
	return -error;
}

/* numpages physically contiguous pages starting at page.  */
static int
pages_run(struct page *page, int numpages, u_int mode)
{
	const paddr_t pa = VM_PAGE_TO_PHYS(&page->p_vmp);
	struct vm_page **pgs;
	int i, error = 0;

	if (numpages <= 0)
		return 0;
	pgs = kmem_alloc(numpages * sizeof(*pgs), KM_SLEEP);
	for (i = 0; i < numpages; i++) {
		if ((pgs[i] = PHYS_TO_VM_PAGE(pa + ptoa(i))) == NULL) {
			error = EINVAL;
			goto out;
		}
	}
	error = pmap_page_set_cacheattr(pgs, numpages, mode);
out:	kmem_free(pgs, numpages * sizeof(*pgs));
	return -error;
}

int
set_pages_array_wc(struct page **pages, int n)
{

	return pages_array(pages, n, PMAP_WRITE_COMBINE);
}

int
set_pages_array_uc(struct page **pages, int n)
{

	return pages_array(pages, n, PMAP_NOCACHE_OVR);
}

int
set_pages_array_wb(struct page **pages, int n)
{

	return pages_array(pages, n, PMAP_WRITE_BACK);
}

int
set_pages_uc(struct page *page, int numpages)
{

	return pages_run(page, numpages, PMAP_NOCACHE_OVR);
}

int
set_pages_wb(struct page *page, int numpages)
{

	return pages_run(page, numpages, PMAP_WRITE_BACK);
}

int
set_memory_wc(unsigned long addr, int numpages)
{

	return -pmap_kva_set_cacheattr(addr, ptoa(numpages),
	    PMAP_WRITE_COMBINE);
}

int
set_memory_uc(unsigned long addr, int numpages)
{

	return -pmap_kva_set_cacheattr(addr, ptoa(numpages),
	    PMAP_NOCACHE_OVR);
}

int
set_memory_wb(unsigned long addr, int numpages)
{

	return -pmap_kva_set_cacheattr(addr, ptoa(numpages), PMAP_WRITE_BACK);
}

#endif	/* __HAVE_PMAP_CACHEATTR */
