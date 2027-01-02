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

/*
 * The wscons console client (console=wscons): a DRM client of its own,
 * in place of DRM's fbdev emulation, that keeps a dumb buffer on the
 * display and attaches a drmfb -- a genfb with vcons screens -- drawing
 * into it.  Linux's fbdev layer is not in the console's path.
 *
 * DRM calls the client's hotplug function once when it registers and
 * again whenever outputs change (a monitor plugged in, a VM window
 * resized).  Each time the client probes the outputs and lays its
 * buffer out on them:
 *
 *  - Mode: what DRM picks for a console -- the connector's video=
 *    option (drm_module.c), else, on the firmware's console display,
 *    the firmware's mode (efiboot's `gop'), else the preferred mode.
 *  - Size: the buffer covers the largest mode; the console shows the
 *    part every output displays (the smallest).  With console_follow
 *    (hw.drm2.console_follow), a change of size makes a new buffer and
 *    the console moves to it (drmfb_retarget: the screens re-lay out,
 *    their terminals get SIGWINCH).  Without it the console keeps its
 *    first size, as Linux's fbcon does, and later modes are kept
 *    within it.
 *  - Runtime mode: a write to hw.drm2.video (sysctl) reaches every
 *    console client (drm_console_video_changed); each re-reads the
 *    connectors' video= options and lays itself out again, following
 *    the new size whatever console_follow says -- the user asked.
 *  - Damage: what the console draws is flushed to the display
 *    (drm_client_buffer_flush: dirty framebuffers, e.g. virtio-gpu
 *    transfers) from a work item, since the console draws in contexts
 *    that cannot sleep.
 *
 * While a DRM master (X, a compositor) holds the display, commits are
 * refused (drm_client_modeset_commit: -EBUSY); DRM calls restore when it
 * lets go, and the client shows its buffer again.
 *
 * DRM's drm_client_setup knows two clients, "fbdev" and "log"; this
 * file provides drm_log_register (Linux's drm_log.c is not built), and
 * drm_module.c maps console=wscons to "log".
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/systm.h>

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>

#include <drm/drm_client.h>
#include <drm/drm_connector.h>
#include <drm/drm_device.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_modes.h>
#include <drm/drm_print.h>
#include <drm/drm_rect.h>
#include <drm/drmfb.h>

#include <video/cmdline.h>

void	drm_log_register(struct drm_device *);

static bool console_follow;	/* hw.drm2.console_follow */
module_param(console_follow, bool, 0644);
MODULE_PARM_DESC(console_follow,
    "The wscons console follows output size changes (default: no)");

struct drm_console {
	struct drm_client_dev	client;
	struct mutex		lock;		/* setup, hotplug, teardown */
	struct drm_client_buffer *buffer;	/* on the display */
	struct iosys_map	map;
	u32			width, height;	/* console's part of it */
	void			*drmfb;		/* device_t, or NULL */
	bool			gone;		/* unregistered */
	struct list_head	entry;		/* drm_consoles */
	struct work_struct	video_work;	/* hw.drm2.video written */

	/* What the console drew since the last flush.  */
	spinlock_t		damage_lock;
	struct drm_rect		damage;
	bool			damaged;
	struct work_struct	damage_work;
};

/* Every console client, for hw.drm2.video writes.  */
static struct mutex drm_consoles_lock;
static struct list_head drm_consoles;

static struct drm_console *
drm_console(struct drm_client_dev *client)
{

	return container_of(client, struct drm_console, client);
}

/* drmfb callbacks */

static void
drm_console_damage(void *cookie, int x, int y, int w, int h)
{
	struct drm_console *dc = cookie;
	unsigned long flags;

	spin_lock_irqsave(&dc->damage_lock, flags);
	if (dc->damaged) {
		dc->damage.x1 = MIN(dc->damage.x1, x);
		dc->damage.y1 = MIN(dc->damage.y1, y);
		dc->damage.x2 = MAX(dc->damage.x2, x + w);
		dc->damage.y2 = MAX(dc->damage.y2, y + h);
	} else {
		dc->damage = DRM_RECT_INIT(x, y, w, h);
		dc->damaged = true;
	}
	spin_unlock_irqrestore(&dc->damage_lock, flags);
	schedule_work(&dc->damage_work);
}

