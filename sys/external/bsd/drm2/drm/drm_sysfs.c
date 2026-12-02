/*	$NetBSD: drm_sysfs.c,v 1.9 2021/12/19 12:30:31 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * Copyright (c) 2026 The aiBSD contributors.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: drm_sysfs.c,v 1.9 2021/12/19 12:30:31 riastradh Exp $");

#include <sys/device.h>
#include <sys/systm.h>

#include <prop/proplib.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/kdev_t.h>
#include <drm/drm_ioctl.h>
#include <linux/slab.h>

#include <drm/drm_device.h>
#include <drm/drm_file.h>
#include <drm/drm_connector.h>
#include <drm/drm_sysfs.h>

#include "../dist/drm/drm_internal.h"

/*
 * BSD replacement for Linux's drm_sysfs.c (GPL-2.0).  Linux publishes
 * DRM devices and connectors in sysfs and sends udev events; NetBSD
 * has neither, so these do nothing yet -- except that each minor gets
 * its device in the compat driver model (drm_sysfs_minor_alloc), as
 * DRM's minor registration expects.
 */

int
drm_sysfs_init(void)
{
	return 0;
}

void
drm_sysfs_destroy(void)
{
}

int
drm_class_device_register(struct device *dev)
{
	return 0;
}

void
drm_class_device_unregister(struct device *dev)
{
}

int
drm_sysfs_connector_add(struct drm_connector *connector)
{
	connector->kdev = connector->dev->dev; /* XXX */
	return 0;
}

int
drm_sysfs_connector_add_late(struct drm_connector *connector)
{
	return 0;
}

void
drm_sysfs_connector_remove_early(struct drm_connector *connector)
{
}

void
drm_sysfs_connector_remove(struct drm_connector *connector)
{
}

/*
 * Output changes, which Linux sends as uevents on the card's device
 * (HOTPLUG=1, CONNECTOR=<id>, PROPERTY=<id>, LEASE=1), go to drvctl(4)
 * listeners as "device-change" events on the driver's device, with the
 * same keys and values and DEVNAME (dri/card<n>) naming the node.
 * Compositors look for exactly these keys (through libudev on NetBSD).
 */
static void
drm_sysfs_event(struct drm_device *dev, const char *key,
    struct drm_connector *connector, struct drm_property *property)
{
	prop_dictionary_t props;
	char buf[32];

	if (dev->dev == NULL || dev->dev->bsddev == NULL ||
	    dev->primary == NULL)
		return;
	if ((props = prop_dictionary_create()) == NULL)
		return;
	snprintf(buf, sizeof(buf), "dri/card%d", dev->primary->index);
	prop_dictionary_set_string(props, "DEVNAME", buf);
	prop_dictionary_set_string_nocopy(props, key, "1");
	if (connector != NULL) {
		snprintf(buf, sizeof(buf), "%u", connector->base.id);
		prop_dictionary_set_string(props, "CONNECTOR", buf);
	}
	if (property != NULL) {
		snprintf(buf, sizeof(buf), "%u", property->base.id);
		prop_dictionary_set_string(props, "PROPERTY", buf);
	}
	devmon_report_change(dev->dev->bsddev, props);
	prop_object_release(props);
}

void
drm_sysfs_hotplug_event(struct drm_device *dev)
{

	drm_sysfs_event(dev, "HOTPLUG", NULL, NULL);
}

void
drm_sysfs_connector_hotplug_event(struct drm_connector *connector)
{

	drm_sysfs_event(connector->dev, "HOTPLUG", connector, NULL);
}

void
drm_sysfs_connector_property_event(struct drm_connector *connector,
    struct drm_property *property)
{

	drm_sysfs_event(connector->dev, "HOTPLUG", connector, property);
}

void
drm_sysfs_lease_event(struct drm_device *dev)
{

	drm_sysfs_event(dev, "LEASE", NULL, NULL);
}

static void
drm_sysfs_minor_release(struct device *kdev)
{

	kfree(kdev);
}

/*
 * The device of a minor -- card%d, renderD%d, accel%d -- allocated and
 * initialized but not added: drm_minor_register adds it, and the last
 * put_device frees it.
 */
struct device *
drm_sysfs_minor_alloc(struct drm_minor *minor)
{
	struct device *kdev;
	const char *fmt;
	int error;

	kdev = kzalloc(sizeof(*kdev), GFP_KERNEL);
	if (kdev == NULL)
		return ERR_PTR(-ENOMEM);
	device_initialize(kdev);
	switch (minor->type) {
	case DRM_MINOR_RENDER:
		fmt = "renderD%d";
		break;
	case DRM_MINOR_ACCEL:
		fmt = "accel%d";	/* no accel device major yet */
		break;
	default:
		fmt = "card%d";
		break;
	}
	if (minor->type != DRM_MINOR_ACCEL)
		kdev->devt = MKDEV(DRM_MAJOR, minor->index);
	kdev->parent = minor->dev->dev;
	kdev->release = drm_sysfs_minor_release;
	dev_set_drvdata(kdev, minor);
	error = dev_set_name(kdev, fmt, minor->index);
	if (error) {
		put_device(kdev);
		return ERR_PTR(error);
	}
	return kdev;
}
