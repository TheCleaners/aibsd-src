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
	u32			num_resources;
	struct resource		*resource;
	const struct platform_device_id	*id_entry;

	/* NetBSD */
	struct list_head	pd_list;
	struct platform_driver	*pd_driver;	/* bound to */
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
#define	platform_device_unregister		linux_platform_device_unregister
#define	__platform_driver_register		linux___platform_driver_register
#define	platform_driver_unregister		linux_platform_driver_unregister
#define	platform_get_resource			linux_platform_get_resource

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