static void
drm_console_damage_work(struct work_struct *work)
{
	struct drm_console *dc = container_of(work, struct drm_console,
	    damage_work);
	struct drm_client_buffer *buffer;
	struct drm_rect rect;
	unsigned long flags;

	spin_lock_irqsave(&dc->damage_lock, flags);
	rect = dc->damage;
	buffer = dc->damaged ? dc->buffer : NULL;
	dc->damaged = false;
	spin_unlock_irqrestore(&dc->damage_lock, flags);

	/*
	 * The buffer stays while this runs: a new one replaces it under
	 * damage_lock, and the old one is deleted after flush_work.
	 */
	if (buffer != NULL)
		(void)drm_client_buffer_flush(buffer, &rect);
}

static void
drm_console_blank(void *cookie, bool on)
{
	struct drm_console *dc = cookie;

	drm_client_modeset_dpms(&dc->client,
	    on ? DRM_MODE_DPMS_ON : DRM_MODE_DPMS_OFF);
}

static void
drm_console_restore(void *cookie)
{
	struct drm_console *dc = cookie;

	(void)drm_client_modeset_commit(&dc->client);
}

static void
drm_console_flush(void *cookie)
{
	struct drm_console *const dc = cookie;

	flush_work(&dc->damage_work);
}

static const struct drmfb_ops drm_console_drmfb_ops = {
	.dfo_damage = drm_console_damage,
	.dfo_blank = drm_console_blank,
	.dfo_restore = drm_console_restore,
	.dfo_flush = drm_console_flush,
};

/* Setup */

/*
 * The firmware console's mode, if this device had it: x86 MD code gives
 * the console's display function its framebuffer's size (properties
 * width, height), and the aperture handover keeps them with is_console.
 */
static bool
drm_console_firmware_mode(struct drm_device *dev, uint32_t *w, uint32_t *h)
{
	device_t d;
	int depth;

	if (dev->dev == NULL)
		return false;
	for (d = dev->dev->bsddev, depth = 0; d != NULL && depth < 3;
	     d = device_parent(d), depth++) {
		if (!device_getprop_bool(d, "is_console"))
			continue;
		if (device_getprop_uint32(d, "width", w) &&
		    device_getprop_uint32(d, "height", h) && *w && *h)
			return true;
	}
	return false;
}

/*
 * No video= option for a connector: on the firmware's console display,
 * ask for the firmware's mode -- what efiboot's `gop' chose -- if the
 * connector offers it.  DRM then picks it as it would a video= mode.
 */
static bool
drm_console_use_firmware_mode(struct drm_console *dc)
{
	struct drm_device *dev = dc->client.dev;
	struct drm_connector_list_iter iter;
	struct drm_connector *connector;
	struct drm_display_mode *mode;
	uint32_t w, h;
	bool set = false;

	if (!drm_console_firmware_mode(dev, &w, &h))
		return false;

	mutex_lock(&dev->mode_config.mutex);
	drm_connector_list_iter_begin(dev, &iter);
	drm_client_for_each_connector_iter(connector, &iter) {
		struct drm_cmdline_mode *cm = &connector->cmdline_mode;
		bool offered = false;

		if (cm->specified)
			continue;
		list_for_each_entry(mode, &connector->modes, head) {
			if (mode->hdisplay == w && mode->vdisplay == h) {
				offered = true;
				break;
			}
		}
		if (!offered)
			continue;
		memset(cm, 0, sizeof(*cm));
		cm->specified = true;
		cm->xres = w;
		cm->yres = h;
		set = true;
	}
	drm_connector_list_iter_end(&iter);
	mutex_unlock(&dev->mode_config.mutex);
	return set;
}

/*
 * The modes DRM chose: the buffer must hold the largest, the console
 * fits the smallest.  False if no output is on.
 */
