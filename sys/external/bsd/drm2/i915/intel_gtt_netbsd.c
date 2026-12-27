/*	$NetBSD$	*/

/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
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

/*
 * What Linux's x86 platform code and its intel-gtt driver give i915:
 *
 * - intel_graphics_stolen_res, the memory the firmware set aside for
 *   the GPU ("stolen"), found from the host bridge's and the GPU's PCI
 *   configuration, by GPU id, before i915 probes the GPU
 *   (intel_graphics_stolen_init, called by the attachment);
 *
 * - the GTT of the GMCH chipsets (gen2 to gen5), which i915 programs
 *   through intel_gmch_*: here through agp(4)'s agp_i810, which owns
 *   the GTT on those chipsets.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/types.h>
#include <sys/agpio.h>
#include <sys/bus.h>
#include <sys/errno.h>
#include <sys/systm.h>

#include <dev/pci/pcivar.h>		/* XXX agpvar.h needs...  */
#include <dev/pci/agpvar.h>
#include <dev/pci/agp_i810var.h>

#include <linux/agp_backend.h>
#include <linux/ioport.h>
#include <linux/pci.h>
#include <linux/scatterlist.h>

#include <drm/intel/i915_drm.h>
#include <drm/intel/intel-gtt.h>
#include <drm/intel/pciids.h>

#include "i915_netbsd.h"

struct resource intel_graphics_stolen_res;

static uint8_t
pci_conf_read8(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t reg)
{
	uint32_t v;

	v = pci_conf_read(pc, tag, reg & ~3);

	return 0xff & (v >> (8 * (reg & 3)));
}

static uint8_t
pci_read8(pci_chipset_tag_t pc, int bus, int dev, int func, bus_size_t reg)
{
	pcitag_t tag = pci_make_tag(pc, bus, dev, func);

	return pci_conf_read8(pc, tag, reg);
}

static uint16_t
pci_conf_read16(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t reg)
{
	uint32_t v;

	KASSERT((reg & 1) == 0);

	v = pci_conf_read(pc, tag, reg & ~2);

	return 0xffff & (v >> (8 * (reg & 2)));
}

static uint16_t
pci_read16(pci_chipset_tag_t pc, int bus, int dev, int func, bus_size_t reg)
{
	pcitag_t tag = pci_make_tag(pc, bus, dev, func);

	return pci_conf_read16(pc, tag, reg);
}

/*
 * Stolen memory: its size from the graphics control register (of the
 * host bridge before gen6, of the GPU since), its base from the top of
 * memory (gen2) or the GPU's base of stolen memory register.
 */

static bus_size_t
i830_tseg_size(pci_chipset_tag_t pc)
{
	uint8_t esmramc = pci_read8(pc, 0, 0, 0, I830_ESMRAMC);

	if ((esmramc & TSEG_ENABLE) == 0)
		return 0;

	return (esmramc & I830_TSEG_SIZE_1M) ? 1024*1024 : 512*1024;
}

static bus_size_t
i845_tseg_size(pci_chipset_tag_t pc)
{
	uint8_t esmramc = pci_read8(pc, 0, 0, 0, I845_ESMRAMC);

	if ((esmramc & TSEG_ENABLE) == 0)
		return 0;

	switch (esmramc & I845_TSEG_SIZE_MASK) {
	case I845_TSEG_SIZE_512K:
		return 512*1024;
	case I845_TSEG_SIZE_1M:
		return 1024*1024;
	default:
		return 0;
	}
}

static bus_size_t
i85x_tseg_size(pci_chipset_tag_t pc)
{
	uint8_t esmramc = pci_read8(pc, 0, 0, 0, I85X_ESMRAMC);

	if ((esmramc & TSEG_ENABLE) == 0)
		return 0;

	return 1024*1024;
}

static bus_size_t
i830_tom(pci_chipset_tag_t pc)
{
	uint8_t drb3 = pci_read8(pc, 0, 0, 0, I830_DRB3);

	return (bus_size_t)32*1024*1024 * drb3;
}

