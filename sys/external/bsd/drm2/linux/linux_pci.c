/*	$NetBSD: linux_pci.c,v 1.30 2024/06/24 21:23:53 riastradh Exp $	*/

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

#ifdef _KERNEL_OPT
#include "acpica.h"
#include "opt_pci.h"
#endif

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_pci.c,v 1.30 2024/06/24 21:23:53 riastradh Exp $");

#include <linux/acpi.h>		/* LINUX_ACPI */
#ifdef LINUX_ACPI
#include <dev/pci/pcivar.h>
#include <dev/acpi/acpivar.h>
#include <dev/acpi/acpi_pci.h>
#endif

#include <sys/kthread.h>
#include <sys/sysctl.h>

#include <sys/once.h>

#include <linux/aperture.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/interrupt.h>
#include <linux/pci.h>
#include <linux/sysfs.h>


device_t
pci_dev_dev(struct pci_dev *pdev)
{

	return pdev->pd_dev;
}

void
pci_set_drvdata(struct pci_dev *pdev, void *drvdata)
{
	dev_set_drvdata(&pdev->dev, drvdata);
}

void *
pci_get_drvdata(struct pci_dev *pdev)
{
	return dev_get_drvdata(&pdev->dev);
}

const char *
pci_name(struct pci_dev *pdev)
{

	/* XXX not sure this has the right format */
	return device_xname(pci_dev_dev(pdev));
}

/* A pci_dev's storage belongs to NetBSD glue or to pci_dev_put.  */
static void
pci_dev_release(struct device *dev)
{
}

/*
 * Give pdev its Linux device, standing for the NetBSD device bsddev.
 * Not added (registered) yet.
 */
static void
pci_dev_linux_init(struct pci_dev *pdev, device_t bsddev)
{

	pdev->dev.bsddev = bsddev;
	device_initialize(&pdev->dev);
	pdev->dev.bus = &linux_pci_bus_type;
	pdev->dev.release = pci_dev_release;
	pdev->dma_mask = DMA_BIT_MASK(32);
	pdev->dev.dma_mask = &pdev->dma_mask;
	pdev->dev.coherent_dma_mask = DMA_BIT_MASK(32);
}

/*
 * Setup enough of a parent that we can access config space.
 * This is gross and grovels pci(4) and ppb(4) internals.
 */
static struct pci_dev *
alloc_fake_parent_device(device_t parent, const struct pci_attach_args *pa)
{

	if (parent == NULL || !device_is_a(parent, "pci"))
		return NULL;

	device_t pparent = device_parent(parent);
	if (pparent == NULL || !device_is_a(pparent, "ppb"))
		return NULL;

	struct pci_softc *pcisc = device_private(parent);
	struct ppb_softc *ppbsc = device_private(pparent);

	struct pci_dev *parentdev = kmem_zalloc(sizeof(*parentdev), KM_SLEEP);

	/* Copy this device's pci_attach_args{} as a base-line. */
	struct pci_attach_args *npa = &parentdev->pd_pa;
	*npa = *pa;

	/* Now update with stuff found in parent. */
	npa->pa_iot = pcisc->sc_iot;
	npa->pa_memt = pcisc->sc_memt;
	npa->pa_dmat = pcisc->sc_dmat;
	npa->pa_dmat64 = pcisc->sc_dmat64;
	npa->pa_pc = pcisc->sc_pc;
	npa->pa_flags = 0;	/* XXX? */

	/* Copy the parent tag, and read some info about it. */
	npa->pa_tag = ppbsc->sc_tag;
	pcireg_t id = pci_conf_read(npa->pa_pc, npa->pa_tag, PCI_ID_REG);
	pcireg_t subid = pci_conf_read(npa->pa_pc, npa->pa_tag,
	    PCI_SUBSYS_ID_REG);
	pcireg_t class = pci_conf_read(npa->pa_pc, npa->pa_tag, PCI_CLASS_REG);

	/*
	 * Fill in as much of pci_attach_args and pci_dev as reasonably possible.
	 * Most of this is not used currently.
	 */
	int bus, device, function;
	pci_decompose_tag(npa->pa_pc, npa->pa_tag, &bus, &device, &function);
	npa->pa_device = device;
	npa->pa_function = function;
	npa->pa_bus = bus;
	npa->pa_id = id;
	npa->pa_class = class;
	npa->pa_intrswiz = pcisc->sc_intrswiz;
	npa->pa_intrtag = pcisc->sc_intrtag;
	npa->pa_intrpin = PCI_INTERRUPT_PIN_NONE;

	parentdev->pd_dev = parent;
	pci_dev_linux_init(parentdev, parent);

	parentdev->bus = NULL;
	parentdev->devfn = device << 3 | function;
	parentdev->vendor = PCI_VENDOR(id);
	parentdev->device = PCI_PRODUCT(id);
	parentdev->subsystem_vendor = PCI_SUBSYS_VENDOR(subid);
	parentdev->subsystem_device = PCI_SUBSYS_ID(subid);
	parentdev->revision = PCI_REVISION(class);
	parentdev->class = __SHIFTOUT(class, 0xffffff00UL); /* ? */

	return parentdev;
}

void
linux_pci_dev_init(struct pci_dev *pdev, device_t dev, device_t parent,
    const struct pci_attach_args *pa, int kludges)
{
	const uint32_t subsystem_id = pci_conf_read(pa->pa_pc, pa->pa_tag,
	    PCI_SUBSYS_ID_REG);
	unsigned i;

	memset(pdev, 0, sizeof(*pdev)); /* paranoia */

	pdev->pd_pa = *pa;
	pdev->pd_kludges = kludges;
	pdev->pd_rom_vaddr = NULL;
	pdev->pd_dev = dev;
	pci_dev_linux_init(pdev, dev);
	/* The bus's DMA tags, for the Linux DMA API (linux_dma.c).  */
	(void)linux_dma_init(&pdev->dev, pa->pa_dmat,
	    pci_dma64_available(pa) ? pa->pa_dmat64 : NULL);
#ifdef LINUX_ACPI
	const int seg = pci_get_segment(pa->pa_pc);
	pdev->pd_ad = acpi_pcidev_find(seg, pa->pa_bus,
	    pa->pa_device, pa->pa_function);
#else
	pdev->pd_ad = NULL;
#endif
	pdev->pd_saved_state = NULL;
	pdev->pd_intr_handles = NULL;
	pdev->bus = kmem_zalloc(sizeof(*pdev->bus), KM_NOSLEEP);
	pdev->bus->pb_pc = pa->pa_pc;
	pdev->bus->pb_dev = parent;
	pdev->bus->number = pa->pa_bus;
	/*
	 * NetBSD doesn't have an easy "am I PCIe" or "give me PCIe speed
	 * from capability" function, but we already emulate the Linux
	 * versions that do.
	 */
	if (pci_is_pcie(pdev)) {
		pdev->bus->max_bus_speed = pcie_get_speed_cap(pdev);
	} else {
		/* XXX: Do AGP/PCI-X, etc.? */
		pdev->bus->max_bus_speed = PCI_SPEED_UNKNOWN;
	}
	pdev->bus->self = alloc_fake_parent_device(parent, pa);
	pdev->devfn = PCI_DEVFN(pa->pa_device, pa->pa_function);
	{
		int off;

		if (pci_get_capability(pa->pa_pc, pa->pa_tag, PCI_CAP_MSI,
			&off, NULL))
			pdev->msi_cap = off;
		if (pci_get_capability(pa->pa_pc, pa->pa_tag, PCI_CAP_MSIX,
			&off, NULL))
			pdev->msix_cap = off;
		if (pci_get_capability(pa->pa_pc, pa->pa_tag,
			PCI_CAP_PCIEXPRESS, &off, NULL))
			pdev->pcie_cap = off;
		if (pci_get_capability(pa->pa_pc, pa->pa_tag, PCI_CAP_PWRMGMT,
			&off, NULL))
			pdev->pm_cap = off;
	}
	pdev->vendor = PCI_VENDOR(pa->pa_id);
	pdev->device = PCI_PRODUCT(pa->pa_id);
	pdev->subsystem_vendor = PCI_SUBSYS_VENDOR(subsystem_id);
	pdev->subsystem_device = PCI_SUBSYS_ID(subsystem_id);
	pdev->revision = PCI_REVISION(pa->pa_class);
	pdev->class = __SHIFTOUT(pa->pa_class, 0xffffff00UL); /* ? */
	pdev->msi_addr_mask = ~(uint64_t)0;

	LIST_INIT(&pdev->pd_iomaps);
	CTASSERT(__arraycount(pdev->pd_resources) == PCI_NUM_RESOURCES);
	/*
	 * Sizing a BAR writes all-ones to it.  Do that only to the device
	 * our driver attaches to: one met by a search (pci_get_class,
	 * pci_get_domain_bus_and_slot, ...) belongs to another driver and
	 * may be in use, and in a bridge the same registers hold its bus
	 * numbers and windows.  Those have no resources here.
	 */
	for (i = 0; dev != NULL && i < PCI_NUM_RESOURCES; i++) {
		const int reg = PCI_BAR(i);

		/*
		 * The register after a 64-bit memory BAR is its upper half,
		 * not a BAR: leave it empty, as Linux does.  (Probing it as
		 * one would write all-ones to the live BAR's upper half and
		 * report a bogus 16-byte BAR at its value.)
		 */
		if (i > 0 &&
		    PCI_MAPREG_TYPE(pdev->pd_resources[i - 1].type) ==
		    PCI_MAPREG_TYPE_MEM &&
		    PCI_MAPREG_MEM_TYPE(pdev->pd_resources[i - 1].type) ==
		    PCI_MAPREG_MEM_TYPE_64BIT) {
			memset(&pdev->pd_resources[i], 0,
			    sizeof(pdev->pd_resources[i]));
			continue;
		}

		pdev->pd_resources[i].type = pci_mapreg_type(pa->pa_pc,
		    pa->pa_tag, reg);
		if (pci_mapreg_info(pa->pa_pc, pa->pa_tag, reg,
			pdev->pd_resources[i].type,
			&pdev->pd_resources[i].addr,
			&pdev->pd_resources[i].size,
			&pdev->pd_resources[i].flags)) {
			pdev->pd_resources[i].addr = 0;
			pdev->pd_resources[i].size = 0;
			pdev->pd_resources[i].flags = 0;
		}

		/* Linux's view of the BAR.  */
		if (pdev->pd_resources[i].size != 0) {
			const pcireg_t type = pdev->pd_resources[i].type;
			struct resource *r = &pdev->resource[i];

			r->start = pdev->pd_resources[i].addr;
			r->end = r->start + pdev->pd_resources[i].size - 1;
			r->flags = PCI_MAPREG_TYPE(type) == PCI_MAPREG_TYPE_IO ?
			    IORESOURCE_IO : IORESOURCE_MEM;
			/* Drivers test the BAR's own bits too.  */
			r->flags |= type;	/* without the prefetch bit */
			if (PCI_MAPREG_TYPE(type) == PCI_MAPREG_TYPE_MEM &&
			    PCI_MAPREG_MEM_TYPE(type) ==
			    PCI_MAPREG_MEM_TYPE_64BIT)
				r->flags |= IORESOURCE_MEM_64;
			if (pdev->pd_resources[i].flags &
			    BUS_SPACE_MAP_PREFETCHABLE)
				r->flags |= IORESOURCE_PREFETCH |
				    PCI_MAPREG_MEM_PREFETCHABLE_MASK;
			aprint_debug_dev(dev, "BAR %d: %s at %#" PRIxBUSADDR
			    ", size %#" PRIxBUSSIZE "%s%s\n", i,
			    (r->flags & IORESOURCE_IO) ? "I/O" : "memory",
			    pdev->pd_resources[i].addr,
			    pdev->pd_resources[i].size,
			    (r->flags & IORESOURCE_MEM_64) ? ", 64-bit" : "",
			    (r->flags & IORESOURCE_PREFETCH) ?
			    ", prefetchable" : "");
		}
	}

	/*
	 * Registered, as a Linux PCI device is once found -- except the
	 * transient ones of a search, which pci_dev_put frees unseen.
	 */
	if (dev != NULL && linux_pci_device_add(pdev))
		aprint_error_dev(dev, "unable to add Linux device\n");
}

