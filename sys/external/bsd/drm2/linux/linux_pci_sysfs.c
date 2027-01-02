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
 * PCI devices in Linux's sysfs.  What every PCI device has there comes
 * from NetBSD's own provider (sys/dev/pci/pci_sysfs.c); a pci_dev adds
 * what is its Linux driver's, in that directory, and takes it away again
 * before the driver goes.  Its driver link names the Linux driver while
 * that is bound.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>

#include <linux/device.h>
#include <linux/kobject.h>
#include <linux/pci.h>
#include <linux/sysfs.h>

#include <dev/pci/pci_sysfs.h>

static struct sysfs_node *
linux_pci_sysfs_claim(struct device *dev)
{
	const struct pci_dev *const pdev = to_pci_dev(dev);

	return pci_sysfs_claim(pdev->pd_pa.pa_pc, pdev->bus->number,
	    PCI_SLOT(pdev->devfn), PCI_FUNC(pdev->devfn));
}

static void
linux_pci_sysfs_release(struct device *dev, struct sysfs_node *sn)
{

	pci_sysfs_release(sn);
}

const struct bus_type linux_pci_bus_type = {
	.name = "pci",
	.nb_sysfs_claim = linux_pci_sysfs_claim,
	.nb_sysfs_release = linux_pci_sysfs_release,
};

void
linux_pci_sysfs_bind(struct pci_dev *pdev, const char *driver)
{

	if (pdev->dev.kobj.sd != NULL)
		pci_sysfs_bind(pdev->dev.kobj.sd, driver);
}

void
linux_pci_sysfs_unbind(struct pci_dev *pdev)
{

	if (pdev->dev.kobj.sd != NULL)
		pci_sysfs_unbind(pdev->dev.kobj.sd);
}

/*
 * Add pdev's device.  Its name is NetBSD's (amdgpu0), which messages
 * show; in sysfs it has the address, as programs expect.
 */
int
linux_pci_device_add(struct pci_dev *pdev)
{

	return device_add(&pdev->dev);
}
