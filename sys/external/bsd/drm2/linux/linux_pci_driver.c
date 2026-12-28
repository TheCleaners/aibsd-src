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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>

#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/pci.h>
#include <linux/pm.h>
#include <linux/sysfs.h>

/*
 * PCI drivers: registration, matching and system sleep -- the parts
 * of the PCI driver bridge that need no PCI hardware (see
 * <linux/pci.h>); the autoconf glue is in linux_pci.c.
 */

static DEFINE_MUTEX(pci_drivers_lock);
static LIST_HEAD(pci_drivers);

/*
 * Console functions whose driver failed to probe after taking the
 * display over from genfb: they no longer match that driver, so genfb
 * attaches to them again (see linux_pci_give_back in linux_pci.c).
 * Forgotten when the driver goes: another one may be registered at the
 * same address later.  Under pci_drivers_lock.
 */
#define	LINUX_PCI_FAILED_MAX	8
static struct {
	const struct pci_driver	*drv;
	int			bus, dev, func;
} linux_pci_failed[LINUX_PCI_FAILED_MAX];
static unsigned linux_pci_nfailed;

/*
 * linux_pci_match_ids(ids, vendor, device, subvendor, subdevice, class)
 *
 *	The first entry of a Linux device id table matching the device,
 *	as Linux's pci_match_one_device: PCI_ANY_ID matches anything,
 *	class compares under class_mask; the table ends with an entry
 *	whose vendor, subvendor and class_mask are all zero.  class is
 *	the 24-bit class code (base, sub, programming interface).
 */
const struct pci_device_id *
linux_pci_match_ids(const struct pci_device_id *ids, uint16_t vendor,
    uint16_t device, uint16_t subvendor, uint16_t subdevice, uint32_t class)
{
	const uint32_t any = (uint32_t)PCI_ANY_ID;

	for (; ids->vendor != 0 || ids->subvendor != 0 || ids->class_mask != 0;
	     ids++) {
		if ((ids->vendor == any || ids->vendor == vendor) &&
		    (ids->device == any || ids->device == device) &&
		    (ids->subvendor == any || ids->subvendor == subvendor) &&
		    (ids->subdevice == any || ids->subdevice == subdevice) &&
		    ((ids->class ^ class) & ids->class_mask) == 0)
			return ids;
	}
	return NULL;
}

/*
 * linux_pci_driver_wants(drv, vendor, device, subvendor, subdevice, class)
 *
 *	True if the driver takes such a device: its table has it, and
 *	nb_accept, if the driver has one, agrees.
 */
bool
linux_pci_driver_wants(const struct pci_driver *drv, uint16_t vendor,
    uint16_t device, uint16_t subvendor, uint16_t subdevice, uint32_t class)
{

	if (linux_pci_match_ids(drv->id_table, vendor, device, subvendor,
		subdevice, class) == NULL)
		return false;
	return drv->nb_accept == NULL ||
	    (*drv->nb_accept)(vendor, device, subvendor, subdevice, class);
}

const struct pci_device_id *
pci_match_id(const struct pci_device_id *ids, struct pci_dev *pdev)
{

	if (ids == NULL)
		return NULL;
	return linux_pci_match_ids(ids, pdev->vendor, pdev->device,
	    pdev->subsystem_vendor, pdev->subsystem_device, pdev->class);
}

int
pci_register_driver(struct pci_driver *drv)
{

	if (drv->driver.name == NULL)
		drv->driver.name = drv->name;
	mutex_lock(&pci_drivers_lock);
	list_add_tail(&drv->nb_link, &pci_drivers);
	mutex_unlock(&pci_drivers_lock);
	linux_sysfs_driver_add("pci", drv->name);
	return 0;
}

/*
 * Devices are detached by autoconf before a driver's module goes, so
 * none is bound here any more.
 */
void
pci_unregister_driver(struct pci_driver *drv)
{
	unsigned i, n;

	linux_sysfs_driver_remove("pci", drv->name);
	mutex_lock(&pci_drivers_lock);
	list_del(&drv->nb_link);
	for (i = n = 0; i < linux_pci_nfailed; i++) {
		if (linux_pci_failed[i].drv != drv)
			linux_pci_failed[n++] = linux_pci_failed[i];
	}
	linux_pci_nfailed = n;
	mutex_unlock(&pci_drivers_lock);
}

