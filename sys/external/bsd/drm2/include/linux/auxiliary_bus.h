/*	$NetBSD$	*/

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

#ifndef _LINUX_AUXILIARY_BUS_H_
#define _LINUX_AUXILIARY_BUS_H_

/*
 * The auxiliary bus: a driver registers devices that stand for parts
 * of its own device, for other drivers to bind to.  The registering
 * driver owns the memory, which its dev.release frees.  See
 * linux_auxiliary.c.
 */

#include <linux/device.h>
#include <linux/mod_devicetable.h>

struct auxiliary_device {
	struct device	dev;
	const char	*name;
	uint32_t	id;
};

void	linux_auxiliary_init(void);
void	linux_auxiliary_fini(void);

#define	to_auxiliary_dev(d)	container_of(d, struct auxiliary_device, dev)

#define	auxiliary_device_init		linux_auxiliary_device_init
#define	__auxiliary_device_add		linux_auxiliary_device_add

int	auxiliary_device_init(struct auxiliary_device *);
int	__auxiliary_device_add(struct auxiliary_device *, const char *);
#define	auxiliary_device_add(auxdev)					      \
	__auxiliary_device_add(auxdev, KBUILD_MODNAME)

/* Drop the reference auxiliary_device_init left; dev.release may run.  */
static inline void
auxiliary_device_uninit(struct auxiliary_device *auxdev)
{

	put_device(&auxdev->dev);
}

void	linux_auxiliary_device_delete(struct auxiliary_device *);
#define	auxiliary_device_delete		linux_auxiliary_device_delete

#endif	/* _LINUX_AUXILIARY_BUS_H_ */
