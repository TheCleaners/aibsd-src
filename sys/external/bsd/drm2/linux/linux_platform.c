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
#include <sys/condvar.h>
#include <sys/systm.h>

#include <linux/aperture.h>
#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/slab.h>
#include <linux/static_init_netbsd.h>
#include <linux/string.h>

const struct bus_type platform_bus_type = {
	.name = "platform",
};

static DEFINE_MUTEX(platform_lock);

/* Signalled when a device's probe or remove finishes (pd_busy).  */
static void platform_cv_init(kcondvar_t *cv) { cv_init(cv, "lxplatfm"); }
static void platform_cv_fini(kcondvar_t *cv) { cv_destroy(cv); }
static kcondvar_t platform_cv
    __LINUX_STATIC_INIT(platform_cv, platform_cv_init, platform_cv_fini);
static LIST_HEAD(platform_devices);
static LIST_HEAD(platform_drivers);
static volatile unsigned platform_auto_id;
static unsigned platform_gen;		/* bumped by each successful bind */

/*
 * Whether drv drives pdev: by the device tree (the driver's
 * of_match_table, for a device with a node), else by id_table, else
 * by name, as Linux's platform_match.
 */
static bool
platform_match(struct platform_driver *drv, struct platform_device *pdev,
    const struct platform_device_id **idp)
{
	const struct platform_device_id *id;

	*idp = NULL;
#ifdef CONFIG_OF
	if (pdev->dev.of_node != NULL && drv->driver.of_match_table != NULL &&
	    of_match_node(drv->driver.of_match_table,
		pdev->dev.of_node) != NULL)
		return true;
#endif
	if (drv->id_table != NULL) {
		for (id = drv->id_table; id->name[0] != '\0'; id++) {
			if (strcmp(id->name, pdev->name) == 0) {
				*idp = id;
				return true;
			}
		}
		return false;
	}
	return drv->driver.name != NULL &&
	    strcmp(drv->driver.name, pdev->name) == 0;
}

/*
 * Whether pdev is worth a probe: never tried since a driver it might
 * match came, or deferred (-EPROBE_DEFER) and something bound since.
 */
static bool
platform_wants_probe(struct platform_device *pdev)
{
	if (pdev->pd_driver != NULL || pdev->pd_busy || pdev->pd_gone)
		return false;
	if (!pdev->pd_attempted)
		return true;
	return pdev->pd_deferred && pdev->pd_tried_gen != platform_gen;
}

/*
 * The next driver to try on pdev: the first that matches it, after the
 * one whose probe last failed on it (if that is still registered).
 */
static struct platform_driver *
platform_next_driver(struct platform_device *pdev,
    const struct platform_device_id **idp)
{
	struct platform_driver *drv;
	bool skip = false;

	if (pdev->pd_failed != NULL) {
		list_for_each_entry(drv, &platform_drivers, pdrv_list) {
			if (drv == pdev->pd_failed) {
				skip = true;
				break;
			}
		}
	}
	list_for_each_entry(drv, &platform_drivers, pdrv_list) {
		if (skip) {
			skip = drv != pdev->pd_failed;
			continue;
		}
		if (platform_match(drv, pdev, idp))
			return drv;
	}
	return NULL;
}

/*
 * Probe every device that wants it with its driver.  Probes run without
 * platform_lock: they register devices, drivers and components of their
 * own, which bind (in nested calls) before the probe returns.
 */
