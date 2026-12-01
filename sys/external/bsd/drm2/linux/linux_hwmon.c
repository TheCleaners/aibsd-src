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
 * Hardware monitoring devices.  See <linux/hwmon.h>.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/errno.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/slab.h>

static void
hwmon_device_release(struct device *dev)
{

	kfree(dev);
}

/*
 * A hwmon device, child of dev, with the driver's data drvdata and its
 * sensor attributes groups (kept for when they are shown).
 */
struct device *
hwmon_device_register_with_groups(struct device *dev, const char *name,
    void *drvdata, const struct attribute_group **groups)
{
	struct device *hwdev;
	int error;

	if (name == NULL || *name == '\0')
		return ERR_PTR(-EINVAL);
	hwdev = kzalloc(sizeof(*hwdev), GFP_KERNEL);
	if (hwdev == NULL)
		return ERR_PTR(-ENOMEM);
	device_initialize(hwdev);
	hwdev->parent = dev;
	hwdev->groups = groups;
	hwdev->release = hwmon_device_release;
	dev_set_drvdata(hwdev, drvdata);
	error = dev_set_name(hwdev, "%s", name);
	if (error) {
		put_device(hwdev);
		return ERR_PTR(error);
	}
	return hwdev;
}

void
hwmon_device_unregister(struct device *hwdev)
{

	if (hwdev == NULL || IS_ERR(hwdev))
		return;
	put_device(hwdev);
}

static void
hwmon_device_unregister_action(void *hwdev)
{

	hwmon_device_unregister(hwdev);
}

/* As above, unregistered when dev's driver detaches.  */
struct device *
devm_hwmon_device_register_with_groups(struct device *dev, const char *name,
    void *drvdata, const struct attribute_group **groups)
{
	struct device *hwdev;
	int error;

	hwdev = hwmon_device_register_with_groups(dev, name, drvdata, groups);
	if (IS_ERR(hwdev))
		return hwdev;
	error = devm_add_action_or_reset(dev, hwmon_device_unregister_action,
	    hwdev);
	if (error)
		return ERR_PTR(error);
	return hwdev;
}
