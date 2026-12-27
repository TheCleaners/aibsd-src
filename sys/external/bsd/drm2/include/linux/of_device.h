/*	$NetBSD: of_device.h,v 1.1 2018/08/27 06:36:35 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_OF_DEVICE_H_
#define	_LINUX_OF_DEVICE_H_

#include <linux/device.h>
#include <linux/mod_devicetable.h>
#include <linux/of.h>
#include <linux/platform_device.h>

#ifdef CONFIG_OF

static inline const struct of_device_id *
of_match_device(const struct of_device_id *matches, const struct device *dev)
{
	if (matches == NULL || dev == NULL)
		return NULL;
	return of_match_node(matches, dev->of_node);
}

/* The data of the driver's match entry for dev's node.  */
static inline const void *
of_device_get_match_data(const struct device *dev)
{
	const struct of_device_id *m;

	if (dev->driver == NULL)
		return NULL;
	m = of_match_device(dev->driver->of_match_table, dev);
	return m != NULL ? m->data : NULL;
}

/* NetBSD: platform devices for device-tree nodes (linux_of.c).  */
struct platform_device;
struct platform_device *linux_of_find_device_by_phandle(int);
struct platform_device *linux_of_platform_device_create(int, struct device *,
	    bus_dma_tag_t);
void	linux_of_platform_device_destroy(struct platform_device *);
int	linux_of_platform_create_matching(const struct of_device_id * const *,
	    unsigned, struct device *, bus_dma_tag_t);

/* Whether drv's device-tree match table names dev's node.  */
static inline bool
of_driver_match_device(struct device *dev, const struct device_driver *drv)
{
	return of_match_device(drv->of_match_table, dev) != NULL;
}

#else	/* !CONFIG_OF */

static inline bool
of_driver_match_device(struct device *dev, const struct device_driver *drv)
{
	(void)dev; (void)drv;
	return false;
}

#endif	/* CONFIG_OF */

struct kobj_uevent_env;

/* The MODALIAS of dev's node for a uevent: it has none.  */
static inline int
of_device_uevent_modalias(const struct device *dev,
    struct kobj_uevent_env *env)
{
	(void)env;
	return dev->of_node == NULL ? -ENODEV : 0;
}

#endif	/* _LINUX_OF_DEVICE_H_ */