int
pci_find_capability(struct pci_dev *pdev, int cap)
{

	return pci_get_capability(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag, cap,
	    NULL, NULL);
}

int
pci_read_config_dword(struct pci_dev *pdev, int reg, uint32_t *valuep)
{

	KASSERT(!ISSET(reg, 3));
	*valuep = pci_conf_read(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag, reg);
	return 0;
}

int
pci_read_config_word(struct pci_dev *pdev, int reg, uint16_t *valuep)
{

	KASSERT(!ISSET(reg, 1));
	*valuep = pci_conf_read(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    (reg &~ 2)) >> (8 * (reg & 2));
	return 0;
}

int
pci_read_config_byte(struct pci_dev *pdev, int reg, uint8_t *valuep)
{

	*valuep = pci_conf_read(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    (reg &~ 3)) >> (8 * (reg & 3));
	return 0;
}

int
pci_write_config_dword(struct pci_dev *pdev, int reg, uint32_t value)
{

	KASSERT(!ISSET(reg, 3));
	pci_conf_write(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag, reg, value);
	return 0;
}

int
pci_bus_read_config_dword(struct pci_bus *bus, unsigned devfn, int reg,
    uint32_t *valuep)
{
	pcitag_t tag = pci_make_tag(bus->pb_pc, bus->number, PCI_SLOT(devfn),
	    PCI_FUNC(devfn));

	KASSERT(!ISSET(reg, 1));
	*valuep = pci_conf_read(bus->pb_pc, tag, reg & ~3) >> (8 * (reg & 3));
	return 0;
}

int
pci_bus_read_config_word(struct pci_bus *bus, unsigned devfn, int reg,
    uint16_t *valuep)
{
	pcitag_t tag = pci_make_tag(bus->pb_pc, bus->number, PCI_SLOT(devfn),
	    PCI_FUNC(devfn));

	KASSERT(!ISSET(reg, 1));
	*valuep = pci_conf_read(bus->pb_pc, tag, reg &~ 2) >> (8 * (reg & 2));
	return 0;
}

int
pci_bus_read_config_byte(struct pci_bus *bus, unsigned devfn, int reg,
    uint8_t *valuep)
{
	pcitag_t tag = pci_make_tag(bus->pb_pc, bus->number, PCI_SLOT(devfn),
	    PCI_FUNC(devfn));

	*valuep = pci_conf_read(bus->pb_pc, tag, reg &~ 3) >> (8 * (reg & 3));
	return 0;
}

int
pci_bus_write_config_dword(struct pci_bus *bus, unsigned devfn, int reg,
    uint32_t value)
{
	pcitag_t tag = pci_make_tag(bus->pb_pc, bus->number, PCI_SLOT(devfn),
	    PCI_FUNC(devfn));

	KASSERT(!ISSET(reg, 3));
	pci_conf_write(bus->pb_pc, tag, reg, value);
	return 0;
}

static void
pci_rmw_config(pci_chipset_tag_t pc, pcitag_t tag, int reg, unsigned int bytes,
    uint32_t value)
{
	const uint32_t mask = ~((~0UL) << (8 * bytes));
	const int reg32 = (reg &~ 3);
	const unsigned int shift = (8 * (reg & 3));
	uint32_t value32;

	KASSERT(bytes <= 4);
	KASSERT(!ISSET(value, ~mask));
	value32 = pci_conf_read(pc, tag, reg32);
	value32 &=~ (mask << shift);
	value32 |= (value << shift);
	pci_conf_write(pc, tag, reg32, value32);
}

int
pci_write_config_word(struct pci_dev *pdev, int reg, uint16_t value)
{

	KASSERT(!ISSET(reg, 1));
	pci_rmw_config(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag, reg, 2, value);
	return 0;
}

int
pci_write_config_byte(struct pci_dev *pdev, int reg, uint8_t value)
{

	pci_rmw_config(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag, reg, 1, value);
	return 0;
}

int
pci_bus_write_config_word(struct pci_bus *bus, unsigned devfn, int reg,
    uint16_t value)
{
	pcitag_t tag = pci_make_tag(bus->pb_pc, bus->number, PCI_SLOT(devfn),
	    PCI_FUNC(devfn));

	KASSERT(!ISSET(reg, 1));
	pci_rmw_config(bus->pb_pc, tag, reg, 2, value);
	return 0;
}

int
pci_bus_write_config_byte(struct pci_bus *bus, unsigned devfn, int reg,
    uint8_t value)
{
	pcitag_t tag = pci_make_tag(bus->pb_pc, bus->number, PCI_SLOT(devfn),
	    PCI_FUNC(devfn));

	pci_rmw_config(bus->pb_pc, tag, reg, 1, value);
	return 0;
}

int
pci_enable_msi(struct pci_dev *pdev)
{
	int n;

	n = pci_alloc_irq_vectors(pdev, 1, 1, PCI_IRQ_MSI);
	return n < 0 ? n : 0;
}

void
pci_disable_msi(struct pci_dev *pdev)
{

	pci_free_irq_vectors(pdev);
}

/*
 * Interrupt vectors.  Tries MSI, then MSI-X, then INTx, as flags allow,
 * each with as many vectors as possible between min and max.  The
 * handles get Linux interrupt numbers (linux_irq.c), consecutive from
 * pdev->irq.
 *
 * Linux prefers MSI-X.  Here MSI comes first because a device reset
 * can clear the MSI-X vector table, which lives in a BAR and which
 * NetBSD cannot reprogram (pci_restore_msi_state below), while MSI's
 * address and data are configuration registers that pci_restore_state
 * restores.  So MSI-X serves only drivers that need more vectors than
 * MSI gives (up to 32), or devices without MSI.
 */
static int
linux_pci_alloc_exact(struct pci_dev *pdev, unsigned type, unsigned n)
{
	const struct pci_attach_args *const pa = &pdev->pd_pa;

	switch (type) {
	case PCI_IRQ_MSIX:
		return pci_msix_alloc_exact(pa, &pdev->pd_intr_handles, n);
	case PCI_IRQ_MSI:
		return pci_msi_alloc_exact(pa, &pdev->pd_intr_handles, n);
	case PCI_IRQ_INTX:
		return n == 1 ? pci_intx_alloc(pa, &pdev->pd_intr_handles) :
		    EINVAL;
	default:
		return EINVAL;
	}
}