static bool
drm_console_sizes(struct drm_console *dc, u32 *bw, u32 *bh, u32 *cw,
    u32 *ch)
{
	struct drm_client_dev *client = &dc->client;
	struct drm_mode_set *ms;
	bool any = false;

	*bw = *bh = 0;
	*cw = *ch = UINT32_MAX;
	mutex_lock(&client->modeset_mutex);
	drm_client_for_each_modeset(ms, client) {
		if (ms->mode == NULL)
			continue;
		*bw = MAX(*bw, (u32)ms->mode->hdisplay);
		*bh = MAX(*bh, (u32)ms->mode->vdisplay);
		*cw = MIN(*cw, (u32)ms->mode->hdisplay);
		*ch = MIN(*ch, (u32)ms->mode->vdisplay);
		any = true;
	}
	mutex_unlock(&client->modeset_mutex);
	return any;
}

static void
drm_console_set_fb(struct drm_console *dc, struct drm_client_buffer *buffer)
{
	struct drm_client_dev *client = &dc->client;
	struct drm_mode_set *ms;

	mutex_lock(&client->modeset_mutex);
	drm_client_for_each_modeset(ms, client) {
		if (ms->mode != NULL)
			ms->fb = buffer->fb;
	}
	mutex_unlock(&client->modeset_mutex);
}

static int
drm_console_attach(struct drm_console *dc)
{
	struct drm_device *dev = dc->client.dev;
	struct drmfb_attach_args dfa;
	device_t parent;

	if (dev->dev == NULL || (parent = dev->dev->bsddev) == NULL)
		return -ENODEV;

	memset(&dfa, 0, sizeof(dfa));
	dfa.dfa_dev = dev;
	dfa.dfa_ops = &drm_console_drmfb_ops;
	dfa.dfa_cookie = dc;
	dfa.dfa_vaddr = dc->map.is_iomem ? (void *)dc->map.vaddr_iomem :
	    dc->map.vaddr;
	dfa.dfa_width = dc->width;
	dfa.dfa_height = dc->height;
	dfa.dfa_stride = dc->buffer->fb->pitches[0];
	dfa.dfa_depth = 32;		/* XRGB8888 */
	dfa.dfa_bgr = false;
	dfa.dfa_iomem = dc->map.is_iomem;
	dfa.dfa_self = &dc->drmfb;

	KERNEL_LOCK(1, NULL);
	(void)config_found(parent, &dfa, NULL, CFARGS(.iattr = "drmfbbus"));
	KERNEL_UNLOCK_ONE(NULL);

	return dc->drmfb != NULL ? 0 : -ENODEV;
}

/*
 * Lay the console out on the outputs: probe, get a buffer of the right
 * size (a new one the first time, or when following a change), show it,
 * and attach or retarget the drmfb.  follow: take a new size (else keep
 * within the current buffer).
 */
