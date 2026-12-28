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
 * Linux kernel objects and devices: lifetime, names, messages.
 *
 * A kobject is named and refcounted; when the last reference goes, its
 * type's release function frees it.  kobject_add records the parent
 * (holding a reference to it) and makes the object's directory in sysfs
 * (linux_sysfs.c).  A device's lifetime is its kobject's; releasing a
 * device first releases its managed resources (linux_devres.c), then
 * calls the device's, its type's or its class's release function.
 * Modelled on FreeBSD's LinuxKPI.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/queue.h>
#include <sys/device.h>
#include <sys/stdarg.h>
#include <sys/reboot.h>
#include <sys/syslog.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/kref.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

static const struct kobj_type device_ktype;

/*
 * Kobjects
 */

void
kobject_init(struct kobject *kobj, const struct kobj_type *ktype)
{
	struct kset *kset = kobj->kset;

	KASSERT(ktype != NULL);
	memset(kobj, 0, sizeof(*kobj));
	kobj->kset = kset;	/* set before, for kobject_init_and_add */
	kref_init(&kobj->kref);
	INIT_LIST_HEAD(&kobj->entry);
	kobj->ktype = ktype;
	kobj->state_initialized = true;
}

int
kobject_set_name_vargs(struct kobject *kobj, const char *fmt, va_list va)
{
	char *name;

	if (fmt == NULL)
		return 0;
	name = kvasprintf(GFP_KERNEL, fmt, va);
	if (name == NULL)
		return -ENOMEM;
	kfree(kobj->name);
	kobj->name = name;
	return 0;
}

int
kobject_set_name(struct kobject *kobj, const char *fmt, ...)
{
	va_list va;
	int ret;

	va_start(va, fmt);
	ret = kobject_set_name_vargs(kobj, fmt, va);
	va_end(va);
	return ret;
}

/* Link kobj under parent, or its kset's kobject, and into its kset.  */
static int
kobject_add_internal(struct kobject *kobj, struct kobject *parent)
{
	int ret;

	if (kobj->kset != NULL) {
		if (parent == NULL)
			parent = &kobj->kset->kobj;
		spin_lock(&kobj->kset->list_lock);
		list_add_tail(&kobj->entry, &kobj->kset->list);
		spin_unlock(&kobj->kset->list_lock);
	}
	kobj->parent = kobject_get(parent);
	kobj->state_in_sysfs = true;
	/* A device's directory needs more than this: see device_add.  */
	if (kobj->ktype == &device_ktype)
		return 0;
	ret = linux_sysfs_kobject_add(kobj);
	if (ret)
		kobject_del(kobj);
	return ret;
}

static int
kobject_add_vargs(struct kobject *kobj, struct kobject *parent,
    const char *fmt, va_list va)
{
	int ret;

	KASSERT(kobj->state_initialized);
	if (kobj->state_in_sysfs)
		return -EINVAL;
	ret = kobject_set_name_vargs(kobj, fmt, va);
	if (ret)
		return ret;
	return kobject_add_internal(kobj, parent);
}

int
kobject_add(struct kobject *kobj, struct kobject *parent, const char *fmt,
    ...)
{
	va_list va;
	int ret;

	va_start(va, fmt);
	ret = kobject_add_vargs(kobj, parent, fmt, va);
	va_end(va);
	return ret;
}

int
kobject_init_and_add(struct kobject *kobj, const struct kobj_type *ktype,
    struct kobject *parent, const char *fmt, ...)
{
	va_list va;
	int ret;

	kobject_init(kobj, ktype);
	va_start(va, fmt);
	ret = kobject_add_vargs(kobj, parent, fmt, va);
	va_end(va);
	return ret;
}

void
kobject_del(struct kobject *kobj)
{
	struct kobject *parent;

	if (kobj == NULL || !kobj->state_in_sysfs)
		return;
	/* First: its show functions neither run nor start after this.  */
	linux_sysfs_kobject_del(kobj);
	if (kobj->kset != NULL) {
		spin_lock(&kobj->kset->list_lock);
		list_del_init(&kobj->entry);
		spin_unlock(&kobj->kset->list_lock);
	}
	parent = kobj->parent;
	kobj->parent = NULL;
	kobj->state_in_sysfs = false;
	kobject_put(parent);
}

/*
 * ksets.  The caller fills in kset->kobj's name, ktype and kset before
 * registering, so initializing must keep them (as Linux's does).
 */
