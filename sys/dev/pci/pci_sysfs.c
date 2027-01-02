/*	$NetBSD$	*/

/*
 * Copyright (c) 2027 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The PCI devices in sysfs, laid out and named as programs that look for
 * them (lspci, libpciaccess, libdrm) know them from Linux: a directory
 * per function, those behind a bridge inside the bridge's, and links to
 * them from bus/pci/devices.
 *
 * The buses say what there is (pci_watch()), so what is shown follows
 * autoconfiguration: nothing here scans the configuration space for
 * devices, and nothing sizes a BAR.
 *
 * pci_sysfs_lock guards what there is; it is held while nodes are added
 * and removed, so no function of a file takes it.  What those read and
 * what changes is guarded by pci_sysfs_data_lock.  Both come after the
 * lock of the buses.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/cpu.h>
#include <sys/device.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/pci_sysfs.h>

#include <fs/sysfs/sysfs.h>

#if defined(__HAVE_PCI_GET_SEGMENT) || defined(__i386__) || defined(__x86_64__)
#define	PCISYS_SEGMENT(pc)	pci_get_segment(pc)
#else
#define	PCISYS_SEGMENT(pc)	0
#endif

enum pcisys_attr {
	PA_VENDOR,
	PA_DEVICE,
	PA_SUBSYSTEM_VENDOR,
	PA_SUBSYSTEM_DEVICE,
	PA_REVISION,
	PA_CLASS,
	PA_IRQ,
	PA_RESOURCE,
	PA_MODALIAS,
	PA_NUMA_NODE,
	PA_ENABLE,
	PA_LOCAL_CPULIST,
	PA_LOCAL_CPUS,
	PA_POWER_STATE,
	PA_UEVENT,
	PA_BOOT_VGA,
	PA_CURRENT_LINK_SPEED,
	PA_CURRENT_LINK_WIDTH,
	PA_MAX_LINK_SPEED,
	PA_MAX_LINK_WIDTH,
	PA_NTEXT
};

static const char *const pcisys_names[PA_NTEXT] = {
	[PA_VENDOR] = "vendor",
	[PA_DEVICE] = "device",
	[PA_SUBSYSTEM_VENDOR] = "subsystem_vendor",
	[PA_SUBSYSTEM_DEVICE] = "subsystem_device",
	[PA_REVISION] = "revision",
	[PA_CLASS] = "class",
	[PA_IRQ] = "irq",
	[PA_RESOURCE] = "resource",
	[PA_MODALIAS] = "modalias",
	[PA_NUMA_NODE] = "numa_node",
	[PA_ENABLE] = "enable",
	[PA_LOCAL_CPULIST] = "local_cpulist",
	[PA_LOCAL_CPUS] = "local_cpus",
	[PA_POWER_STATE] = "power_state",
	[PA_UEVENT] = "uevent",
	[PA_BOOT_VGA] = "boot_vga",
	[PA_CURRENT_LINK_SPEED] = "current_link_speed",
	[PA_CURRENT_LINK_WIDTH] = "current_link_width",
	[PA_MAX_LINK_SPEED] = "max_link_speed",
	[PA_MAX_LINK_WIDTH] = "max_link_width",
};

/* The files above, config and the subsystem link.  */
#define	PCISYS_NNODES	(PA_NTEXT + 2)

#define	PCISYS_DRVNAME	32

struct pcisys_dev {
	/* Constant */
	struct pcisys_bus	*pd_bus;
	int			pd_dev, pd_func;
	char			pd_name[sizeof("ffffffff:ff:1f.7")];
	pci_chipset_tag_t	pd_pc;
	pcitag_t		pd_tag;
	pcireg_t		pd_id, pd_class, pd_subsys, pd_bhlc;
	size_t			pd_cfgsize;
	int			pd_pcie, pd_pm;	/* capabilities, or 0 */

	/* Under pci_sysfs_lock */
	struct sysfs_node	*pd_node;	/* the directory */
	struct sysfs_node	*pd_link;	/* bus/pci/devices/<name> */
	struct sysfs_node	*pd_driver;	/* <directory>/driver */
	struct sysfs_node	*pd_bound;	/* .../drivers/<drv>/<name> */
	struct sysfs_node	*pd_own[PCISYS_NNODES];
	device_t		pd_child;	/* NetBSD's driver */
	char			pd_other[PCISYS_DRVNAME]; /* or a layer's */
	bool			pd_claimed;

	/* Under pci_sysfs_data_lock, written with pci_sysfs_lock too */
	TAILQ_ENTRY(pcisys_dev)	pd_entry;
	struct pci_bar		pd_bar[PCI_NBARS];
	char			pd_drvname[PCISYS_DRVNAME]; /* "": none */
	bool			pd_enabled;
	bool			pd_console;
};

