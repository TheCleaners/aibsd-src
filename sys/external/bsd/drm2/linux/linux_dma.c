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
 * The Linux DMA API on bus_dma(9); see <linux/dma-mapping.h>.
 *
 * Design after FreeBSD's LinuxKPI (linux_pci.c): per-device DMA tags
 * narrowed to the DMA mask, single mappings tracked by DMA address with
 * a 1:1 shortcut where bus addresses are physical, one map per mapped
 * scatterlist kept in its first entry.  NetBSD loads physical segments
 * with bus_dmamap_load_raw, which coalesces adjacent ones -- as Linux
 * allows dma_map_sg to.
 *
 * Coherent allocations that are write-combining get that cache mode on
 * their pages first (pmap_page_set_cacheattr), so that no cached alias
 * of them remains (the direct map's included).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/bus.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/rbtree.h>
#include <sys/systm.h>

#include <uvm/uvm_extern.h>
#include <uvm/uvm_physseg.h>

#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/mm_types.h>
#include <linux/mm.h>
#include <linux/sched.h>
#include <linux/scatterlist.h>

#include <asm/page.h>
#include <asm/pgtable.h>

#if defined(__i386__) || defined(__x86_64__)
#define	LINUX_DMA_IDENTITY	1	/* bus address == physical address */
#endif

struct linux_dma {
	bus_dma_tag_t	ld_bus32, ld_bus64;	/* the bus's */
	bus_dma_tag_t	ld_tag;			/* streaming, per dma_mask */
	bool		ld_tag_sub;		/* ld_tag is a subregion */
	bus_dma_tag_t	ld_ctag;		/* coherent, per its mask */
	bool		ld_ctag_sub;
	unsigned	ld_max_seg;
	kmutex_t	ld_lock;
	rb_tree_t	ld_maps;		/* struct linux_dma_map */
};

/* A tracked single mapping or coherent allocation.  */
struct linux_dma_map {
	rb_node_t		ldm_node;
	dma_addr_t		ldm_addr;
	bus_size_t		ldm_size;
	bus_dma_tag_t		ldm_tag;
	bus_dmamap_t		ldm_map;
	/* coherent allocations */
	bus_dma_segment_t	ldm_seg;
	void			*ldm_kva;
	u_int			ldm_cache;	/* PMAP_* mode set, or 0 */
};

static int
ldm_compare_nodes(void *ctx, const void *a, const void *b)
{
	const struct linux_dma_map *x = a, *y = b;

	return x->ldm_addr < y->ldm_addr ? -1 : x->ldm_addr > y->ldm_addr;
}

static int
ldm_compare_key(void *ctx, const void *n, const void *k)
{
	const struct linux_dma_map *x = n;
	const dma_addr_t key = *(const dma_addr_t *)k;

	return x->ldm_addr < key ? -1 : x->ldm_addr > key;
}

static const rb_tree_ops_t ldm_ops = {
	.rbto_compare_nodes = ldm_compare_nodes,
	.rbto_compare_key = ldm_compare_key,
	.rbto_node_offset = offsetof(struct linux_dma_map, ldm_node),
};

static int
dma_flags(void)
{

	return linux_can_sleep() ? BUS_DMA_WAITOK : BUS_DMA_NOWAIT;
}

static int
dir_flags(enum dma_data_direction dir)
{

	switch (dir) {
	case DMA_TO_DEVICE:	return BUS_DMA_WRITE;
	case DMA_FROM_DEVICE:	return BUS_DMA_READ;
	default:		return BUS_DMA_READ | BUS_DMA_WRITE;
	}
}

static int
pre_sync(enum dma_data_direction dir)
{

	switch (dir) {
	case DMA_TO_DEVICE:	return BUS_DMASYNC_PREWRITE;
	case DMA_FROM_DEVICE:	return BUS_DMASYNC_PREREAD;
	default:		return BUS_DMASYNC_PREREAD | BUS_DMASYNC_PREWRITE;
	}
}

static int
post_sync(enum dma_data_direction dir)
{

	switch (dir) {
	case DMA_TO_DEVICE:	return BUS_DMASYNC_POSTWRITE;
	case DMA_FROM_DEVICE:	return BUS_DMASYNC_POSTREAD;
	default:		return BUS_DMASYNC_POSTREAD | BUS_DMASYNC_POSTWRITE;
	}
}

/*
 * Setup
 */

int
linux_dma_init(struct device *dev, bus_dma_tag_t bus32, bus_dma_tag_t bus64)
{
	struct linux_dma *ld;

	ld = kmem_zalloc(sizeof(*ld), KM_SLEEP);
	ld->ld_bus32 = bus32;
	ld->ld_bus64 = bus64;
	ld->ld_tag = bus32;
	ld->ld_ctag = bus32;
	ld->ld_max_seg = 65536;		/* Linux's default */
	mutex_init(&ld->ld_lock, MUTEX_DEFAULT, IPL_VM);
	rb_tree_init(&ld->ld_maps, &ldm_ops);
	dev->dma_nb = ld;
	return 0;
}

void
linux_dma_fini(struct device *dev)
{
	struct linux_dma *ld = dev->dma_nb;

	if (ld == NULL)
		return;
	KASSERTMSG(RB_TREE_MIN(&ld->ld_maps) == NULL,
	    "%s: DMA mappings left", __func__);
	if (ld->ld_tag_sub)
		bus_dmatag_destroy(ld->ld_tag);
	if (ld->ld_ctag_sub)
		bus_dmatag_destroy(ld->ld_ctag);
	mutex_destroy(&ld->ld_lock);
	kmem_free(ld, sizeof(*ld));
	dev->dma_nb = NULL;
}

/* A tag for mask: the bus's 32- or 64-bit one, narrowed if needed.  */
static int
tag_for_mask(struct linux_dma *ld, u64 mask, bus_dma_tag_t *tagp, bool *subp)
{
	bus_dma_tag_t base;
	bus_addr_t limit;

	if (mask > DMA_BIT_MASK(32) && ld->ld_bus64 != NULL) {
		base = ld->ld_bus64;
		limit = (bus_addr_t)~(bus_addr_t)0;
	} else {
		base = ld->ld_bus32;
		limit = (bus_addr_t)DMA_BIT_MASK(32);
	}
	if (mask >= limit) {
		*tagp = base;
		*subp = false;
		return 0;
	}
	if (bus_dmatag_subregion(base, 0, (bus_addr_t)mask, tagp,
		BUS_DMA_WAITOK) != 0)
		return -EIO;
	*subp = (*tagp != base);
	return 0;
}

/*
 * dma_coerce_mask_and_coherent(dev, mask)
 *
 *	For a device whose bus gave it no DMA mask (a faux or platform
 *	device): keep the mask in the coherent mask's storage, as Linux
 *	does, then set both.
 */
int
dma_coerce_mask_and_coherent(struct device *dev, u64 mask)
{

	dev->dma_mask = &dev->coherent_dma_mask;
	return dma_set_mask_and_coherent(dev, mask);
}

int
dma_set_mask(struct device *dev, u64 mask)
{
	struct linux_dma *ld = dev->dma_nb;
	bus_dma_tag_t tag;
	bool sub;
	int ret;

	if (ld == NULL || dev->dma_mask == NULL)
		return -EIO;
	if (mask < DMA_BIT_MASK(24))
		return -EIO;
	if ((ret = tag_for_mask(ld, mask, &tag, &sub)) != 0)
		return ret;
	if (ld->ld_tag_sub)
		bus_dmatag_destroy(ld->ld_tag);
	ld->ld_tag = tag;
	ld->ld_tag_sub = sub;
	*dev->dma_mask = mask;
	return 0;
}

int
dma_set_coherent_mask(struct device *dev, u64 mask)
{
	struct linux_dma *ld = dev->dma_nb;
	bus_dma_tag_t tag;
	bool sub;
	int ret;

	if (ld == NULL)
		return -EIO;
	if (mask < DMA_BIT_MASK(24))
		return -EIO;
	if ((ret = tag_for_mask(ld, mask, &tag, &sub)) != 0)
		return ret;
	if (ld->ld_ctag_sub)
		bus_dmatag_destroy(ld->ld_ctag);
	ld->ld_ctag = tag;
	ld->ld_ctag_sub = sub;
	dev->coherent_dma_mask = mask;
	return 0;
}

u64
dma_get_mask(struct device *dev)
{

	return *dev->dma_mask;
}

/* Is there RAM above what the device can address?  */
bool
dma_addressing_limited(struct device *dev)
{

	return dev->dma_mask != NULL &&
	    *dev->dma_mask < (u64)ptoa(uvm_physseg_get_highest_frame() + 1) - 1;
}

int
dma_set_max_seg_size(struct device *dev, unsigned size)
{

	if (dev->dma_nb == NULL)
		return -EIO;
	dev->dma_nb->ld_max_seg = size;
	return 0;
}

unsigned
dma_get_max_seg_size(struct device *dev)
{

	return dev->dma_nb != NULL ? dev->dma_nb->ld_max_seg : 65536;
}

/*
 * Single mappings
 */

static dma_addr_t
map_phys(struct device *dev, paddr_t pa, size_t size,
    enum dma_data_direction dir, unsigned long attrs)
{
	struct linux_dma *ld = dev->dma_nb;
	struct linux_dma_map *ldm;
	bus_dma_segment_t seg;
	int error;

	KASSERT(ld != NULL);
	KASSERT(size != 0);
#ifdef LINUX_DMA_IDENTITY
	/* Within the mask: the physical address, untracked.  */
	if (pa + size - 1 <= *dev->dma_mask)
		return (dma_addr_t)pa;
#endif
	ldm = kmem_zalloc(sizeof(*ldm),
	    linux_can_sleep() ? KM_SLEEP : KM_NOSLEEP);
	if (ldm == NULL)
		return DMA_MAPPING_ERROR;
	ldm->ldm_tag = ld->ld_tag;
	ldm->ldm_size = size;
	error = bus_dmamap_create(ldm->ldm_tag, size, 1, size, 0, dma_flags(),
	    &ldm->ldm_map);
	if (error)
		goto fail0;
	/*
	 * All of it: a port's bus_dmamap_load_raw reads its own fields
	 * of the segments it is given (arm: whether one is coherent).
	 */
	memset(&seg, 0, sizeof(seg));
	seg.ds_addr = pa;
	seg.ds_len = size;
	error = bus_dmamap_load_raw(ldm->ldm_tag, ldm->ldm_map, &seg, 1, size,
	    dma_flags() | dir_flags(dir));
	if (error)
		goto fail1;	/* e.g. beyond the mask, and no bounce */
	KASSERT(ldm->ldm_map->dm_nsegs == 1);
	ldm->ldm_addr = ldm->ldm_map->dm_segs[0].ds_addr;
	if ((attrs & DMA_ATTR_SKIP_CPU_SYNC) == 0)
		bus_dmamap_sync(ldm->ldm_tag, ldm->ldm_map, 0, size,
		    pre_sync(dir));
	mutex_enter(&ld->ld_lock);
	if (rb_tree_insert_node(&ld->ld_maps, ldm) != ldm) {
		mutex_exit(&ld->ld_lock);
		bus_dmamap_unload(ldm->ldm_tag, ldm->ldm_map);
		goto fail1;	/* the same address mapped twice */
	}
	mutex_exit(&ld->ld_lock);
	return ldm->ldm_addr;

fail1:	bus_dmamap_destroy(ldm->ldm_tag, ldm->ldm_map);
fail0:	kmem_free(ldm, sizeof(*ldm));
	return DMA_MAPPING_ERROR;
}

static void
unmap_phys(struct device *dev, dma_addr_t addr, size_t size,
    enum dma_data_direction dir, unsigned long attrs)
{
	struct linux_dma *ld = dev->dma_nb;
	struct linux_dma_map *ldm;

	mutex_enter(&ld->ld_lock);
	ldm = rb_tree_find_node(&ld->ld_maps, &addr);
	if (ldm != NULL)
		rb_tree_remove_node(&ld->ld_maps, ldm);
	mutex_exit(&ld->ld_lock);
	if (ldm == NULL)
		return;		/* untracked (1:1) */
	if ((attrs & DMA_ATTR_SKIP_CPU_SYNC) == 0)
		bus_dmamap_sync(ldm->ldm_tag, ldm->ldm_map, 0, ldm->ldm_size,
		    post_sync(dir));
	bus_dmamap_unload(ldm->ldm_tag, ldm->ldm_map);
	bus_dmamap_destroy(ldm->ldm_tag, ldm->ldm_map);
	kmem_free(ldm, sizeof(*ldm));
}

dma_addr_t
dma_map_page_attrs(struct device *dev, struct page *page, size_t offset,
    size_t size, enum dma_data_direction dir, unsigned long attrs)
{

	return map_phys(dev, page_to_phys(page) + offset, size, dir, attrs);
}

void
dma_unmap_page_attrs(struct device *dev, dma_addr_t addr, size_t size,
    enum dma_data_direction dir, unsigned long attrs)
{

	unmap_phys(dev, addr, size, dir, attrs);
}

/* Device memory (e.g. another device's BAR), for peer-to-peer DMA.  */
dma_addr_t
dma_map_resource(struct device *dev, phys_addr_t pa, size_t size,
    enum dma_data_direction dir, unsigned long attrs)
{

	return map_phys(dev, pa, size, dir, attrs | DMA_ATTR_SKIP_CPU_SYNC);
}

void
dma_unmap_resource(struct device *dev, dma_addr_t addr, size_t size,
    enum dma_data_direction dir, unsigned long attrs)
{

	unmap_phys(dev, addr, size, dir, attrs | DMA_ATTR_SKIP_CPU_SYNC);
}

static void
sync_single(struct device *dev, dma_addr_t addr, size_t size, int op)
{
	struct linux_dma *ld = dev->dma_nb;
	struct linux_dma_map *ldm;

	mutex_enter(&ld->ld_lock);
	ldm = rb_tree_find_node(&ld->ld_maps, &addr);
	if (ldm != NULL)
		bus_dmamap_sync(ldm->ldm_tag, ldm->ldm_map, 0,
		    MIN(size, ldm->ldm_size), op);
	mutex_exit(&ld->ld_lock);
	if (ldm == NULL)
		membar_sync();	/* untracked: coherent, order only */
}

void
dma_sync_single_for_cpu(struct device *dev, dma_addr_t addr, size_t size,
    enum dma_data_direction dir)
{

	sync_single(dev, addr, size, post_sync(dir));
}

void
dma_sync_single_for_device(struct device *dev, dma_addr_t addr, size_t size,
    enum dma_data_direction dir)
{

	sync_single(dev, addr, size, pre_sync(dir));
}

/*
 * Whether entry sg is one physical run: always for an entry made from
 * pages; for one made from a kernel buffer (sg_set_buf), only if the
 * buffer's pages follow each other in physical memory.
 */
static bool
sg_buf_contiguous(const struct scatterlist *sg)
{
	vaddr_t va, end;
	paddr_t pa0, pa;

	if (sg->nb_kva == 0 || sg->length == 0)
		return true;
	va = sg->nb_kva;
	end = va + sg->length;
	if (!pmap_extract(pmap_kernel(), va, &pa0))
		return false;
	for (va = trunc_page(va) + PAGE_SIZE; va < end; va += PAGE_SIZE) {
		if (!pmap_extract(pmap_kernel(), va, &pa) ||
		    pa != trunc_page(pa0) + (va - trunc_page(sg->nb_kva)))
			return false;
	}
	return true;
}

/*
 * Scatterlists: one map for the list, in its first entry.  Returns
 * the number of DMA segments (entries may have been coalesced); the
 * first that many entries carry them, the rest have length 0.
 */
int
dma_map_sg_attrs(struct device *dev, struct scatterlist *sgl, int nents,
    enum dma_data_direction dir, unsigned long attrs)
{
	struct linux_dma *ld = dev->dma_nb;
	const km_flag_t km = linux_can_sleep() ? KM_SLEEP : KM_NOSLEEP;
	bus_dma_segment_t *segs;
	struct scatterlist *sg;
	bus_dmamap_t map;
	bus_size_t total = 0;
	int i, n, error;

	KASSERT(ld != NULL);
	KASSERT(nents > 0);
	/* Zeroed: bus_dmamap_load_raw reads the port's own fields too.  */
	segs = kmem_zalloc(nents * sizeof(*segs), km);
	if (segs == NULL)
		return 0;
	for_each_sg(sgl, sg, nents, i) {
		if (!sg_buf_contiguous(sg)) {
			/*
			 * One entry, more than one physical run: kmem(9)
			 * memory is contiguous only virtually, unlike Linux's
			 * kmalloc memory.  Refuse rather than let the device
			 * reach the wrong pages.
			 */
			printf("%s: entry %d (%u bytes at %p) is not physically"
			    " contiguous\n", __func__, i, sg->length,
			    (void *)sg->nb_kva);
			error = EINVAL;
			goto out;
		}
		segs[i].ds_addr = sg_phys(sg);
		segs[i].ds_len = sg->length;
		total += sg->length;
	}
	error = bus_dmamap_create(ld->ld_tag, total, nents, ld->ld_max_seg,
	    0, dma_flags(), &map);
	if (error)
		goto out;
	error = bus_dmamap_load_raw(ld->ld_tag, map, segs, nents, total,
	    dma_flags() | dir_flags(dir));
	if (error) {
		bus_dmamap_destroy(ld->ld_tag, map);
		goto out;
	}
	/*
	 * For a new buffer this sync is what takes the pages' zero-fill
	 * out of the CPU cache, before anything is written past the cache
	 * (tests/models/dma/FreshPage.tla: Flushed).
	 */
	if ((attrs & DMA_ATTR_SKIP_CPU_SYNC) == 0)
		bus_dmamap_sync(ld->ld_tag, map, 0, total, pre_sync(dir));
	n = map->dm_nsegs;
	for_each_sg(sgl, sg, nents, i) {
		if (i < n) {
			sg_dma_address(sg) = map->dm_segs[i].ds_addr;
			sg_dma_len(sg) = map->dm_segs[i].ds_len;
		} else {
			sg_dma_address(sg) = 0;
			sg_dma_len(sg) = 0;
		}
	}
	sgl->dma_map = map;
	sgl->dma_tag = ld->ld_tag;
out:	kmem_free(segs, nents * sizeof(*segs));
	return error ? 0 : n;
}

void
dma_unmap_sg_attrs(struct device *dev, struct scatterlist *sgl, int nents,
    enum dma_data_direction dir, unsigned long attrs)
{
	bus_dmamap_t map = sgl->dma_map;

	if (map == NULL)
		return;
	if ((attrs & DMA_ATTR_SKIP_CPU_SYNC) == 0)
		bus_dmamap_sync(sgl->dma_tag, map, 0, map->dm_mapsize,
		    post_sync(dir));
	bus_dmamap_unload(sgl->dma_tag, map);
	bus_dmamap_destroy(sgl->dma_tag, map);
	sgl->dma_map = NULL;
	sgl->dma_tag = NULL;
}

void
dma_sync_sg_for_cpu(struct device *dev, struct scatterlist *sgl, int nents,
    enum dma_data_direction dir)
{

	if (sgl->dma_map != NULL)
		bus_dmamap_sync(sgl->dma_tag, sgl->dma_map, 0,
		    sgl->dma_map->dm_mapsize, post_sync(dir));
}

void
dma_sync_sg_for_device(struct device *dev, struct scatterlist *sgl,
    int nents, enum dma_data_direction dir)
{

	if (sgl->dma_map != NULL)
		bus_dmamap_sync(sgl->dma_tag, sgl->dma_map, 0,
		    sgl->dma_map->dm_mapsize, pre_sync(dir));
}

/*
 * Coherent allocations: physically contiguous, zeroed, within the
 * coherent mask, mapped in the kernel (write-combining on request).
 */
static int
set_pages_cache(bus_dma_segment_t *seg, size_t size, u_int mode)
{
#ifdef __HAVE_PMAP_CACHEATTR
	const size_t n = atop(round_page(size));
	struct vm_page **pgs;
	size_t i;
	int error;

	pgs = kmem_alloc(n * sizeof(*pgs), KM_SLEEP);
	for (i = 0; i < n; i++)
		pgs[i] = PHYS_TO_VM_PAGE(seg->ds_addr + ptoa(i));
	error = pmap_page_set_cacheattr(pgs, n, mode);
	kmem_free(pgs, n * sizeof(*pgs));
	return error;
#elif defined(__arm__) || defined(__aarch64__)
	/*
	 * The attribute comes with the kernel mapping: arm's
	 * bus_dmamem_map maps BUS_DMA_PREFETCHABLE write-combining (and
	 * BUS_DMA_COHERENT uncached) and keeps the caches clean.
	 */
	return 0;
#else
	return mode == PMAP_WRITE_BACK ? 0 : EOPNOTSUPP;
#endif
}

void *
dma_alloc_attrs(struct device *dev, size_t size, dma_addr_t *addrp,
    gfp_t gfp, unsigned long attrs)
{
	struct linux_dma *ld = dev->dma_nb;
	struct linux_dma_map *ldm;
	const bool wc = (attrs & DMA_ATTR_WRITE_COMBINE) != 0;
	int nseg, error;

	*addrp = DMA_MAPPING_ERROR;
	if (ld == NULL || size == 0)
		return NULL;
	size = round_page(size);
	ldm = kmem_zalloc(sizeof(*ldm), KM_SLEEP);
	ldm->ldm_tag = ld->ld_ctag;
	ldm->ldm_size = size;

	error = bus_dmamem_alloc(ldm->ldm_tag, size, PAGE_SIZE, 0,
	    &ldm->ldm_seg, 1, &nseg, BUS_DMA_WAITOK);
	if (error)
		goto fail0;
	if (wc) {
		if (set_pages_cache(&ldm->ldm_seg, size, PMAP_WRITE_COMBINE))
			goto fail1;
		ldm->ldm_cache = PMAP_WRITE_COMBINE;
	}
	error = bus_dmamem_map(ldm->ldm_tag, &ldm->ldm_seg, 1, size,
	    &ldm->ldm_kva, BUS_DMA_WAITOK | BUS_DMA_COHERENT |
	    (wc ? BUS_DMA_PREFETCHABLE : 0));
	if (error)
		goto fail2;
	memset(ldm->ldm_kva, 0, size);
	error = bus_dmamap_create(ldm->ldm_tag, size, 1, size, 0,
	    BUS_DMA_WAITOK, &ldm->ldm_map);
	if (error)
		goto fail3;
	error = bus_dmamap_load_raw(ldm->ldm_tag, ldm->ldm_map, &ldm->ldm_seg,
	    1, size, BUS_DMA_WAITOK);
	if (error)
		goto fail4;
	ldm->ldm_addr = ldm->ldm_map->dm_segs[0].ds_addr;

	mutex_enter(&ld->ld_lock);
	if (rb_tree_insert_node(&ld->ld_maps, ldm) != ldm)
		panic("%s: DMA address %#jx mapped twice", __func__,
		    (uintmax_t)ldm->ldm_addr);
	mutex_exit(&ld->ld_lock);
	*addrp = ldm->ldm_addr;
	return ldm->ldm_kva;

fail4:	bus_dmamap_destroy(ldm->ldm_tag, ldm->ldm_map);
fail3:	bus_dmamem_unmap(ldm->ldm_tag, ldm->ldm_kva, size);
fail2:	if (ldm->ldm_cache)
		(void)set_pages_cache(&ldm->ldm_seg, size, PMAP_WRITE_BACK);
fail1:	bus_dmamem_free(ldm->ldm_tag, &ldm->ldm_seg, 1);
fail0:	kmem_free(ldm, sizeof(*ldm));
	return NULL;
}

void
dma_free_attrs(struct device *dev, size_t size, void *vaddr, dma_addr_t addr,
    unsigned long attrs)
{
	struct linux_dma *ld = dev->dma_nb;
	struct linux_dma_map *ldm;

	if (vaddr == NULL)
		return;
	mutex_enter(&ld->ld_lock);
	ldm = rb_tree_find_node(&ld->ld_maps, &addr);
	if (ldm != NULL)
		rb_tree_remove_node(&ld->ld_maps, ldm);
	mutex_exit(&ld->ld_lock);
	KASSERTMSG(ldm != NULL && ldm->ldm_kva == vaddr,
	    "%s: %p/%#jx was not allocated by dma_alloc_attrs", __func__,
	    vaddr, (uintmax_t)addr);
	bus_dmamap_unload(ldm->ldm_tag, ldm->ldm_map);
	bus_dmamap_destroy(ldm->ldm_tag, ldm->ldm_map);
	bus_dmamem_unmap(ldm->ldm_tag, ldm->ldm_kva, ldm->ldm_size);
	if (ldm->ldm_cache)
		(void)set_pages_cache(&ldm->ldm_seg, ldm->ldm_size,
		    PMAP_WRITE_BACK);
	bus_dmamem_free(ldm->ldm_tag, &ldm->ldm_seg, 1);
	kmem_free(ldm, sizeof(*ldm));
}

/* The coherent allocation at addr, as dma_alloc_attrs made it.  */
static struct linux_dma_map *
dma_coherent_lookup(struct device *dev, void *vaddr, dma_addr_t addr)
{
	struct linux_dma *ld = dev->dma_nb;
	struct linux_dma_map *ldm;

	mutex_enter(&ld->ld_lock);
	ldm = rb_tree_find_node(&ld->ld_maps, &addr);
	mutex_exit(&ld->ld_lock);
	KASSERTMSG(ldm != NULL && ldm->ldm_kva == vaddr,
	    "%p/%#jx was not allocated by dma_alloc_attrs", vaddr,
	    (uintmax_t)addr);
	return ldm;
}

/*
 * dma_get_sgtable_attrs(dev, sgt, vaddr, addr, size, attrs)
 *
 *	The pages of a coherent allocation as a scatter list (for
 *	exporting it): one entry, the allocation being one physically
 *	contiguous segment.
 */
int
dma_get_sgtable_attrs(struct device *dev, struct sg_table *sgt, void *vaddr,
    dma_addr_t addr, size_t size, unsigned long attrs)
{
	struct linux_dma_map *ldm = dma_coherent_lookup(dev, vaddr, addr);
	int ret;

	KASSERT(size <= ldm->ldm_size);
	if ((ret = sg_alloc_table(sgt, 1, GFP_KERNEL)) != 0)
		return ret;
	sg_set_page(sgt->sgl, pfn_to_page(atop(ldm->ldm_seg.ds_addr)),
	    PAGE_ALIGN(size), 0);
	return 0;
}

/*
 * dma_mmap_attrs(dev, vma, vaddr, addr, size, attrs)
 *
 *	Map a coherent allocation into vma, from vma->vm_pgoff pages into
 *	it, with the cache mode it was allocated with.
 */
int
dma_mmap_attrs(struct device *dev, struct vm_area_struct *vma, void *vaddr,
    dma_addr_t addr, size_t size, unsigned long attrs)
{
	struct linux_dma_map *ldm = dma_coherent_lookup(dev, vaddr, addr);
	const unsigned long npages = PAGE_ALIGN(size) >> PAGE_SHIFT;

	if (vma->vm_pgoff >= atop(ldm->ldm_size) ||
	    npages > atop(ldm->ldm_size) - vma->vm_pgoff)
		return -ENXIO;
	if (attrs & DMA_ATTR_WRITE_COMBINE)
		vma->vm_page_prot = pgprot_writecombine(vma->vm_page_prot);
	return remap_pfn_range(vma, vma->vm_start,
	    atop(ldm->ldm_seg.ds_addr) + vma->vm_pgoff, npages << PAGE_SHIFT,
	    vma->vm_page_prot);
}

/*
 * dma_mmap_pages(dev, vma, size, page)
 *
 *	Map size bytes of physically contiguous pages from page into vma,
 *	from vma->vm_pgoff pages in.
 */
int
dma_mmap_pages(struct device *dev, struct vm_area_struct *vma, size_t size,
    struct page *page)
{

	return remap_pfn_range(vma, vma->vm_start,
	    page_to_pfn(page) + vma->vm_pgoff, PAGE_ALIGN(size),
	    vma->vm_page_prot);
}