void
kset_init(struct kset *kset)
{
	struct kobject *kobj = &kset->kobj;

	kref_init(&kobj->kref);
	INIT_LIST_HEAD(&kobj->entry);
	kobj->state_initialized = true;
	INIT_LIST_HEAD(&kset->list);
	spin_lock_init(&kset->list_lock);
}

int
kset_register(struct kset *kset)
{

	if (kset == NULL || kset->kobj.ktype == NULL)
		return -EINVAL;
	kset_init(kset);
	if (kset->kobj.state_in_sysfs)
		return -EINVAL;
	return kobject_add_internal(&kset->kobj, kset->kobj.parent);
}

void
kset_unregister(struct kset *kset)
{

	if (kset == NULL)
		return;
	kobject_del(&kset->kobj);
	kobject_put(&kset->kobj);
}

static ssize_t
kobj_attr_show(struct kobject *kobj, struct attribute *attr, char *buf)
{
	struct kobj_attribute *ka = container_of(attr, struct kobj_attribute,
	    attr);

	return ka->show != NULL ? (*ka->show)(kobj, ka, buf) : -EIO;
}

static ssize_t
kobj_attr_store(struct kobject *kobj, struct attribute *attr,
    const char *buf, size_t count)
{
	struct kobj_attribute *ka = container_of(attr, struct kobj_attribute,
	    attr);

	return ka->store != NULL ? (*ka->store)(kobj, ka, buf, count) : -EIO;
}

const struct sysfs_ops kobj_sysfs_ops = {
	.show = kobj_attr_show,
	.store = kobj_attr_store,
};

struct kobject *
kobject_get(struct kobject *kobj)
{

	if (kobj != NULL)
		kref_get(&kobj->kref);
	return kobj;
}

static void
kobject_release(struct kref *kref)
{
	struct kobject *kobj = container_of(kref, struct kobject, kref);
	char *name = kobj->name;

	kobject_del(kobj);
	/* The release function may free kobj; free the name after.  */
	if (kobj->ktype->release != NULL)
		(*kobj->ktype->release)(kobj);
	kfree(name);
}

void
kobject_put(struct kobject *kobj)
{

	if (kobj == NULL)
		return;
	KASSERT(kobj->state_initialized);
	kref_put(&kobj->kref, kobject_release);
}

static void
dynamic_kobj_release(struct kobject *kobj)
{

	kfree(kobj);
}

static const struct kobj_type dynamic_kobj_ktype = {
	.release = dynamic_kobj_release,
	.sysfs_ops = &kobj_sysfs_ops,
};

struct kobject *
kobject_create_and_add(const char *name, struct kobject *parent)
{
	struct kobject *kobj;

	kobj = kzalloc(sizeof(*kobj), GFP_KERNEL);
	if (kobj == NULL)
		return NULL;
	if (kobject_init_and_add(kobj, &dynamic_kobj_ktype, parent, "%s",
		name)) {
		kobject_put(kobj);
		return NULL;
	}
	return kobj;
}

/*
 * Devices
 */

static void
linux_device_release(struct kobject *kobj)
{
	struct device *dev = kobj_to_dev(kobj);

	devres_release_all(dev);
	spin_lock_destroy(&dev->devres_lock);
	if (dev->release != NULL)
		(*dev->release)(dev);
	else if (dev->type != NULL && dev->type->release != NULL)
		(*dev->type->release)(dev);
	else if (dev->class != NULL && dev->class->dev_release != NULL)
		(*dev->class->dev_release)(dev);
	else
		printf("linux device `%s': no release function\n",
		    kobj->name ? kobj->name : "?");
}

static const struct kobj_type device_ktype = {
	.release = linux_device_release,
	.sysfs_ops = &linux_dev_sysfs_ops,
};

void
device_initialize(struct device *dev)
{
	device_t bsddev = dev->bsddev;

	/*
	 * Linux callers fill in fields (parent, type, release, ...)
	 * before or after this; only the kobject is reset.
	 */
	kobject_init(&dev->kobj, &device_ktype);
	dev->bsddev = bsddev;
	spin_lock_init(&dev->devres_lock);
	INIT_LIST_HEAD(&dev->devres_head);
	INIT_LIST_HEAD(&dev->nbsd_entry);
	INIT_LIST_HEAD(&dev->nbsd_bus_entry);
}

int
dev_set_name(struct device *dev, const char *fmt, ...)
{
	va_list va;
	int ret;

	va_start(va, fmt);
	ret = kobject_set_name_vargs(&dev->kobj, fmt, va);
	va_end(va);
	return ret;
}