struct pcisys_bus {
	LIST_ENTRY(pcisys_bus)	pb_entry;
	struct pci_softc	*pb_sc;
	struct sysfs_node	*pb_dir;	/* its devices' are here */
	int			pb_domain;
	bool			pb_root;	/* pb_dir is its own */
	struct pcisys_dev	*pb_dev[32 * 8];
};

static kmutex_t pci_sysfs_lock;
static kmutex_t pci_sysfs_data_lock;
static LIST_HEAD(, pcisys_bus) pcisys_buses =
    LIST_HEAD_INITIALIZER(pcisys_buses);
static TAILQ_HEAD(, pcisys_dev) pcisys_devs =
    TAILQ_HEAD_INITIALIZER(pcisys_devs);
static struct sysfs_node *pcisys_devices;	/* devices */
static struct sysfs_node *pcisys_class;		/* bus/pci */
static struct sysfs_node *pcisys_links;		/* bus/pci/devices */
static struct sysfs_node *pcisys_drivers;	/* bus/pci/drivers */

/*
 * The files.  arg0 is the device, arg1 which file.
 */

#define	PCISYS_MODALIAS							      \
	"pci:v%08Xd%08Xsv%08Xsd%08Xbc%02Xsc%02Xi%02X"
#define	PCISYS_MODALIAS_ARGS(pd)					      \
	(unsigned)PCI_VENDOR((pd)->pd_id),				      \
	(unsigned)PCI_PRODUCT((pd)->pd_id),				      \
	(unsigned)PCI_SUBSYS_VENDOR((pd)->pd_subsys),			      \
	(unsigned)PCI_SUBSYS_ID((pd)->pd_subsys),			      \
	(unsigned)PCI_CLASS((pd)->pd_class),				      \
	(unsigned)PCI_SUBCLASS((pd)->pd_class),				      \
	(unsigned)PCI_INTERFACE((pd)->pd_class)

/* Start, end and flags, as Linux's struct resource has them.  */
#define	LINUX_IORESOURCE_IO		0x00000100
#define	LINUX_IORESOURCE_MEM		0x00000200
#define	LINUX_IORESOURCE_PREFETCH	0x00002000
#define	LINUX_IORESOURCE_READONLY	0x00004000
#define	LINUX_IORESOURCE_SIZEALIGN	0x00040000
#define	LINUX_IORESOURCE_MEM_64		0x00100000

static uint64_t
pcisys_resource_flags(const struct pci_bar *bar, int i)
{
	uint64_t flags = LINUX_IORESOURCE_SIZEALIGN;

	if (i == PCI_BAR_ROM)
		return flags | LINUX_IORESOURCE_MEM |
		    LINUX_IORESOURCE_PREFETCH | LINUX_IORESOURCE_READONLY;
	flags |= bar->pb_type;
	if (PCI_MAPREG_TYPE(bar->pb_type) == PCI_MAPREG_TYPE_IO)
		return flags | LINUX_IORESOURCE_IO;
	flags |= LINUX_IORESOURCE_MEM;
	if (PCI_MAPREG_MEM_PREFETCHABLE(bar->pb_type))
		flags |= LINUX_IORESOURCE_PREFETCH;
	if (PCI_MAPREG_MEM_TYPE(bar->pb_type) == PCI_MAPREG_MEM_TYPE_64BIT)
		flags |= LINUX_IORESOURCE_MEM_64;
	return flags;
}

static size_t
pcisys_resource(struct pcisys_dev *pd, char *buf, size_t size)
{
	struct pci_bar bar[PCI_NBARS];
	uint64_t start, end, flags;
	size_t n = 0;
	int i;

	mutex_enter(&pci_sysfs_data_lock);
	memcpy(bar, pd->pd_bar, sizeof(bar));
	mutex_exit(&pci_sysfs_data_lock);

	for (i = 0; i < PCI_NBARS; i++) {
		start = end = flags = 0;
		if (bar[i].pb_size != 0) {
			start = bar[i].pb_addr;
			end = start + bar[i].pb_size - 1;
			flags = pcisys_resource_flags(&bar[i], i);
		}
		n += snprintf(buf + n, size - n, "0x%016" PRIx64
		    " 0x%016" PRIx64 " 0x%016" PRIx64 "\n", start, end,
		    flags);
	}
	return n;
}

static const char *
pcisys_power_state(struct pcisys_dev *pd)
{
	pcireg_t pmcsr;

	if (pd->pd_pm == 0)
		return "D0";
	pmcsr = pci_conf_read(pd->pd_pc, pd->pd_tag,
	    pd->pd_pm + PCI_PMCSR);
	if (pmcsr == 0xffffffff)	/* it does not even answer */
		return "D3cold";
	switch (__SHIFTOUT(pmcsr, PCI_PMCSR_STATE_MASK)) {
	case 0:
		return "D0";
	case 1:
		return "D1";
	case 2:
		return "D2";
	default:
		return "D3hot";
	}
}