static void
platform_bind_all(void)
{
	struct platform_device *pdev;
	struct platform_driver *drv;
	const struct platform_device_id *id = NULL;
	u_int gen;
	int error;

	for (;;) {
		mutex_lock(&platform_lock);
		drv = NULL;
		list_for_each_entry(pdev, &platform_devices, pd_list) {
			if (!platform_wants_probe(pdev))
				continue;
			if ((drv = platform_next_driver(pdev, &id)) != NULL)
				break;
			pdev->pd_attempted = true;	/* no driver yet */
			pdev->pd_deferred = false;
			pdev->pd_failed = NULL;
		}
		if (drv == NULL) {
			mutex_unlock(&platform_lock);
			return;
		}
		/*
		 * Busy until the probe returns: unregistering the device
		 * or its driver waits for that.  The generation is read
		 * now, so that a bind during the probe makes a deferral
		 * worth another try.
		 */
		pdev->pd_busy = true;
		pdev->pd_tried_gen = platform_gen;
		pdev->id_entry = id;
		pdev->dev.driver = &drv->driver;
		get_device(&pdev->dev);
		mutex_unlock(&platform_lock);

		gen = linux_console_heir_gen();
		error = drv->probe != NULL ? (*drv->probe)(pdev) : 0;
		if (error)
			linux_console_heir_drop(gen);
		if (error && error != -ENODEV && error != -ENXIO &&
		    error != -EPROBE_DEFER)
			printf("%s: probe by %s failed: %d\n",
			    dev_name(&pdev->dev), drv->driver.name, error);

		/* What the failed probe managed goes, as on Linux.  */
		if (error)
			devres_release_all(&pdev->dev);

		mutex_lock(&platform_lock);
		pdev->pd_deferred = error == -EPROBE_DEFER;
		/* A failure passes the device on to the next driver.  */
		pdev->pd_attempted = (error == 0 || pdev->pd_deferred) &&
		    !pdev->pd_rearm;
		pdev->pd_rearm = false;
		pdev->pd_failed = error == 0 || pdev->pd_deferred ? NULL : drv;
		if (error == 0) {
			pdev->pd_driver = drv;
			platform_gen++;		/* deferred ones may go now */
		} else {
			pdev->dev.driver = NULL;
			pdev->id_entry = NULL;
		}
		pdev->pd_busy = false;
		cv_broadcast(&platform_cv);
		mutex_unlock(&platform_lock);
		put_device(&pdev->dev);
	}
}

/*
 * Unbind pdev (if bound) once no probe or remove of it runs; called
 * and returns with platform_lock held.  pd_driver stays set while the
 * driver's remove runs, so that unregistering that driver waits.
 */
static void
platform_unbind_locked(struct platform_device *pdev)
{
	struct platform_driver *drv;

	while (pdev->pd_busy)
		cv_wait(&platform_cv, &platform_lock.mtx_lock);
	if ((drv = pdev->pd_driver) == NULL)
		return;
	pdev->pd_busy = true;
	mutex_unlock(&platform_lock);
	if (drv->remove != NULL)
		(*drv->remove)(pdev);
	devres_release_all(&pdev->dev);	/* what the driver managed */
	mutex_lock(&platform_lock);
	pdev->pd_driver = NULL;
	pdev->dev.driver = NULL;
	pdev->id_entry = NULL;
	pdev->pd_attempted = false;	/* another driver may take it */
	pdev->pd_busy = false;
	cv_broadcast(&platform_cv);
}

static void
platform_device_release(struct device *dev)
{
	struct platform_device *pdev = to_platform_device(dev);

	linux_pm_runtime_fini(&pdev->dev);
	kfree(pdev->dev.platform_data);
	kfree(pdev->resource);
	kfree(__UNCONST(pdev->name));
	kfree(pdev);
}

struct platform_device *
platform_device_alloc(const char *name, int id)
{
	struct platform_device *pdev;

	pdev = kzalloc(sizeof(*pdev), GFP_KERNEL);
	if (pdev == NULL)
		return NULL;
	pdev->name = kstrdup(name, GFP_KERNEL);
	if (pdev->name == NULL) {
		kfree(pdev);
		return NULL;
	}
	if (id == PLATFORM_DEVID_AUTO) {
		pdev->id_auto = true;
		id = atomic_inc_uint_nv(&platform_auto_id) - 1;
	}
	pdev->id = id;
	INIT_LIST_HEAD(&pdev->pd_list);
	pdev->dev.bus = &platform_bus_type;
	pdev->dev.release = platform_device_release;
	device_initialize(&pdev->dev);
	/*
	 * As on Linux, a platform device has a DMA mask of its own, of
	 * 32 bits until its driver sets another: dma_set_mask() fails
	 * for a device without one.
	 */
	pdev->platform_dma_mask = DMA_BIT_MASK(32);
	pdev->dev.dma_mask = &pdev->platform_dma_mask;
	linux_pm_runtime_init(&pdev->dev);	/* runtime PM, as on Linux */
	return pdev;
}