int
device_add(struct device *dev)
{

	return linux_device_add_at(dev, NULL, NULL);
}

int
linux_device_add_at(struct device *dev, const char *root,
    const char *sysfsname)
{
	const char *name;
	int ret;

	if (dev->init_name != NULL) {
		ret = dev_set_name(dev, "%s", dev->init_name);
		if (ret)
			return ret;
		dev->init_name = NULL;
	}
	name = dev->kobj.name;
	if (name == NULL && dev->bsddev != NULL)
		name = device_xname(dev->bsddev);
	if (name == NULL)
		return -EINVAL;
	ret = kobject_add(&dev->kobj,
	    dev->parent != NULL ? &dev->parent->kobj : NULL, "%s", name);
	if (ret)
		return ret;
	/* Keep the parent alive as long as we are added.  */
	get_device(dev->parent);
	ret = linux_sysfs_device_add(dev, root, sysfsname);
	/* On its bus, bound to a driver if one takes it.  */
	if (ret == 0)
		ret = linux_bus_add_device(dev);
	if (ret) {
		linux_sysfs_device_del(dev);
		kobject_del(&dev->kobj);
		put_device(dev->parent);
		return ret;
	}
	return 0;
}

int
device_register(struct device *dev)
{

	device_initialize(dev);
	return device_add(dev);
}

void
device_del(struct device *dev)
{
	struct device *parent = dev->parent;

	if (!device_is_registered(dev))
		return;
	linux_bus_del_device(dev);
	linux_sysfs_device_del(dev);
	kobject_del(&dev->kobj);
	put_device(parent);
}

void
device_unregister(struct device *dev)
{

	device_del(dev);
	put_device(dev);
}

struct created_device {
	struct device		cd_dev;
	SLIST_ENTRY(created_device) cd_entry;
};
static SLIST_HEAD(, created_device) created_devices =
    SLIST_HEAD_INITIALIZER(created_devices);
static DEFINE_MUTEX(created_devices_lock);

static void
created_device_release(struct device *dev)
{

	kfree(container_of(dev, struct created_device, cd_dev));
}

struct device *
device_create(const struct class *class, struct device *parent, dev_t devt,
    void *data, const char *fmt, ...)
{
	struct created_device *cd;
	va_list va;
	int ret;

	cd = kzalloc(sizeof(*cd), GFP_KERNEL);
	if (cd == NULL)
		return ERR_PTR(-ENOMEM);
	device_initialize(&cd->cd_dev);
	cd->cd_dev.class = class;
	cd->cd_dev.parent = parent;
	cd->cd_dev.devt = devt;
	cd->cd_dev.driver_data = data;
	cd->cd_dev.release = created_device_release;
	va_start(va, fmt);
	ret = kobject_set_name_vargs(&cd->cd_dev.kobj, fmt, va);
	va_end(va);
	if (ret == 0)
		ret = device_add(&cd->cd_dev);
	if (ret) {
		put_device(&cd->cd_dev);
		return ERR_PTR(ret);
	}
	mutex_lock(&created_devices_lock);
	SLIST_INSERT_HEAD(&created_devices, cd, cd_entry);
	mutex_unlock(&created_devices_lock);
	return &cd->cd_dev;
}

void
device_destroy(const struct class *class, dev_t devt)
{
	struct created_device *cd;

	mutex_lock(&created_devices_lock);
	SLIST_FOREACH(cd, &created_devices, cd_entry) {
		if (cd->cd_dev.class == class && cd->cd_dev.devt == devt) {
			SLIST_REMOVE(&created_devices, cd, created_device,
			    cd_entry);
			break;
		}
	}
	mutex_unlock(&created_devices_lock);
	if (cd != NULL)
		device_unregister(&cd->cd_dev);
}

struct device *
get_device(struct device *dev)
{

	if (dev != NULL)
		kobject_get(&dev->kobj);
	return dev;
}

void
put_device(struct device *dev)
{

	if (dev != NULL)
		kobject_put(&dev->kobj);
}

const char *
dev_name(const struct device *dev)
{

	if (dev->kobj.name != NULL)
		return dev->kobj.name;
	if (dev->init_name != NULL)
		return dev->init_name;
	if (dev->bsddev != NULL)
		return device_xname(dev->bsddev);
	return "";
}