/* The speeds of a PCIe link are numbered from 1 in the registers.  */
static size_t
pcisys_speed(char *buf, size_t size, unsigned speed)
{
	static const char *const speeds[] = {
		[1] = "2.5", "5.0", "8.0", "16.0", "32.0", "64.0",
	};

	if (speed == 0 || speed >= __arraycount(speeds))
		return snprintf(buf, size, "Unknown\n");
	return snprintf(buf, size, "%s GT/s PCIe\n", speeds[speed]);
}

/*
 * The display the system started on: the first VGA device that machine-
 * dependent code marked as the console, or else the first that decodes.
 */
static bool
pcisys_boot_vga(struct pcisys_dev *self)
{
	struct pcisys_dev *pd, *boot = NULL;
	pcireg_t csr;

	mutex_enter(&pci_sysfs_data_lock);
	TAILQ_FOREACH(pd, &pcisys_devs, pd_entry) {
		if (PCI_CLASS(pd->pd_class) != PCI_CLASS_DISPLAY ||
		    PCI_SUBCLASS(pd->pd_class) != PCI_SUBCLASS_DISPLAY_VGA)
			continue;
		if (pd->pd_console) {
			boot = pd;
			break;
		}
		csr = pci_conf_read(pd->pd_pc, pd->pd_tag,
		    PCI_COMMAND_STATUS_REG);
		if (boot == NULL && (csr & PCI_COMMAND_IO_ENABLE) != 0 &&
		    (csr & PCI_COMMAND_MEM_ENABLE) != 0)
			boot = pd;
	}
	mutex_exit(&pci_sysfs_data_lock);
	return boot == self;
}

