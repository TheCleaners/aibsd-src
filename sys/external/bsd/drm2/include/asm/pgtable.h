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

#ifndef _ASM_PGTABLE_H_
#define _ASM_PGTABLE_H_

/*
 * Page protections.  A pgprot_t here is a UVM protection (VM_PROT_*)
 * ored with a pmap cache mode (PMAP_NOCACHE, PMAP_WRITE_COMBINE, ...,
 * none meaning the default, write-back), which is what pmap_enter and
 * pmap_kenter_pa take.
 */

#include <uvm/uvm_extern.h>

#include <asm/processor.h>

#include <linux/mm_types.h>

#define	__pgprot(x)		((pgprot_t)(x))

#define	PAGE_NONE		__pgprot(VM_PROT_NONE)
#define	PAGE_READONLY		__pgprot(VM_PROT_READ)
#define	PAGE_SHARED		__pgprot(VM_PROT_READ | VM_PROT_WRITE)
#define	PAGE_KERNEL		__pgprot(VM_PROT_READ | VM_PROT_WRITE)
#define	PAGE_KERNEL_RO		__pgprot(VM_PROT_READ)
#define	PAGE_KERNEL_IO		__pgprot(VM_PROT_READ | VM_PROT_WRITE | \
				    PMAP_NOCACHE)

static inline pgprot_t
pgprot_cachemode(pgprot_t prot, unsigned mode)
{
	return (prot & ~(pgprot_t)PMAP_CACHE_MASK) | mode;
}

#define	pgprot_writecombine(prot)	pgprot_cachemode((prot), PMAP_WRITE_COMBINE)
#define	pgprot_noncached(prot)		pgprot_cachemode((prot), PMAP_NOCACHE)
#define	pgprot_device(prot)		pgprot_cachemode((prot), PMAP_NOCACHE)

/* No memory encryption (SEV/TDX guests): protections are unchanged.  */
#define	pgprot_decrypted(prot)		(prot)
#define	pgprot_encrypted(prot)		(prot)

/*
 * Huge pages mapped by one page-middle-directory entry (2 MiB on x86
 * and on arm64 with 4 KiB pages).  The mmap bridge faults single pages
 * only, so faults of this order never arrive; drivers compare against
 * it.
 */
#if defined(__i386__) && !defined(PAE)
#define	PMD_SHIFT	22
#else
#define	PMD_SHIFT	21
#endif
#define	PMD_SIZE	(1UL << PMD_SHIFT)
#define	PMD_MASK	(~(PMD_SIZE - 1))
#define	PMD_ORDER	(PMD_SHIFT - PAGE_SHIFT)

#endif	/* _ASM_PGTABLE_H_ */
