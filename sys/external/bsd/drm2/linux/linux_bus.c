/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Linux's driver model for buses of Linux devices that NetBSD's
 * autoconfiguration does not see (MIPI DSI peripherals of a GPU, say):
 * a registered bus keeps its devices and drivers, and binds each added
 * device to the first driver that matches, calling the bus's or the
 * driver's probe; removal unbinds.  Devices without a registered bus
 * are only recorded, for device_for_each_child.
 *
 * One mutex keeps the lists.  Probes and removes run without it, on a
 * device marked as being bound, so they may add and remove devices
 * themselves.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/kobject.h>
#include <linux/list.h>
#include <linux/of.h>
#include <linux/pm.h>
#include <linux/slab.h>

struct linux_bus {
	const struct bus_type	*lb_bus;
	struct list_head	lb_entry;	/* linux_buses */
	struct list_head	lb_devices;	/* nbsd_bus_entry */
	struct list_head	lb_drivers;	/* nbsd_bus_entry */
};

static kmutex_t linux_bus_lock;
static struct list_head linux_buses = LIST_HEAD_INIT(linux_buses);
static struct list_head linux_devices = LIST_HEAD_INIT(linux_devices);

void
linux_bus_init(void)
{

	mutex_init(&linux_bus_lock, MUTEX_DEFAULT, IPL_NONE);
}

void
linux_bus_fini(void)
{

	KASSERT(list_empty(&linux_buses));
	mutex_destroy(&linux_bus_lock);
}

static struct linux_bus *
linux_bus_lookup(const struct bus_type *bus)
{
	struct linux_bus *lb;

	KASSERT(mutex_owned(&linux_bus_lock));
	list_for_each_entry(lb, &linux_buses, lb_entry) {
		if (lb->lb_bus == bus)
			return lb;
	}
	return NULL;
}

int
bus_register(const struct bus_type *bus)
{
	struct linux_bus *lb;

	lb = kmem_zalloc(sizeof(*lb), KM_SLEEP);
	lb->lb_bus = bus;
	INIT_LIST_HEAD(&lb->lb_devices);
	INIT_LIST_HEAD(&lb->lb_drivers);
	mutex_enter(&linux_bus_lock);
	if (linux_bus_lookup(bus) != NULL) {
		mutex_exit(&linux_bus_lock);
		kmem_free(lb, sizeof(*lb));
		return -EEXIST;
	}
	list_add_tail(&lb->lb_entry, &linux_buses);
	mutex_exit(&linux_bus_lock);
	return 0;
}

void
bus_unregister(const struct bus_type *bus)
{
	struct linux_bus *lb;

	mutex_enter(&linux_bus_lock);
	lb = linux_bus_lookup(bus);
	KASSERTMSG(lb != NULL, "bus %s not registered", bus->name);
	KASSERTMSG(list_empty(&lb->lb_devices) && list_empty(&lb->lb_drivers),
	    "bus %s still has devices or drivers", bus->name);
	list_del(&lb->lb_entry);
	mutex_exit(&linux_bus_lock);
	kmem_free(lb, sizeof(*lb));
}

/*
 * Bind dev to drv if they match: true if the driver now drives it.
 * dev is unbound; called without the lock.
 */
static bool
linux_bus_try_bind(struct device *dev, struct device_driver *drv)
{
	const struct bus_type *bus = dev->bus;
	int ret;

	if (bus->match != NULL && (*bus->match)(dev, drv) <= 0)
		return false;
	dev->driver = drv;
	if (bus->probe != NULL)
		ret = (*bus->probe)(dev);
	else if (drv->probe != NULL)
		ret = (*drv->probe)(dev);
	else
		ret = 0;
	if (ret) {
		dev->driver = NULL;
		if (ret != -ENODEV && ret != -ENXIO)
			printf("%s: probe of %s failed: %d\n", drv->name,
			    dev_name(dev), ret);
		return false;
	}
	return true;
}

static void
linux_bus_unbind(struct device *dev)
{
	struct device_driver *drv = dev->driver;

	if (drv == NULL)
		return;
	if (dev->bus->remove != NULL)
		(*dev->bus->remove)(dev);
	else if (drv->remove != NULL)
		(void)(*drv->remove)(dev);
	devres_release_all(dev);
	dev->driver = NULL;
}