static int
pcisys_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{
	struct pcisys_dev *const pd = arg0;
	const enum pcisys_attr attr = (uintptr_t)arg1;
	char drvname[PCISYS_DRVNAME];
	const size_t size = PAGE_SIZE;
	size_t n = 0;
	pcireg_t reg;
	bool enabled;
	int i, nwords;

	mutex_enter(&pci_sysfs_data_lock);
	strlcpy(drvname, pd->pd_drvname, sizeof(drvname));
	enabled = pd->pd_enabled;
	mutex_exit(&pci_sysfs_data_lock);

	switch (attr) {
	case PA_VENDOR:
		n = snprintf(buf, size, "0x%04x\n",
		    (unsigned)PCI_VENDOR(pd->pd_id));
		break;
	case PA_DEVICE:
		n = snprintf(buf, size, "0x%04x\n",
		    (unsigned)PCI_PRODUCT(pd->pd_id));
		break;
	case PA_SUBSYSTEM_VENDOR:
		n = snprintf(buf, size, "0x%04x\n",
		    (unsigned)PCI_SUBSYS_VENDOR(pd->pd_subsys));
		break;
	case PA_SUBSYSTEM_DEVICE:
		n = snprintf(buf, size, "0x%04x\n",
		    (unsigned)PCI_SUBSYS_ID(pd->pd_subsys));
		break;
	case PA_REVISION:
		n = snprintf(buf, size, "0x%02x\n",
		    (unsigned)PCI_REVISION(pd->pd_class));
		break;
	case PA_CLASS:
		n = snprintf(buf, size, "0x%06x\n",
		    (unsigned)(pd->pd_class >> 8));
		break;
	case PA_IRQ:
		/*
		 * Read each time: where the firmware's tables route the
		 * interrupts, mapping one writes what it got here.
		 */
		reg = pci_conf_read(pd->pd_pc, pd->pd_tag,
		    PCI_INTERRUPT_REG);
		n = snprintf(buf, size, "%u\n",
		    PCI_INTERRUPT_PIN(reg) != 0 ?
		    (unsigned)PCI_INTERRUPT_LINE(reg) : 0);
		break;
	case PA_RESOURCE:
		n = pcisys_resource(pd, buf, size);
		break;
	case PA_MODALIAS:
		n = snprintf(buf, size, PCISYS_MODALIAS "\n",
		    PCISYS_MODALIAS_ARGS(pd));
		break;
	case PA_NUMA_NODE:	/* NetBSD does not say.  */
		n = snprintf(buf, size, "-1\n");
		break;
	case PA_ENABLE:
		n = snprintf(buf, size, "%d\n", enabled);
		break;
	case PA_LOCAL_CPULIST:	/* The CPUs near it: so, all.  */
		if (ncpu == 1)
			n = snprintf(buf, size, "0\n");
		else
			n = snprintf(buf, size, "0-%d\n", ncpu - 1);
		break;
	case PA_LOCAL_CPUS:	/* As a mask, the highest word first.  */
		nwords = howmany(ncpu, 32);
		for (i = nwords; i-- > 0;) {
			reg = i == nwords - 1 && ncpu % 32 != 0 ?
			    (1U << (ncpu % 32)) - 1 : ~0U;
			n += snprintf(buf + n, size - n, "%0*x%s",
			    i == nwords - 1 ?
			    (int)howmany((ncpu - 1) % 32 + 1, 4) : 8,
			    (unsigned)reg, i > 0 ? "," : "\n");
		}
		break;
	case PA_POWER_STATE:
		n = snprintf(buf, size, "%s\n", pcisys_power_state(pd));
		break;
	case PA_UEVENT:
		if (drvname[0] != '\0')
			n = snprintf(buf, size, "DRIVER=%s\n", drvname);
		n += snprintf(buf + n, size - n, "PCI_CLASS=%04X\n"
		    "PCI_ID=%04X:%04X\nPCI_SUBSYS_ID=%04X:%04X\n"
		    "PCI_SLOT_NAME=%s\nMODALIAS=" PCISYS_MODALIAS "\n",
		    (unsigned)(pd->pd_class >> 8),
		    (unsigned)PCI_VENDOR(pd->pd_id),
		    (unsigned)PCI_PRODUCT(pd->pd_id),
		    (unsigned)PCI_SUBSYS_VENDOR(pd->pd_subsys),
		    (unsigned)PCI_SUBSYS_ID(pd->pd_subsys),
		    pd->pd_name, PCISYS_MODALIAS_ARGS(pd));
		break;
	case PA_BOOT_VGA:
		n = snprintf(buf, size, "%d\n", pcisys_boot_vga(pd));
		break;
	case PA_CURRENT_LINK_SPEED:
		reg = pci_conf_read(pd->pd_pc, pd->pd_tag,
		    pd->pd_pcie + PCIE_LCSR);
		n = pcisys_speed(buf, size,
		    __SHIFTOUT(reg, PCIE_LCSR_LINKSPEED));
		break;
	case PA_CURRENT_LINK_WIDTH:
		reg = pci_conf_read(pd->pd_pc, pd->pd_tag,
		    pd->pd_pcie + PCIE_LCSR);
		n = snprintf(buf, size, "%u\n",
		    (unsigned)__SHIFTOUT(reg, PCIE_LCSR_NLW));
		break;
	case PA_MAX_LINK_SPEED:
		reg = pci_conf_read(pd->pd_pc, pd->pd_tag,
		    pd->pd_pcie + PCIE_LCAP);
		n = pcisys_speed(buf, size,
		    __SHIFTOUT(reg, PCIE_LCAP_MAX_SPEED));
		break;
	case PA_MAX_LINK_WIDTH:
		reg = pci_conf_read(pd->pd_pc, pd->pd_tag,
		    pd->pd_pcie + PCIE_LCAP);
		n = snprintf(buf, size, "%u\n",
		    (unsigned)__SHIFTOUT(reg, PCIE_LCAP_MAX_WIDTH));
		break;
	case PA_NTEXT:
		return EINVAL;
	}
	*lenp = MIN(n, size - 1);
	return 0;
}

static const struct sysfs_file_ops pcisys_text_ops = {
	.sfo_show = pcisys_show,
};

/*
 * The configuration space.  Reading some registers beyond the standard
 * header has effects on some devices: only for the superuser.
 */
static int
pcisys_config_read(void *arg0, void *arg1, void *buf, off_t off,
    size_t *lenp)
{
	struct pcisys_dev *const pd = arg0;
	uint8_t *const p = buf;
	size_t size = pd->pd_cfgsize, len, i;
	pcireg_t reg = 0;

	if (kauth_authorize_generic(kauth_cred_get(), KAUTH_GENERIC_ISSUSER,
		NULL) != 0)
		size = PCI_HDRTYPE_TYPE(pd->pd_bhlc) == PCI_HDRTYPE_PCB ?
		    128 : 64;
	if (off < 0 || (uint64_t)off >= size) {
		*lenp = 0;
		return 0;
	}
	len = MIN(*lenp, size - (size_t)off);
	for (i = 0; i < len; i++) {
		const unsigned at = off + i;

		if (i == 0 || (at & 3) == 0)
			reg = pci_conf_read(pd->pd_pc, pd->pd_tag, at & ~3);
		p[i] = reg >> (8 * (at & 3));
	}
	*lenp = len;
	return 0;
}

static const struct sysfs_file_ops pcisys_config_ops = {
	.sfo_read = pcisys_config_read,
};

/*
 * The nodes
 */

static void
pcisys_complain(const struct pcisys_dev *pd, const char *what, int error)
{

	printf("sysfs: PCI %s: unable to add %s: error %d\n", pd->pd_name,
	    what, error);
}

