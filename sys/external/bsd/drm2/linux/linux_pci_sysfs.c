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
 * What sysfs shows of a PCI device itself, whatever its driver: its
 * identity, addresses, configuration space and link.  Written from
 * Linux's Documentation/ABI/testing/sysfs-bus-pci and what programs
 * (libdrm, libpciaccess, pciutils) read.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/cpu.h>
#include <sys/kauth.h>
#include <sys/systm.h>

#include <linux/fs.h>		/* first: it has a macro named file */
#include <linux/device.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/pci.h>
#include <linux/sysfs.h>

#include <asm-generic/video.h>

#define	PCI_ATTR(_name, _fmt, _expr)					      \
static ssize_t								      \
_name##_show(struct device *dev, struct device_attribute *attr, char *buf)    \
{									      \
	struct pci_dev *const pdev = to_pci_dev(dev);			      \
									      \
	return sysfs_emit(buf, _fmt "\n", _expr);			      \
}									      \
static DEVICE_ATTR_RO(_name)

PCI_ATTR(vendor, "0x%04x", pdev->vendor);
PCI_ATTR(subsystem_vendor, "0x%04x", pdev->subsystem_vendor);
PCI_ATTR(subsystem_device, "0x%04x", pdev->subsystem_device);
PCI_ATTR(revision, "0x%02x", pdev->revision);
PCI_ATTR(class, "0x%06x", pdev->class);
PCI_ATTR(irq, "%d", pdev->irq);
PCI_ATTR(enable, "%d", pci_is_enabled(pdev));
PCI_ATTR(boot_vga, "%d", video_is_primary_device(&pdev->dev));

/* The file "device"; the word is a macro in this code.  */
static ssize_t
device_id_show(struct device *dev, struct device_attribute *attr, char *buf)
{

	return sysfs_emit(buf, "0x%04x\n", to_pci_dev(dev)->device);
}
static struct device_attribute dev_attr_device_id = {
	.attr = { .name = "device", .mode = 0444 },
	.show = device_id_show,
};

#define	PCI_MODALIAS							      \
	"pci:v%08Xd%08Xsv%08Xsd%08Xbc%02Xsc%02Xi%02X"
#define	PCI_MODALIAS_ARGS(pdev)						      \
	(pdev)->vendor, (pdev)->device, (pdev)->subsystem_vendor,	      \
	(pdev)->subsystem_device, ((pdev)->class >> 16) & 0xff,		      \
	((pdev)->class >> 8) & 0xff, (pdev)->class & 0xff

static ssize_t
modalias_show(struct device *dev, struct device_attribute *attr, char *buf)
{

	return sysfs_emit(buf, PCI_MODALIAS "\n",
	    PCI_MODALIAS_ARGS(to_pci_dev(dev)));
}
static DEVICE_ATTR_RO(modalias);

/* NetBSD does not say which node a device is at.  */
static ssize_t
numa_node_show(struct device *dev, struct device_attribute *attr, char *buf)
{

	return sysfs_emit(buf, "-1\n");
}
static DEVICE_ATTR_RO(numa_node);

/* The CPUs near the device: so, all.  */
static ssize_t
local_cpulist_show(struct device *dev, struct device_attribute *attr,
    char *buf)
{

	if (ncpu == 1)
		return sysfs_emit(buf, "0\n");
	return sysfs_emit(buf, "0-%d\n", ncpu - 1);
}
static DEVICE_ATTR_RO(local_cpulist);

/* The same as a mask, in words of 32 bits, the highest first.  */
static ssize_t
local_cpus_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	const int nwords = howmany(ncpu, 32);
	uint32_t word;
	ssize_t n = 0;
	int i;

	for (i = nwords; i-- > 0;) {
		word = i == nwords - 1 && ncpu % 32 != 0 ?
		    (1U << (ncpu % 32)) - 1 : ~0U;
		n += sysfs_emit_at(buf, n, "%0*x%s",
		    i == nwords - 1 ? howmany((ncpu - 1) % 32 + 1, 4) : 8,
		    word, i > 0 ? "," : "\n");
	}
	return n;
}
static DEVICE_ATTR_RO(local_cpus);