/* Bind dev to the first driver of its bus that takes it.  */
static void
linux_bus_attach(struct linux_bus *lb, struct device *dev)
{
	struct device_driver **drvs;
	struct device_driver *drv;
	unsigned n, nalloc, i;

	mutex_enter(&linux_bus_lock);
	n = 0;
	list_for_each_entry(drv, &lb->lb_drivers, nbsd_bus_entry)
		n++;
	mutex_exit(&linux_bus_lock);
	if (n == 0)
		return;
	nalloc = n;
	drvs = kmem_alloc(nalloc * sizeof(drvs[0]), KM_SLEEP);
	mutex_enter(&linux_bus_lock);
	i = 0;
	list_for_each_entry(drv, &lb->lb_drivers, nbsd_bus_entry) {
		if (i == n)
			break;
		drvs[i++] = drv;
	}
	mutex_exit(&linux_bus_lock);
	/* Drivers are unregistered only by their own module, not now.  */
	for (n = i, i = 0; i < n; i++) {
		if (linux_bus_try_bind(dev, drvs[i]))
			break;
	}
	kmem_free(drvs, nalloc * sizeof(drvs[0]));
}

/* For device_add: record dev, and bind it if it is on a bus.  */
int
linux_bus_add_device(struct device *dev)
{
	struct linux_bus *lb = NULL;

	/*
	 * Buses of the compat layer's own (PCI, platform, auxiliary) keep
	 * their devices themselves and are not registered here.
	 */
	mutex_enter(&linux_bus_lock);
	if (dev->bus != NULL)
		lb = linux_bus_lookup(dev->bus);
	list_add_tail(&dev->nbsd_entry, &linux_devices);
	if (lb != NULL)
		list_add_tail(&dev->nbsd_bus_entry, &lb->lb_devices);
	mutex_exit(&linux_bus_lock);
	if (lb != NULL && dev->driver == NULL)
		linux_bus_attach(lb, dev);
	return 0;
}

/* For device_del: unbind dev and forget it.  */
void
linux_bus_del_device(struct device *dev)
{

	bool onbus;

	mutex_enter(&linux_bus_lock);
	onbus = !list_empty(&dev->nbsd_bus_entry);
	mutex_exit(&linux_bus_lock);
	if (onbus)
		linux_bus_unbind(dev);
	mutex_enter(&linux_bus_lock);
	list_del_init(&dev->nbsd_entry);
	list_del_init(&dev->nbsd_bus_entry);
	mutex_exit(&linux_bus_lock);
}

/*
 * The bus's devices, referenced: *np of them in an array of *nallocp
 * (devices added meanwhile are bound by their own device_add).
 */
static struct device **
linux_bus_devices(struct linux_bus *lb, unsigned *np, unsigned *nallocp)
{
	struct device **devs;
	struct device *dev;
	unsigned n, i;

	mutex_enter(&linux_bus_lock);
	n = 0;
	list_for_each_entry(dev, &lb->lb_devices, nbsd_bus_entry)
		n++;
	mutex_exit(&linux_bus_lock);
	*np = *nallocp = n;
	if (n == 0)
		return NULL;
	devs = kmem_alloc(n * sizeof(devs[0]), KM_SLEEP);
	mutex_enter(&linux_bus_lock);
	i = 0;
	list_for_each_entry(dev, &lb->lb_devices, nbsd_bus_entry) {
		if (i == n)
			break;
		devs[i++] = get_device(dev);
	}
	mutex_exit(&linux_bus_lock);
	*np = i;
	return devs;
}

int
driver_register(struct device_driver *drv)
{
	struct linux_bus *lb;
	struct device **devs;
	unsigned n, nalloc, i;

	if (drv->bus == NULL)
		return -EINVAL;
	mutex_enter(&linux_bus_lock);
	if ((lb = linux_bus_lookup(drv->bus)) == NULL) {
		mutex_exit(&linux_bus_lock);
		return -EINVAL;
	}
	list_add_tail(&drv->nbsd_bus_entry, &lb->lb_drivers);
	mutex_exit(&linux_bus_lock);

	devs = linux_bus_devices(lb, &n, &nalloc);
	for (i = 0; i < n; i++) {
		if (devs[i]->driver == NULL)
			(void)linux_bus_try_bind(devs[i], drv);
		put_device(devs[i]);
	}
	if (devs != NULL)
		kmem_free(devs, nalloc * sizeof(devs[0]));
	return 0;
}