static bus_size_t
i85x_tom(pci_chipset_tag_t pc)
{
	uint8_t drb3 = pci_read8(pc, 0, 0, 1, I85X_DRB3);

	return (bus_size_t)32*1024*1024 * drb3;
}

static bus_size_t
i830_stolen_size(pci_chipset_tag_t pc, pcitag_t tag)
{
	uint16_t gmch_ctrl = pci_read16(pc, 0, 0, 0, I830_GMCH_CTRL);

	switch (gmch_ctrl & I830_GMCH_GMS_MASK) {
	case I830_GMCH_GMS_STOLEN_512:
		return 512*1024;
	case I830_GMCH_GMS_STOLEN_1024:
		return 1024*1024;
	case I830_GMCH_GMS_STOLEN_8192:
		return 8*1024*1024;
	case I830_GMCH_GMS_LOCAL:
	default:
		aprint_error("%s: invalid gmch_ctrl 0x%04x\n", __func__,
		    gmch_ctrl);
		return 0;
	}
}

static bus_size_t
gen3_stolen_size(pci_chipset_tag_t pc, pcitag_t tag)
{
	uint16_t gmch_ctrl = pci_read16(pc, 0, 0, 0, I830_GMCH_CTRL);

	switch (gmch_ctrl & I855_GMCH_GMS_MASK) {
	case I855_GMCH_GMS_STOLEN_1M:
		return 1024*1024;
	case I855_GMCH_GMS_STOLEN_4M:
		return 4*1024*1024;
	case I855_GMCH_GMS_STOLEN_8M:
		return 8*1024*1024;
	case I855_GMCH_GMS_STOLEN_16M:
		return 16*1024*1024;
	case I855_GMCH_GMS_STOLEN_32M:
		return 32*1024*1024;
	case I915_GMCH_GMS_STOLEN_48M:
		return 48*1024*1024;
	case I915_GMCH_GMS_STOLEN_64M:
		return 64*1024*1024;
	case G33_GMCH_GMS_STOLEN_128M:
		return 128*1024*1024;
	case G33_GMCH_GMS_STOLEN_256M:
		return 256*1024*1024;
	case INTEL_GMCH_GMS_STOLEN_96M:
		return 96*1024*1024;
	case INTEL_GMCH_GMS_STOLEN_160M:
		return 160*1024*1024;
	case INTEL_GMCH_GMS_STOLEN_224M:
		return 224*1024*1024;
	case INTEL_GMCH_GMS_STOLEN_352M:
		return 352*1024*1024;
	default:
		aprint_error("%s: invalid gmch_ctrl 0x%04x\n", __func__,
		    gmch_ctrl);
		return 0;
	}
}

static bus_size_t
gen6_stolen_size(pci_chipset_tag_t pc, pcitag_t tag)
{
	uint16_t gmch_ctrl = pci_conf_read16(pc, tag, SNB_GMCH_CTRL);
	uint16_t gms = (gmch_ctrl >> SNB_GMCH_GMS_SHIFT) & SNB_GMCH_GMS_MASK;

	return (bus_size_t)32*1024*1024 * gms;
}

static bus_size_t
gen8_stolen_size(pci_chipset_tag_t pc, pcitag_t tag)
{
	uint16_t gmch_ctrl = pci_conf_read16(pc, tag, SNB_GMCH_CTRL);
	uint16_t gms = (gmch_ctrl >> BDW_GMCH_GMS_SHIFT) & BDW_GMCH_GMS_MASK;

	return (bus_size_t)32*1024*1024 * gms;
}

static bus_size_t
chv_stolen_size(pci_chipset_tag_t pc, pcitag_t tag)
{
	uint16_t gmch_ctrl = pci_conf_read16(pc, tag, SNB_GMCH_CTRL);
	uint16_t gms = (gmch_ctrl >> SNB_GMCH_GMS_SHIFT) & SNB_GMCH_GMS_MASK;

	if (gms <= 0x10)
		return (bus_size_t)32*1024*1024 * gms;
	else if (gms <= 0x16)
		return (bus_size_t)(8 + 4*(gms - 0x11))*1024*1024;
	else
		return (bus_size_t)(36 + 4*(gms - 0x17))*1024*1024;
}