static void
pcisys_remove(struct sysfs_node **nodep)
{

	if (*nodep == NULL)
		return;
	sysfs_node_remove(*nodep);
	sysfs_node_rele(*nodep);
	*nodep = NULL;
}

/*
 * The driver link and the driver's link back: of the layer that claimed
 * the device if it has bound a driver, of NetBSD's driver otherwise.
 */
static void
pcisys_update_driver(struct pcisys_dev *pd)
{
	struct sysfs_node *drv;
	const char *name = "";
	int error;

	KASSERT(mutex_owned(&pci_sysfs_lock));
	if (pd->pd_other[0] != '\0')
		name = pd->pd_other;
	else if (pd->pd_child != NULL)
		name = device_cfdriver(pd->pd_child)->cd_name;
	if (strcmp(name, pd->pd_drvname) == 0)
		return;

	pcisys_remove(&pd->pd_driver);
	pcisys_remove(&pd->pd_bound);
	mutex_enter(&pci_sysfs_data_lock);
	strlcpy(pd->pd_drvname, name, sizeof(pd->pd_drvname));
	mutex_exit(&pci_sysfs_data_lock);
	if (name[0] == '\0')
		return;

	/* The driver's directory stays: it may have other devices.  */
	error = sysfs_node_subdir(pcisys_drivers, pd->pd_drvname, &drv);
	if (error == 0) {
		error = sysfs_node_link(drv, pd->pd_name, pd->pd_node,
		    &pd->pd_bound);
		if (error == 0)
			error = sysfs_node_link(pd->pd_node, "driver", drv,
			    &pd->pd_driver);
		sysfs_node_rele(drv);
	}
	if (error)
		pcisys_complain(pd, "its driver", error);
}

static int
pcisys_add_nodes(struct pcisys_dev *pd, struct sysfs_node *dir)
{
	const bool vga = PCI_CLASS(pd->pd_class) == PCI_CLASS_DISPLAY &&
	    PCI_SUBCLASS(pd->pd_class) == PCI_SUBCLASS_DISPLAY_VGA;
	unsigned a, n = 0;
	int error;

	error = sysfs_node_dir(dir, pd->pd_name, &pd->pd_node);
	if (error)
		return error;
	for (a = 0; a < PA_NTEXT; a++) {
		if (a == PA_BOOT_VGA && !vga)
			continue;
		if (a >= PA_CURRENT_LINK_SPEED && pd->pd_pcie == 0)
			continue;
		error = sysfs_node_file(pd->pd_node, pcisys_names[a], 0444,
		    PAGE_SIZE, &pcisys_text_ops, pd, (void *)(uintptr_t)a,
		    &pd->pd_own[n++]);
		if (error)
			return error;
	}
	error = sysfs_node_file(pd->pd_node, "config", 0644, pd->pd_cfgsize,
	    &pcisys_config_ops, pd, NULL, &pd->pd_own[n++]);
	if (error)
		return error;
	error = sysfs_node_link(pd->pd_node, "subsystem", pcisys_class,
	    &pd->pd_own[n++]);
	KASSERT(n <= __arraycount(pd->pd_own));
	return error;
}

static void
pcisys_dev_destroy(struct pcisys_dev *pd)
{
	unsigned i;

	KASSERT(mutex_owned(&pci_sysfs_lock));
	mutex_enter(&pci_sysfs_data_lock);
	TAILQ_REMOVE(&pcisys_devs, pd, pd_entry);
	mutex_exit(&pci_sysfs_data_lock);
	pd->pd_bus->pb_dev[pd->pd_dev * 8 + pd->pd_func] = NULL;

	pcisys_remove(&pd->pd_link);
	pcisys_remove(&pd->pd_bound);
	/* With it go all below it, and the calls for them end.  */
	if (pd->pd_node != NULL)
		sysfs_node_remove(pd->pd_node);
	for (i = 0; i < __arraycount(pd->pd_own); i++) {
		if (pd->pd_own[i] != NULL)
			sysfs_node_rele(pd->pd_own[i]);
	}
	if (pd->pd_driver != NULL)
		sysfs_node_rele(pd->pd_driver);
	if (pd->pd_node != NULL)
		sysfs_node_rele(pd->pd_node);
	kmem_free(pd, sizeof(*pd));
}

