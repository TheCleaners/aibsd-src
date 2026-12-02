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
 * Linux's fbdev registration, for DRM's fbdev emulation: the fb_info
 * gets a NetBSD console, a drmfb device (drmfb.c) attached under the
 * driver's device.  Kept apart from drmfb.c so DRM links in kernels
 * configured without drmfb (no console on DRM displays then).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/fb.h>

#include <drm/drmfb.h>

/* Does dev's driver have the interface attribute drmfbbus?  */
static bool
has_drmfbbus(device_t dev)
{
	const struct cfiattrdata * const *ap;

	ap = device_cfdriver(dev)->cd_attrs;
	if (ap == NULL)
		return false;
	for (; *ap != NULL; ap++) {
		if (strcmp((*ap)->ci_name, "drmfbbus") == 0)
			return true;
	}
	return false;
}

/*
 * register_framebuffer(info)
 *
 *	Attach a drmfb for info under the device it belongs to.  -ENODEV
 *	if none attached (no drmfb configured, or the driver's device
 *	lacks the drmfbbus attribute); DRM then runs without fbdev
 *	emulation, as Linux does without fbdev.
 */
int
register_framebuffer(struct fb_info *info)
{
	struct drmfb_attach_args dfa = { .dfa_info = info };
	device_t parent;

	if (info->device == NULL || (parent = info->device->bsddev) == NULL)
		return -ENODEV;
	if (info->screen_buffer == NULL || !has_drmfbbus(parent))
		return -ENODEV;

	KERNEL_LOCK(1, NULL);
	(void)config_found(parent, &dfa, NULL,
	    CFARGS(.iattr = "drmfbbus"));
	KERNEL_UNLOCK_ONE(NULL);

	return info->nbsd_drmfb != NULL ? 0 : -ENODEV;
}

/*
 * unregister_framebuffer(info)
 *
 *	Detach info's drmfb, if still attached (the driver's device
 *	detaches its children before the driver's remove runs).  A
 *	console display goes too: the kernel console falls back to what
 *	it was before.
 */
void
unregister_framebuffer(struct fb_info *info)
{
	device_t self = info->nbsd_drmfb;

	if (self != NULL) {
		KERNEL_LOCK(1, NULL);
		(void)config_detach(self, DETACH_FORCE);
		KERNEL_UNLOCK_ONE(NULL);
	}

	/*
	 * The registration was the last reference (there is no /dev/fb
	 * to hold others): on Linux its release calls fb_destroy, which
	 * is where DRM's fbdev emulation frees its buffer and client.
	 * info is gone afterwards.
	 */
	if (info->fbops != NULL && info->fbops->fb_destroy != NULL)
		(*info->fbops->fb_destroy)(info);
}