/* Start, end and flags of the BARs and the ROM.  */
static ssize_t
resource_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct pci_dev *const pdev = to_pci_dev(dev);
	const struct resource *r;
	ssize_t n = 0;
	unsigned i;

	for (i = 0; i < __arraycount(pdev->resource); i++) {
		r = &pdev->resource[i];
		n += sysfs_emit_at(buf, n,
		    "0x%016" PRIx64 " 0x%016" PRIx64 " 0x%016" PRIx64 "\n",
		    (uint64_t)r->start, (uint64_t)r->end, (uint64_t)r->flags);
	}
	return n;
}
static DEVICE_ATTR_RO(resource);

static ssize_t
power_state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct pci_dev *const pdev = to_pci_dev(dev);
	uint16_t pmcsr;

	if (pdev->pm_cap == 0)
		return sysfs_emit(buf, "unknown\n");
	pci_read_config_word(pdev, pdev->pm_cap + PCI_PMCSR, &pmcsr);
	if (pmcsr == 0xffff)	/* it does not even answer */
		return sysfs_emit(buf, "D3cold\n");
	if ((pmcsr & PCI_PMCSR_STATE_MASK) == PCI_PMCSR_STATE_D3)
		return sysfs_emit(buf, "D3hot\n");
	return sysfs_emit(buf, "D%u\n", pmcsr & PCI_PMCSR_STATE_MASK);
}
static DEVICE_ATTR_RO(power_state);

/*
 * The PCIe link: speeds are numbered from 1 in the registers
 */

static ssize_t
pci_emit_speed(char *buf, unsigned speed)
{
	static const char *const speeds[] = {
		[1] = "2.5", "5.0", "8.0", "16.0", "32.0", "64.0",
	};

	if (speed == 0 || speed >= __arraycount(speeds))
		return sysfs_emit(buf, "Unknown\n");
	return sysfs_emit(buf, "%s GT/s PCIe\n", speeds[speed]);
}

static ssize_t
current_link_speed_show(struct device *dev, struct device_attribute *attr,
    char *buf)
{
	uint16_t lnksta;

	if (pcie_capability_read_word(to_pci_dev(dev), PCI_EXP_LNKSTA,
		&lnksta))
		return -EINVAL;
	return pci_emit_speed(buf, lnksta & 0xf);
}
static DEVICE_ATTR_RO(current_link_speed);

static ssize_t
current_link_width_show(struct device *dev, struct device_attribute *attr,
    char *buf)
{
	uint16_t lnksta;

	if (pcie_capability_read_word(to_pci_dev(dev), PCI_EXP_LNKSTA,
		&lnksta))
		return -EINVAL;
	return sysfs_emit(buf, "%u\n", (lnksta >> 4) & 0x3f);
}
static DEVICE_ATTR_RO(current_link_width);

static ssize_t
max_link_speed_show(struct device *dev, struct device_attribute *attr,
    char *buf)
{
	uint32_t lnkcap;

	if (pcie_capability_read_dword(to_pci_dev(dev), PCI_EXP_LNKCAP,
		&lnkcap))
		return -EINVAL;
	return pci_emit_speed(buf, lnkcap & 0xf);
}
static DEVICE_ATTR_RO(max_link_speed);

static ssize_t
max_link_width_show(struct device *dev, struct device_attribute *attr,
    char *buf)
{
	uint32_t lnkcap;

	if (pcie_capability_read_dword(to_pci_dev(dev), PCI_EXP_LNKCAP,
		&lnkcap))
		return -EINVAL;
	return sysfs_emit(buf, "%u\n", (lnkcap >> 4) & 0x3f);
}
static DEVICE_ATTR_RO(max_link_width);

/*
 * The configuration space.  Beyond the standard header, reading some
 * registers has effects on some devices: only for the superuser.
 */
static ssize_t
config_read(struct file *file, struct kobject *kobj,
    const struct bin_attribute *attr, char *buf, loff_t off, size_t len)
{
	struct pci_dev *const pdev = to_pci_dev(kobj_to_dev(kobj));
	size_t size = pdev->pcie_cap != 0 ? 4096 : 256, i;

	if (kauth_authorize_generic(kauth_cred_get(), KAUTH_GENERIC_ISSUSER,
		NULL) != 0)
		size = 64;
	if (off < 0 || (size_t)off >= size)
		return 0;
	len = MIN(len, size - off);
	for (i = 0; i < len; i++)
		pci_read_config_byte(pdev, off + i, (uint8_t *)&buf[i]);
	return len;
}

