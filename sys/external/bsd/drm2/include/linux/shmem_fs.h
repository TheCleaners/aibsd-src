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

#ifndef _LINUX_SHMEM_FS_H_
#define _LINUX_SHMEM_FS_H_

/*
 * shmem files: anonymous, swappable memory with a file's interface, as
 * GEM objects and TTM's swap storage use them.  Here a shmem file's
 * pages live in a UVM anonymous object (uao_create), which the page
 * daemon pages out to swap like any anonymous memory once nobody holds
 * a reference to a page.  linux_shmem.c.
 */

#include <linux/fs.h>
#include <linux/gfp.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/pagemap.h>

struct vfsmount;

#define	shmem_file_setup		linux_shmem_file_setup
#define	shmem_file_setup_with_mnt	linux_shmem_file_setup_with_mnt
#define	shmem_read_folio_gfp		linux_shmem_read_folio_gfp
#define	shmem_truncate_range		linux_shmem_truncate_range
#define	shmem_write_folio		linux_shmem_write_folio

struct file *	shmem_file_setup(const char *, loff_t, vma_flags_t);
struct file *	shmem_file_setup_with_mnt(struct vfsmount *, const char *,
		    loff_t, vma_flags_t);
struct folio *	shmem_read_folio_gfp(struct address_space *, pgoff_t, gfp_t);
void		shmem_truncate_range(struct inode *, loff_t, loff_t);
int		shmem_write_folio(struct folio *);

static inline struct page *
shmem_read_mapping_page_gfp(struct address_space *mapping, pgoff_t index,
    gfp_t gfp)
{
	struct folio *folio = shmem_read_folio_gfp(mapping, index, gfp);

	if (IS_ERR(folio))
		return ERR_CAST(folio);
	return folio_file_page(folio, index);
}

static inline struct page *
shmem_read_mapping_page(struct address_space *mapping, pgoff_t index)
{
	return shmem_read_mapping_page_gfp(mapping, index,
	    mapping_gfp_mask(mapping));
}

/* No placement preference for mappings (transparent huge pages).  */
static inline unsigned long
shmem_get_unmapped_area(struct file *file __unused, unsigned long addr,
    unsigned long len __unused, unsigned long pgoff __unused,
    unsigned long flags __unused)
{
	return addr;
}

#endif	/* _LINUX_SHMEM_FS_H_ */