/* What the function is, as far as it does not change.  */
static struct pcisys_dev *
pcisys_dev_create(struct pcisys_bus *pb, int dev, int func, pcireg_t id)
{
	struct pci_softc *sc = pb->pb_sc;
	const pci_chipset_tag_t pc = sc->sc_pc;
	const pcitag_t tag = pci_make_tag(pc, sc->sc_bus, dev, func);
	struct pcisys_dev *pd;
	int off, error;

	pd = kmem_zalloc(sizeof(*pd), KM_SLEEP);
	pd->pd_bus = pb;
	pd->pd_dev = dev;
	pd->pd_func = func;
	snprintf(pd->pd_name, sizeof(pd->pd_name), "%04x:%02x:%02x.%u",
	    pb->pb_domain, sc->sc_bus, dev, func);
	pd->pd_pc = pc;
	pd->pd_tag = tag;
	pd->pd_id = id;
	pd->pd_class = pci_conf_read(pc, tag, PCI_CLASS_REG);
	pd->pd_bhlc = pci_conf_read(pc, tag, PCI_BHLC_REG);
	switch (PCI_HDRTYPE_TYPE(pd->pd_bhlc)) {
	case PCI_HDRTYPE_DEVICE:
		pd->pd_subsys = pci_conf_read(pc, tag, PCI_SUBSYS_ID_REG);
		break;
	case PCI_HDRTYPE_PCB:
		pd->pd_subsys = pci_conf_read(pc, tag, 0x40);
		break;
	default:
		if (pci_get_capability(pc, tag, PCI_CAP_SUBVENDOR, &off,
		    NULL))
			pd->pd_subsys = pci_conf_read(pc, tag, off + 4);
		break;
	}
	if (pci_get_capability(pc, tag, PCI_CAP_PCIEXPRESS, &off, NULL))
		pd->pd_pcie = off;
	if (pci_get_capability(pc, tag, PCI_CAP_PWRMGMT, &off, NULL))
		pd->pd_pm = off;
	/* The extended space, where it can be reached.  */
	pd->pd_cfgsize = PCI_CONF_SIZE;
	if ((pd->pd_pcie != 0 ||
		pci_get_capability(pc, tag, PCI_CAP_PCIX, NULL, NULL)) &&
	    pci_conf_read(pc, tag, PCI_CONF_SIZE) != 0xffffffff)
		pd->pd_cfgsize = PCI_EXTCONF_SIZE;

	pb->pb_dev[dev * 8 + func] = pd;
	mutex_enter(&pci_sysfs_data_lock);
	TAILQ_INSERT_TAIL(&pcisys_devs, pd, pd_entry);
	mutex_exit(&pci_sysfs_data_lock);

	error = pcisys_add_nodes(pd, pb->pb_dir);
	if (error) {
		pcisys_complain(pd, "its directory", error);
		pcisys_dev_destroy(pd);
		return NULL;
	}
	return pd;
}

/*
 * What the buses tell
 */

static struct pcisys_bus *
pcisys_bus_find(const struct pci_softc *sc)
{
	struct pcisys_bus *pb;

	LIST_FOREACH(pb, &pcisys_buses, pb_entry) {
		if (pb->pb_sc == sc)
			break;
	}
	return pb;
}

/* Is there another root of that domain and bus number?  */
static bool
pcisys_root_taken(int domain, int bus)
{
	struct pcisys_bus *pb;

	LIST_FOREACH(pb, &pcisys_buses, pb_entry) {
		if (pb->pb_root && pb->pb_domain == domain &&
		    pb->pb_sc->sc_bus == bus)
			return true;
	}
	return false;
}

/*
 * A bus goes below the bridge it is behind.  One behind none, or behind
 * something that is not a bridge to us, is the root of a tree of its own.
 */
static struct pcisys_bus *
pcisys_bus_get(struct pci_softc *sc)
{
	struct pcisys_bus *pb, *up;
	struct pcisys_dev *bridge = NULL;
	char name[sizeof("pciffffffff:ff")];
	int error;

	if ((pb = pcisys_bus_find(sc)) != NULL)
		return pb;
	pb = kmem_zalloc(sizeof(*pb), KM_SLEEP);
	pb->pb_sc = sc;
	if (sc->sc_upstream != NULL &&
	    (up = pcisys_bus_find(sc->sc_upstream)) != NULL)
		bridge = up->pb_dev[sc->sc_upfunc + 8 * sc->sc_updev];
	if (bridge != NULL && bridge->pd_node != NULL &&
	    PCI_HDRTYPE_TYPE(bridge->pd_bhlc) != PCI_HDRTYPE_DEVICE) {
		pb->pb_domain = bridge->pd_bus->pb_domain;
		pb->pb_dir = bridge->pd_node;
		sysfs_node_hold(pb->pb_dir);
	} else {
		pb->pb_root = true;
		pb->pb_domain = PCISYS_SEGMENT(sc->sc_pc);
		while (pcisys_root_taken(pb->pb_domain, sc->sc_bus))
			pb->pb_domain++;
		snprintf(name, sizeof(name), "pci%04x:%02x", pb->pb_domain,
		    sc->sc_bus);
		error = sysfs_node_subdir(pcisys_devices, name, &pb->pb_dir);
		if (error) {
			printf("sysfs: unable to add devices/%s: error %d\n",
			    name, error);
			kmem_free(pb, sizeof(*pb));
			return NULL;
		}
	}
	LIST_INSERT_HEAD(&pcisys_buses, pb, pb_entry);
	return pb;
}

