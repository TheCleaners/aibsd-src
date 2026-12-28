/*	$NetBSD: dma-mapping.h,v 1.10 2021/12/19 12:21:30 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * Copyright (c) 2026 The aiBSD contributors.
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

#ifndef _LINUX_DMA_MAPPING_H_
#define _LINUX_DMA_MAPPING_H_

/*
 * The Linux DMA API, on bus_dma(9), per Linux struct device: the device
 * carries the bus's DMA tags (32-bit and, if the bus has one, 64-bit)
 * and narrows them to its DMA mask.  Single mappings (dma_map_page,
 * coherent allocations) are tracked by DMA address; on x86, where
 * NetBSD uses no IOMMU, a page within the mask maps to its physical
 * address and needs no tracking.  A mapped scatterlist keeps its map
 * in its first entry.  See linux_dma.c.
 */

#include <sys/param.h>
#include <sys/bus.h>

#include <machine/limits.h>

#include <linux/dma-direction.h>
#include <linux/scatterlist.h>
#include <linux/types.h>

struct device;
struct page;


#define	DMA_ATTR_WEAK_ORDERING		__BIT(1)
#define	DMA_ATTR_WRITE_COMBINE		__BIT(2)
#define	DMA_ATTR_NO_KERNEL_MAPPING	__BIT(4)
#define	DMA_ATTR_SKIP_CPU_SYNC		__BIT(5)
#define	DMA_ATTR_FORCE_CONTIGUOUS	__BIT(6)
#define	DMA_ATTR_NO_WARN		__BIT(8)

#define	DMA_MAPPING_ERROR		(~(dma_addr_t)0)

static inline uintmax_t
DMA_BIT_MASK(unsigned nbits)
{

	if (nbits == CHAR_BIT*sizeof(uintmax_t))
		return ~(uintmax_t)0;
	return ~(~(uintmax_t)0 << nbits);
}

#define	dma_addressing_limited		linux_dma_addressing_limited
#define	dma_alloc_attrs			linux_dma_alloc_attrs
#define	dma_free_attrs			linux_dma_free_attrs
#define	dma_get_sgtable_attrs		linux_dma_get_sgtable_attrs
#define	dma_mmap_attrs			linux_dma_mmap_attrs
#define	dma_mmap_pages			linux_dma_mmap_pages
#define	dma_get_mask			linux_dma_get_mask
#define	dma_get_max_seg_size		linux_dma_get_max_seg_size
#define	dma_map_page_attrs		linux_dma_map_page_attrs
#define	dma_map_resource		linux_dma_map_resource
#define	dma_map_sg_attrs		linux_dma_map_sg_attrs
#define	dma_set_coherent_mask		linux_dma_set_coherent_mask
#define	dma_set_mask			linux_dma_set_mask
#define	dma_set_max_seg_size		linux_dma_set_max_seg_size
#define	dma_sync_sg_for_cpu		linux_dma_sync_sg_for_cpu
#define	dma_sync_sg_for_device		linux_dma_sync_sg_for_device
#define	dma_sync_single_for_cpu		linux_dma_sync_single_for_cpu
#define	dma_sync_single_for_device	linux_dma_sync_single_for_device
#define	dma_unmap_page_attrs		linux_dma_unmap_page_attrs
#define	dma_unmap_resource		linux_dma_unmap_resource
#define	dma_unmap_sg_attrs		linux_dma_unmap_sg_attrs

u64	dma_get_mask(struct device *);
int	dma_set_mask(struct device *, u64);
int	dma_set_coherent_mask(struct device *, u64);
bool	dma_addressing_limited(struct device *);
int	dma_set_max_seg_size(struct device *, unsigned);
unsigned dma_get_max_seg_size(struct device *);

dma_addr_t dma_map_page_attrs(struct device *, struct page *, size_t,
	    size_t, enum dma_data_direction, unsigned long);
