/*	$NetBSD$	*/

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
 * The auxiliary bus (<linux/auxiliary_bus.h>) and the bus notifier
 * chain (<linux/device/bus.h>).
 *
 * A driver registers auxiliary devices for parts of its device that
 * another driver serves: i915 does for the HECI interface of a GPU's
 * GSC, which Linux's MEI driver binds to.  A device is registered as
 * "<module>.<name>.<id>" and announced on the bus's notifier chain;
 * drivers bind by that name.  No auxiliary drivers exist here yet, so a
 * device stays unbound, as on a Linux system without the module that
 * would serve it, and the BOUND/UNBOUND events never happen.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/errno.h>

#include <linux/auxiliary_bus.h>
#include <linux/device/bus.h>
#include <linux/notifier.h>

const struct bus_type linux_auxiliary_bus_type = {
	.name = "auxiliary",
};

static struct atomic_notifier_head linux_auxiliary_notifier;

void
linux_auxiliary_init(void)
{

	ATOMIC_INIT_NOTIFIER_HEAD(&linux_auxiliary_notifier);
}

void
linux_auxiliary_fini(void)
{

	ATOMIC_CLEANUP_NOTIFIER_HEAD(&linux_auxiliary_notifier);
}

int
bus_register_notifier(const struct bus_type *bus, struct notifier_block *nb)
{

	if (bus != &linux_auxiliary_bus_type)
		return -EINVAL;
	atomic_notifier_chain_register(&linux_auxiliary_notifier, nb);
	return 0;
}

int
bus_unregister_notifier(const struct bus_type *bus, struct notifier_block *nb)
{

	if (bus != &linux_auxiliary_bus_type)
		return -EINVAL;
	atomic_notifier_chain_unregister(&linux_auxiliary_notifier, nb);
	return 0;
}

/*
 * First step: the caller has set name, id, dev.parent and dev.release.
 * On success the device holds a reference that auxiliary_device_uninit
 * drops.
 */
int
auxiliary_device_init(struct auxiliary_device *auxdev)
{
	struct device *dev = &auxdev->dev;

	if (dev->parent == NULL || auxdev->name == NULL)
		return -EINVAL;
	if (dev->release == NULL &&
	    (dev->type == NULL || dev->type->release == NULL))
		return -EINVAL;

	dev->bus = &linux_auxiliary_bus_type;
	device_initialize(dev);
	return 0;
}

int
__auxiliary_device_add(struct auxiliary_device *auxdev, const char *modname)
{
	struct device *dev = &auxdev->dev;
	int ret;

	if (modname == NULL)
		return -EINVAL;
	ret = dev_set_name(dev, "%s.%s.%u", modname, auxdev->name,
	    auxdev->id);
	if (ret)
		return ret;
	ret = device_add(dev);
	if (ret)
		return ret;
	atomic_notifier_call_chain(&linux_auxiliary_notifier,
	    BUS_NOTIFY_ADD_DEVICE, dev);
	return 0;
}

void
linux_auxiliary_device_delete(struct auxiliary_device *auxdev)
{
	struct device *dev = &auxdev->dev;

	atomic_notifier_call_chain(&linux_auxiliary_notifier,
	    BUS_NOTIFY_DEL_DEVICE, dev);
	device_del(dev);
	atomic_notifier_call_chain(&linux_auxiliary_notifier,
	    BUS_NOTIFY_REMOVED_DEVICE, dev);
}
