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
#include <sys/mutex.h>
#include <sys/queue.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <prop/proplib.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/kconfig_netbsd.h>
#include <linux/kdev_t.h>
#include <linux/of.h>
#include <linux/pci.h>
#include <drm/drm_ioctl.h>
#include <linux/slab.h>

#include <drm/drm_device.h>
#include <drm/drm_file.h>
#include <drm/drm_connector.h>
#include <drm/drm_sysfs.h>

#ifdef CONFIG_OF
#include <dev/fdt/fdtvar.h>
#endif

#include "../dist/drm/drm_internal.h"

/*
 * BSD replacement for Linux's drm_sysfs.c (GPL-2.0).  Minors and
 * connectors are devices of the class drm in the compat driver model,
 * which sysfs shows; output changes are events of drvctl(4) instead of
 * udev's.
 */

static struct class drm_sysfs_class = {
	.name = "drm",
};
struct class *drm_class = &drm_sysfs_class;

/*
 * The device of a minor, with what hw.drm2.pciinfo.<minor> or
 * hw.drm2.ofinfo.<minor> reports about it.  On Linux, libdrm finds a
 * node's PCI address and IDs, or its device tree node, in sysfs; a
 * render node refuses GET_UNIQUE, and reading the IDs from /dev/pciN
 * takes privileges a client lacks.  The sysctls answer for any node,
 * to anyone.
 */
struct drm_minor_kdev {
	struct device		mk_kdev;
	LIST_ENTRY(drm_minor_kdev) mk_entry;
	int			mk_index;
	char			mk_pciinfo[128];	/* "" if not PCI */
	char			mk_ofinfo[384];	/* "" if no device tree node */
};

static kmutex_t drm_minor_kdevs_lock;
static LIST_HEAD(, drm_minor_kdev) drm_minor_kdevs =
    LIST_HEAD_INITIALIZER(drm_minor_kdevs);
static struct sysctllog *drm_sysfs_sysctllog;

/*
 * hw.drm2.pciinfo.<minor>: "pci:<domain>:<bus>:<dev>.<func>" -- the
 * bus id GET_UNIQUE gives a primary node -- then vendor=, device=,
 * subvendor=, subdevice= and revision=, in hex.
 *
 * hw.drm2.ofinfo.<minor>, for a device that has a device tree node
 * and is not on PCI: "platform:<the node's path>", then compatible=
 * with the node's compatible strings, separated by spaces (each has
 * a comma of its own, "vendor,device").
 */
static int
drm_sysctl_businfo(SYSCTLFN_ARGS)
{
	struct drm_minor_kdev *mk;
	const bool of = strcmp(rnode->sysctl_name, "ofinfo") == 0;
	char buf[MAX(sizeof(mk->mk_pciinfo), sizeof(mk->mk_ofinfo))];
	size_t len;
	int error;

	if (namelen == 1 && name[0] == CTL_QUERY)
		return sysctl_query(SYSCTLFN_CALL(rnode));
	if (newp != NULL)
		return EPERM;
	if (namelen != 1)
		return EINVAL;

	buf[0] = '\0';
	mutex_enter(&drm_minor_kdevs_lock);
	LIST_FOREACH(mk, &drm_minor_kdevs, mk_entry) {
		if (mk->mk_index == name[0]) {
			strlcpy(buf, of ? mk->mk_ofinfo : mk->mk_pciinfo,
			    sizeof(buf));
			break;
		}
	}
	mutex_exit(&drm_minor_kdevs_lock);
	if (buf[0] == '\0')
		return ENOENT;

	len = strlen(buf) + 1;
	if (oldp == NULL) {
		*oldlenp = len;
		return 0;
	}
	error = sysctl_copyout(l, buf, oldp, MIN(*oldlenp, len));
	if (error == 0 && *oldlenp < len)
		error = ENOMEM;
	*oldlenp = len;
	return error;
}

int
drm_sysfs_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&drm_minor_kdevs_lock, MUTEX_DEFAULT, IPL_NONE);
	error = sysctl_createv(&drm_sysfs_sysctllog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, "drm2",
	    SYSCTL_DESCR("DRM driver parameters"),
	    NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&drm_sysfs_sysctllog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "pciinfo",
		    SYSCTL_DESCR("PCI address and IDs of a DRM minor"),
		    drm_sysctl_businfo, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&drm_sysfs_sysctllog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "ofinfo",
		    SYSCTL_DESCR("Device tree node of a DRM minor"),
		    drm_sysctl_businfo, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error)
		printf("drm: hw.drm2 bus information: error %d\n", error);
	return 0;
}

void
drm_sysfs_destroy(void)
{

	sysctl_teardown(&drm_sysfs_sysctllog);
	KASSERT(LIST_EMPTY(&drm_minor_kdevs));
	mutex_destroy(&drm_minor_kdevs_lock);
}

/* A device below nobody's, for global settings.  */
int
drm_class_device_register(struct device *dev)
{

	dev->class = drm_class;
	return device_register(dev);
}

