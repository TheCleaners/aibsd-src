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
 * Planes composed by the display engine: an overlay plane blended over
 * the primary (per-pixel and plane alpha), scaled when the plane can
 * scale, and moved every vertical blank; and the cursor plane.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <err.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drmctl.h"
#include "drm_fourcc.h"

#define	PLANE_OVERLAY	0	/* the "type" property's values */
#define	PLANE_PRIMARY	1
#define	PLANE_CURSOR	2

struct planeinfo {
	struct drmobj	obj;
	uint32_t	index;
	bool		argb;		/* takes ARGB8888 */
};

/* An overlay plane the display's CRTC can use; -1 if there is none.  */
static int
find_overlay(const struct display *dp, struct planeinfo *pl)
{
	struct drm_mode_get_plane gp;
	uint32_t i, j, prop, *formats;
	uint64_t type;
	int idx = drm_crtc_index(&dev, dp->crtc);

	for (i = 0; i < dev.nplanes; i++) {
		memset(pl, 0, sizeof(*pl));
		pl->obj.id = dev.planes[i];
		pl->obj.type = DRM_MODE_OBJECT_PLANE;
		snprintf(pl->obj.name, sizeof(pl->obj.name), "plane%u", i);
		pl->index = i;
		if (drm_find_prop(&dev, &pl->obj, "type", &prop, &type) ==
		    -1 || type != PLANE_OVERLAY)
			continue;
		memset(&gp, 0, sizeof(gp));
		gp.plane_id = dev.planes[i];
		drm_ioctl(&dev, DRM_IOCTL_MODE_GETPLANE, &gp, "GETPLANE");
		if (idx < 0 || (gp.possible_crtcs & (1u << idx)) == 0 ||
		    gp.crtc_id != 0)
			continue;
		if ((formats = calloc(gp.count_format_types + 1, 4)) == NULL)
			err(EXIT_FAILURE, "calloc");
		gp.format_type_ptr = (uintptr_t)formats;
		drm_ioctl(&dev, DRM_IOCTL_MODE_GETPLANE, &gp, "GETPLANE");
		for (j = 0; j < gp.count_format_types; j++)
			if (formats[j] == DRM_FORMAT_ARGB8888)
				pl->argb = true;
		free(formats);
		return 0;
	}
	return -1;
}

static int
set_plane(const struct display *dp, const struct planeinfo *pl,
    const struct fb *f, int32_t x, int32_t y, uint32_t w, uint32_t h)
{
	struct drm_mode_set_plane sp;

	memset(&sp, 0, sizeof(sp));
	sp.plane_id = pl->obj.id;
	sp.crtc_id = f != NULL ? dp->crtc : 0;
	sp.fb_id = f != NULL ? f->id : 0;
	sp.crtc_x = x;
	sp.crtc_y = y;
	sp.crtc_w = w;
	sp.crtc_h = h;
	if (f != NULL) {
		sp.src_w = f->width << 16;	/* 16.16 fixed point */
		sp.src_h = f->height << 16;
	}
	return drm_ioctl_try(&dev, DRM_IOCTL_MODE_SETPLANE, &sp);
}

/*
 * Per-pixel alpha, fading from opaque at the left to a quarter at the
 * right, premultiplied as the default blend mode expects.  XRGB
 * buffers keep their pixels; the plane's alpha property alone blends.
 */
static void
fade_alpha(struct fb *f, bool argb)
{
	uint32_t x, y, a, c;

	for (y = 0; y < f->height; y++)
		for (x = 0; x < f->width; x++) {
			uint32_t *p = &f->shadow[y * f->width + x];

			if (!argb) {
				*p |= 0xff000000u;
				continue;
			}
			a = 255 - (x * 192) / (f->width ? f->width : 1);
			c = *p;
			*p = a << 24 |
			    (((c >> 16) & 0xff) * a / 255) << 16 |
			    (((c >> 8) & 0xff) * a / 255) << 8 |
			    ((c & 0xff) * a / 255);
		}
	fb_flush(f);
}

/*
 * overlay [pattern]: a pattern on the primary plane, a grid on an
 * overlay plane bouncing over it.
 */