void
linux_pci_failed_record(const struct pci_driver *drv, int bus, int dev,
    int func)
{

	mutex_lock(&pci_drivers_lock);
	if (linux_pci_nfailed < LINUX_PCI_FAILED_MAX) {
		linux_pci_failed[linux_pci_nfailed].drv = drv;
		linux_pci_failed[linux_pci_nfailed].bus = bus;
		linux_pci_failed[linux_pci_nfailed].dev = dev;
		linux_pci_failed[linux_pci_nfailed].func = func;
		linux_pci_nfailed++;
	}
	mutex_unlock(&pci_drivers_lock);
}

bool
linux_pci_failed_p(const struct pci_driver *drv, int bus, int dev, int func)
{
	unsigned i;
	bool failed = false;

	mutex_lock(&pci_drivers_lock);
	for (i = 0; i < linux_pci_nfailed && !failed; i++) {
		failed = linux_pci_failed[i].drv == drv &&
		    linux_pci_failed[i].bus == bus &&
		    linux_pci_failed[i].dev == dev &&
		    linux_pci_failed[i].func == func;
	}
	mutex_unlock(&pci_drivers_lock);
	return failed;
}

struct pci_driver *
linux_pci_driver_find(const char *name)
{
	struct pci_driver *drv;

	mutex_lock(&pci_drivers_lock);
	list_for_each_entry(drv, &pci_drivers, nb_link) {
		if (strcmp(drv->name, name) == 0)
			goto out;
	}
	drv = NULL;
out:	mutex_unlock(&pci_drivers_lock);
	return drv;
}

/*
 * System sleep through the driver's dev_pm_ops, in Linux's order:
 * prepare, suspend, suspend_late, suspend_noirq; and back with
 * resume_noirq, resume_early, resume, complete.  A failed suspend step
 * is unwound.  Hibernation (freeze/thaw/poweroff/restore) has no NetBSD
 * counterpart; runtime PM is the driver's own business.
 */
bool
linux_pci_pm_suspend(struct pci_dev *pdev)
{
	const struct dev_pm_ops *pm;
	struct device *dev = &pdev->dev;
	const char *step;
	int error;

	if (pdev->driver == NULL || (pm = pdev->driver->driver.pm) == NULL)
		return true;
	/*
	 * A positive return from prepare lets Linux skip the suspend of
	 * a runtime-suspended device (direct complete); not an error.
	 */
	step = "prepare";
	if (pm->prepare != NULL && (error = (*pm->prepare)(dev)) < 0)
		goto fail0;
	step = "suspend";
	if (pm->suspend != NULL && (error = (*pm->suspend)(dev)) != 0)
		goto fail1;
	step = "suspend_late";
	if (pm->suspend_late != NULL && (error = (*pm->suspend_late)(dev)) != 0)
		goto fail2;
	step = "suspend_noirq";
	if (pm->suspend_noirq != NULL &&
	    (error = (*pm->suspend_noirq)(dev)) != 0)
		goto fail3;
	return true;

fail3:	if (pm->resume_early != NULL)
		(void)(*pm->resume_early)(dev);
fail2:	if (pm->resume != NULL)
		(void)(*pm->resume)(dev);
fail1:	if (pm->complete != NULL)
		(*pm->complete)(dev);
fail0:	dev_err(dev, "%s failed: %d\n", step, error);
	return false;
}

bool
linux_pci_pm_resume(struct pci_dev *pdev)
{
	const struct dev_pm_ops *pm;
	struct device *dev = &pdev->dev;
	bool ok = true;

	if (pdev->driver == NULL || (pm = pdev->driver->driver.pm) == NULL)
		return true;
	if (pm->resume_noirq != NULL && (*pm->resume_noirq)(dev) != 0)
		ok = false;
	if (pm->resume_early != NULL && (*pm->resume_early)(dev) != 0)
		ok = false;
	if (pm->resume != NULL && (*pm->resume)(dev) != 0)
		ok = false;
	if (pm->complete != NULL)
		(*pm->complete)(dev);
	return ok;
}