static bus_size_t
gen9_stolen_size(pci_chipset_tag_t pc, pcitag_t tag)
{
	uint16_t gmch_ctrl = pci_conf_read16(pc, tag, SNB_GMCH_CTRL);
	uint16_t gms = (gmch_ctrl >> BDW_GMCH_GMS_SHIFT) & BDW_GMCH_GMS_MASK;

	if (gms <= 0xef)
		return (bus_size_t)32*1024*1024 * gms;
	else
		return (bus_size_t)(4 + 4*(gms - 0xf0))*1024*1024;
}

static bus_addr_t
i830_stolen_base(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t stolen_size)
{

	return i830_tom(pc) - i830_tseg_size(pc) - stolen_size;
}

static bus_addr_t
i845_stolen_base(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t stolen_size)
{

	return i830_tom(pc) - i845_tseg_size(pc) - stolen_size;
}

static bus_addr_t
i85x_stolen_base(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t stolen_size)
{

	return i85x_tom(pc) - i85x_tseg_size(pc) - stolen_size;
}

static bus_addr_t
i865_stolen_base(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t stolen_size)
{
	uint16_t toud = pci_read16(pc, 0, 0, 0, I865_TOUD);

	return i845_tseg_size(pc) + (64*1024 * toud);
}

static bus_addr_t
gen3_stolen_base(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t stolen_size)
{
	uint32_t bsm = pci_conf_read(pc, tag, INTEL_BSM);

	return bsm & INTEL_BSM_MASK;
}

static bus_addr_t
gen11_stolen_base(pci_chipset_tag_t pc, pcitag_t tag, bus_size_t stolen_size)
{
	uint64_t bsm;

	bsm = pci_conf_read(pc, tag, INTEL_GEN11_BSM_DW0) & INTEL_BSM_MASK;
	bsm |= (uint64_t)pci_conf_read(pc, tag, INTEL_GEN11_BSM_DW1) << 32;

	return bsm;
}

struct intel_stolen_ops {
	bus_size_t	(*size)(pci_chipset_tag_t, pcitag_t);
	bus_addr_t	(*base)(pci_chipset_tag_t, pcitag_t, bus_size_t);
};

static const struct intel_stolen_ops i830_stolen_ops = {
	.size = i830_stolen_size,
	.base = i830_stolen_base,
};

static const struct intel_stolen_ops i845_stolen_ops = {
	.size = i830_stolen_size,
	.base = i845_stolen_base,
};

static const struct intel_stolen_ops i85x_stolen_ops = {
	.size = gen3_stolen_size,
	.base = i85x_stolen_base,
};

static const struct intel_stolen_ops i865_stolen_ops = {
	.size = gen3_stolen_size,
	.base = i865_stolen_base,
};

static const struct intel_stolen_ops gen3_stolen_ops = {
	.size = gen3_stolen_size,
	.base = gen3_stolen_base,
};

static const struct intel_stolen_ops gen6_stolen_ops = {
	.size = gen6_stolen_size,
	.base = gen3_stolen_base,
};

static const struct intel_stolen_ops gen8_stolen_ops = {
	.size = gen8_stolen_size,
	.base = gen3_stolen_base,
};

static const struct intel_stolen_ops gen9_stolen_ops = {
	.size = gen9_stolen_size,
	.base = gen3_stolen_base,
};

static const struct intel_stolen_ops chv_stolen_ops = {
	.size = chv_stolen_size,
	.base = gen3_stolen_base,
};

static const struct intel_stolen_ops gen11_stolen_ops = {
	.size = gen9_stolen_size,
	.base = gen11_stolen_base,
};

/*
 * The GPUs whose stolen memory the system reports this way: the
 * integrated ones up to gen12.  Later ones (Meteor Lake on) have i915
 * find it itself.
 */
struct intel_stolen_id {
	uint16_t			device;
	const struct intel_stolen_ops	*ops;
};
#define	INTEL_STOLEN(id, ops)	{ (id), (ops) }