int
cmd_overlay(int argc, char **argv)
{
	const char *pattern = argc > 1 ? argv[1] : "flag";
	const struct drm_mode_modeinfo *m;
	struct display dp;
	struct planeinfo pl;
	struct fb f, o;
	uint32_t alpha_prop = 0, ow, oh, dw, dh;
	uint64_t old_alpha = 0;
	bool scaled = true, have_alpha;
	int32_t x, y, vx, vy;
	int moves = 0, failures = 0, nowait = 0, secs;
	double t0, t1;

	check_pattern(pattern);
	m = target_mode(target_conn(opt_conn));
	display_open(&dp, target_conn(opt_conn));
	if (find_overlay(&dp, &pl) == -1)
		errx(EXIT_FAILURE, "%s: no free overlay plane for crtc%d",
		    dev.path, drm_crtc_index(&dev, dp.crtc));

	fb_create(&f, m->hdisplay, m->vdisplay);
	fb_draw(&f, pattern, dp.conn, 0);
	fb_info(&f, &dp, m, "overlay");
	if (display_set(&dp, m, f.id) == -1)
		err(EXIT_FAILURE, "%s: setting mode", dp.conn->name);

	/* A third of the screen, from a buffer half that: 2x scaling.  */
	dw = m->hdisplay / 3;
	dh = m->vdisplay / 3;
	ow = dw / 2;
	oh = dh / 2;
	fb_create_format(&o, ow, oh, pl.argb ? DRM_FORMAT_ARGB8888 :
	    DRM_FORMAT_XRGB8888);
	fb_draw(&o, "grid", dp.conn, 0);
	fade_alpha(&o, pl.argb);

	have_alpha = drm_find_prop(&dev, &pl.obj, "alpha", &alpha_prop,
	    &old_alpha) == 0;
	if (have_alpha &&
	    drm_set_prop_id(&dev, &pl.obj, alpha_prop, 0xc000) == -1)
		have_alpha = false;

	x = 0;
	y = 0;
	if (set_plane(&dp, &pl, &o, x, y, dw, dh) == -1) {
		/* No scaling on this plane: show the buffer as it is.  */
		scaled = false;
		dw = ow;
		dh = oh;
		if (set_plane(&dp, &pl, &o, x, y, dw, dh) == -1)
			err(EXIT_FAILURE, "%s: SETPLANE", pl.obj.name);
	}
	printf("%s: %s over %s, %ux%u %s %ux%u, %s alpha%s; %s\n",
	    dp.conn->name, pl.obj.name, pattern, ow, oh,
	    scaled ? "scaled to" : "unscaled at", dw, dh,
	    pl.argb ? "per-pixel" : "no per-pixel",
	    have_alpha ? " and plane alpha 75%" : ", no plane alpha",
	    opt_time < 0 ? "interrupt to end" : "timed");
	fflush(stdout);

	/* Bounce, one step per vertical blank.  */
	vx = (int32_t)(m->hdisplay / 240) + 1;
	vy = (int32_t)(m->vdisplay / 240) + 1;
	secs = opt_time < 0 ? 0 : opt_time;
	t0 = now();
	while (!interrupted && (opt_time < 0 || now() - t0 < secs)) {
		if (wait_vblank(&dp) == -1)
			nowait++;
		x += vx;
		y += vy;
		if (x < 0 || x + (int32_t)dw > (int32_t)m->hdisplay) {
			vx = -vx;
			x += 2 * vx;
		}
		if (y < 0 || y + (int32_t)dh > (int32_t)m->vdisplay) {
			vy = -vy;
			y += 2 * vy;
		}
		if (set_plane(&dp, &pl, &o, x, y, dw, dh) == -1)
			failures++;
		else
			moves++;
	}
	t1 = now();
	printf("%d moves in %.2f s = %.2f per second, %d refused, %d "
	    "vblank waits failed\n", moves, t1 - t0,
	    t1 > t0 ? moves / (t1 - t0) : 0.0, failures, nowait);

	(void)set_plane(&dp, &pl, NULL, 0, 0, 0, 0);
	if (have_alpha)
		(void)drm_set_prop_id(&dev, &pl.obj, alpha_prop, old_alpha);
	display_close(&dp);
	fb_destroy(&o);
	fb_destroy(&f);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

/* A crosshair in a ring, on transparency (premultiplied ARGB).  */
static void
cursor_image(struct fb *c)
{
	uint32_t x, y, w = c->width, h = c->height;
	double cx = (w - 1) / 2.0, cy = (h - 1) / 2.0, r, d;

	r = (w < h ? w : h) / 2.0 - 2;
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			uint32_t *p = &c->shadow[y * w + x];

			d = hypot(x - cx, y - cy);
			*p = 0;
			if (fabs(d - r) < 1.5 || fabs(d - r / 2) < 1)
				*p = 0xffffff00u;	/* yellow */
			if ((fabs(x - cx) < 1 || fabs(y - cy) < 1) && d < r)
				*p = 0xffffffffu;
			if (fabs(d - r) < 0.5)
				*p = 0xff000000u;	/* dark edge */
		}
	fb_flush(c);
}