int
pci_alloc_irq_vectors(struct pci_dev *pdev, unsigned min, unsigned max,
    unsigned flags)
{
	const struct pci_attach_args *const pa = &pdev->pd_pa;
	static const unsigned order[] = { PCI_IRQ_MSI, PCI_IRQ_MSIX,
	    PCI_IRQ_INTX };
	unsigned i, n, avail;
	int base;

	if (pdev->pd_intr_handles != NULL)
		return -EBUSY;
	if (min == 0 || min > max)
		return -EINVAL;
	for (i = 0; i < __arraycount(order); i++) {
		if (!(flags & order[i]))
			continue;
		switch (order[i]) {
		case PCI_IRQ_MSIX:
			avail = pci_msix_count(pa->pa_pc, pa->pa_tag);
			break;
		case PCI_IRQ_MSI:
			avail = pci_msi_count(pa->pa_pc, pa->pa_tag);
			break;
		default:
			avail = 1;
			break;
		}
		for (n = MIN(max, avail); n >= min && n > 0; n--) {
			/* A device sends 1, 2, 4... different MSIs. */
			if (order[i] == PCI_IRQ_MSI && !powerof2(n))
				continue;
			if (linux_pci_alloc_exact(pdev, order[i], n) == 0)
				goto found;
		}
	}
	return -ENOSPC;

found:	base = linux_irq_alloc(pa->pa_pc, pdev->pd_intr_handles, n);
	if (base < 0) {
		pci_intr_release(pa->pa_pc, pdev->pd_intr_handles, n);
		pdev->pd_intr_handles = NULL;
		return base;
	}
	pdev->irq = base;
	pdev->pd_nvecs = n;
	pdev->msix_enabled = order[i] == PCI_IRQ_MSIX;
	pdev->msi_enabled = order[i] == PCI_IRQ_MSI;
	return n;
}

/* Their handlers must have been freed (free_irq).  */
void
pci_free_irq_vectors(struct pci_dev *pdev)
{
	const struct pci_attach_args *const pa = &pdev->pd_pa;

	if (pdev->pd_intr_handles == NULL)
		return;
	linux_irq_free(pdev->irq, pdev->pd_nvecs);
	pci_intr_release(pa->pa_pc, pdev->pd_intr_handles, pdev->pd_nvecs);
	pdev->pd_intr_handles = NULL;
	pdev->pd_nvecs = 0;
	pdev->irq = 0;
	pdev->msi_enabled = pdev->msix_enabled = false;
}

int
pci_irq_vector(struct pci_dev *pdev, unsigned nr)
{

	if (pdev->pd_intr_handles == NULL || nr >= (unsigned)pdev->pd_nvecs)
		return -EINVAL;
	return pdev->irq + nr;
}

/*
 * After a reset: MSI's address, data and mask are configuration
 * registers, restored by pci_restore_state, which drivers call first.
 * The MSI-X vector table is in a BAR, and NetBSD has no way to
 * reprogram it: a device using MSI-X loses its interrupts across a
 * reset.  That is why pci_alloc_irq_vectors prefers MSI; say so if it
 * happens anyway.
 */
void
pci_restore_msi_state(struct pci_dev *pdev)
{

	if (pdev->msix_enabled)
		dev_warn(&pdev->dev, "MSI-X vectors not restored after reset;"
		    " interrupts may stop\n");
}

void
pci_set_master(struct pci_dev *pdev)
{
	pcireg_t csr;

	csr = pci_conf_read(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    PCI_COMMAND_STATUS_REG);
	csr |= PCI_COMMAND_MASTER_ENABLE;
	pci_conf_write(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    PCI_COMMAND_STATUS_REG, csr);
}

void
pci_clear_master(struct pci_dev *pdev)
{
	pcireg_t csr;

	csr = pci_conf_read(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    PCI_COMMAND_STATUS_REG);
	csr &= ~(pcireg_t)PCI_COMMAND_MASTER_ENABLE;
	pci_conf_write(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    PCI_COMMAND_STATUS_REG, csr);
}

int
pcie_capability_read_dword(struct pci_dev *pdev, int reg, uint32_t *valuep)
{
	pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	pcitag_t tag = pdev->pd_pa.pa_tag;
	int off;

	*valuep = 0;

	/* Must have capabilities. */
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return 1;

	*valuep = pci_conf_read(pc, tag, off + reg);

	return 0;
}

int
pcie_capability_read_word(struct pci_dev *pdev, int reg, uint16_t *valuep)
{
	pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	pcitag_t tag = pdev->pd_pa.pa_tag;
	int off;

	*valuep = 0;

	/* Must have capabilities. */
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return 1;

	*valuep = pci_conf_read(pc, tag, off + (reg &~ 2)) >> (8 * (reg & 2));

	return 0;
}

int
pcie_capability_write_dword(struct pci_dev *pdev, int reg, uint32_t value)
{
	pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	pcitag_t tag = pdev->pd_pa.pa_tag;
	int off;

	/* Must have capabilities. */
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return 1;

	pci_conf_write(pc, tag, off + reg, value);

	return 0;
}

int
pcie_capability_write_word(struct pci_dev *pdev, int reg, uint16_t value)
{
	pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	pcitag_t tag = pdev->pd_pa.pa_tag;
	int off;

	/* Must have capabilities. */
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return 1;

	pci_rmw_config(pc, tag, off + reg, 2, value);

	return 0;
}

/* From PCIe 5.0 7.5.3.4 "Device Control Register" */
static const unsigned readrqmax[] = {
	128,
	256,
	512,
	1024,
	2048,
	4096,
};

int
pcie_get_readrq(struct pci_dev *pdev)
{
	pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	pcitag_t tag = pdev->pd_pa.pa_tag;
	unsigned val;
	int off;

	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return -EINVAL; /* XXX NetBSD->Linux */

	val = __SHIFTOUT(pci_conf_read(pc, tag, off + PCIE_DCSR),
	    PCIE_DCSR_MAX_READ_REQ);

	if (val >= __arraycount(readrqmax))
		val = 0;
	return readrqmax[val];
}

int
pcie_set_readrq(struct pci_dev *pdev, int val)
{
	pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	pcitag_t tag = pdev->pd_pa.pa_tag;
	pcireg_t reg, newval = 0;
	unsigned i;
	int off;

	for (i = 0; i < __arraycount(readrqmax); i++) {
		if (readrqmax[i] == val) {
			newval = i;
			break;
		}
	}

	if (i == __arraycount(readrqmax))
		return -EINVAL;

	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return -EINVAL; /* XXX NetBSD->Linux */

	reg = pci_conf_read(pc, tag, off + PCIE_DCSR);
	reg &= ~PCIE_DCSR_MAX_READ_REQ | (newval << 12);
	pci_conf_write(pc, tag, off + PCIE_DCSR, reg);

	return 0;
}

bus_addr_t
pcibios_align_resource(void *p, const struct resource *resource,
    bus_addr_t addr, bus_size_t size)
{
	panic("pcibios_align_resource has accessed unaligned neurons!");
}

int
pci_bus_alloc_resource(struct pci_bus *bus, struct resource *resource,
    bus_size_t size, bus_size_t align, bus_addr_t start, int type __unused,
    bus_addr_t (*align_fn)(void *, const struct resource *, bus_addr_t,
	bus_size_t) __unused,
    struct pci_dev *pdev)
{
	const struct pci_attach_args *const pa = &pdev->pd_pa;
	bus_space_tag_t bst;
	int error;

	switch (resource->flags) {
	case IORESOURCE_MEM:
		bst = pa->pa_memt;
		break;

	case IORESOURCE_IO:
		bst = pa->pa_iot;
		break;

	default:
		panic("I don't know what kind of resource you want!");
	}

	resource->r_bst = bst;
	error = bus_space_alloc(bst, start, __type_max(bus_addr_t),
	    size, align, 0, 0, &resource->start, &resource->r_bsh);
	if (error)
		return error;

	resource->end = start + (size - 1);
	return 0;
}

static int
pci_match_any(void *cookie, const struct pci_attach_args *pa)
{

	return 1;
}

/*
 * Look at the one device asked for and not at all devices of all buses:
 * drivers ask for every number there could be, one after the other.
 */
struct pci_dev *
pci_get_domain_bus_and_slot(int domain, int bus, int slot)
{
	extern struct cfdriver pci_cd;
	const int locators[2] = { PCI_SLOT(slot), PCI_FUNC(slot) };
	struct pci_attach_args pa;
	struct pci_softc *sc;
	int unit;

	for (unit = 0; unit < pci_cd.cd_ndevs; unit++) {
		sc = device_lookup_private(&pci_cd, unit);
		if (sc != NULL && sc->sc_bus == bus &&
		    pci_get_segment(sc->sc_pc) == domain &&
		    pci_enumerate_bus1(sc, locators, &pci_match_any, NULL,
			&pa) != 0)
			break;
	}
	if (unit >= pci_cd.cd_ndevs)
		return NULL;

	struct pci_dev *const pdev = kmem_zalloc(sizeof(*pdev), KM_SLEEP);
	linux_pci_dev_init(pdev, NULL, NULL, &pa, NBPCI_KLUDGE_GET_MUMBLE);

	return pdev;
}

void
pci_dev_put(struct pci_dev *pdev)
{

	if (pdev == NULL)
		return;

	KASSERT(ISSET(pdev->pd_kludges, NBPCI_KLUDGE_GET_MUMBLE));
	/* Undo all of linux_pci_dev_init, its Linux device's lock too.  */
	linux_pci_dev_destroy(pdev);
	kmem_free(pdev, sizeof(*pdev));
}

struct pci_get_class_state {
	uint32_t		class_subclass_interface;
	uint32_t		mask;	/* of class_subclass_interface */
	const struct pci_dev	*from;
};

