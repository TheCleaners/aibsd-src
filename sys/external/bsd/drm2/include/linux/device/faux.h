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

#ifndef _LINUX_DEVICE_FAUX_H_
#define _LINUX_DEVICE_FAUX_H_

/*
 * Faux devices: a device with no hardware behind it, for a driver that
 * only needs something to hang a DRM device (vgem, vkms) or firmware
 * on.  Linux puts them on a bus of their own with one driver that
 * always matches; here creating one is just registering a Linux
 * device, with the optional probe and remove callbacks run as Linux
 * runs them.  See linux_faux.c.
 */

#include <linux/device.h>

struct faux_device {
	struct device	dev;
};

struct faux_device_ops {
	int	(*probe)(struct faux_device *);
	void	(*remove)(struct faux_device *);
};

#define	to_faux_device(d)	container_of(d, struct faux_device, dev)

#define	faux_device_create		linux_faux_device_create
#define	faux_device_create_with_groups	linux_faux_device_create_with_groups
#define	faux_device_destroy		linux_faux_device_destroy

struct faux_device *faux_device_create(const char *, struct device *,
	    const struct faux_device_ops *);
struct faux_device *faux_device_create_with_groups(const char *,
	    struct device *, const struct faux_device_ops *,
	    const struct attribute_group **);
void	faux_device_destroy(struct faux_device *);

static inline void *
faux_device_get_drvdata(const struct faux_device *fdev)
{
	return dev_get_drvdata(&fdev->dev);
}

static inline void
faux_device_set_drvdata(struct faux_device *fdev, void *data)
{
	dev_set_drvdata(&fdev->dev, data);
}

#endif	/* _LINUX_DEVICE_FAUX_H_ */