static int
drm_console_setup(struct drm_console *dc, bool follow)
{
	struct drm_client_dev *client = &dc->client;
	struct drm_client_buffer *buffer, *old = NULL;
	struct iosys_map map;
	unsigned long flags;
	u32 bw, bh, cw, ch, limw = 0, limh = 0;
	bool fresh;
	int ret;

	/* Not following: later modes stay within the console's buffer. */
	if (dc->buffer != NULL && !follow) {
		limw = dc->buffer->fb->width;
		limh = dc->buffer->fb->height;
	}
	ret = drm_client_modeset_probe(client, limw, limh);
	if (ret)
		return ret;
	if (drm_console_use_firmware_mode(dc)) {
		ret = drm_client_modeset_probe(client, limw, limh);
		if (ret)
			return ret;
	}
	if (!drm_console_sizes(dc, &bw, &bh, &cw, &ch))
		return 0;		/* nothing on: keep what we have */

	fresh = dc->buffer == NULL ||
	    bw > dc->buffer->fb->width || bh > dc->buffer->fb->height ||
	    (follow && (cw != dc->width || ch != dc->height));
	if (!fresh) {
		drm_console_set_fb(dc, dc->buffer);
		ret = drm_client_modeset_commit(client);
		return ret == -EBUSY ? 0 : ret;
	}

	buffer = drm_client_buffer_create_dumb(client, bw, bh,
	    DRM_FORMAT_XRGB8888);
	if (IS_ERR(buffer))
		return PTR_ERR(buffer);
	ret = drm_client_buffer_vmap(buffer, &map);
	if (ret) {
		drm_client_buffer_delete(buffer);
		return ret;
	}
	iosys_map_memset(&map, 0, 0, (size_t)buffer->fb->pitches[0] * bh);

	drm_console_set_fb(dc, buffer);
	ret = drm_client_modeset_commit(client);
	if (ret && ret != -EBUSY) {	/* -EBUSY: a master has it */
		drm_client_buffer_delete(buffer);
		return ret;
	}

	if (dc->drmfb == NULL) {
		dc->buffer = buffer;
		dc->map = map;
		dc->width = cw;
		dc->height = ch;
		ret = drm_console_attach(dc);
		if (ret == -ENODEV)	/* no NetBSD device (vkms, vgem) */
			drm_dbg_kms(client->dev, "no console: no device\n");
		else if (ret)
			drm_warn(client->dev, "no console: %d\n", ret);
		return 0;
	}

	ret = -drmfb_retarget(dc->drmfb,
	    map.is_iomem ? (void *)map.vaddr_iomem : map.vaddr, cw, ch,
	    buffer->fb->pitches[0]);
	if (ret) {
		/* The console stays on the old buffer.  */
		drm_console_set_fb(dc, dc->buffer);
		(void)drm_client_modeset_commit(client);
		drm_client_buffer_delete(buffer);
		return ret;
	}
	spin_lock_irqsave(&dc->damage_lock, flags);
	old = dc->buffer;
	dc->buffer = buffer;
	dc->map = map;
	spin_unlock_irqrestore(&dc->damage_lock, flags);
	dc->width = cw;
	dc->height = ch;
	flush_work(&dc->damage_work);
	drm_client_buffer_delete(old);
	drm_info(client->dev, "console %ux%u\n", cw, ch);
	return 0;
}

/*
 * hw.drm2.video changed: each connector's video= option again, as
 * drm_connector_get_cmdline_mode read it at setup (modes only; a
 * forced state or panel orientation is not undone at run time).  No
 * option clears the mode, and the firmware's mode applies again.
 */
static void
drm_console_reread_video(struct drm_console *dc)
{
	struct drm_device *dev = dc->client.dev;
	struct drm_connector_list_iter iter;
	struct drm_connector *connector;

	mutex_lock(&dev->mode_config.mutex);
	drm_connector_list_iter_begin(dev, &iter);
	drm_for_each_connector_iter(connector, &iter) {
		struct drm_cmdline_mode *cm = &connector->cmdline_mode;
		const char *option = video_get_options(connector->name);

		memset(cm, 0, sizeof(*cm));
		if (option != NULL &&
		    !drm_mode_parse_command_line_for_connector(option,
			connector, cm)) {
			drm_warn(dev, "%s: bad video= option `%s'\n",
			    connector->name, option);
			memset(cm, 0, sizeof(*cm));
		}
	}
	drm_connector_list_iter_end(&iter);
	mutex_unlock(&dev->mode_config.mutex);
}

static void
drm_console_video_work(struct work_struct *work)
{
	struct drm_console *dc = container_of(work, struct drm_console,
	    video_work);
	int ret = 0;

	mutex_lock(&dc->lock);
	if (!dc->gone) {
		drm_console_reread_video(dc);
		ret = drm_console_setup(dc, true);
	}
	mutex_unlock(&dc->lock);
	if (ret)
		drm_warn(dc->client.dev, "console: new mode: %d\n", ret);
}

/*
 * drm_console_video_changed()
 *
 *	hw.drm2.video was written: every console client takes the new
 *	modes, from a work item (the writer holds the sysctl lock).
 */