static const struct bin_attribute bin_attr_config = {
	.attr = { .name = "config", .mode = 0644 },
	.size = 4096,
	.read = config_read,
};

static struct attribute *linux_pci_attrs[] = {
	&dev_attr_vendor.attr,
	&dev_attr_device_id.attr,
	&dev_attr_subsystem_vendor.attr,
	&dev_attr_subsystem_device.attr,
	&dev_attr_revision.attr,
	&dev_attr_class.attr,
	&dev_attr_irq.attr,
	&dev_attr_enable.attr,
	&dev_attr_boot_vga.attr,
	&dev_attr_modalias.attr,
	&dev_attr_numa_node.attr,
	&dev_attr_local_cpulist.attr,
	&dev_attr_local_cpus.attr,
	&dev_attr_resource.attr,
	&dev_attr_power_state.attr,
	&dev_attr_current_link_speed.attr,
	&dev_attr_current_link_width.attr,
	&dev_attr_max_link_speed.attr,
	&dev_attr_max_link_width.attr,
	NULL
};

static const struct bin_attribute *const linux_pci_bin_attrs[] = {
	&bin_attr_config,
	NULL
};

static umode_t
linux_pci_attr_visible(struct kobject *kobj, struct attribute *attr, int n)
{
	struct pci_dev *const pdev = to_pci_dev(kobj_to_dev(kobj));

	if (attr == &dev_attr_boot_vga.attr &&
	    (pdev->class >> 8) != PCI_CLASS_DISPLAY_VGA)
		return 0;
	if ((attr == &dev_attr_current_link_speed.attr ||
		attr == &dev_attr_current_link_width.attr ||
		attr == &dev_attr_max_link_speed.attr ||
		attr == &dev_attr_max_link_width.attr) && !pci_is_pcie(pdev))
		return 0;
	return attr->mode;
}

static const struct attribute_group linux_pci_group = {
	.attrs = linux_pci_attrs,
	.bin_attrs = linux_pci_bin_attrs,
	.is_visible = linux_pci_attr_visible,
};

static const struct attribute_group *linux_pci_groups[] = {
	&linux_pci_group,
	NULL
};

static int
linux_pci_uevent(const struct device *dev, struct kobj_uevent_env *env)
{
	const struct pci_dev *const pdev = to_pci_dev(
	    (struct device *)__UNCONST(dev));

	if (add_uevent_var(env, "PCI_CLASS=%04X", pdev->class) ||
	    add_uevent_var(env, "PCI_ID=%04X:%04X", pdev->vendor,
		pdev->device) ||
	    add_uevent_var(env, "PCI_SUBSYS_ID=%04X:%04X",
		pdev->subsystem_vendor, pdev->subsystem_device) ||
	    add_uevent_var(env, "PCI_SLOT_NAME=%04x:%02x:%02x.%d",
		pci_domain_nr(pdev->bus), pdev->bus->number,
		PCI_SLOT(pdev->devfn), PCI_FUNC(pdev->devfn)) ||
	    add_uevent_var(env, "MODALIAS=" PCI_MODALIAS,
		PCI_MODALIAS_ARGS(pdev)))
		return -ENOMEM;
	return 0;
}

const struct bus_type linux_pci_bus_type = {
	.name = "pci",
	.uevent = linux_pci_uevent,
};

/*
 * Add pdev's device.  Its name is NetBSD's (amdgpu0), which messages
 * show; in sysfs it has the address, as programs expect.  The bridges
 * above it are not shown.
 */
int
linux_pci_device_add(struct pci_dev *pdev)
{
	char root[sizeof("pciDDDD:BB") + 8], name[sizeof("DDDD:BB:DD.F") + 8];
	const int domain = pci_domain_nr(pdev->bus);

	snprintf(root, sizeof(root), "pci%04x:%02x", domain,
	    pdev->bus->number);
	snprintf(name, sizeof(name), "%04x:%02x:%02x.%u", domain,
	    pdev->bus->number, PCI_SLOT(pdev->devfn), PCI_FUNC(pdev->devfn));
	pdev->dev.groups = linux_pci_groups;
	return linux_device_add_at(&pdev->dev, root, name);
}