void
driver_unregister(struct device_driver *drv)
{
	struct linux_bus *lb;
	struct device **devs;
	unsigned n, nalloc, i;

	mutex_enter(&linux_bus_lock);
	lb = linux_bus_lookup(drv->bus);
	KASSERT(lb != NULL);
	list_del_init(&drv->nbsd_bus_entry);
	mutex_exit(&linux_bus_lock);

	devs = linux_bus_devices(lb, &n, &nalloc);
	for (i = 0; i < n; i++) {
		if (devs[i]->driver == drv)
			linux_bus_unbind(devs[i]);
		put_device(devs[i]);
	}
	if (devs != NULL)
		kmem_free(devs, nalloc * sizeof(devs[0]));
}

/* The bus's device for the device-tree node np, referenced, or NULL.  */
struct device *
bus_find_device_by_of_node(const struct bus_type *bus,
    const struct device_node *np)
{
	struct linux_bus *lb;
	struct device *dev, *found = NULL;

	if (np == NULL)
		return NULL;
	mutex_enter(&linux_bus_lock);
	if ((lb = linux_bus_lookup(bus)) != NULL) {
		list_for_each_entry(dev, &lb->lb_devices, nbsd_bus_entry) {
			if (dev->of_node == np) {
				found = get_device(dev);
				break;
			}
		}
	}
	mutex_exit(&linux_bus_lock);
	return found;
}

/*
 * Call fn on each added child of parent, until it returns nonzero,
 * which is returned.  fn may remove the child.
 */
int
device_for_each_child(struct device *parent, void *data,
    int (*fn)(struct device *, void *))
{
	struct device **devs;
	struct device *dev;
	unsigned n, nalloc, i;
	int ret = 0;

	mutex_enter(&linux_bus_lock);
	n = 0;
	list_for_each_entry(dev, &linux_devices, nbsd_entry) {
		if (dev->parent == parent)
			n++;
	}
	mutex_exit(&linux_bus_lock);
	if (n == 0)
		return 0;
	nalloc = n;
	devs = kmem_alloc(nalloc * sizeof(devs[0]), KM_SLEEP);
	mutex_enter(&linux_bus_lock);
	i = 0;
	list_for_each_entry(dev, &linux_devices, nbsd_entry) {
		if (dev->parent == parent && i < n)
			devs[i++] = get_device(dev);
	}
	mutex_exit(&linux_bus_lock);
	n = i;
	for (i = 0; i < n; i++) {
		if (ret == 0)
			ret = (*fn)(devs[i], data);
		put_device(devs[i]);
	}
	kmem_free(devs, nalloc * sizeof(devs[0]));
	return ret;
}

void
device_set_node(struct device *dev, struct fwnode_handle *fwnode)
{

	dev->fwnode = fwnode;
	dev->of_node = to_of_node(fwnode);
}

/* Uevents are not sent (<linux/kobject.h>): the variable is kept.  */
int
add_uevent_var(struct kobj_uevent_env *env, const char *fmt, ...)
{
	va_list va;
	int len;

	if (env->envp_idx >= (int)__arraycount(env->envp))
		return -ENOMEM;
	va_start(va, fmt);
	len = vsnprintf(&env->buf[env->buflen],
	    sizeof(env->buf) - env->buflen, fmt, va);
	va_end(va);
	if (len >= (int)sizeof(env->buf) - env->buflen)
		return -ENOMEM;
	env->envp[env->envp_idx++] = &env->buf[env->buflen];
	env->buflen += len + 1;
	return 0;
}

/* A bus's PM operations that hand on to its device's driver's own.  */
#define	LINUX_PM_GENERIC(op)						      \
int									      \
pm_generic_##op(struct device *dev)					      \
{									      \
	const struct dev_pm_ops *pm = dev->driver != NULL ?		      \
	    dev->driver->pm : NULL;					      \
									      \
	return pm != NULL && pm->op != NULL ? (*pm->op)(dev) : 0;	      \
}
LINUX_PM_GENERIC(runtime_suspend)
LINUX_PM_GENERIC(runtime_resume)
LINUX_PM_GENERIC(suspend)
LINUX_PM_GENERIC(resume)
LINUX_PM_GENERIC(freeze)
LINUX_PM_GENERIC(thaw)
LINUX_PM_GENERIC(poweroff)
LINUX_PM_GENERIC(restore)
