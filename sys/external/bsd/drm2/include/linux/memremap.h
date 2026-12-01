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

#ifndef _LINUX_MEMREMAP_H_
#define _LINUX_MEMREMAP_H_

#include <sys/types.h>
#include <sys/errno.h>

#include <linux/err.h>

/*
 * Device memory with struct pages (ZONE_DEVICE): Linux can give device
 * memory -- a GPU's VRAM -- struct pages, so that the core VM can
 * migrate process memory into it and back (HMM, shared virtual memory
 * for compute).  Not supported: the types exist for the structures
 * that embed them, and creating such memory fails.
 */
struct device;
struct page;
struct vm_fault;
struct dev_pagemap;

enum memory_type {
	MEMORY_DEVICE_PRIVATE = 1,
	MEMORY_DEVICE_COHERENT,
	MEMORY_DEVICE_FS_DAX,
	MEMORY_DEVICE_GENERIC,
	MEMORY_DEVICE_PCI_P2PDMA,
};

struct dev_pagemap_ops {
	void	(*page_free)(struct page *);
	unsigned (*migrate_to_ram)(struct vm_fault *);
	int	(*memory_failure)(struct dev_pagemap *, unsigned long,
		    unsigned long, int);
};

struct dev_pagemap_range {
	uint64_t	start;
	uint64_t	end;
};

struct dev_pagemap {
	enum memory_type		type;
	unsigned int			flags;
	const struct dev_pagemap_ops	*ops;
	void				*owner;
	int				nr_range;
	struct dev_pagemap_range	range;
};

static inline void *
devm_memremap_pages(struct device *dev, struct dev_pagemap *pgmap)
{
	(void)dev; (void)pgmap;
	return ERR_PTR(-EOPNOTSUPP);
}

static inline void
devm_memunmap_pages(struct device *dev, struct dev_pagemap *pgmap)
{
	(void)dev; (void)pgmap;
}

#endif	/* _LINUX_MEMREMAP_H_ */