static int
pci_get_class_match(void *cookie, const struct pci_attach_args *pa)
{
	struct pci_get_class_state *C = cookie;

	if (C->from) {
		if ((pci_get_segment(C->from->pd_pa.pa_pc) ==
			pci_get_segment(pa->pa_pc)) &&
		    C->from->pd_pa.pa_bus == pa->pa_bus &&
		    C->from->pd_pa.pa_device == pa->pa_device &&
		    C->from->pd_pa.pa_function == pa->pa_function)
			C->from = NULL;
		return 0;
	}
	if (C->class_subclass_interface !=
	    ((PCI_CLASS(pa->pa_class) << 16 |
		PCI_SUBCLASS(pa->pa_class) << 8 |
		PCI_INTERFACE(pa->pa_class)) & C->mask))
		return 0;

	return 1;
}

/*
 * The next device after from (or the first) whose class, subclass and
 * interface match class_subclass_interface under mask; drops from.
 */
static struct pci_dev *
pci_get_class_masked(uint32_t class_subclass_interface, uint32_t mask,
    struct pci_dev *from)
{
	struct pci_get_class_state context = {
		class_subclass_interface & mask, mask, from
	}, *C = &context;
	struct pci_attach_args pa;
	struct pci_dev *pdev = NULL;

	if (!pci_find_device1(&pa, &pci_get_class_match, C))
		goto out;
	pdev = kmem_zalloc(sizeof(*pdev), KM_SLEEP);
	linux_pci_dev_init(pdev, NULL, NULL, &pa, NBPCI_KLUDGE_GET_MUMBLE);

out:	if (from)
		pci_dev_put(from);
	return pdev;
}

struct pci_dev *
pci_get_class(uint32_t class_subclass_interface, struct pci_dev *from)
{

	return pci_get_class_masked(class_subclass_interface, 0xffffff,
	    from);
}

/* As pci_get_class, matching only the base class.  */
struct pci_dev *
pci_get_base_class(unsigned int class, struct pci_dev *from)
{

	return pci_get_class_masked((class & 0xff) << 16, 0xff0000, from);
}

int
pci_dev_present(const struct pci_device_id *ids)
{

	/* XXX implement me -- pci_find_device doesn't pass a cookie */
	return 0;
}

void
pci_unmap_rom(struct pci_dev *pdev, void __pci_rom_iomem *vaddr __unused)
{

	/* XXX Disable the ROM address decoder.  */
	KASSERT(ISSET(pdev->pd_kludges, NBPCI_KLUDGE_MAP_ROM));
	KASSERT(vaddr == pdev->pd_rom_vaddr);
	bus_space_unmap(pdev->pd_rom_bst, pdev->pd_rom_bsh, pdev->pd_rom_size);
	pdev->pd_kludges &= ~NBPCI_KLUDGE_MAP_ROM;
	pdev->pd_rom_vaddr = NULL;
}

/* XXX Whattakludge!  Should move this in sys/arch/.  */
static int
pci_map_rom_md(struct pci_dev *pdev)
{
#if defined(__i386__) || defined(__x86_64__) || defined(__ia64__)
	const bus_addr_t rom_base = 0xc0000;
	const bus_size_t rom_size = 0x20000;
	bus_space_handle_t rom_bsh;
	int error;

	if (PCI_CLASS(pdev->pd_pa.pa_class) != PCI_CLASS_DISPLAY)
		return ENXIO;
	if (PCI_SUBCLASS(pdev->pd_pa.pa_class) != PCI_SUBCLASS_DISPLAY_VGA)
		return ENXIO;
	/* XXX Check whether this is the primary VGA card?  */
	error = bus_space_map(pdev->pd_pa.pa_memt, rom_base, rom_size,
	    (BUS_SPACE_MAP_LINEAR | BUS_SPACE_MAP_PREFETCHABLE), &rom_bsh);
	if (error)
		return ENXIO;

	pdev->pd_rom_bst = pdev->pd_pa.pa_memt;
	pdev->pd_rom_bsh = rom_bsh;
	pdev->pd_rom_size = rom_size;
	pdev->pd_kludges |= NBPCI_KLUDGE_MAP_ROM;

	return 0;
#else
	return ENXIO;
#endif
}

void __pci_rom_iomem *
pci_map_rom(struct pci_dev *pdev, size_t *sizep)
{

	KASSERT(!ISSET(pdev->pd_kludges, NBPCI_KLUDGE_MAP_ROM));

	if (pci_mapreg_map(&pdev->pd_pa, PCI_MAPREG_ROM, PCI_MAPREG_TYPE_ROM,
		(BUS_SPACE_MAP_PREFETCHABLE | BUS_SPACE_MAP_LINEAR),
		&pdev->pd_rom_bst, &pdev->pd_rom_bsh, NULL, &pdev->pd_rom_size)
	    != 0)
		goto fail_mi;
	pdev->pd_kludges |= NBPCI_KLUDGE_MAP_ROM;

	/* XXX This type is obviously wrong in general...  */
	if (pci_find_rom(&pdev->pd_pa, pdev->pd_rom_bst, pdev->pd_rom_bsh,
		pdev->pd_rom_size, PCI_ROM_CODE_TYPE_X86,
		&pdev->pd_rom_found_bsh, &pdev->pd_rom_found_size)) {
		pci_unmap_rom(pdev, NULL);
		goto fail_mi;
	}
	goto success;

fail_mi:
	if (pci_map_rom_md(pdev) != 0)
		goto fail_md;

	/* XXX This type is obviously wrong in general...  */
	if (pci_find_rom(&pdev->pd_pa, pdev->pd_rom_bst, pdev->pd_rom_bsh,
		pdev->pd_rom_size, PCI_ROM_CODE_TYPE_X86,
		&pdev->pd_rom_found_bsh, &pdev->pd_rom_found_size)) {
		pci_unmap_rom(pdev, NULL);
		goto fail_md;
	}

success:
	KASSERT(pdev->pd_rom_found_size <= SIZE_T_MAX);
	*sizep = pdev->pd_rom_found_size;
	pdev->pd_rom_vaddr = bus_space_vaddr(pdev->pd_rom_bst,
	    pdev->pd_rom_found_bsh);
	return pdev->pd_rom_vaddr;

fail_md:
	return NULL;
}

void __pci_rom_iomem *
pci_platform_rom(struct pci_dev *pdev __unused, size_t *sizep)
{

	*sizep = 0;
	return NULL;
}

int
pci_enable_rom(struct pci_dev *pdev)
{
	const pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	const pcitag_t tag = pdev->pd_pa.pa_tag;
	pcireg_t addr;
	int s;

	/* XXX Don't do anything if the ROM isn't there.  */

	s = splhigh();
	addr = pci_conf_read(pc, tag, PCI_MAPREG_ROM);
	addr |= PCI_MAPREG_ROM_ENABLE;
	pci_conf_write(pc, tag, PCI_MAPREG_ROM, addr);
	splx(s);

	return 0;
}

void
pci_disable_rom(struct pci_dev *pdev)
{
	const pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	const pcitag_t tag = pdev->pd_pa.pa_tag;
	pcireg_t addr;
	int s;

	s = splhigh();
	addr = pci_conf_read(pc, tag, PCI_MAPREG_ROM);
	addr &= ~(pcireg_t)PCI_MAPREG_ROM_ENABLE;
	pci_conf_write(pc, tag, PCI_MAPREG_ROM, addr);
	splx(s);
}

bus_addr_t
pci_resource_start(struct pci_dev *pdev, unsigned i)
{

	if (i == PCI_NUM_RESOURCES)	/* the ROM: see pci_map_rom */
		return 0;
	if (i >= PCI_NUM_RESOURCES)
		panic("resource %d >= max %d", i, PCI_NUM_RESOURCES);
	return pdev->pd_resources[i].addr;
}

bus_size_t
pci_resource_len(struct pci_dev *pdev, unsigned i)
{

	if (i == PCI_NUM_RESOURCES)	/* the ROM: see pci_map_rom */
		return 0;
	if (i >= PCI_NUM_RESOURCES)
		panic("resource %d >= max %d", i, PCI_NUM_RESOURCES);
	return pdev->pd_resources[i].size;
}

bus_addr_t
pci_resource_end(struct pci_dev *pdev, unsigned i)
{

	return pci_resource_start(pdev, i) + (pci_resource_len(pdev, i) - 1);
}

int
pci_resource_flags(struct pci_dev *pdev, unsigned i)
{

	if (i == PCI_NUM_RESOURCES)	/* the ROM: see pci_map_rom */
		return 0;
	if (i >= PCI_NUM_RESOURCES)
		panic("resource %d >= max %d", i, PCI_NUM_RESOURCES);
	/* Linux's IORESOURCE_* (pd_resources has bus_space's flags).  */
	return pdev->resource[i].flags;
}

/*
 * Mappings of BARs (pci_iomap and friends).  A memory BAR is mapped
 * linearly and its kernel address returned; an I/O BAR is mapped with
 * bus_space and returned as a cookie in [LINUX_PIO_BASE,
 * LINUX_PIO_LIMIT) that ioread and iowrite recognize (<linux/io.h>).
 * Each mapping is remembered on the device, so pci_iounmap and the
 * device's teardown unmap exactly what was mapped.
 */
struct linux_pci_iomap {
	LIST_ENTRY(linux_pci_iomap)	lpi_link;
	void __iomem			*lpi_addr;
	bus_space_tag_t			lpi_bst;
	bus_space_handle_t		lpi_bsh;
	bus_size_t			lpi_size;
	int				lpi_pio;	/* slot, or -1 */
};

static struct {
	bus_space_tag_t		bst;
	bus_space_handle_t	bsh;
	bus_size_t		size;
	bool			used;
} linux_pio_slots[LINUX_PIO_NSLOTS];
static kmutex_t linux_pio_lock;
static ONCE_DECL(linux_pio_once);

