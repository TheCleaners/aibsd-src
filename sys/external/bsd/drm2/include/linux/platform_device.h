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

#ifndef _LINUX_PLATFORM_DEVICE_H_
#define _LINUX_PLATFORM_DEVICE_H_

/*
 * Platform devices: devices not found on a self-describing bus, here
 * the sub-devices a driver creates for other drivers (a GPU's HDMI
 * audio codec, audio coprocessor, camera ISP).  A bus of its own:
 * devices and drivers are registered by name and matched by name or by
 * the driver's id_table.  linux_platform.c.
 */

#include <sys/types.h>

#include <linux/device.h>
#include <linux/interrupt.h>	/* platform_get_irq users request it */
#include <linux/ioport.h>
#include <linux/list.h>
#include <linux/types.h>

#define	PLATFORM_DEVID_NONE	(-1)
#define	PLATFORM_DEVID_AUTO	(-2)
#define	PLATFORM_NAME_SIZE	20

struct platform_device_id {
	char		name[PLATFORM_NAME_SIZE];
	unsigned long	driver_data;
};

struct platform_device {
	const char		*name;
	int			id;
	bool			id_auto;
	struct device		dev;
	u64			platform_dma_mask;	/* dev.dma_mask */
	u32			num_resources;
	struct resource		*resource;
	const struct platform_device_id	*id_entry;

	/* NetBSD */
	struct list_head	pd_list;
	struct platform_driver	*pd_driver;	/* bound to */
	bool			pd_busy;	/* in a probe or remove */
	bool			pd_gone;	/* being unregistered */
	bool			pd_rearm;	/* a driver came during a probe */
	struct platform_driver	*pd_failed;	/* last probe failed (compared only) */
	bool			pd_attempted;	/* probed since a driver came */
	bool			pd_deferred;	/* last probe: -EPROBE_DEFER */
	unsigned		pd_tried_gen;	/* platform_gen of that probe */
};

/* A device to register, with all it has (platform_device_register_full).  */
struct platform_device_info {
	struct device		*parent;
	struct fwnode_handle	*fwnode;
	const char		*name;
	int			id;
	const struct resource	*res;
	unsigned int		num_res;
	const void		*data;
	size_t			size_data;
	u64			dma_mask;
	const struct property_entry *properties;
};

struct platform_driver {
	int	(*probe)(struct platform_device *);
	void	(*remove)(struct platform_device *);
	void	(*shutdown)(struct platform_device *);
	struct device_driver	driver;
	const struct platform_device_id	*id_table;

	/* NetBSD */
	struct list_head	pdrv_list;
};

#define	platform_bus_type			linux_platform_bus_type
#define	platform_device_register_data		linux_platform_device_register_data
#define	platform_device_register_resndata	linux_platform_device_register_resndata
#define	platform_device_register_full		linux_platform_device_register_full
#define	platform_device_unregister		linux_platform_device_unregister
#define	__platform_driver_register		linux___platform_driver_register
#define	platform_driver_unregister		linux_platform_driver_unregister
#define	platform_get_resource			linux_platform_get_resource
#define	platform_get_resource_byname		linux_platform_get_resource_byname
#define	platform_device_alloc			linux_platform_device_alloc
#define	platform_device_add_resources		linux_platform_device_add_resources
#define	platform_device_add_data		linux_platform_device_add_data
#define	platform_device_add			linux_platform_device_add
#define	platform_device_put			linux_platform_device_put
#define	__platform_register_drivers		linux___platform_register_drivers
#define	platform_unregister_drivers		linux_platform_unregister_drivers
#define	platform_find_device_by_driver		linux_platform_find_device_by_driver
#define	platform_get_irq			linux_platform_get_irq
#define	platform_get_irq_optional		linux_platform_get_irq_optional
#define	platform_get_irq_byname			linux_platform_get_irq_byname
#define	platform_get_irq_byname_optional	linux_platform_get_irq_byname_optional
#define	devm_platform_ioremap_resource		linux_devm_platform_ioremap_resource
#define	devm_platform_ioremap_resource_byname	linux_devm_platform_ioremap_resource_byname
#define	devm_platform_get_and_ioremap_resource	linux_devm_platform_get_and_ioremap_resource