static void
pcisys_present(struct pci_softc *sc, int dev, int func)
{
	const struct pci_child *c = &sc->PCI_SC_DEVICESC(dev, func);
	const struct pci_func *pf = c->c_func;
	struct pcisys_bus *pb;
	struct pcisys_dev *pd;
	bool console, new = false;
	int error;

	mutex_enter(&pci_sysfs_lock);
	if ((pb = pcisys_bus_get(sc)) == NULL)
		goto out;
	pd = pb->pb_dev[dev * 8 + func];
	/* Another device in its place?  */
	if (pd != NULL && !pd->pd_claimed && (pd->pd_id != pf->pf_id ||
		pd->pd_class != pci_conf_read(pd->pd_pc, pd->pd_tag,
		    PCI_CLASS_REG))) {
		pcisys_dev_destroy(pd);
		pd = NULL;
	}
	if (pd == NULL) {
		if ((pd = pcisys_dev_create(pb, dev, func, pf->pf_id)) ==
		    NULL)
			goto out;
		new = true;
	}

	console = c->c_dev != NULL &&
	    device_getprop_bool(c->c_dev, "is_console");
	pd->pd_child = c->c_dev;
	mutex_enter(&pci_sysfs_data_lock);
	memcpy(pd->pd_bar, pf->pf_bar, sizeof(pd->pd_bar));
	pd->pd_enabled = c->c_dev != NULL;
	pd->pd_console = console;
	mutex_exit(&pci_sysfs_data_lock);
	pcisys_update_driver(pd);

	/* Programs find it by this one, when all is there.  */
	if (new) {
		error = sysfs_node_link(pcisys_links, pd->pd_name,
		    pd->pd_node, &pd->pd_link);
		if (error)
			pcisys_complain(pd, "its link", error);
	}
out:	mutex_exit(&pci_sysfs_lock);
}

static void
pcisys_absent(struct pci_softc *sc, int dev, int func)
{
	struct pcisys_bus *pb;

	mutex_enter(&pci_sysfs_lock);
	if ((pb = pcisys_bus_find(sc)) != NULL &&
	    pb->pb_dev[dev * 8 + func] != NULL)
		pcisys_dev_destroy(pb->pb_dev[dev * 8 + func]);
	mutex_exit(&pci_sysfs_lock);
}

static void
pcisys_bus_destroy(struct pcisys_bus *pb)
{
	unsigned i;

	KASSERT(mutex_owned(&pci_sysfs_lock));
	for (i = 0; i < __arraycount(pb->pb_dev); i++) {
		if (pb->pb_dev[i] != NULL)
			pcisys_dev_destroy(pb->pb_dev[i]);
	}
	LIST_REMOVE(pb, pb_entry);
	if (pb->pb_root)
		sysfs_node_remove(pb->pb_dir);
	sysfs_node_rele(pb->pb_dir);
	kmem_free(pb, sizeof(*pb));
}

static void
pcisys_bus_detached(struct pci_softc *sc)
{
	struct pcisys_bus *pb;

	mutex_enter(&pci_sysfs_lock);
	if ((pb = pcisys_bus_find(sc)) != NULL)
		pcisys_bus_destroy(pb);
	mutex_exit(&pci_sysfs_lock);
}

static const struct pci_watcher pcisys_watcher = {
	.pw_present = pcisys_present,
	.pw_absent = pcisys_absent,
	.pw_bus_detached = pcisys_bus_detached,
};

/*
 * For a driver layer
 */

static struct pcisys_dev *
pcisys_by_node(const struct sysfs_node *sn)
{
	struct pcisys_dev *pd;

	KASSERT(mutex_owned(&pci_sysfs_lock));
	TAILQ_FOREACH(pd, &pcisys_devs, pd_entry) {
		if (pd->pd_node == sn)
			break;
	}
	return pd;
}

struct sysfs_node *
pci_sysfs_claim(pci_chipset_tag_t pc, int bus, int dev, int func)
{
	struct pcisys_bus *pb;
	struct pcisys_dev *pd;
	struct sysfs_node *sn = NULL;

	mutex_enter(&pci_sysfs_lock);
	LIST_FOREACH(pb, &pcisys_buses, pb_entry) {
		if (pb->pb_sc->sc_pc != pc || pb->pb_sc->sc_bus != bus)
			continue;
		pd = pb->pb_dev[dev * 8 + func];
		if (pd != NULL && !pd->pd_claimed) {
			pd->pd_claimed = true;
			sn = pd->pd_node;
			sysfs_node_hold(sn);
		}
		break;
	}
	mutex_exit(&pci_sysfs_lock);
	return sn;
}