void	dma_unmap_page_attrs(struct device *, dma_addr_t, size_t,
	    enum dma_data_direction, unsigned long);
dma_addr_t dma_map_resource(struct device *, phys_addr_t, size_t,
	    enum dma_data_direction, unsigned long);
void	dma_unmap_resource(struct device *, dma_addr_t, size_t,
	    enum dma_data_direction, unsigned long);
void	dma_sync_single_for_cpu(struct device *, dma_addr_t, size_t,
	    enum dma_data_direction);
void	dma_sync_single_for_device(struct device *, dma_addr_t, size_t,
	    enum dma_data_direction);

int	dma_map_sg_attrs(struct device *, struct scatterlist *, int,
	    enum dma_data_direction, unsigned long);
void	dma_unmap_sg_attrs(struct device *, struct scatterlist *, int,
	    enum dma_data_direction, unsigned long);
void	dma_sync_sg_for_cpu(struct device *, struct scatterlist *, int,
	    enum dma_data_direction);
void	dma_sync_sg_for_device(struct device *, struct scatterlist *, int,
	    enum dma_data_direction);

void	*dma_alloc_attrs(struct device *, size_t, dma_addr_t *, gfp_t,
	    unsigned long);
struct sg_table;
struct vm_area_struct;
struct page;
int	dma_get_sgtable_attrs(struct device *, struct sg_table *, void *,
	    dma_addr_t, size_t, unsigned long);
int	dma_mmap_attrs(struct device *, struct vm_area_struct *, void *,
	    dma_addr_t, size_t, unsigned long);
int	dma_mmap_pages(struct device *, struct vm_area_struct *, size_t,
	    struct page *);
#define	dma_get_sgtable(dev, sgt, va, addr, size)			      \
	dma_get_sgtable_attrs((dev), (sgt), (va), (addr), (size), 0)
#define	dma_mmap_coherent(dev, vma, va, addr, size)			      \
	dma_mmap_attrs((dev), (vma), (va), (addr), (size), 0)
#define	dma_mmap_wc(dev, vma, va, addr, size)				      \
	dma_mmap_attrs((dev), (vma), (va), (addr), (size),		      \
	    DMA_ATTR_WRITE_COMBINE)
void	dma_free_attrs(struct device *, size_t, void *, dma_addr_t,
	    unsigned long);

/* NetBSD glue: give a Linux device the bus's DMA tags.  */
int	linux_dma_init(struct device *, bus_dma_tag_t, bus_dma_tag_t);
void	linux_dma_fini(struct device *);


static inline int
dma_set_mask_and_coherent(struct device *dev, u64 mask)
{
	int ret;

	if ((ret = dma_set_mask(dev, mask)) != 0)
		return ret;
	return dma_set_coherent_mask(dev, mask);
}

/* For a device whose bus gave it no DMA mask (faux, platform).  */
#define	dma_coerce_mask_and_coherent	linux_dma_coerce_mask_and_coherent
int	dma_coerce_mask_and_coherent(struct device *, u64);

static inline size_t
dma_max_mapping_size(struct device *dev)
{
	(void)dev;
	return SIZE_MAX;	/* no bounce-buffer limit */
}

static inline size_t
dma_opt_mapping_size(struct device *dev)
{
	(void)dev;
	return SIZE_MAX;
}

static inline int
dma_mapping_error(struct device *dev, dma_addr_t addr)
{
	(void)dev;
	return addr == DMA_MAPPING_ERROR ? -ENOMEM : 0;
}

static inline dma_addr_t
dma_map_page(struct device *dev, struct page *page, size_t offset,
    size_t size, enum dma_data_direction dir)
{
	return dma_map_page_attrs(dev, page, offset, size, dir, 0);
}

static inline void
dma_unmap_page(struct device *dev, dma_addr_t addr, size_t size,
    enum dma_data_direction dir)
{
	dma_unmap_page_attrs(dev, addr, size, dir, 0);
}