static const struct intel_stolen_id intel_stolen_ids[] = {
	INTEL_I830_IDS(INTEL_STOLEN, &i830_stolen_ops),
	INTEL_I845G_IDS(INTEL_STOLEN, &i845_stolen_ops),
	INTEL_I85X_IDS(INTEL_STOLEN, &i85x_stolen_ops),
	INTEL_I865G_IDS(INTEL_STOLEN, &i865_stolen_ops),
	INTEL_I915G_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_I915GM_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_I945G_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_I945GM_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_VLV_IDS(INTEL_STOLEN, &gen6_stolen_ops),
	INTEL_PNV_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_I965G_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_G33_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_I965GM_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_GM45_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_G45_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_ILK_IDS(INTEL_STOLEN, &gen3_stolen_ops),
	INTEL_SNB_IDS(INTEL_STOLEN, &gen6_stolen_ops),
	INTEL_IVB_IDS(INTEL_STOLEN, &gen6_stolen_ops),
	INTEL_HSW_IDS(INTEL_STOLEN, &gen6_stolen_ops),
	INTEL_BDW_IDS(INTEL_STOLEN, &gen8_stolen_ops),
	INTEL_CHV_IDS(INTEL_STOLEN, &chv_stolen_ops),
	INTEL_SKL_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_BXT_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_KBL_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_CFL_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_WHL_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_CML_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_GLK_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_CNL_IDS(INTEL_STOLEN, &gen9_stolen_ops),
	INTEL_ICL_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_EHL_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_JSL_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_TGL_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_RKL_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_ADLS_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_ADLP_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_ADLN_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_RPLS_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_RPLU_IDS(INTEL_STOLEN, &gen11_stolen_ops),
	INTEL_RPLP_IDS(INTEL_STOLEN, &gen11_stolen_ops),
};

/*
 * Set intel_graphics_stolen_res for the Intel GPU pa attaches, before
 * i915 probes it.  Left empty (i915 then goes without stolen memory)
 * for other devices and where the registers report none.
 */
void
intel_graphics_stolen_init(const struct pci_attach_args *pa)
{
	const struct intel_stolen_ops *ops;
	bus_size_t size;
	bus_addr_t base;
	unsigned i;

	intel_graphics_stolen_res = DEFINE_RES_MEM(0, 0);
	intel_graphics_stolen_res.name = "Graphics Stolen Memory";
	if (PCI_VENDOR(pa->pa_id) != PCI_VENDOR_INTEL)
		return;
	/*
	 * boot -x: the registers this reads (graphics control, base of
	 * stolen memory, the 64-bit base of gen11 on).
	 */
	aprint_debug("i915: GMCH_CTRL 0x%04x BSM 0x%08x BSM64 0x%08x%08x\n",
	    pci_conf_read16(pa->pa_pc, pa->pa_tag, SNB_GMCH_CTRL),
	    pci_conf_read(pa->pa_pc, pa->pa_tag, INTEL_BSM),
	    pci_conf_read(pa->pa_pc, pa->pa_tag, INTEL_GEN11_BSM_DW1),
	    pci_conf_read(pa->pa_pc, pa->pa_tag, INTEL_GEN11_BSM_DW0));
	for (i = 0; i < __arraycount(intel_stolen_ids); i++) {
		if (intel_stolen_ids[i].device == PCI_PRODUCT(pa->pa_id))
			break;
	}
	if (i == __arraycount(intel_stolen_ids)) {
		aprint_debug("i915: device 0x%04x: stolen memory left to i915\n",
		    PCI_PRODUCT(pa->pa_id));
		return;
	}
	ops = intel_stolen_ids[i].ops;
	size = (*ops->size)(pa->pa_pc, pa->pa_tag);
	base = size == 0 ? 0 : (*ops->base)(pa->pa_pc, pa->pa_tag, size);
	if (size == 0 || base == 0) {
		aprint_debug("i915: no stolen memory (base 0x%"PRIxMAX
		    ", %"PRIuMAX" bytes)\n", (uintmax_t)base, (uintmax_t)size);
		return;
	}
	intel_graphics_stolen_res =
	    DEFINE_RES_MEM((resource_size_t)base, (resource_size_t)size);
	intel_graphics_stolen_res.name = "Graphics Stolen Memory";
	aprint_debug("i915: stolen memory 0x%"PRIxMAX", %"PRIuMAX" MB\n",
	    (uintmax_t)base, (uintmax_t)size >> 20);
}