static int
linux_pio_init(void)
{

	mutex_init(&linux_pio_lock, MUTEX_DEFAULT, IPL_NONE);
	return 0;
}

static int
linux_pio_alloc(bus_space_tag_t bst, bus_space_handle_t bsh, bus_size_t size)
{
	int slot;

	RUN_ONCE(&linux_pio_once, linux_pio_init);
	mutex_enter(&linux_pio_lock);
	for (slot = 0; slot < LINUX_PIO_NSLOTS; slot++) {
		if (!linux_pio_slots[slot].used)
			break;
	}
	if (slot < LINUX_PIO_NSLOTS) {
		linux_pio_slots[slot].bst = bst;
		linux_pio_slots[slot].bsh = bsh;
		linux_pio_slots[slot].size = size;
		linux_pio_slots[slot].used = true;
	} else {
		slot = -1;
	}
	mutex_exit(&linux_pio_lock);
	return slot;
}

static void
linux_pio_free(int slot)
{

	mutex_enter(&linux_pio_lock);
	KASSERT(linux_pio_slots[slot].used);
	linux_pio_slots[slot].used = false;
	mutex_exit(&linux_pio_lock);
}

/*
 * The slot is fixed while it is mapped, so the access needs no lock;
 * using an unmapped cookie is the driver's bug, as on Linux.
 */
static void
linux_pio_where(const volatile void __iomem *addr, int width,
    bus_space_tag_t *bstp, bus_space_handle_t *bshp, bus_size_t *offp)
{
	uintptr_t a = (uintptr_t)addr - LINUX_PIO_BASE;
	unsigned slot = a / LINUX_PIO_SPAN;

	KASSERT(slot < LINUX_PIO_NSLOTS);
	KASSERTMSG(linux_pio_slots[slot].used, "unmapped I/O cookie %p",
	    addr);
	*offp = a % LINUX_PIO_SPAN;
	KASSERT(*offp + width <= linux_pio_slots[slot].size);
	*bstp = linux_pio_slots[slot].bst;
	*bshp = linux_pio_slots[slot].bsh;
}

uint32_t
linux_pio_read(const volatile void __iomem *addr, int width)
{
	bus_space_tag_t bst;
	bus_space_handle_t bsh;
	bus_size_t off;

	linux_pio_where(addr, width, &bst, &bsh, &off);
	switch (width) {
	case 1:
		return bus_space_read_1(bst, bsh, off);
	case 2:
		return bus_space_read_2(bst, bsh, off);
	default:
		return bus_space_read_4(bst, bsh, off);
	}
}

void
linux_pio_write(volatile void __iomem *addr, uint32_t v, int width)
{
	bus_space_tag_t bst;
	bus_space_handle_t bsh;
	bus_size_t off;

	linux_pio_where(addr, width, &bst, &bsh, &off);
	switch (width) {
	case 1:
		bus_space_write_1(bst, bsh, off, v);
		break;
	case 2:
		bus_space_write_2(bst, bsh, off, v);
		break;
	default:
		bus_space_write_4(bst, bsh, off, v);
		break;
	}
}

/*
 * pci_iomap_range(pdev, bar, offset, maxlen)
 *
 *	Map BAR bar from offset, maxlen bytes (0: to the end), as Linux's
 *	pci_iomap_range.  NULL on failure.
 */
void __pci_iomem *
pci_iomap_range(struct pci_dev *pdev, unsigned bar, bus_size_t offset,
    bus_size_t maxlen)
{
	struct linux_pci_iomap *m;
	bus_space_tag_t bst;
	bus_size_t len;
	pcireg_t type;
	int flags;

	if (bar >= PCI_NUM_RESOURCES)
		return NULL;
	if (pdev->pd_resources[bar].size <= offset)
		return NULL;
	len = pdev->pd_resources[bar].size - offset;
	if (maxlen != 0 && maxlen < len)
		len = maxlen;
	type = PCI_MAPREG_TYPE(pdev->pd_resources[bar].type);

	m = kmem_zalloc(sizeof(*m), KM_SLEEP);
	m->lpi_size = len;
	m->lpi_pio = -1;
	if (type == PCI_MAPREG_TYPE_MEM) {
		bst = pdev->pd_pa.pa_memt;
		flags = BUS_SPACE_MAP_LINEAR | pdev->pd_resources[bar].flags;
	} else {
		if (len > LINUX_PIO_SPAN ||
		    !ISSET(pdev->pd_pa.pa_flags, PCI_FLAGS_IO_OKAY))
			goto fail0;
		bst = pdev->pd_pa.pa_iot;
		flags = 0;
	}
	if (bus_space_map(bst, pdev->pd_resources[bar].addr + offset, len,
		flags, &m->lpi_bsh))
		goto fail0;
	m->lpi_bst = bst;
	if (type == PCI_MAPREG_TYPE_MEM) {
		m->lpi_addr = bus_space_vaddr(bst, m->lpi_bsh);
	} else {
		if ((m->lpi_pio = linux_pio_alloc(bst, m->lpi_bsh, len)) == -1)
			goto fail1;
		m->lpi_addr = (void __iomem *)(LINUX_PIO_BASE +
		    (uintptr_t)m->lpi_pio * LINUX_PIO_SPAN);
	}
	LIST_INSERT_HEAD(&pdev->pd_iomaps, m, lpi_link);
	return m->lpi_addr;

fail1:	bus_space_unmap(bst, m->lpi_bsh, len);
fail0:	kmem_free(m, sizeof(*m));
	return NULL;
}

void __pci_iomem *
pci_iomap(struct pci_dev *pdev, unsigned bar, bus_size_t maxlen)
{

	return pci_iomap_range(pdev, bar, 0, maxlen);
}

static void
linux_pci_iomap_free(struct linux_pci_iomap *m)
{

	LIST_REMOVE(m, lpi_link);
	if (m->lpi_pio != -1)
		linux_pio_free(m->lpi_pio);
	bus_space_unmap(m->lpi_bst, m->lpi_bsh, m->lpi_size);
	kmem_free(m, sizeof(*m));
}

void
pci_iounmap(struct pci_dev *pdev, void __pci_iomem *addr)
{
	struct linux_pci_iomap *m;

	if (addr == NULL)
		return;
	LIST_FOREACH(m, &pdev->pd_iomaps, lpi_link) {
		if (m->lpi_addr == addr)
			break;
	}
	KASSERTMSG(m != NULL, "pci_iounmap of unmapped %p", addr);
	linux_pci_iomap_free(m);
}

struct linux_pcim_iomap {
	struct pci_dev	*pdev;
	void __iomem	*addr;
};

static void
linux_pcim_iounmap(void *cookie)
{
	struct linux_pcim_iomap *pm = cookie;

	pci_iounmap(pm->pdev, pm->addr);
	kmem_free(pm, sizeof(*pm));
}

/*
 * pcim_iomap_region(pdev, bar, name)
 *
 *	Map all of BAR bar until the driver detaches.  Linux also claims
 *	the region for name; here bus_space_map has reserved the range.
 */
void __iomem *
pcim_iomap_region(struct pci_dev *pdev, int bar, const char *name)
{
	struct linux_pcim_iomap *pm;
	void __iomem *addr;
	int error;

	if (bar < 0 || (addr = pci_iomap(pdev, bar, 0)) == NULL)
		return ERR_PTR(-ENOMEM);
	pm = kmem_alloc(sizeof(*pm), KM_SLEEP);
	pm->pdev = pdev;
	pm->addr = addr;
	error = devm_add_action_or_reset(&pdev->dev, linux_pcim_iounmap, pm);
	if (error)
		return ERR_PTR(error);
	return addr;
}

/*
 * The saved configuration: as in Linux, saving again replaces it, and
 * restoring keeps it (a device may be restored more than once).  Freed
 * with the device.
 */
int
pci_save_state(struct pci_dev *pdev)
{

	if (pdev->pd_saved_state == NULL)
		pdev->pd_saved_state = kmem_alloc(sizeof(*pdev->pd_saved_state),
		    KM_SLEEP);
	pci_conf_capture(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    pdev->pd_saved_state);
	CTASSERT(sizeof(pdev->saved_config_space) ==
	    sizeof(pdev->pd_saved_state->reg));
	memcpy(pdev->saved_config_space, pdev->pd_saved_state->reg,
	    sizeof(pdev->saved_config_space));
	return 0;
}

void
pci_restore_state(struct pci_dev *pdev)
{

	if (pdev->pd_saved_state == NULL)
		return;
	pci_conf_restore(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
	    pdev->pd_saved_state);
}

struct pci_saved_state {
	struct pci_conf_state	pss_conf;
};

/* A copy of the saved configuration, or NULL if none was saved.  */
struct pci_saved_state *
pci_store_saved_state(struct pci_dev *pdev)
{
	struct pci_saved_state *pss;

	if (pdev->pd_saved_state == NULL)
		return NULL;
	pss = kmalloc(sizeof(*pss), GFP_KERNEL);
	if (pss != NULL)
		pss->pss_conf = *pdev->pd_saved_state;
	return pss;
}

/* Make the copy the saved configuration (pss NULL: none).  */
int
pci_load_saved_state(struct pci_dev *pdev, struct pci_saved_state *pss)
{

	if (pss == NULL) {
		if (pdev->pd_saved_state != NULL) {
			kmem_free(pdev->pd_saved_state,
			    sizeof(*pdev->pd_saved_state));
			pdev->pd_saved_state = NULL;
		}
		return 0;
	}
	if (pdev->pd_saved_state == NULL)
		pdev->pd_saved_state = kmem_alloc(sizeof(*pdev->pd_saved_state),
		    KM_SLEEP);
	*pdev->pd_saved_state = pss->pss_conf;
	return 0;
}

