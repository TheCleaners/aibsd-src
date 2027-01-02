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

#include <dev/wsfb/genfbvar.h>

#include <linux/backlight.h>
#include <linux/device.h>
#include <linux/fb.h>

#include <drm/drm_client.h>
#include <drm/drm_fb_helper.h>
#include <drm/drm_print.h>
#include <drm/drmfb.h>

/*
 * The console drew: tell the driver, which copies the fbdev helper's
 * shadow to the display, or, if the drawing went straight to memory the
 * display reads, still has to be told (i915: a compressed or
 * self-refreshing display does not look at the memory by itself).
 */
static void
drm_fbdev_netbsd_damage(void *cookie, int x, int y, int w, int h)
{
	struct fb_info *const info = cookie;
	struct drm_fb_helper *const fb_helper = info->par;

	if (fb_helper->funcs == NULL || fb_helper->funcs->fb_dirty == NULL)
		return;		/* the drawing is all there is to do */
	if (info->state != FBINFO_STATE_RUNNING) {
		/* The GPU is suspended: the shadow keeps it, shown on resume. */
		info->nbsd_damaged = true;
		return;
	}
	w = MIN(w, (int)info->var.xres - x);
	h = MIN(h, (int)info->var.yres - y);
	if (w > 0 && h > 0)
		drm_fb_helper_damage_area(info, x, y, w, h);
}

static void
drm_fbdev_netbsd_blank(void *cookie, bool on)
{
	struct fb_info *const info = cookie;
	struct drm_fb_helper *const fb_helper = info->par;

	mutex_lock(&fb_helper->lock);
	drm_client_modeset_dpms(&fb_helper->client,
	    on ? DRM_MODE_DPMS_ON : DRM_MODE_DPMS_OFF);
	mutex_unlock(&fb_helper->lock);
}

/* Back to text: put the fbdev mode back, as fbcon does on a VT switch.  */
static void
drm_fbdev_netbsd_restore(void *cookie)
{
	struct fb_info *const info = cookie;

	drm_fb_helper_restore_fbdev_mode_unlocked(info->par, false);
}

static void
drm_fbdev_netbsd_flush(void *cookie)
{
	struct fb_info *const info = cookie;
	struct drm_fb_helper *const fb_helper = info->par;

	flush_work(&fb_helper->damage_work);
}

/* The panel's brightness, through the Linux backlight (linux_backlight.c). */
static int
drm_fbdev_netbsd_brightness_get(void *cookie, int *valp)
{

	return linux_backlight_get(valp);
}

static int
drm_fbdev_netbsd_brightness_set(void *cookie, int val)
{

	return linux_backlight_set(val);
}

static int
drm_fbdev_netbsd_brightness_step(void *cookie, int delta)
{

	return linux_backlight_step(delta);
}

static const struct genfb_parameter_callback drm_fbdev_netbsd_brightness = {
	.gpc_get_parameter = drm_fbdev_netbsd_brightness_get,
	.gpc_set_parameter = drm_fbdev_netbsd_brightness_set,
	.gpc_upd_parameter = drm_fbdev_netbsd_brightness_step,
};

static const struct drmfb_ops drm_fbdev_netbsd_ops = {
	.dfo_damage = drm_fbdev_netbsd_damage,
	.dfo_blank = drm_fbdev_netbsd_blank,
	.dfo_restore = drm_fbdev_netbsd_restore,
	.dfo_flush = drm_fbdev_netbsd_flush,
};

/*
 * fb_set_suspend(info, state)
 *
 *	The DRM driver suspends or resumes the GPU behind the console.
 *	While suspended the console keeps drawing into the shadow but
 *	sends nothing to the driver (as fbcon stops drawing in Linux);
 *	on resume, what changed meanwhile is shown at once.
 */
void
fb_set_suspend(struct fb_info *info, int state)
{

	info->state = state ? FBINFO_STATE_SUSPENDED : FBINFO_STATE_RUNNING;
	if (info->state == FBINFO_STATE_RUNNING && info->nbsd_damaged) {
		info->nbsd_damaged = false;
		drm_fbdev_netbsd_damage(info, 0, 0, info->var.xres,
		    info->var.yres);
	}
}

void	drm_log_register(struct drm_device *);

/*
 * console=wscons in a kernel without drmfb: the console client
 * (drm_console.c, built with drmfb) is not there.
 */
__weak void
drm_log_register(struct drm_device *dev)
{

	drm_warn(dev, "console=wscons: no drmfb in this kernel\n");
}

__weak void
drm_console_video_changed(void)
{
}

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
	struct drm_fb_helper *const fb_helper = info->par;
	struct drmfb_attach_args dfa;
	device_t parent;

	if (info->device == NULL || (parent = info->device->bsddev) == NULL)
		return -ENODEV;
	if (info->screen_buffer == NULL || !has_drmfbbus(parent))
		return -ENODEV;

	memset(&dfa, 0, sizeof(dfa));
	dfa.dfa_dev = fb_helper != NULL ? fb_helper->dev : NULL;
	dfa.dfa_ops = &drm_fbdev_netbsd_ops;
	dfa.dfa_cookie = info;
	dfa.dfa_vaddr = info->screen_buffer;
	dfa.dfa_width = info->var.xres;
	dfa.dfa_height = info->var.yres;
	dfa.dfa_stride = info->fix.line_length;
	dfa.dfa_depth = info->var.bits_per_pixel;
	dfa.dfa_bgr = info->var.bits_per_pixel >= 24 &&
	    info->var.red.offset == 0 && info->var.blue.offset != 0;
	/* The helper's shadow or system memory, else device memory.  */
	dfa.dfa_iomem = (info->flags & FBINFO_VIRTFB) == 0;
	dfa.dfa_self = &info->nbsd_drmfb;
	dfa.dfa_brightness = linux_backlight_present() ?
	    &drm_fbdev_netbsd_brightness : NULL;
	info->nbsd_drmfb = NULL;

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
