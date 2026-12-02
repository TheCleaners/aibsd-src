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
 * Faux devices (<linux/device/faux.h>): written from the interface's
 * documentation.  Create: register a Linux device, then run the probe
 * callback, failing the creation if it fails.  Destroy: run the remove
 * callback, release the device's managed resources -- what unbinding
 * its driver does on Linux, and what breaks the cycle of a DRM device
 * that holds its parent while a managed action on the parent holds the
 * DRM device -- and unregister.  The last reference frees it.
 *
 * DMA: on Linux a faux device maps directly (bus address = physical
 * address), which drivers such as vgem rely on to import other
 * devices' buffers.  Here it gets the platform's DMA tag for system
 * memory: x86's PCI tags (no IOMMU translation), arm's generic tag.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/bus.h>

#include <linux/device.h>
#include <linux/device/faux.h>
#include <linux/dma-mapping.h>
#include <linux/slab.h>

#if defined(__i386__) || defined(__x86_64__)
#include <dev/pci/pcivar.h>		/* pci_bus_dma_tag */
#elif defined(__arm__) || defined(__aarch64__)
extern struct arm32_bus_dma_tag arm_generic_dma_tag;
#endif

static void
faux_dma_tags(bus_dma_tag_t *bus32, bus_dma_tag_t *bus64)
{
#if defined(__i386__) || defined(__x86_64__)
	*bus32 = &pci_bus_dma_tag;
#ifdef _LP64
	*bus64 = &pci_bus_dma64_tag;
#else
	*bus64 = NULL;
#endif
#elif defined(__arm__) || defined(__aarch64__)
	*bus32 = *bus64 = &arm_generic_dma_tag;
#else
	*bus32 = *bus64 = NULL;		/* no DMA: dma_set_mask fails */
#endif
}

struct faux_object {
	struct faux_device		fo_fdev;
	const struct faux_device_ops	*fo_ops;
};

static struct bus_type faux_bus_type = {
	.name = "faux",
};

static void
faux_device_release(struct device *dev)
{
	struct faux_device *fdev = to_faux_device(dev);
	struct faux_object *fo = container_of(fdev, struct faux_object,
	    fo_fdev);

	linux_dma_fini(dev);
	kfree(fo);
}

struct faux_device *
faux_device_create_with_groups(const char *name, struct device *parent,
    const struct faux_device_ops *ops,
    const struct attribute_group **groups __unused)
{
	struct faux_object *fo;
	struct device *dev;
	bus_dma_tag_t bus32, bus64;
	int error;

	fo = kzalloc(sizeof(*fo), GFP_KERNEL);
	if (fo == NULL)
		return NULL;
	fo->fo_ops = ops;
	dev = &fo->fo_fdev.dev;
	dev->parent = parent;
	dev->bus = &faux_bus_type;
	dev->release = faux_device_release;
	device_initialize(dev);
	faux_dma_tags(&bus32, &bus64);
	if (bus32 != NULL)
		(void)linux_dma_init(dev, bus32, bus64);
	error = dev_set_name(dev, "%s", name);
	if (error == 0)
		error = device_add(dev);
	if (error) {
		put_device(dev);
		return NULL;
	}
	if (ops != NULL && ops->probe != NULL &&
	    (*ops->probe)(&fo->fo_fdev) != 0) {
		devres_release_all(dev);
		device_unregister(dev);
		return NULL;
	}
	return &fo->fo_fdev;
}

struct faux_device *
faux_device_create(const char *name, struct device *parent,
    const struct faux_device_ops *ops)
{

	return faux_device_create_with_groups(name, parent, ops, NULL);
}

void
faux_device_destroy(struct faux_device *fdev)
{
	struct faux_object *fo;

	if (fdev == NULL)
		return;
	fo = container_of(fdev, struct faux_object, fo_fdev);
	if (fo->fo_ops != NULL && fo->fo_ops->remove != NULL)
		(*fo->fo_ops->remove)(fdev);
	devres_release_all(&fdev->dev);
	device_unregister(&fdev->dev);
}