int
platform_device_add_resources(struct platform_device *pdev,
    const struct resource *res, unsigned int nres)
{
	struct resource *r = NULL;

	if (nres) {
		r = kmemdup(res, nres * sizeof(*res), GFP_KERNEL);
		if (r == NULL)
			return -ENOMEM;
	}
	kfree(pdev->resource);
	pdev->resource = r;
	pdev->num_resources = nres;
	return 0;
}

int
platform_device_add_data(struct platform_device *pdev, const void *data,
    size_t size)
{
	void *d = NULL;

	if (size) {
		d = kmemdup(data, size, GFP_KERNEL);
		if (d == NULL)
			return -ENOMEM;
	}
	kfree(pdev->dev.platform_data);
	pdev->dev.platform_data = d;
	return 0;
}

int
platform_device_add(struct platform_device *pdev)
{
	int error;

	if (pdev->id == PLATFORM_DEVID_NONE)
		error = dev_set_name(&pdev->dev, "%s", pdev->name);
	else
		error = dev_set_name(&pdev->dev, "%s.%d%s", pdev->name,
		    pdev->id, pdev->id_auto ? ".auto" : "");
	if (error == 0)
		error = device_add(&pdev->dev);
	if (error)
		return error;

	mutex_lock(&platform_lock);
	list_add_tail(&pdev->pd_list, &platform_devices);
	mutex_unlock(&platform_lock);
	platform_bind_all();
	return 0;
}

void
platform_device_put(struct platform_device *pdev)
{
	if (!IS_ERR_OR_NULL(pdev))
		put_device(&pdev->dev);
}

struct platform_device *
platform_device_register_resndata(struct device *parent, const char *name,
    int id, const struct resource *res, unsigned int nres, const void *data,
    size_t size)
{
	struct platform_device *pdev;
	int error;

	if ((pdev = platform_device_alloc(name, id)) == NULL)
		return ERR_PTR(-ENOMEM);
	pdev->dev.parent = parent;
	if ((error = platform_device_add_resources(pdev, res, nres)) != 0 ||
	    (error = platform_device_add_data(pdev, data, size)) != 0 ||
	    (error = platform_device_add(pdev)) != 0) {
		platform_device_put(pdev);
		return ERR_PTR(error);
	}
	return pdev;
}

/*
 * As platform_device_register_resndata, with a DMA mask; firmware nodes
 * and properties are not supported (none exist here).
 */
struct platform_device *
platform_device_register_full(const struct platform_device_info *info)
{
	struct platform_device *pdev;
	int error;

	if (info->fwnode != NULL || info->properties != NULL)
		return ERR_PTR(-EOPNOTSUPP);
	if ((pdev = platform_device_alloc(info->name, info->id)) == NULL)
		return ERR_PTR(-ENOMEM);
	pdev->dev.parent = info->parent;
	if (info->dma_mask) {
		pdev->platform_dma_mask = info->dma_mask;
		pdev->dev.dma_mask = &pdev->platform_dma_mask;
		pdev->dev.coherent_dma_mask = info->dma_mask;
	}
	if ((error = platform_device_add_resources(pdev, info->res,
		    info->num_res)) != 0 ||
	    (error = platform_device_add_data(pdev, info->data,
		    info->size_data)) != 0 ||
	    (error = platform_device_add(pdev)) != 0) {
		platform_device_put(pdev);
		return ERR_PTR(error);
	}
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
	pdev->pd_gone = true;		/* no new probes */
	platform_unbind_locked(pdev);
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
	/* The unbound devices it matches are worth a probe.  */
	list_for_each_entry(pdev, &platform_devices, pd_list) {
		const struct platform_device_id *id;

		if (pdev->pd_driver != NULL || !platform_match(drv, pdev, &id))
			continue;
		if (pdev->pd_busy)
			pdev->pd_rearm = true;	/* once its probe returns */
		else
			pdev->pd_attempted = false;
	}
	mutex_unlock(&platform_lock);
	platform_bind_all();
	return 0;
}

void
platform_driver_unregister(struct platform_driver *drv)
{
	struct platform_device *pdev;

	/*
	 * Off the list first, so no new probe picks it; then wait for
	 * its probes and removes in progress and unbind its devices.
	 */
	mutex_lock(&platform_lock);
	list_del(&drv->pdrv_list);
	for (;;) {
		list_for_each_entry(pdev, &platform_devices, pd_list) {
			if (pdev->dev.driver == &drv->driver)
				break;
		}
		if (&pdev->pd_list == &platform_devices)
			break;
		get_device(&pdev->dev);
		platform_unbind_locked(pdev);
		mutex_unlock(&platform_lock);
		put_device(&pdev->dev);
		mutex_lock(&platform_lock);
	}
	mutex_unlock(&platform_lock);
	platform_bind_all();	/* other drivers may take what it left */
}