/* What is ours in a claimed directory.  Called with sysfs_lock held.  */
static bool
pcisys_ours(void *cookie, struct sysfs_node *sn)
{
	const struct pcisys_dev *pd = cookie;
	const struct pcisys_dev *below;
	unsigned i;

	if (sn == pd->pd_driver)
		return true;
	for (i = 0; i < __arraycount(pd->pd_own); i++) {
		if (sn == pd->pd_own[i])
			return true;
	}
	/* The devices behind a bridge.  */
	TAILQ_FOREACH(below, &pcisys_devs, pd_entry) {
		if (sn == below->pd_node)
			return true;
	}
	return false;
}

void
pci_sysfs_release(struct sysfs_node *sn)
{
	struct pcisys_dev *pd;

	mutex_enter(&pci_sysfs_lock);
	/* Gone with its bus, and all that was in it, if not found.  */
	if ((pd = pcisys_by_node(sn)) != NULL) {
		KASSERT(pd->pd_claimed);
		pd->pd_other[0] = '\0';
		pcisys_update_driver(pd);
		sysfs_node_prune(sn, pcisys_ours, pd);
		pd->pd_claimed = false;
	}
	mutex_exit(&pci_sysfs_lock);
}

static void
pcisys_set_other(struct sysfs_node *sn, const char *name)
{
	struct pcisys_dev *pd;

	mutex_enter(&pci_sysfs_lock);
	if ((pd = pcisys_by_node(sn)) != NULL) {
		strlcpy(pd->pd_other, name, sizeof(pd->pd_other));
		pcisys_update_driver(pd);
	}
	mutex_exit(&pci_sysfs_lock);
}

void
pci_sysfs_bind(struct sysfs_node *sn, const char *name)
{

	pcisys_set_other(sn, name);
}

void
pci_sysfs_unbind(struct sysfs_node *sn)
{

	pcisys_set_other(sn, "");
}

/*
 * The module
 */

static void
pcisys_tree_remove(void)
{

	pcisys_remove(&pcisys_drivers);
	pcisys_remove(&pcisys_links);
	pcisys_remove(&pcisys_class);
	if (pcisys_devices != NULL)
		sysfs_node_rele(pcisys_devices);
	pcisys_devices = NULL;
	mutex_destroy(&pci_sysfs_data_lock);
	mutex_destroy(&pci_sysfs_lock);
}

static int
pcisys_init(void)
{
	struct sysfs_node *bus;
	int error = ENOENT;

	mutex_init(&pci_sysfs_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&pci_sysfs_data_lock, MUTEX_DEFAULT, IPL_NONE);
	pcisys_devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	bus = sysfs_node_lookup(sysfs_node_root(), "bus");
	if (bus != NULL && pcisys_devices != NULL) {
		error = sysfs_node_subdir(bus, "pci", &pcisys_class);
		if (error == 0)
			error = sysfs_node_subdir(pcisys_class, "devices",
			    &pcisys_links);
		if (error == 0)
			error = sysfs_node_subdir(pcisys_class, "drivers",
			    &pcisys_drivers);
	}
	if (bus != NULL)
		sysfs_node_rele(bus);
	if (error == 0)
		error = pci_watch(&pcisys_watcher);
	if (error)
		pcisys_tree_remove();
	return error;
}

static int
pcisys_fini(void)
{
	struct pcisys_dev *pd;
	struct pcisys_bus *pb;

	mutex_enter(&pci_sysfs_lock);
	TAILQ_FOREACH(pd, &pcisys_devs, pd_entry) {
		if (pd->pd_claimed) {
			mutex_exit(&pci_sysfs_lock);
			return EBUSY;
		}
	}
	mutex_exit(&pci_sysfs_lock);

	pci_unwatch(&pcisys_watcher);
	mutex_enter(&pci_sysfs_lock);
	/*
	 * Buses below others first: the newest are at the head of the
	 * list.
	 */
	while ((pb = LIST_FIRST(&pcisys_buses)) != NULL)
		pcisys_bus_destroy(pb);
	mutex_exit(&pci_sysfs_lock);
	pcisys_tree_remove();
	return 0;
}

MODULE(MODULE_CLASS_DRIVER, sysfs_pci, "pci,sysfs");

static int
sysfs_pci_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return pcisys_init();
	case MODULE_CMD_FINI:
		return pcisys_fini();
	case MODULE_CMD_AUTOUNLOAD:
		/* Programs expect what they saw to stay.  */
		return EBUSY;
	default:
		return ENOTTY;
	}
}