static void
linux_pcim_disable_device(void *pdev)
{

	pci_disable_device(pdev);
}

int
pcim_enable_device(struct pci_dev *pdev)
{
	int error;

	error = pci_enable_device(pdev);
	if (error)
		return error;
	return devm_add_action_or_reset(&pdev->dev, linux_pcim_disable_device,
	    pdev);
}

bool
pci_is_enabled(struct pci_dev *pdev)
{

	return pdev->pd_enablecnt > 0;
}

/* Offset of extended capability cap, or 0.  */
int
pci_find_ext_capability(struct pci_dev *pdev, int cap)
{
	int off;

	if (pci_get_ext_capability(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag, cap,
		&off, NULL) == 0)
		return 0;
	return off;
}

/* The PCIe port type (PCI_EXP_TYPE_*), from the capability's flags.  */
int
pci_pcie_type(struct pci_dev *pdev)
{
	uint16_t flags;

	if (pcie_capability_read_word(pdev, PCI_EXP_FLAGS, &flags))
		return -1;
	return (flags & PCI_EXP_FLAGS_TYPE) >> 4;
}

/* The bridge above the device, or NULL on a root bus.  */
struct pci_dev *
pci_upstream_bridge(struct pci_dev *pdev)
{

	if (pdev->bus == NULL)
		return NULL;
	return pdev->bus->self;
}

/*
 * The root port above the device, or NULL.  XXX Only the bridge
 * directly above is known (a device behind a switch finds none).
 */
struct pci_dev *
pcie_find_root_port(struct pci_dev *pdev)
{
	struct pci_dev *bridge = pci_upstream_bridge(pdev);

	if (bridge != NULL && pci_is_pcie(bridge) &&
	    pci_pcie_type(bridge) == PCI_EXP_TYPE_ROOT_PORT)
		return bridge;
	return NULL;
}

/* Wait up to about a second for outstanding transactions; 1 if none.  */
int
pci_wait_for_pending_transaction(struct pci_dev *pdev)
{
	uint16_t sta;
	int i, ms;

	for (i = 0; i < 4; i++) {
		if (pcie_capability_read_word(pdev, PCI_EXP_DEVSTA, &sta))
			return 1;	/* not PCIe */
		if (!(sta & PCI_EXP_DEVSTA_TRPND))
			return 1;
		ms = 100 << i;
		kpause("pcitrpnd", false, MAX(1, mstohz(ms)), NULL);
	}
	return 0;
}

/*
 * Device power state, through the PCI power management capability.
 * D3cold -- power removed -- needs the platform (ACPI), so D3cold
 * means D3hot here.
 */
int
pci_set_power_state(struct pci_dev *pdev, pci_power_t state)
{
	static const pcireg_t pmcsr[] = {
		[PCI_D0] = PCI_PMCSR_STATE_D0,
		[PCI_D1] = PCI_PMCSR_STATE_D1,
		[PCI_D2] = PCI_PMCSR_STATE_D2,
		[PCI_D3hot] = PCI_PMCSR_STATE_D3,
		[PCI_D3cold] = PCI_PMCSR_STATE_D3,
	};

	if (state < PCI_D0 || state > PCI_D3cold)
		return -EINVAL;
	if (pci_set_powerstate(pdev->pd_pa.pa_pc, pdev->pd_pa.pa_tag,
		pmcsr[state]))
		return -EIO;
	return 0;
}

/* Wake-up from D3 (PME) is not set up: the device cannot wake us.  */
int
pci_wake_from_d3(struct pci_dev *pdev __unused, bool enable)
{

	return enable ? -EINVAL : 0;
}

/*
 * Reset the function alone, by function-level reset when the device
 * has it, keeping its configuration.
 */
int
pci_reset_function(struct pci_dev *pdev)
{
	uint32_t cap;
	uint16_t ctl;

	if (pcie_capability_read_dword(pdev, PCI_EXP_DEVCAP, &cap) ||
	    !(cap & PCIE_DCAP_FLR))
		return -ENOTTY;
	pci_save_state(pdev);
	(void)pci_wait_for_pending_transaction(pdev);
	(void)pcie_capability_read_word(pdev, PCI_EXP_DEVCTL, &ctl);
	(void)pcie_capability_write_word(pdev, PCI_EXP_DEVCTL,
	    ctl | PCIE_DCSR_INITIATE_FLR);
	kpause("pciflr", false, MAX(1, mstohz(100)), NULL);
	pci_restore_state(pdev);
	return 0;
}

/* Whether the device still answers (a vendor ID other than all ones).  */
bool
pci_device_is_present(struct pci_dev *pdev)
{
	uint16_t vendor;

	pci_read_config_word(pdev, PCI_VENDOR_ID, &vendor);
	return !PCI_POSSIBLE_ERROR(vendor);
}

bool
pcie_aspm_enabled(struct pci_dev *pdev)
{
	uint16_t ctl;

	if (pcie_capability_read_word(pdev, PCI_EXP_LNKCTL, &ctl))
		return false;
	return (ctl & (PCIE_LCSR_ASPM_L0S | PCIE_LCSR_ASPM_L1)) != 0;
}

/* Maximum payload size in bytes (128 to 4096).  */
int
pcie_get_mps(struct pci_dev *pdev)
{
	uint16_t ctl;

	if (pcie_capability_read_word(pdev, PCI_EXP_DEVCTL, &ctl))
		return 128;
	return 128 << __SHIFTOUT(ctl, PCIE_DCSR_MAX_PAYLOAD);
}

enum pcie_link_width
pcie_get_width_cap(struct pci_dev *pdev)
{
	uint32_t cap;

	if (pcie_capability_read_dword(pdev, PCI_EXP_LNKCAP, &cap))
		return PCIE_LNK_WIDTH_UNKNOWN;
	return __SHIFTOUT(cap, PCIE_LCAP_MAX_WIDTH);
}

/*
 * Resizable BAR.  Changing a BAR's size means moving bridge windows,
 * which NetBSD cannot do yet (plan, core change 9): the BAR keeps the
 * size the firmware gave it.  The size encoding is the capability's:
 * log2(bytes) - 20.
 */
int
pci_rebar_bytes_to_size(uint64_t bytes)
{
	int size;

	bytes = MAX(bytes, (uint64_t)1 << 20);
	size = ilog2(roundup_pow_of_two(bytes)) - 20;
	return MIN(size, 31);
}

int
pci_rebar_get_max_size(struct pci_dev *pdev __unused, int bar __unused)
{

	return -ENOTSUPP;
}

int
pci_resize_resource(struct pci_dev *pdev __unused, int bar __unused,
    int size __unused, uint32_t exclude_bars __unused)
{

	return -ENOTSUPP;
}

bool
pci_is_pcie(struct pci_dev *pdev)
{

	return (pci_find_capability(pdev, PCI_CAP_PCIEXPRESS) != 0);
}

bool
pci_dma_supported(struct pci_dev *pdev, uintmax_t mask)
{

	/* XXX Cop-out.  */
	if (mask > DMA_BIT_MASK(32))
		return pci_dma64_available(&pdev->pd_pa);
	else
		return true;
}

bool
pci_is_thunderbolt_attached(struct pci_dev *pdev)
{

	/* XXX Cop-out.  */
	return false;
}

bool
pci_is_root_bus(struct pci_bus *bus)
{

	return bus->number == 0;
}

int
pci_domain_nr(struct pci_bus *bus)
{

	return pci_get_segment(bus->pb_pc);
}

/*
 * pci_enable_device/pci_disable_device, counted as in Linux.  NetBSD's
 * own PCI code (pmf) does not count, so the device can be enabled
 * behind this count's back; drivers' calls (probe, resume) balance.
 */

int
linux_pci_enable_device(struct pci_dev *pdev)
{
	const struct pci_attach_args *pa = &pdev->pd_pa;
	pcireg_t csr;
	int s;

	if (pdev->pd_enablecnt++)
		return 0;

	s = splhigh();
	csr = pci_conf_read(pa->pa_pc, pa->pa_tag, PCI_COMMAND_STATUS_REG);
	/* If someone else (firmware) already enabled it, credit them.  */
	if (csr & (PCI_COMMAND_IO_ENABLE|PCI_COMMAND_MEM_ENABLE))
		pdev->pd_enablecnt++;
	csr |= PCI_COMMAND_IO_ENABLE;
	csr |= PCI_COMMAND_MEM_ENABLE;
	pci_conf_write(pa->pa_pc, pa->pa_tag, PCI_COMMAND_STATUS_REG, csr);
	splx(s);

	return 0;
}

void
linux_pci_disable_device(struct pci_dev *pdev)
{
	const struct pci_attach_args *pa = &pdev->pd_pa;
	pcireg_t csr;
	int s;

	if (--pdev->pd_enablecnt)
		return;

	s = splhigh();
	csr = pci_conf_read(pa->pa_pc, pa->pa_tag, PCI_COMMAND_STATUS_REG);
	csr &= ~PCI_COMMAND_IO_ENABLE;
	csr &= ~PCI_COMMAND_MEM_ENABLE;
	pci_conf_write(pa->pa_pc, pa->pa_tag, PCI_COMMAND_STATUS_REG, csr);
	splx(s);
}

