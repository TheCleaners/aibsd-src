/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _DRM_INTEL_INTEL_GTT_H_
#define _DRM_INTEL_INTEL_GTT_H_

/*
 * The GTT of the GMCH chipsets (gen2 to gen5), as i915 programs it:
 * provided by i915's glue over agp(4)'s agp_i810 (intel_gtt_netbsd.c).
 * Stands for upstream's header of the same name in every build.
 */

#include <linux/agp_backend.h>
#include <linux/types.h>

struct agp_bridge_data;
struct pci_dev;
struct sg_table;

/* The size of the GTT's address space and the CPU's aperture onto it.  */
void	intel_gmch_gtt_get(u64 *, phys_addr_t *, resource_size_t *);

/* Take the GTT over (1) or not (0, no GMCH GTT here); give it back.  */
int	intel_gmch_probe(struct pci_dev *, struct pci_dev *,
	    struct agp_bridge_data *);
void	intel_gmch_remove(void);

bool	intel_gmch_enable_gtt(void);
void	intel_gmch_gtt_flush(void);

/*
 * Entries by GTT page: flags are AGP_USER_MEMORY (uncached) or
 * AGP_USER_CACHED_MEMORY, possibly with AGP_USER_CACHED_MEMORY_GFDT.
 * A cleared entry maps a scratch page.
 */
void	intel_gmch_gtt_insert_page(dma_addr_t, unsigned int, unsigned int);
void	intel_gmch_gtt_insert_sg_entries(struct sg_table *, unsigned int,
	    unsigned int);
void	intel_gmch_gtt_clear_range(unsigned int, unsigned int);
dma_addr_t
	intel_gmch_gtt_read_entry(unsigned int, bool *, bool *);

/* AGP memory types of the i810 and of physical pages; unused here.  */
#define	AGP_DCACHE_MEMORY		1
#define	AGP_PHYS_MEMORY			2
#define	AGP_USER_CACHED_MEMORY_GFDT	(1 << 3)

#endif	/* _DRM_INTEL_INTEL_GTT_H_ */