void
drm_console_video_changed(void)
{
	struct drm_console *dc;

	mutex_lock(&drm_consoles_lock);
	list_for_each_entry(dc, &drm_consoles, entry)
		schedule_work(&dc->video_work);
	mutex_unlock(&drm_consoles_lock);
}

/* Client functions */

static int
drm_console_hotplug(struct drm_client_dev *client)
{
	struct drm_console *dc = drm_console(client);
	int ret;

	mutex_lock(&dc->lock);
	ret = dc->gone ? 0 : drm_console_setup(dc, console_follow);
	mutex_unlock(&dc->lock);
	if (ret)
		drm_dbg_kms(client->dev, "console setup: %d\n", ret);
	return 0;
}

static int
drm_console_client_restore(struct drm_client_dev *client, bool force)
{

	return force ? drm_client_modeset_commit_locked(client) :
	    drm_client_modeset_commit(client);
}

static int
drm_console_resume(struct drm_client_dev *client)
{

	(void)drm_client_modeset_commit(client);
	return 0;
}

static void
drm_console_unregister(struct drm_client_dev *client)
{
	struct drm_console *dc = drm_console(client);

	mutex_lock(&drm_consoles_lock);
	list_del(&dc->entry);
	mutex_unlock(&drm_consoles_lock);
	cancel_work_sync(&dc->video_work);

	mutex_lock(&dc->lock);
	dc->gone = true;
	if (dc->drmfb != NULL) {
		KERNEL_LOCK(1, NULL);
		(void)config_detach(dc->drmfb, DETACH_FORCE);
		KERNEL_UNLOCK_ONE(NULL);
	}
	cancel_work_sync(&dc->damage_work);
	drm_client_buffer_delete(dc->buffer);
	dc->buffer = NULL;
	mutex_unlock(&dc->lock);
	drm_client_release(client);
}

static void
drm_console_free(struct drm_client_dev *client)
{
	struct drm_console *dc = drm_console(client);

	spin_lock_destroy(&dc->damage_lock);
	mutex_destroy(&dc->lock);
	kfree(dc);
}

static const struct drm_client_funcs drm_console_funcs = {
	.owner		= THIS_MODULE,
	.free		= drm_console_free,
	.unregister	= drm_console_unregister,
	.restore	= drm_console_client_restore,
	.hotplug	= drm_console_hotplug,
	.resume		= drm_console_resume,
};

/*
 * drm_log_register(dev)
 *
 *	DRM's "log" client slot (drm_client_setup), console=wscons: set up
 *	the wscons console client on dev.
 */
void
drm_log_register(struct drm_device *dev)
{
	struct drm_console *dc;
	int ret;

	dc = kzalloc(sizeof(*dc), GFP_KERNEL);
	if (dc == NULL) {
		drm_warn(dev, "no memory for the console client\n");
		return;
	}
	mutex_init(&dc->lock);
	spin_lock_init(&dc->damage_lock);
	INIT_WORK(&dc->damage_work, drm_console_damage_work);
	INIT_WORK(&dc->video_work, drm_console_video_work);

	ret = drm_client_init(dev, &dc->client, "wscons", &drm_console_funcs);
	if (ret) {
		drm_warn(dev, "console client: %d\n", ret);
		spin_lock_destroy(&dc->damage_lock);
		mutex_destroy(&dc->lock);
		kfree(dc);
		return;
	}
	mutex_lock(&drm_consoles_lock);
	list_add_tail(&dc->entry, &drm_consoles);
	mutex_unlock(&drm_consoles_lock);
	drm_client_register(&dc->client);	/* calls hotplug: setup */
}

static int __init
drm_console_init(void)
{

	mutex_init(&drm_consoles_lock);
	INIT_LIST_HEAD(&drm_consoles);
	return 0;
}
module_init(drm_console_init);

static void __exit
drm_console_exit(void)
{

	KASSERT(list_empty(&drm_consoles));
	mutex_destroy(&drm_consoles_lock);
}
module_exit(drm_console_exit);