void
linux_pci_dev_destroy(struct pci_dev *pdev)
{

	/* Release what the driver managed, and unregister.  */
	devres_release_all(&pdev->dev);
	linux_dma_fini(&pdev->dev);
	device_del(&pdev->dev);
	put_device(&pdev->dev);

	if (pdev->bus != NULL && pdev->bus->self != NULL) {
		/* The fake parent has a Linux device of its own.  */
		put_device(&pdev->bus->self->dev);
		kmem_free(pdev->bus->self, sizeof(*pdev->bus->self));
	}
	if (pdev->bus != NULL) {
		kmem_free(pdev->bus, sizeof(*pdev->bus));
		pdev->bus = NULL;
	}
	if (ISSET(pdev->pd_kludges, NBPCI_KLUDGE_MAP_ROM)) {
		pci_unmap_rom(pdev, pdev->pd_rom_vaddr);
		pdev->pd_rom_vaddr = 0;
	}
	while (!LIST_EMPTY(&pdev->pd_iomaps))
		linux_pci_iomap_free(LIST_FIRST(&pdev->pd_iomaps));

	if (pdev->pd_saved_state != NULL) {
		kmem_free(pdev->pd_saved_state, sizeof(*pdev->pd_saved_state));
		pdev->pd_saved_state = NULL;
	}

	/* The driver must have freed its interrupt vectors.  */
	KASSERT(pdev->pd_intr_handles == NULL);
}

enum pci_bus_speed
pcie_get_speed_cap(struct pci_dev *dev)
{
	pci_chipset_tag_t pc = dev->pd_pa.pa_pc;
	pcitag_t tag = dev->pd_pa.pa_tag;
	pcireg_t lcap, lcap2, xcap;
	int off;

	/* Must have capabilities. */
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return PCI_SPEED_UNKNOWN;

	/* Only PCIe 3.x has LCAP2. */
	xcap = pci_conf_read(pc, tag, off + PCIE_XCAP);
	if (__SHIFTOUT(xcap, PCIE_XCAP_VER_MASK) >= 2) {
		lcap2 = pci_conf_read(pc, tag, off + PCIE_LCAP2);
		if (lcap2) {
			if ((lcap2 & PCIE_LCAP2_SUP_LNKS64) != 0) {
				return PCIE_SPEED_64_0GT;
			}
			if ((lcap2 & PCIE_LCAP2_SUP_LNKS32) != 0) {
				return PCIE_SPEED_32_0GT;
			}
			if ((lcap2 & PCIE_LCAP2_SUP_LNKS16) != 0) {
				return PCIE_SPEED_16_0GT;
			}
			if ((lcap2 & PCIE_LCAP2_SUP_LNKS8) != 0) {
				return PCIE_SPEED_8_0GT;
			}
			if ((lcap2 & PCIE_LCAP2_SUP_LNKS5) != 0) {
				return PCIE_SPEED_5_0GT;
			}
			if ((lcap2 & PCIE_LCAP2_SUP_LNKS2) != 0) {
				return PCIE_SPEED_2_5GT;
			}
		}
	}

	lcap = pci_conf_read(pc, tag, off + PCIE_LCAP);
	if ((lcap & PCIE_LCAP_MAX_SPEED) == PCIE_LCAP_MAX_SPEED_64) {
		return PCIE_SPEED_64_0GT;
	}
	if ((lcap & PCIE_LCAP_MAX_SPEED) == PCIE_LCAP_MAX_SPEED_32) {
		return PCIE_SPEED_32_0GT;
	}
	if ((lcap & PCIE_LCAP_MAX_SPEED) == PCIE_LCAP_MAX_SPEED_16) {
		return PCIE_SPEED_16_0GT;
	}
	if ((lcap & PCIE_LCAP_MAX_SPEED) == PCIE_LCAP_MAX_SPEED_8) {
		return PCIE_SPEED_8_0GT;
	}
	if ((lcap & PCIE_LCAP_MAX_SPEED) == PCIE_LCAP_MAX_SPEED_5) {
		return PCIE_SPEED_5_0GT;
	}
	if ((lcap & PCIE_LCAP_MAX_SPEED) == PCIE_LCAP_MAX_SPEED_2) {
		return PCIE_SPEED_2_5GT;
	}

	return PCI_SPEED_UNKNOWN;
}

/*
 * This should walk the tree, it only checks this device currently.
 * It also does not write to limiting_dev (the only caller in drm2
 * currently does not use it.)
 */
unsigned
pcie_bandwidth_available(struct pci_dev *dev,
    struct pci_dev **limiting_dev,
    enum pci_bus_speed *speed,
    enum pcie_link_width *width)
{
	pci_chipset_tag_t pc = dev->pd_pa.pa_pc;
	pcitag_t tag = dev->pd_pa.pa_tag;
	pcireg_t lcsr;
	unsigned per_line_speed, num_lanes;
	int off;

	/* Must have capabilities. */
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL) == 0)
		return 0;

	if (speed)
		*speed = PCI_SPEED_UNKNOWN;
	if (width)
		*width = 0;

	lcsr = pci_conf_read(pc, tag, off + PCIE_LCSR);

	switch (lcsr & PCIE_LCSR_NLW) {
	case PCIE_LCSR_NLW_X1:
	case PCIE_LCSR_NLW_X2:
	case PCIE_LCSR_NLW_X4:
	case PCIE_LCSR_NLW_X8:
	case PCIE_LCSR_NLW_X12:
	case PCIE_LCSR_NLW_X16:
	case PCIE_LCSR_NLW_X32:
		num_lanes = __SHIFTOUT(lcsr, PCIE_LCSR_NLW);
		if (width)
			*width = num_lanes;
		break;
	default:
		num_lanes = 0;
		break;
	}

	switch (__SHIFTOUT(lcsr, PCIE_LCSR_LINKSPEED)) {
	case PCIE_LCSR_LINKSPEED_2:
		*speed = PCIE_SPEED_2_5GT;
		per_line_speed = 2500 * 8 / 10;
		break;
	case PCIE_LCSR_LINKSPEED_5:
		*speed = PCIE_SPEED_5_0GT;
		per_line_speed = 5000 * 8 / 10;
		break;
	case PCIE_LCSR_LINKSPEED_8:
		*speed = PCIE_SPEED_8_0GT;
		per_line_speed = 8000 * 128 / 130;
		break;
	case PCIE_LCSR_LINKSPEED_16:
		*speed = PCIE_SPEED_16_0GT;
		per_line_speed = 16000 * 128 / 130;
		break;
	case PCIE_LCSR_LINKSPEED_32:
		*speed = PCIE_SPEED_32_0GT;
		per_line_speed = 32000 * 128 / 130;
		break;
	case PCIE_LCSR_LINKSPEED_64:
		*speed = PCIE_SPEED_64_0GT;
		per_line_speed = 64000 * 128 / 130;
		break;
	default:
		per_line_speed = 0;
	}

	return num_lanes * per_line_speed;
}

/*
 * The autoconf side of the PCI driver bridge (see <linux/pci.h>);
 * registration, matching and system sleep are in linux_pci_driver.c.
 */

/* Test hook: the next probe fails, as if the driver had.  */
static int linux_pci_fail_next_probe;

SYSCTL_SETUP(sysctl_linux_pci_setup, "Linux PCI driver test hooks")
{
	const struct sysctlnode *node = NULL;

	sysctl_createv(clog, 0, NULL, &node, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "linux_pci", SYSCTL_DESCR("Linux PCI drivers"),
	    NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL);
	if (node == NULL)
		return;
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT|CTLFLAG_READWRITE,
	    CTLTYPE_INT, "fail_next_probe",
	    SYSCTL_DESCR("Testing: make the next driver probe fail"),
	    NULL, 0, &linux_pci_fail_next_probe, 0, CTL_CREATE, CTL_EOL);
}

/*
 * linux_pci_driver_match(name, pa)
 *
 *	True if the registered Linux PCI driver called name would take
 *	the device: for a cfattach's match, which returns its priority.
 *	The driver must have registered (its module_init has run: see
 *	drm_guarantee_initialized for built-in kernels).
 */
int
linux_pci_driver_match(const char *name, const struct pci_attach_args *pa)
{
	struct pci_driver *drv;
	pcireg_t subsys;

	if ((drv = linux_pci_driver_find(name)) == NULL || drv->id_table == NULL)
		return 0;
	if (linux_pci_failed_p(drv, pa->pa_bus, pa->pa_device, pa->pa_function))
		return 0;
	subsys = pci_conf_read(pa->pa_pc, pa->pa_tag, PCI_SUBSYS_ID_REG);
	return linux_pci_driver_wants(drv, PCI_VENDOR(pa->pa_id),
	    PCI_PRODUCT(pa->pa_id), PCI_SUBSYS_VENDOR(subsys),
	    PCI_SUBSYS_ID(subsys), (uint32_t)(pa->pa_class >> 8));
}

/*
 * The Linux driver's own code (probe, remove, shutdown, power
 * management) runs without the big kernel lock, as it was written for
 * a kernel without one.  autoconf calls these with the lock held, and
 * a driver busy-waits for its hardware (amdgpu polls the SMU, the PSP
 * and display registers for seconds when the GPU does not answer):
 * holding the lock across that would stall every interrupt handler and
 * soft interrupt that still needs it, system-wide, until the heartbeat
 * check panics.  Sleeping drops the lock anyway, so autoconf sees
 * nothing new; the NetBSD interfaces the drivers reach that want the
 * lock (attaching drmfb, the console) take it themselves.
 *
 * Probe and remove still run one at a time, as Linux runs them: without
 * the kernel lock, autoconf's configroot threads would otherwise run
 * two GPUs' probes side by side, through driver and DRM state written
 * for probes that interleave at most where they sleep.
 * (linux_virtio, with no busy-waiting drivers, keeps the kernel lock.)
 * A waiter sleeps on a condition variable rather than on the mutex,
 * which would spin for as long as the busy-waiting owner runs.
 */