/*
 * cursor [pattern]: the hardware cursor, moving along a Lissajous
 * curve one step per vertical blank.
 */
int
cmd_cursor(int argc, char **argv)
{
	const char *pattern = argc > 1 ? argv[1] : "grid";
	const struct drm_mode_modeinfo *m;
	struct drm_get_cap cap;
	struct drm_mode_cursor cu;
	struct display dp;
	struct fb f, c;
	uint32_t cw = 64, ch = 64;
	int moves = 0, failures = 0, nowait = 0, secs;
	double t0, t1, t = 0;

	check_pattern(pattern);
	m = target_mode(target_conn(opt_conn));
	display_open(&dp, target_conn(opt_conn));

	memset(&cap, 0, sizeof(cap));
	cap.capability = DRM_CAP_CURSOR_WIDTH;
	if (drm_ioctl_try(&dev, DRM_IOCTL_GET_CAP, &cap) == 0 && cap.value)
		cw = (uint32_t)cap.value;
	cap.capability = DRM_CAP_CURSOR_HEIGHT;
	if (drm_ioctl_try(&dev, DRM_IOCTL_GET_CAP, &cap) == 0 && cap.value)
		ch = (uint32_t)cap.value;

	fb_create(&f, m->hdisplay, m->vdisplay);
	fb_draw(&f, pattern, dp.conn, 0);
	fb_info(&f, &dp, m, "cursor");
	if (display_set(&dp, m, f.id) == -1)
		err(EXIT_FAILURE, "%s: setting mode", dp.conn->name);
	fb_create_format(&c, cw, ch, DRM_FORMAT_ARGB8888);
	cursor_image(&c);

	memset(&cu, 0, sizeof(cu));
	cu.flags = DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE;
	cu.crtc_id = dp.crtc;
	cu.x = (int32_t)(m->hdisplay - cw) / 2;
	cu.y = (int32_t)(m->vdisplay - ch) / 2;
	cu.width = cw;
	cu.height = ch;
	cu.handle = c.handle;
	if (drm_ioctl_try(&dev, DRM_IOCTL_MODE_CURSOR, &cu) == -1)
		err(EXIT_FAILURE, "%s: CURSOR", dp.conn->name);
	printf("%s: %ux%u cursor over %s; %s\n", dp.conn->name, cw, ch,
	    pattern, opt_time < 0 ? "interrupt to end" : "timed");
	fflush(stdout);

	secs = opt_time < 0 ? 0 : opt_time;
	t0 = now();
	while (!interrupted && (opt_time < 0 || now() - t0 < secs)) {
		if (wait_vblank(&dp) == -1)
			nowait++;
		t += 0.02;
		memset(&cu, 0, sizeof(cu));
		cu.flags = DRM_MODE_CURSOR_MOVE;
		cu.crtc_id = dp.crtc;
		/* Partly off the edges too: cursors may hang over them.  */
		cu.x = (int32_t)(m->hdisplay / 2.0 +
		    (m->hdisplay / 2.0 + cw / 3.0) * sin(1.3 * t)) -
		    (int32_t)cw / 2;
		cu.y = (int32_t)(m->vdisplay / 2.0 +
		    (m->vdisplay / 2.0 + ch / 3.0) * sin(1.7 * t)) -
		    (int32_t)ch / 2;
		if (drm_ioctl_try(&dev, DRM_IOCTL_MODE_CURSOR, &cu) == -1)
			failures++;
		else
			moves++;
	}
	t1 = now();
	printf("%d moves in %.2f s = %.2f per second, %d refused, %d "
	    "vblank waits failed\n", moves, t1 - t0,
	    t1 > t0 ? moves / (t1 - t0) : 0.0, failures, nowait);

	memset(&cu, 0, sizeof(cu));
	cu.flags = DRM_MODE_CURSOR_BO;
	cu.crtc_id = dp.crtc;
	(void)drm_ioctl_try(&dev, DRM_IOCTL_MODE_CURSOR, &cu);
	display_close(&dp);
	fb_destroy(&c);
	fb_destroy(&f);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
