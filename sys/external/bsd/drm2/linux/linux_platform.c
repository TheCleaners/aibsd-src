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
 * The platform bus: devices registered by drivers for other drivers
 * (sub-devices), matched to platform drivers by name or id_table, as on
 * Linux.  A device is probed when a matching driver is registered, or
 * at once if one already is; unregistering removes it from its driver.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/ioport.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/string.h>

const struct bus_type platform_bus_type = {
	.name = "platform",
};

static DEFINE_MUTEX(platform_lock);
static LIST_HEAD(platform_devices);
static LIST_HEAD(platform_drivers);
static volatile unsigned platform_auto_id;

/* Matched by driver name, not by an id_table entry.  */
static const struct platform_device_id platform_name_match;

static const struct platform_device_id *
platform_match(struct platform_driver *drv, struct platform_device *pdev)
{
	const struct platform_device_id *id;

	if (drv->id_table != NULL) {
		for (id = drv->id_table; id->name[0] != '\0'; id++)
			if (strcmp(id->name, pdev->name) == 0)
				return id;
		return NULL;
	}
	if (drv->driver.name != NULL && strcmp(drv->driver.name, pdev->name)
	    == 0)
		return &platform_name_match;
	return NULL;
}

/* Bind pdev to drv if they match; platform_lock held.  */
static void
platform_try_bind(struct platform_driver *drv, struct platform_device *pdev)
{
	const struct platform_device_id *id;
	int error;

	if (pdev->pd_driver != NULL)
		return;
	if ((id = platform_match(drv, pdev)) == NULL)
		return;
	pdev->id_entry = drv->id_table != NULL ? id : NULL;
	pdev->dev.driver = &drv->driver;
	error = drv->probe != NULL ? (*drv->probe)(pdev) : 0;
	if (error) {
		pdev->dev.driver = NULL;
		pdev->id_entry = NULL;
		if (error != -ENODEV && error != -ENXIO)
			printf("%s: probe by %s failed: %d\n",
			    dev_name(&pdev->dev), drv->driver.name, error);
		return;
	}
	pdev->pd_driver = drv;
}

static void
platform_unbind(struct platform_device *pdev)
{
	struct platform_driver *drv = pdev->pd_driver;

	if (drv == NULL)
		return;
	if (drv->remove != NULL)
		(*drv->remove)(pdev);
	pdev->pd_driver = NULL;
	pdev->dev.driver = NULL;
	pdev->id_entry = NULL;
}

static void
platform_device_release(struct device *dev)
{
	struct platform_device *pdev = to_platform_device(dev);

	kfree(pdev->dev.platform_data);
	kfree(pdev->resource);
	kfree(__UNCONST(pdev->name));
	kfree(pdev);
}

struct platform_device *
platform_device_register_resndata(struct device *parent, const char *name,
    int id, const struct resource *res, unsigned int nres, const void *data,
    size_t size)
{
	struct platform_driver *drv;
	struct platform_device *pdev;
	int error;

	pdev = kzalloc(sizeof(*pdev), GFP_KERNEL);
	if (pdev == NULL)
		return ERR_PTR(-ENOMEM);
	pdev->name = kstrdup(name, GFP_KERNEL);
	if (id == PLATFORM_DEVID_AUTO) {
		pdev->id_auto = true;
		id = atomic_inc_uint_nv(&platform_auto_id) - 1;
	}
	pdev->id = id;
	INIT_LIST_HEAD(&pdev->pd_list);
	if (nres) {
		pdev->resource = kmemdup(res, nres * sizeof(*res), GFP_KERNEL);
		pdev->num_resources = nres;
	}
	if (size)
		pdev->dev.platform_data = kmemdup(data, size, GFP_KERNEL);
	pdev->dev.parent = parent;
	pdev->dev.bus = &platform_bus_type;
	pdev->dev.release = platform_device_release;
	if (pdev->name == NULL || (nres && pdev->resource == NULL) ||
	    (size && pdev->dev.platform_data == NULL)) {
		platform_device_release(&pdev->dev);
		return ERR_PTR(-ENOMEM);
	}
	device_initialize(&pdev->dev);	/* before naming, as on Linux */
	if (id == PLATFORM_DEVID_NONE)
		error = dev_set_name(&pdev->dev, "%s", name);
	else
		error = dev_set_name(&pdev->dev, "%s.%d%s", name, id,
		    pdev->id_auto ? ".auto" : "");
	if (error == 0)
		error = device_add(&pdev->dev);
	if (error) {
		put_device(&pdev->dev);
		return ERR_PTR(error);
	}

	mutex_lock(&platform_lock);
	list_add_tail(&pdev->pd_list, &platform_devices);
	list_for_each_entry(drv, &platform_drivers, pdrv_list) {
		platform_try_bind(drv, pdev);
		if (pdev->pd_driver != NULL)
			break;
	}
	mutex_unlock(&platform_lock);
	return pdev;
}

struct platform_device *
platform_device_register_data(struct device *parent, const char *name,
    int id, const void *data, size_t size)
{
	return platform_device_register_resndata(parent, name, id, NULL, 0,
	    data, size);
}

void
platform_device_unregister(struct platform_device *pdev)
{

	if (IS_ERR_OR_NULL(pdev))
		return;
	mutex_lock(&platform_lock);
	platform_unbind(pdev);
	list_del_init(&pdev->pd_list);
	mutex_unlock(&platform_lock);
	device_unregister(&pdev->dev);
}

int
__platform_driver_register(struct platform_driver *drv,
    struct module *owner __unused)
{
	struct platform_device *pdev;

	drv->driver.bus = &platform_bus_type;
	mutex_lock(&platform_lock);
	list_add_tail(&drv->pdrv_list, &platform_drivers);
	list_for_each_entry(pdev, &platform_devices, pd_list)
		platform_try_bind(drv, pdev);
	mutex_unlock(&platform_lock);
	return 0;
}

void
platform_driver_unregister(struct platform_driver *drv)
{
	struct platform_device *pdev;

	mutex_lock(&platform_lock);
	list_for_each_entry(pdev, &platform_devices, pd_list)
		if (pdev->pd_driver == drv)
			platform_unbind(pdev);
	list_del(&drv->pdrv_list);
	mutex_unlock(&platform_lock);
}

struct resource *
platform_get_resource(struct platform_device *pdev, unsigned int type,
    unsigned int num)
{
	u32 i;

	for (i = 0; i < pdev->num_resources; i++) {
		struct resource *r = &pdev->resource[i];

		if ((r->flags & type) && num-- == 0)
			return r;
	}
	return NULL;
}