/*
 * The GMCH GTT, through agp_i810.
 */

/*
 * The entry at off, as agp_i810_write_gtt_entry wrote it: the bus
 * address it maps, and its flags (AGP_I810_GTT_*) in *flagsp.
 */
static bus_addr_t
intel_gtt_read_pte(struct agp_i810_softc *isc, off_t off, int *flagsp)
{
	uint32_t pte;
	bus_addr_t addr;

	pte = bus_space_read_4(isc->gtt_bst, isc->gtt_bsh,
	    4*(off >> AGP_PAGE_SHIFT));
	*flagsp = pte & 0x7;
	addr = pte & ~(uint32_t)0xfff;
	if (sizeof(bus_addr_t) > sizeof(uint32_t) &&
	    (isc->chiptype == CHIP_I965 ||
		isc->chiptype == CHIP_G33 ||
		isc->chiptype == CHIP_PINEVIEW ||
		isc->chiptype == CHIP_G4X))
		addr |= (bus_addr_t)(pte & 0xf0) << 28;
	return addr;
}

/* Access to this should be single-threaded.  */
static struct {
	bus_dma_segment_t	scratch_seg;
	bus_dmamap_t		scratch_map;
} intel_gtt;

void
intel_gmch_gtt_get(u64 *gtt_total, phys_addr_t *mappable_base,
    resource_size_t *mappable_end)
{
	struct agp_softc *const sc = agp_i810_sc;
	struct agp_i810_softc *isc;

	if (sc == NULL) {
		*gtt_total = 0;
		*mappable_base = 0;
		*mappable_end = 0;
		return;
	}
	isc = sc->as_chipc;
	*gtt_total = (u64)(isc->gtt_size / sizeof(uint32_t)) << PAGE_SHIFT;
	*mappable_base = sc->as_apaddr;
	*mappable_end = sc->as_apsize;
}

int
intel_gmch_probe(struct pci_dev *bridge_pdev __unused,
    struct pci_dev *gpu_pdev __unused, struct agp_bridge_data *bridge __unused)
{
	struct agp_softc *const sc = agp_i810_sc;
	int nsegs;
	int error;

	if (sc == NULL)
		return 0;

	error = bus_dmamem_alloc(sc->as_dmat, PAGE_SIZE, PAGE_SIZE, 0,
	    &intel_gtt.scratch_seg, 1, &nsegs, BUS_DMA_WAITOK);
	if (error)
		goto fail0;
	KASSERT(nsegs == 1);

	error = bus_dmamap_create(sc->as_dmat, PAGE_SIZE, 1, PAGE_SIZE, 0,
	    BUS_DMA_WAITOK, &intel_gtt.scratch_map);
	if (error)
		goto fail1;

	error = bus_dmamap_load_raw(sc->as_dmat, intel_gtt.scratch_map,
	    &intel_gtt.scratch_seg, 1, PAGE_SIZE, BUS_DMA_WAITOK);
	if (error)
		goto fail2;

	/* Success!  */
	return 1;

fail2:	bus_dmamap_destroy(sc->as_dmat, intel_gtt.scratch_map);
fail1:	bus_dmamem_free(sc->as_dmat, &intel_gtt.scratch_seg, 1);
fail0:	KASSERT(error);
	return 0;
}

void
intel_gmch_remove(void)
{
	struct agp_softc *const sc = agp_i810_sc;

	bus_dmamap_unload(sc->as_dmat, intel_gtt.scratch_map);
	bus_dmamap_destroy(sc->as_dmat, intel_gtt.scratch_map);
	bus_dmamem_free(sc->as_dmat, &intel_gtt.scratch_seg, 1);
}

bool
intel_gmch_enable_gtt(void)
{
	struct agp_softc *const sc = agp_i810_sc;

	if (sc == NULL)
		return false;
	agp_i810_reset(sc->as_chipc);
	return true;
}