const char *
dev_driver_string(const struct device *dev)
{

	if (dev->driver != NULL && dev->driver->name != NULL)
		return dev->driver->name;
	if (dev->bsddev != NULL)
		return device_cfdriver(dev->bsddev)->cd_name;
	return "";
}

/*
 * Messages
 */

/* The name messages carry: the NetBSD device's, else the Linux one's.  */
static const char *
linux_dev_xname(const struct device *dev)
{

	if (dev == NULL)
		return "?";
	if (dev->bsddev != NULL)
		return device_xname(dev->bsddev);
	return dev_name(dev);
}

void
linux_dev_printf(enum linux_dev_level level, const struct device *dev,
    const char *fmt, ...)
{
	static const char *const prefix[] = {
		[LINUX_DEV_DEBUG] = "debug: ",
		[LINUX_DEV_INFO] = "",
		[LINUX_DEV_NOTICE] = "notice: ",
		[LINUX_DEV_WARN] = "warn: ",
		[LINUX_DEV_ERR] = "error: ",
		[LINUX_DEV_CRIT] = "critical: ",
	};
	char buf[256];
	va_list va;

	va_start(va, fmt);
	linux_vsnprintf(buf, sizeof(buf), fmt, va);
	va_end(va);

	/*
	 * While the driver attaches the device: autoconfiguration
	 * messages, quiet or verbose as the boot asks, errors counted as
	 * autoconfiguration errors.
	 */
	if (dev != NULL && dev->bsddev != NULL && dev->nbsd_attaching) {
		switch (level) {
		case LINUX_DEV_DEBUG:
			aprint_debug_dev(dev->bsddev, "%s%s", prefix[level],
			    buf);
			break;
		case LINUX_DEV_ERR:
		case LINUX_DEV_CRIT:
			aprint_error_dev(dev->bsddev, "%s%s", prefix[level],
			    buf);
			break;
		default:
			aprint_normal_dev(dev->bsddev, "%s%s", prefix[level],
			    buf);
			break;
		}
		return;
	}

	/*
	 * Afterwards (resume, reset, hotplug, errors at run time):
	 * problems to the console, the rest to the message log only, and
	 * debugging in debug boots.
	 */
	switch (level) {
	case LINUX_DEV_DEBUG:
		if (boothowto & AB_DEBUG)
			log(LOG_DEBUG, "%s: %s%s", linux_dev_xname(dev),
			    prefix[level], buf);
		break;
	case LINUX_DEV_INFO:
		log(LOG_INFO, "%s: %s", linux_dev_xname(dev), buf);
		break;
	case LINUX_DEV_NOTICE:
		log(LOG_NOTICE, "%s: %s%s", linux_dev_xname(dev),
		    prefix[level], buf);
		break;
	default:
		printf("%s: %s%s", linux_dev_xname(dev), prefix[level], buf);
		break;
	}
}

/*
 * sysfs show helpers: format into a page-sized buffer.
 */

int
sysfs_emit(char *buf, const char *fmt, ...)
{
	va_list va;
	int len;

	/* Like Linux: only into a show buffer, which is page-aligned.  */
	if ((uintptr_t)buf & (PAGE_SIZE - 1))
		return 0;
	va_start(va, fmt);
	len = vscnprintf(buf, PAGE_SIZE, fmt, va);
	va_end(va);
	return len;
}

int
sysfs_emit_at(char *buf, int at, const char *fmt, ...)
{
	va_list va;
	int len;

	if (((uintptr_t)buf & (PAGE_SIZE - 1)) || at < 0 || at >= PAGE_SIZE)
		return 0;
	va_start(va, fmt);
	len = vscnprintf(buf + at, PAGE_SIZE - at, fmt, va);
	va_end(va);
	return len;
}

static void
linux_device_bsddev_release(struct device *dev)
{

	if (dev->dma_nb != NULL)
		linux_dma_fini(dev);
	kfree(dev);
}

struct device *
linux_device_bsddev_create(device_t bsddev, bus_dma_tag_t dmat)
{
	struct device *dev;

	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (dev == NULL)
		return NULL;
	dev->bsddev = bsddev;
	dev->release = linux_device_bsddev_release;
	device_initialize(dev);
	if (dmat != NULL)
		(void)linux_dma_init(dev, dmat, dmat);
	if (dev_set_name(dev, "%s", device_xname(bsddev)) != 0) {
		put_device(dev);
		return NULL;
	}
	return dev;
}

void
linux_device_bsddev_destroy(struct device *dev)
{

	if (dev == NULL)
		return;
	devres_release_all(dev);
	put_device(dev);
}