void
drm_class_device_unregister(struct device *dev)
{

	device_unregister(dev);
}

/*
 * A connector's device, card<n>-<name>, below the card's.  Its files
 * tell what is connected, without asking the hardware: status is what
 * the last probe found.
 */

static ssize_t
status_show(struct device *kdev, struct device_attribute *attr, char *buf)
{
	struct drm_connector *connector = dev_get_drvdata(kdev);

	return sysfs_emit(buf, "%s\n",
	    drm_get_connector_status_name(READ_ONCE(connector->status)));
}
static DEVICE_ATTR_RO(status);

static ssize_t
enabled_show(struct device *kdev, struct device_attribute *attr, char *buf)
{
	struct drm_connector *connector = dev_get_drvdata(kdev);

	/* An encoder is all that says it is in use without locks.  */
	return sysfs_emit(buf, "%s\n",
	    READ_ONCE(connector->encoder) != NULL ? "enabled" : "disabled");
}
static DEVICE_ATTR_RO(enabled);

static ssize_t
dpms_show(struct device *kdev, struct device_attribute *attr, char *buf)
{
	struct drm_connector *connector = dev_get_drvdata(kdev);

	return sysfs_emit(buf, "%s\n",
	    drm_get_dpms_name(READ_ONCE(connector->dpms)));
}
static DEVICE_ATTR_RO(dpms);

/* The names of the modes, one to a line.  */
static ssize_t
modes_show(struct device *kdev, struct device_attribute *attr, char *buf)
{
	struct drm_connector *connector = dev_get_drvdata(kdev);
	struct drm_display_mode *mode;
	ssize_t n = 0;

	mutex_lock(&connector->dev->mode_config.mutex);
	list_for_each_entry(mode, &connector->modes, head)
		n += sysfs_emit_at(buf, n, "%s\n", mode->name);
	mutex_unlock(&connector->dev->mode_config.mutex);
	return n;
}
static DEVICE_ATTR_RO(modes);

static ssize_t
connector_id_show(struct device *kdev, struct device_attribute *attr,
    char *buf)
{
	struct drm_connector *connector = dev_get_drvdata(kdev);

	return sysfs_emit(buf, "%d\n", connector->base.id);
}
static DEVICE_ATTR_RO(connector_id);

static ssize_t
edid_read(struct file *file, struct kobject *kobj,
    const struct bin_attribute *attr, char *buf, loff_t off, size_t len)
{
	struct drm_connector *connector = dev_get_drvdata(kobj_to_dev(kobj));
	const struct drm_property_blob *blob;
	ssize_t n = 0;

	mutex_lock(&connector->dev->mode_config.mutex);
	blob = connector->edid_blob_ptr;
	if (blob != NULL && off >= 0 && off < blob->length) {
		n = MIN(len, blob->length - off);
		memcpy(buf, (const char *)blob->data + off, n);
	}
	mutex_unlock(&connector->dev->mode_config.mutex);
	return n;
}
static const struct bin_attribute bin_attr_edid = {
	.attr = { .name = "edid", .mode = 0444 },
	.read = edid_read,
};

static struct attribute *drm_connector_attrs[] = {
	&dev_attr_status.attr,
	&dev_attr_enabled.attr,
	&dev_attr_dpms.attr,
	&dev_attr_modes.attr,
	&dev_attr_connector_id.attr,
	NULL
};

static const struct bin_attribute *const drm_connector_bin_attrs[] = {
	&bin_attr_edid,
	NULL
};

static const struct attribute_group drm_connector_group = {
	.attrs = drm_connector_attrs,
	.bin_attrs = drm_connector_bin_attrs,
};

static const struct attribute_group *drm_connector_groups[] = {
	&drm_connector_group,
	NULL
};

static int
drm_connector_uevent(const struct device *kdev, struct kobj_uevent_env *env)
{
	const struct drm_connector *connector = dev_get_drvdata(kdev);

	return add_uevent_var(env, "CONNECTOR_ID=%d", connector->base.id);
}

static const struct device_type drm_connector_type = {
	.name = "drm_connector",
	.uevent = drm_connector_uevent,
};

static void
drm_connector_kdev_release(struct device *kdev)
{

	kfree(kdev);
}