static kmutex_t linux_pci_probe_lock;
static kcondvar_t linux_pci_probe_cv;
static bool linux_pci_probe_busy;
static ONCE_DECL(linux_pci_probe_once);

static int
linux_pci_probe_lock_init(void)
{

	mutex_init(&linux_pci_probe_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&linux_pci_probe_cv, "lnxprobe");
	return 0;
}

static void
linux_pci_probe_enter(void)
{

	RUN_ONCE(&linux_pci_probe_once, linux_pci_probe_lock_init);
	mutex_enter(&linux_pci_probe_lock);
	while (linux_pci_probe_busy)
		cv_wait(&linux_pci_probe_cv, &linux_pci_probe_lock);
	linux_pci_probe_busy = true;
	mutex_exit(&linux_pci_probe_lock);
}

static void
linux_pci_probe_exit(void)
{

	mutex_enter(&linux_pci_probe_lock);
	linux_pci_probe_busy = false;
	cv_signal(&linux_pci_probe_cv);
	mutex_exit(&linux_pci_probe_lock);
}

static int
linux_pci_unlock(void)
{
	int nlocks;

	KERNEL_UNLOCK_ALL(NULL, &nlocks);
	return nlocks;
}

static void
linux_pci_relock(int nlocks)
{

	if (nlocks > 0)
		KERNEL_LOCK(nlocks, NULL);
}

static bool
linux_pci_pmf_suspend(device_t self, const pmf_qual_t *qual)
{
	struct linux_pci_softc *sc = device_private(self);
	int nlocks = linux_pci_unlock();
	bool ok;

	ok = linux_pci_pm_suspend(&sc->lps_pdev);
	linux_pci_relock(nlocks);
	return ok;
}

static bool
linux_pci_pmf_resume(device_t self, const pmf_qual_t *qual)
{
	struct linux_pci_softc *sc = device_private(self);
	int nlocks = linux_pci_unlock();
	bool ok;

	ok = linux_pci_pm_resume(&sc->lps_pdev);
	linux_pci_relock(nlocks);
	return ok;
}

static bool
linux_pci_pmf_shutdown(device_t self, int howto)
{
	struct linux_pci_softc *sc = device_private(self);
	int nlocks;

	if (sc->lps_driver->shutdown != NULL) {
		nlocks = linux_pci_unlock();
		(*sc->lps_driver->shutdown)(&sc->lps_pdev);
		linux_pci_relock(nlocks);
	}
	return true;
}

/*
 * The driver of a console function failed after genfb had given the
 * display up (linux_aperture.c): detach it and rescan, so genfb (which
 * no longer loses the match) attaches again and the console comes back,
 * as far as the firmware's framebuffer survived the driver's attempt.
 */
static void
linux_pci_give_back_thread(void *cookie)
{
	device_t self = cookie;
	device_t parent = device_parent(self);
	static const int wildcard[2] = { -1, -1 };	/* dev, function */
	int error;

	KERNEL_LOCK(1, NULL);
	device_acquire(parent);
	error = config_detach(self, DETACH_FORCE);
	if (error == 0)
		(void)config_rescan(parent, "pci", wildcard);
	device_release(parent);
	KERNEL_UNLOCK_ONE(NULL);
	kthread_exit(0);
}

static void
linux_pci_give_back(device_t self, const struct pci_driver *drv,
    const struct pci_dev *pdev)
{

	if (!device_getprop_bool(self, "is_console"))
		return;
	linux_pci_failed_record(drv, pdev->bus->number, PCI_SLOT(pdev->devfn),
	    PCI_FUNC(pdev->devfn));
	aprint_error_dev(self, "giving the console display back\n");
	if (kthread_create(PRI_NONE, 0, NULL, linux_pci_give_back_thread,
		self, NULL, "%s", "lnxpciback") != 0)
		aprint_error_dev(self, "unable to give the display back\n");
}

/* After the root file system is mounted: probe, as Linux would.  */
static void
linux_pci_attach_real(device_t self)
{
	struct linux_pci_softc *sc = device_private(self);
	struct pci_driver *drv = sc->lps_driver;
	struct pci_dev *pdev = &sc->lps_pdev;
	int ret, nlocks;

	pdev->driver = drv;
	(void)linux_sysfs_driver_bind(&pdev->dev, drv->name);
	if (linux_pci_fail_next_probe) {
		linux_pci_fail_next_probe = 0;
		ret = -ENXIO;	/* test hook: as if probe had failed */
	} else {
		/* boot -x: where a probe that never returns stopped.  */
		const int t0 = getticks();

		aprint_debug_dev(self, "%s: probe\n", drv->name);
		pdev->dev.nbsd_attaching = true;
		nlocks = linux_pci_unlock();
		linux_pci_probe_enter();
		ret = (*drv->probe)(pdev, sc->lps_id);
		linux_pci_probe_exit();
		linux_pci_relock(nlocks);
		pdev->dev.nbsd_attaching = false;
		aprint_debug_dev(self, "%s: probe returned %d after %d ms\n",
		    drv->name, ret, (int)((getticks() - t0) * 1000 / hz));
	}
	if (ret) {
		pdev->driver = NULL;
		linux_sysfs_driver_unbind(&pdev->dev);
		aprint_error_dev(self, "%s: probe failed: %d\n", drv->name,
		    -ret);
		linux_pci_give_back(self, drv, pdev);
		return;
	}
	sc->lps_probed = true;
	/* The driver works without its attributes: say so, no more.  */
	ret = device_add_groups(&pdev->dev, drv->dev_groups);
	if (ret)
		aprint_error_dev(self, "attributes not shown in sysfs: "
		    "error %d\n", -ret);
	/*
	 * The console went to this device with the firmware's display;
	 * if it has none to show (no drmfb took the console), let the
	 * next display take it.
	 */
	if (device_getprop_bool(self, "is_console"))
		linux_console_unclaim();
	if (!pmf_device_register1(self, linux_pci_pmf_suspend,
		linux_pci_pmf_resume, linux_pci_pmf_shutdown))
		aprint_error_dev(self, "unable to establish power handler\n");
}

/*
 * linux_pci_driver_attach(self, name, pa)
 *
 *	A cfattach's attach for the Linux PCI driver called name (which
 *	matched): self's softc is a struct linux_pci_softc.  Builds the
 *	Linux pci_dev; probe runs once the root file system is mounted.
 */
void
linux_pci_driver_attach(device_t self, const char *name,
    const struct pci_attach_args *pa)
{
	struct linux_pci_softc *sc = device_private(self);

	pci_aprint_devinfo(pa, NULL);
	sc->lps_dev = self;
	sc->lps_driver = linux_pci_driver_find(name);
	KASSERTMSG(sc->lps_driver != NULL, "%s: driver %s not registered",
	    device_xname(self), name);
	sc->lps_probed = false;
	linux_pci_dev_init(&sc->lps_pdev, self, device_parent(self), pa, 0);
	sc->lps_id = pci_match_id(sc->lps_driver->id_table, &sc->lps_pdev);
	KASSERT(sc->lps_id != NULL);
	aprint_debug_dev(self, "%s: probe deferred until the root file "
	    "system is mounted\n", name);
	config_mountroot(self, linux_pci_attach_real);
}

/*
 * linux_pci_driver_detach(self, flags)
 *
 *	A cfattach's detach for a Linux PCI driver.  A driver with
 *	nb_tryremove can refuse, but not with DETACH_FORCE: autoconf
 *	panics if that fails.  Then the device goes for autoconf, and what
 *	the driver and its users still use of it stays for good.
 */
int
linux_pci_driver_detach(device_t self, int flags)
{
	struct linux_pci_softc *sc = device_private(self);
	struct pci_dev *pdev = &sc->lps_pdev;
	struct pci_driver *const drv = sc->lps_driver;
	int error;

	error = config_detach_children(self, flags);
	if (error)
		return error;
	if (sc->lps_probed) {
		pmf_device_deregister(self);
		/* The driver's attributes use what remove takes down.  */
		device_remove_groups(&pdev->dev, drv->dev_groups);
		if (drv->nb_tryremove != NULL || drv->remove != NULL) {
			int nlocks;

			nlocks = linux_pci_unlock();
			linux_pci_probe_enter();
			if (drv->nb_tryremove != NULL)
				error = (*drv->nb_tryremove)(pdev);
			else
				(*drv->remove)(pdev);
			linux_pci_probe_exit();
			linux_pci_relock(nlocks);
		}
		if (error != 0 && (flags & DETACH_FORCE) == 0) {
			if (!pmf_device_register1(self, linux_pci_pmf_suspend,
				linux_pci_pmf_resume, linux_pci_pmf_shutdown))
				aprint_error_dev(self,
				    "unable to establish power handler\n");
			(void)device_add_groups(&pdev->dev, drv->dev_groups);
			return error;
		}
		if (error != 0) {
			static deviter_t di;

			/*
			 * pdev is in the softc.  Autoconf frees no device
			 * while anyone walks the list of devices, so begin a
			 * walk that never ends.
			 */
			aprint_error_dev(self, "forced to go while in use: "
			    "its memory is not given back\n");
			(void)deviter_first(&di, 0);
			/* What is not freed is not shown either.  */
			linux_sysfs_device_del(&pdev->dev);
			return 0;
		}
		pdev->driver = NULL;
		sc->lps_probed = false;
	}
	linux_pci_dev_destroy(pdev);
	return 0;
}
