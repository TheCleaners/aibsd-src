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

#ifndef _DRM_DRM_BSDDEV_H_
#define _DRM_DRM_BSDDEV_H_

/*
 * Bridges and panels for NetBSD's own drivers.  DRM 7.3 counts
 * references to them and makes them only through devm_drm_bridge_alloc
 * and devm_drm_panel_alloc, whose last reference goes with a Linux
 * struct device.  A NetBSD driver has a device_t: these give it a
 * Linux device standing for it (made on first use, kept in *ldevp; see
 * linux_device_bsddev_create) and allocate through DRM's own functions.
 * The driver's detach, if it has one, removes the bridge or panel and
 * calls linux_device_bsddev_destroy(*ldevp), which drops the reference.
 */

#include <sys/device.h>

#include <linux/device.h>
#include <linux/err.h>

#include <drm/drm_bridge.h>
#include <drm/drm_panel.h>

static inline struct device *
drm_bsddev_ldev(struct device **ldevp, device_t self)
{

	if (*ldevp == NULL)
		*ldevp = linux_device_bsddev_create(self, NULL);
	return *ldevp;
}

/* A bridge with funcs; driver_private for the driver.  NULL on failure. */
static inline struct drm_bridge *
drm_bridge_alloc_bsddev(struct device **ldevp, device_t self,
    const struct drm_bridge_funcs *funcs, void *driver_private)
{
	struct device *ldev = drm_bsddev_ldev(ldevp, self);
	struct drm_bridge *bridge;

	if (ldev == NULL)
		return NULL;
	bridge = __devm_drm_bridge_alloc(ldev, sizeof(*bridge), 0, funcs);
	if (IS_ERR(bridge))
		return NULL;
	bridge->driver_private = driver_private;
	return bridge;
}

/*
 * A panel embedded at offset in a size-byte container, as
 * devm_drm_panel_alloc makes them.  NULL on failure.
 */
static inline void *
drm_panel_alloc_bsddev(struct device **ldevp, device_t self, size_t size,
    size_t offset, const struct drm_panel_funcs *funcs, int connector_type)
{
	struct device *ldev = drm_bsddev_ldev(ldevp, self);
	void *container;

	if (ldev == NULL)
		return NULL;
	container = __devm_drm_panel_alloc(ldev, size, offset, funcs,
	    connector_type);
	return IS_ERR(container) ? NULL : container;
}

#endif	/* _DRM_DRM_BSDDEV_H_ */