void
intel_gmch_gtt_flush(void)
{

	KASSERT(agp_i810_sc != NULL);
	agp_i810_chipset_flush(agp_i810_sc->as_chipc);
}

static int
intel_gtt_flags(unsigned flags)
{
	int gtt_flags = AGP_I810_GTT_VALID;

	switch (flags & ~AGP_USER_CACHED_MEMORY_GFDT) {
	case AGP_USER_MEMORY:
		break;
	case AGP_USER_CACHED_MEMORY:
		gtt_flags |= AGP_I810_GTT_CACHED;
		break;
	default:
		panic("invalid intel gtt flags: %x", flags);
	}

	return gtt_flags;
}

static void
intel_gtt_write(struct agp_i810_softc *isc, off_t va, bus_addr_t addr,
    int gtt_flags)
{
	int error;

	error = agp_i810_write_gtt_entry(isc, va, addr, gtt_flags);
	if (error)
		device_printf(agp_i810_sc->as_dev,
		    "write gtt entry %"PRIxMAX" -> %"PRIxMAX
		    " (flags=%x) failed: %d\n",
		    (uintmax_t)va, (uintmax_t)addr, gtt_flags, error);
}

void
intel_gmch_gtt_insert_page(dma_addr_t addr, unsigned int pg,
    unsigned int flags)
{
	struct agp_i810_softc *const isc = agp_i810_sc->as_chipc;
	const off_t va = (off_t)pg << PAGE_SHIFT;

	intel_gtt_write(isc, va, addr, intel_gtt_flags(flags));
	agp_i810_post_gtt_entry(isc, va);
	intel_gmch_gtt_flush();
}

void
intel_gmch_gtt_insert_sg_entries(struct sg_table *st, unsigned int pg_start,
    unsigned int flags)
{
	struct agp_i810_softc *const isc = agp_i810_sc->as_chipc;
	const int gtt_flags = intel_gtt_flags(flags);
	off_t va = (off_t)pg_start << PAGE_SHIFT;
	struct scatterlist *sg;
	unsigned i;

	for_each_sg(st->sgl, sg, st->nents, i) {
		bus_addr_t addr = sg_dma_address(sg);
		bus_size_t len;

		KASSERTMSG((sg_dma_len(sg) & (PAGE_SIZE - 1)) == 0,
		    "segment length not divisible by PAGE_SIZE: %jx",
		    (uintmax_t)sg_dma_len(sg));
		for (len = sg_dma_len(sg); len >= PAGE_SIZE;
		     len -= PAGE_SIZE, addr += PAGE_SIZE, va += PAGE_SIZE)
			intel_gtt_write(isc, va, addr, gtt_flags);
	}
	if (va != (off_t)pg_start << PAGE_SHIFT)
		agp_i810_post_gtt_entry(isc, va - PAGE_SIZE);
	intel_gmch_gtt_flush();
}

void
intel_gmch_gtt_clear_range(unsigned int first_entry, unsigned int num_entries)
{
	struct agp_i810_softc *const isc = agp_i810_sc->as_chipc;
	const bus_addr_t addr = intel_gtt.scratch_map->dm_segs[0].ds_addr;
	off_t va = (off_t)first_entry << PAGE_SHIFT;

	if (num_entries == 0)
		return;
	while (num_entries--) {
		intel_gtt_write(isc, va, addr, AGP_I810_GTT_VALID);
		va += PAGE_SIZE;
	}
	agp_i810_post_gtt_entry(isc, va - PAGE_SIZE);
}

dma_addr_t
intel_gmch_gtt_read_entry(unsigned int pg, bool *is_present, bool *is_local)
{
	struct agp_i810_softc *const isc = agp_i810_sc->as_chipc;
	bus_addr_t addr;
	int flags;

	addr = intel_gtt_read_pte(isc, (off_t)pg << PAGE_SHIFT, &flags);
	*is_present = (flags & AGP_I810_GTT_VALID) != 0;
	*is_local = (flags & AGP_I810_GTT_CACHED) == AGP_I810_GTT_I810_DCACHE;
	return addr;
}