extern const struct bus_type platform_bus_type;

struct platform_device *
	platform_device_register_resndata(struct device *, const char *, int,
	    const struct resource *, unsigned int, const void *, size_t);
struct platform_device *
	platform_device_register_data(struct device *, const char *, int,
	    const void *, size_t);
void	platform_device_unregister(struct platform_device *);

/* A platform device without parent or data, with resources res.  */
static inline struct platform_device *
platform_device_register_simple(const char *name, int id,
    const struct resource *res, unsigned int nres)
{
	return platform_device_register_resndata(NULL, name, id, res, nres,
	    NULL, 0);
}
int	__platform_driver_register(struct platform_driver *, struct module *);
void	platform_driver_unregister(struct platform_driver *);
struct resource *
	platform_get_resource(struct platform_device *, unsigned int,
	    unsigned int);
struct resource *
	platform_get_resource_byname(struct platform_device *, unsigned int,
	    const char *);
struct platform_device *
	platform_device_alloc(const char *, int);
struct platform_device *
	platform_device_register_full(const struct platform_device_info *);
int	platform_device_add_resources(struct platform_device *,
	    const struct resource *, unsigned int);
int	platform_device_add_data(struct platform_device *, const void *,
	    size_t);
int	platform_device_add(struct platform_device *);
void	platform_device_put(struct platform_device *);
int	__platform_register_drivers(struct platform_driver * const *,
	    unsigned int, struct module *);
void	platform_unregister_drivers(struct platform_driver * const *,
	    unsigned int);
struct device *
	platform_find_device_by_driver(struct device *,
	    const struct device_driver *);
int	platform_get_irq(struct platform_device *, unsigned int);
int	platform_get_irq_optional(struct platform_device *, unsigned int);
int	platform_get_irq_byname(struct platform_device *, const char *);
int	platform_get_irq_byname_optional(struct platform_device *,
	    const char *);
void __iomem *
	devm_platform_ioremap_resource(struct platform_device *,
	    unsigned int);
void __iomem *
	devm_platform_ioremap_resource_byname(struct platform_device *,
	    const char *);
void __iomem *
	devm_platform_get_and_ioremap_resource(struct platform_device *,
	    unsigned int, struct resource **);

#define	platform_register_drivers(drivers, count)			      	__platform_register_drivers((drivers), (count), THIS_MODULE)

#define	platform_driver_register(drv)					      \
	__platform_driver_register((drv), THIS_MODULE)

#define	module_platform_driver(drv)					      \
static int __init __CONCAT(drv,_init)(void)				      \
{									      \
	return platform_driver_register(&(drv));			      \
}									      \
static void __exit __CONCAT(drv,_exit)(void)				      \
{									      \
	platform_driver_unregister(&(drv));				      \
}									      \
module_init(__CONCAT(drv,_init));					      \
module_exit(__CONCAT(drv,_exit))

static inline struct platform_device *
to_platform_device(struct device *dev)
{
	return container_of(dev, struct platform_device, dev);
}

static inline void *
platform_get_drvdata(const struct platform_device *pdev)
{
	return pdev->dev.driver_data;
}

static inline void
platform_set_drvdata(struct platform_device *pdev, void *data)
{
	pdev->dev.driver_data = data;
}

static inline void *
dev_get_platdata(const struct device *dev)
{
	return dev->platform_data;
}

static inline const struct platform_device_id *
platform_get_device_id(const struct platform_device *pdev)
{
	return pdev->id_entry;
}

#endif	/* _LINUX_PLATFORM_DEVICE_H_ */