int
drm_sysfs_connector_add(struct drm_connector *connector)
{
	struct drm_device *dev = connector->dev;
	struct device *kdev;
	int error;

	if (connector->kdev != NULL)
		return 0;
	kdev = kzalloc(sizeof(*kdev), GFP_KERNEL);
	if (kdev == NULL)
		return -ENOMEM;
	/* Messages about it are about the device: it has a NetBSD name. */
	kdev->bsddev = dev->dev->bsddev;
	device_initialize(kdev);
	kdev->class = drm_class;
	kdev->type = &drm_connector_type;
	kdev->parent = dev->primary->kdev;
	kdev->groups = drm_connector_groups;
	kdev->release = drm_connector_kdev_release;
	dev_set_drvdata(kdev, connector);
	error = dev_set_name(kdev, "card%d-%s", dev->primary->index,
	    connector->name);
	if (error == 0)
		error = device_add(kdev);
	if (error) {
		put_device(kdev);
		return error;
	}
	connector->kdev = kdev;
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

	if (connector->kdev == NULL)
		return;
	device_unregister(connector->kdev);
	connector->kdev = NULL;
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

static int
drm_minor_uevent(const struct device *kdev, struct kobj_uevent_env *env)
{

	return add_uevent_var(env, "DEVNAME=%s/%s",
	    strncmp(dev_name(kdev), "accel", 5) == 0 ? "accel" : "dri",
	    dev_name(kdev));
}

static const struct device_type drm_minor_type = {
	.name = "drm_minor",
	.uevent = drm_minor_uevent,
};

static void
drm_sysfs_minor_release(struct device *kdev)
{
	struct drm_minor_kdev *mk = container_of(kdev, struct drm_minor_kdev,
	    mk_kdev);

	mutex_enter(&drm_minor_kdevs_lock);
	LIST_REMOVE(mk, mk_entry);
	mutex_exit(&drm_minor_kdevs_lock);
	kfree(mk);
}

/*
 * The device of a minor -- card%d, renderD%d, accel%d -- allocated and
 * initialized but not added: drm_minor_register adds it, and the last
 * put_device frees it.
 */
struct device *
drm_sysfs_minor_alloc(struct drm_minor *minor)
{
	struct drm_minor_kdev *mk;
	struct device *kdev, *dev;
	struct pci_dev *pdev;
	const char *fmt;
	int error;

	mk = kzalloc(sizeof(*mk), GFP_KERNEL);
	if (mk == NULL)
		return ERR_PTR(-ENOMEM);
	mk->mk_index = minor->index;
	/*
	 * Accel minors are numbered apart from card and render minors,
	 * and have no device node yet: no entry, lest accel0 answer for
	 * card0.
	 */
	/*
	 * A device on a PCI transport -- virtio-gpu's virtio device, whose
	 * parent is the virtio-pci function -- reports that function, as
	 * libdrm finds it on Linux by going up from a virtio device.
	 */
	pdev = NULL;
	for (dev = minor->dev->dev; dev != NULL; dev = dev->parent) {
		if (dev_is_pci(dev)) {
			pdev = to_pci_dev(dev);
			break;
		}
	}
	if (minor->type != DRM_MINOR_ACCEL && pdev != NULL) {
		snprintf(mk->mk_pciinfo, sizeof(mk->mk_pciinfo),
		    "pci:%04x:%02x:%02x.%u vendor=0x%04x device=0x%04x"
		    " subvendor=0x%04x subdevice=0x%04x revision=0x%02x",
		    pci_domain_nr(pdev->bus), pdev->bus->number,
		    PCI_SLOT(pdev->devfn), PCI_FUNC(pdev->devfn),
		    pdev->vendor, pdev->device, pdev->subsystem_vendor,
		    pdev->subsystem_device, pdev->revision);
	}
#ifdef CONFIG_OF
	/* The device itself or the one it stands on, as for PCI.  */
	for (dev = minor->dev->dev;
	     minor->type != DRM_MINOR_ACCEL && pdev == NULL && dev != NULL;
	     dev = dev->parent) {
		const int phandle =
		    dev->of_node != NULL ? dev->of_node->phandle : 0;
		const char *compat, *c;
		char path[256];
		size_t n, clen;
		bool any;
		int len;

		if (phandle <= 0 ||
		    !fdtbus_get_path(phandle, path, sizeof(path)))
			continue;
		n = snprintf(mk->mk_ofinfo, sizeof(mk->mk_ofinfo),
		    "platform:%s compatible=", path);
		compat = fdtbus_get_prop(phandle, "compatible", &len);
		any = false;
		for (c = compat; c != NULL && c < compat + len;
		     c += clen + 1) {
			/* The last string may lack its end in a bad tree.  */
			clen = strnlen(c, compat + len - c);
			if (clen == 0)
				continue;
			/*
			 * Whole strings only: one that is cut short may be the
			 * name of another device.
			 */
			if (n + (any ? 1 : 0) + clen >= sizeof(mk->mk_ofinfo))
				break;
			n += snprintf(mk->mk_ofinfo + n,
			    sizeof(mk->mk_ofinfo) - n, "%s%.*s",
			    any ? " " : "", (int)clen, c);
			any = true;
		}
		break;
	}
#endif
	mutex_enter(&drm_minor_kdevs_lock);
	LIST_INSERT_HEAD(&drm_minor_kdevs, mk, mk_entry);
	mutex_exit(&drm_minor_kdevs_lock);

	kdev = &mk->mk_kdev;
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
	kdev->class = drm_class;
	kdev->type = &drm_minor_type;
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