int
__platform_register_drivers(struct platform_driver * const *drivers,
    unsigned int count, struct module *owner)
{
	unsigned int i;
	int error;

	for (i = 0; i < count; i++) {
		error = __platform_driver_register(drivers[i], owner);
		if (error) {
			while (i-- > 0)
				platform_driver_unregister(drivers[i]);
			return error;
		}
	}
	return 0;
}

void
platform_unregister_drivers(struct platform_driver * const *drivers,
    unsigned int count)
{
	while (count-- > 0)
		platform_driver_unregister(drivers[count]);
}

/* The first device drv is bound to, referenced; NULL if none.  */
struct device *
platform_find_device_by_driver(struct device *start,
    const struct device_driver *ddrv)
{
	struct platform_device *pdev;
	bool past = start == NULL;

	mutex_lock(&platform_lock);
	list_for_each_entry(pdev, &platform_devices, pd_list) {
		if (!past) {
			past = &pdev->dev == start;
			continue;
		}
		if (pdev->pd_driver != NULL &&
		    &pdev->pd_driver->driver == ddrv) {
			get_device(&pdev->dev);
			mutex_unlock(&platform_lock);
			return &pdev->dev;
		}
	}
	mutex_unlock(&platform_lock);
	return NULL;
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

struct resource *
platform_get_resource_byname(struct platform_device *pdev, unsigned int type,
    const char *name)
{
	u32 i;

	for (i = 0; i < pdev->num_resources; i++) {
		struct resource *r = &pdev->resource[i];

		if ((r->flags & type) && r->name != NULL &&
		    strcmp(r->name, name) == 0)
			return r;
	}
	return NULL;
}

/* Interrupt resources hold interrupt numbers (linux_irq.c) in start.  */
int
platform_get_irq_optional(struct platform_device *pdev, unsigned int num)
{
	struct resource *r;

	if ((r = platform_get_resource(pdev, IORESOURCE_IRQ, num)) == NULL)
		return -ENXIO;
	return r->start;
}

int
platform_get_irq(struct platform_device *pdev, unsigned int num)
{
	int irq = platform_get_irq_optional(pdev, num);

	if (irq < 0)
		dev_err(&pdev->dev, "IRQ index %u not found\n", num);
	return irq;
}

int
platform_get_irq_byname_optional(struct platform_device *pdev,
    const char *name)
{
	struct resource *r;

	if ((r = platform_get_resource_byname(pdev, IORESOURCE_IRQ, name))
	    == NULL)
		return -ENXIO;
	return r->start;
}

int
platform_get_irq_byname(struct platform_device *pdev, const char *name)
{
	int irq = platform_get_irq_byname_optional(pdev, name);

	if (irq < 0)
		dev_err(&pdev->dev, "IRQ %s not found\n", name);
	return irq;
}

static void __iomem *
platform_ioremap(struct platform_device *pdev, struct resource *r)
{
	void __iomem *va;

	if (r == NULL)
		return IOMEM_ERR_PTR(-EINVAL);
	va = devm_ioremap(&pdev->dev, r->start, resource_size(r));
	return va != NULL ? va : IOMEM_ERR_PTR(-ENOMEM);
}

void __iomem *
devm_platform_get_and_ioremap_resource(struct platform_device *pdev,
    unsigned int num, struct resource **resp)
{
	struct resource *r = platform_get_resource(pdev, IORESOURCE_MEM, num);

	if (resp != NULL)
		*resp = r;
	return platform_ioremap(pdev, r);
}

void __iomem *
devm_platform_ioremap_resource(struct platform_device *pdev, unsigned int num)
{
	return devm_platform_get_and_ioremap_resource(pdev, num, NULL);
}

void __iomem *
devm_platform_ioremap_resource_byname(struct platform_device *pdev,
    const char *name)
{
	return platform_ioremap(pdev,
	    platform_get_resource_byname(pdev, IORESOURCE_MEM, name));
}