static inline int
dma_map_sg(struct device *dev, struct scatterlist *sg, int nents,
    enum dma_data_direction dir)
{
	return dma_map_sg_attrs(dev, sg, nents, dir, 0);
}

static inline void
dma_unmap_sg(struct device *dev, struct scatterlist *sg, int nents,
    enum dma_data_direction dir)
{
	dma_unmap_sg_attrs(dev, sg, nents, dir, 0);
}

/*
 * Memory of a process that an interval notifier watches stays as long as it is
 * mapped for a device, even if the driver has removed the notifier: it does
 * so when the object is freed, and unmaps it when the device is idle
 * (linux_hmm.c).
 */
extern volatile unsigned linux_interval_notifiers;
struct linux_sgt_hold *
	linux_sgt_hold(struct sg_table *);
void	linux_sgt_rele(struct linux_sgt_hold *);

/* Map a table: its nents becomes the number of DMA segments.  */
static inline int
dma_map_sgtable(struct device *dev, struct sg_table *sgt,
    enum dma_data_direction dir, unsigned long attrs)
{
	int n;

	n = dma_map_sg_attrs(dev, sgt->sgl, sgt->orig_nents, dir, attrs);
	if (n <= 0)
		return -EIO;
	sgt->nents = n;
	sgt->sgt_hold = unlikely(linux_interval_notifiers != 0) ?
	    linux_sgt_hold(sgt) : NULL;
	return 0;
}

static inline void
dma_unmap_sgtable(struct device *dev, struct sg_table *sgt,
    enum dma_data_direction dir, unsigned long attrs)
{
	dma_unmap_sg_attrs(dev, sgt->sgl, sgt->orig_nents, dir, attrs);
	if (unlikely(sgt->sgt_hold != NULL)) {
		linux_sgt_rele(sgt->sgt_hold);
		sgt->sgt_hold = NULL;
	}
}

static inline void
dma_sync_sgtable_for_cpu(struct device *dev, struct sg_table *sgt,
    enum dma_data_direction dir)
{
	dma_sync_sg_for_cpu(dev, sgt->sgl, sgt->orig_nents, dir);
}

static inline void
dma_sync_sgtable_for_device(struct device *dev, struct sg_table *sgt,
    enum dma_data_direction dir)
{
	dma_sync_sg_for_device(dev, sgt->sgl, sgt->orig_nents, dir);
}

static inline void *
dma_alloc_coherent(struct device *dev, size_t size, dma_addr_t *addrp,
    gfp_t gfp)
{
	return dma_alloc_attrs(dev, size, addrp, gfp, 0);
}

static inline void
dma_free_coherent(struct device *dev, size_t size, void *vaddr,
    dma_addr_t addr)
{
	dma_free_attrs(dev, size, vaddr, addr, 0);
}

static inline void *
dma_alloc_wc(struct device *dev, size_t size, dma_addr_t *addrp, gfp_t gfp)
{
	return dma_alloc_attrs(dev, size, addrp, gfp, DMA_ATTR_WRITE_COMBINE);
}

static inline void
dma_free_wc(struct device *dev, size_t size, void *vaddr, dma_addr_t addr)
{
	dma_free_attrs(dev, size, vaddr, addr, DMA_ATTR_WRITE_COMBINE);
}

/* x86 is cache-coherent for DMA: noncoherent memory is coherent.  */
static inline void *
dma_alloc_noncoherent(struct device *dev, size_t size, dma_addr_t *addrp,
    enum dma_data_direction dir, gfp_t gfp)
{
	(void)dir;
	return dma_alloc_attrs(dev, size, addrp, gfp, 0);
}

static inline void
dma_free_noncoherent(struct device *dev, size_t size, void *vaddr,
    dma_addr_t addr, enum dma_data_direction dir)
{
	(void)dir;
	dma_free_attrs(dev, size, vaddr, addr, 0);
}

#endif  /* _LINUX_DMA_MAPPING_H_ */
