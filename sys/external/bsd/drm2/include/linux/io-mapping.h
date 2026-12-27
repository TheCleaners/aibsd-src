/*	$NetBSD: io-mapping.h,v 1.13 2021/12/19 12:28:04 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_IO_MAPPING_H_
#define _LINUX_IO_MAPPING_H_

#include <sys/types.h>

#include <linux/io.h>
#include <linux/mm_types.h>

#include <asm/pgtable.h>
#include <linux/slab.h>

/*
 * Linux's io_mapping: a window on a range of device memory (typically
 * a BAR), mapped write-combining a piece at a time.  Each piece is an
 * ioremap_wc of its own and is unmapped by address alone, as in
 * Linux; bus addresses are physical wherever this is used.  The
 * "atomic" mappings are the same: callers here run in thread context.
 */

struct io_mapping {
	resource_size_t		base;	/* Linux API */
	unsigned long		size;	/* Linux API */
	pgprot_t		prot;	/* Linux API: of user mappings of it */
};

static inline struct io_mapping *
io_mapping_init_wc(struct io_mapping *iomap, resource_size_t base,
    unsigned long size)
{

	iomap->base = base;
	iomap->size = size;
	iomap->prot = pgprot_writecombine(PAGE_KERNEL_IO);
	return iomap;
}

static inline void
io_mapping_fini(struct io_mapping *iomap)
{
	(void)iomap;
}

static inline struct io_mapping *
io_mapping_create_wc(resource_size_t base, unsigned long size)
{
	struct io_mapping *iomap;

	if ((iomap = kmalloc(sizeof(*iomap), GFP_KERNEL)) == NULL)
		return NULL;
	return io_mapping_init_wc(iomap, base, size);
}

static inline void
io_mapping_free(struct io_mapping *iomap)
{

	io_mapping_fini(iomap);
	kfree(iomap);
}

static inline void *
io_mapping_map_wc(struct io_mapping *iomap, unsigned long offset,
    unsigned long size)
{

	KASSERT(offset <= iomap->size && size <= iomap->size - offset);
	return __UNVOLATILE(ioremap_wc(iomap->base + offset, size));
}

static inline void
io_mapping_unmap(void *vaddr)
{

	iounmap(vaddr);
}

static inline void *
io_mapping_map_atomic_wc(struct io_mapping *iomap, unsigned long offset)
{

	return io_mapping_map_wc(iomap, offset, PAGE_SIZE);
}

static inline void
io_mapping_unmap_atomic(void *vaddr)
{

	iounmap(vaddr);
}

/*
 * Short-lived, thread-local mapping of one page, unmapped by address
 * alone: a one-page ioremap_wc (bus addresses are physical where this
 * is used).  Nestable, unlike the atomic mapping; may allocate KVA.
 */
static inline void *
io_mapping_map_local_wc(struct io_mapping *mapping, unsigned long offset)
{

	KASSERT(offset <= mapping->size - PAGE_SIZE);
	return __UNVOLATILE(ioremap_wc(mapping->base + offset, PAGE_SIZE));
}

static inline void
io_mapping_unmap_local(void *vaddr)
{

	iounmap(vaddr);
}

#endif  /* _LINUX_IO_MAPPING_H_ */
