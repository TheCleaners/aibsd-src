/*	$NetBSD: drm_sysfs.h,v 1.1 2021/12/19 10:35:52 riastradh Exp $	*/

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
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

#ifndef _DRM_DRM_SYSFS_H_
#define	_DRM_DRM_SYSFS_H_

/*
 * BSD replacement for Linux's drm_sysfs.h (GPL-2.0): the same API,
 * declared from how DRM core uses it.  NetBSD has no sysfs or udev, so
 * the events go nowhere for now (a devmon/drvctl event would be the
 * NetBSD counterpart).  See drm/drm_sysfs.c.
 */

#include <linux/device_netbsd.h>
struct device;
struct drm_connector;
struct drm_device;
struct drm_property;

int	drm_class_device_register(struct device *);
void	drm_class_device_unregister(struct device *);

void	drm_sysfs_hotplug_event(struct drm_device *);
void	drm_sysfs_connector_hotplug_event(struct drm_connector *);
void	drm_sysfs_connector_property_event(struct drm_connector *,
	    struct drm_property *);

#endif	/* _DRM_DRM_SYSFS_H_ */
