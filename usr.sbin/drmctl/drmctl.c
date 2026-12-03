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
 * drmctl: inspect and set up displays through DRM's mode-setting
 * interface.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/mman.h>
#include <sys/time.h>

#include <err.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "drmctl.h"

struct drmdev dev;
const char *opt_conn, *opt_mode;
int opt_time = -1;
bool opt_info;
static bool opt_verbose, opt_raw;

volatile sig_atomic_t interrupted;

__dead static void
usage(void)
{

	fprintf(stderr,
	    "usage: %s [-d device] list [-v]\n"
	    "       %s [-d device] modes [connector]\n"
	    "       %s [-d device] edid [-x] [connector]\n"
	    "       %s [-d device] get object [property]\n"
	    "       %s [-d device] set object property value\n"
	    "       %s [-i] [-d device] [-c connector] [-m mode] [-t secs] show "
	    "[pattern]\n"
	    "       %s [-i] [-d device] [-c connector] [-t secs] cycle "
	    "[pattern]\n"
	    "       %s [-i] [-d device] [-c connector] [-m mode] [-t secs] "
	    "flip\n"
	    "       %s [-d device] [-c connector] [-m mode] [-t secs] color "
	    "preset [pattern]\n"
	    "       %s [-d device] [-c connector] [-m mode] [-t secs] "
	    "overlay [pattern]\n"
	    "       %s [-d device] [-c connector] [-m mode] [-t secs] "
	    "cursor [pattern]\n",
	    getprogname(), getprogname(), getprogname(), getprogname(),
	    getprogname(), getprogname(), getprogname(), getprogname(),
	    getprogname(), getprogname(), getprogname());
	exit(EXIT_FAILURE);
}

static void
onsignal(int sig)
{

	interrupted = 1;
}

double
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static const char *
status_name(uint32_t s)
{

	return s == 1 ? "connected" : s == 2 ? "disconnected" : "unknown";
}

static void
print_mode(uint32_t i, const struct drm_mode_modeinfo *m)
{

	printf("  %2u: %ux%u%s@%.2f  %.2f MHz  h %u %u %u %u  v %u %u %u %u"
	    "%s%s\n", i, m->hdisplay, m->vdisplay,
	    (m->flags & DRM_MODE_FLAG_INTERLACE) ? "i" : "",
	    drm_mode_refresh(m), m->clock / 1000.0,
	    m->hdisplay, m->hsync_start, m->hsync_end, m->htotal,
	    m->vdisplay, m->vsync_start, m->vsync_end, m->vtotal,
	    (m->type & DRM_MODE_TYPE_PREFERRED) ? "  preferred" : "",
	    (m->type & DRM_MODE_TYPE_DRIVER) ? "" : "  (user)");
}

struct drmconn *
target_conn(const char *name)
{
	struct drmconn *c;

	if (name == NULL) {
		if ((c = drm_conn_default(&dev)) == NULL)
			errx(EXIT_FAILURE, "%s: no connected output",
			    dev.path);
		return c;
	}
	if ((c = drm_conn_lookup(&dev, name)) == NULL)
		errx(EXIT_FAILURE, "%s: no connector `%s'", dev.path, name);
	return c;
}

const struct drm_mode_modeinfo *
target_mode(const struct drmconn *c)
{
	const struct drm_mode_modeinfo *m;

	if (c->status != 1 || c->nmodes == 0)
		errx(EXIT_FAILURE, "%s: not connected", c->name);
	if ((m = drm_mode_lookup(c, opt_mode)) == NULL)
		errx(EXIT_FAILURE, "%s: no mode `%s' (see `%s modes')",
		    c->name, opt_mode, getprogname());
	return m;
}

/*
 * list
 */
static int
cmd_list(int argc, char **argv)
{
	struct drm_mode_crtc gc;
	struct drm_mode_get_plane gp;
	struct drmobj o;
	uint32_t i;

	if (argc > 1 && strcmp(argv[1], "-v") == 0)
		opt_verbose = true;
	printf("%s: %s, %u CRTCs, %u planes, framebuffers %ux%u to %ux%u\n",
	    dev.path, dev.driver, dev.res.count_crtcs, dev.nplanes,
	    dev.res.min_width, dev.res.min_height, dev.res.max_width,
	    dev.res.max_height);
	for (i = 0; i < dev.res.count_connectors; i++) {
		struct drmconn *c = &dev.conn[i];

		printf("%s: %s", c->name, status_name(c->status));
		if (c->status == 1) {
			const struct drm_mode_modeinfo *m =
			    drm_mode_lookup(c, NULL);

			printf(", %u modes", c->nmodes);
			if (m != NULL)
				printf(", preferred %ux%u@%.2f", m->hdisplay,
				    m->vdisplay, drm_mode_refresh(m));
			if (c->mm_width && c->mm_height)
				printf(", %ux%u mm", c->mm_width,
				    c->mm_height);
		}
		printf("\n");
		if (opt_verbose) {
			memset(&o, 0, sizeof(o));
			o.id = c->id;
			o.type = DRM_MODE_OBJECT_CONNECTOR;
			strlcpy(o.name, c->name, sizeof(o.name));
			drm_print_props(&dev, &o, NULL, "    ");
		}
	}
	for (i = 0; i < dev.res.count_crtcs; i++) {
		memset(&gc, 0, sizeof(gc));
		gc.crtc_id = dev.crtcs[i];
		drm_ioctl(&dev, DRM_IOCTL_MODE_GETCRTC, &gc, "GETCRTC");
		printf("crtc%u: ", i);
		if (gc.mode_valid)
			printf("%ux%u@%.2f, framebuffer %u at %u,%u\n",
			    gc.mode.hdisplay, gc.mode.vdisplay,
			    drm_mode_refresh(&gc.mode), gc.fb_id, gc.x, gc.y);
		else
			printf("off\n");
		if (opt_verbose) {
			memset(&o, 0, sizeof(o));
			o.id = dev.crtcs[i];
			o.type = DRM_MODE_OBJECT_CRTC;
			snprintf(o.name, sizeof(o.name), "crtc%u", i);
			drm_print_props(&dev, &o, NULL, "    ");
		}
	}
	for (i = 0; i < dev.nplanes; i++) {
		memset(&gp, 0, sizeof(gp));
		gp.plane_id = dev.planes[i];
		drm_ioctl(&dev, DRM_IOCTL_MODE_GETPLANE, &gp, "GETPLANE");
		printf("plane%u: ", i);
		if (gp.crtc_id != 0)
			printf("on crtc%d", drm_crtc_index(&dev, gp.crtc_id));
		else
			printf("unused");
		printf(", %u formats, crtcs %#x\n", gp.count_format_types,
		    gp.possible_crtcs);
		if (opt_verbose) {
			memset(&o, 0, sizeof(o));
			o.id = dev.planes[i];
			o.type = DRM_MODE_OBJECT_PLANE;
			snprintf(o.name, sizeof(o.name), "plane%u", i);
			drm_print_props(&dev, &o, NULL, "    ");
		}
	}
	return EXIT_SUCCESS;
}

/*
 * modes [connector]
 */
static int
cmd_modes(int argc, char **argv)
{
	struct drmconn *c;
	uint32_t i;

	c = target_conn(argc > 1 ? argv[1] : opt_conn);
	printf("%s: %s, %u modes\n", c->name, status_name(c->status),
	    c->nmodes);
	for (i = 0; i < c->nmodes; i++)
		print_mode(i, &c->modes[i]);
	return EXIT_SUCCESS;
}

/*
 * edid [-x] [connector]
 */
static int
cmd_edid(int argc, char **argv)
{
	struct drmconn *c;
	struct drmobj o;
	uint32_t blob, len;
	uint8_t *data;
	int i = 1;

	if (argc > i && strcmp(argv[i], "-x") == 0) {
		opt_raw = true;
		i++;
	}
	c = target_conn(argc > i ? argv[i] : opt_conn);
	memset(&o, 0, sizeof(o));
	o.id = c->id;
	o.type = DRM_MODE_OBJECT_CONNECTOR;
	strlcpy(o.name, c->name, sizeof(o.name));
	if ((blob = drm_find_prop_blob(&dev, &o, "EDID")) == 0)
		errx(EXIT_FAILURE, "%s: no EDID", c->name);
	data = drm_get_blob(&dev, blob, &len);
	if (!opt_raw)
		printf("%s: EDID, %u bytes\n", c->name, len);
	edid_print(data, len, opt_raw);
	free(data);
	return EXIT_SUCCESS;
}

/*
 * get object [property], set object property value
 */
static int
cmd_get(int argc, char **argv)
{
	struct drmobj o;

	if (argc < 2 || argc > 3)
		usage();
	if (drm_obj_lookup(&dev, argv[1], &o) == -1)
		errx(EXIT_FAILURE, "no object `%s' (a connector, crtcN or "
		    "planeN)", argv[1]);
	drm_print_props(&dev, &o, argc == 3 ? argv[2] : NULL, "");
	return EXIT_SUCCESS;
}

static int
cmd_set(int argc, char **argv)
{
	struct drmobj o;

	if (argc != 4)
		usage();
	if (drm_obj_lookup(&dev, argv[1], &o) == -1)
		errx(EXIT_FAILURE, "no object `%s' (a connector, crtcN or "
		    "planeN)", argv[1]);
	drm_master(&dev, true);
	drm_set_prop(&dev, &o, argv[2], argv[3]);
	drm_print_props(&dev, &o, argv[2], "");
	drm_master(&dev, false);
	return EXIT_SUCCESS;
}

/*
 * Showing things: a dumb buffer per frame, the CRTC's previous state
 * put back on the way out.
 */
/*
 * A dumb buffer as a framebuffer: XRGB8888 by default (ADDFB, which
 * every driver takes), or the given four-character format (ADDFB2).
 */
void
fb_create_format(struct fb *f, uint32_t w, uint32_t h, uint32_t fourcc)
{
	struct drm_mode_create_dumb cd;
	struct drm_mode_fb_cmd fc;
	struct drm_mode_fb_cmd2 fc2;
	struct drm_mode_map_dumb md;
	uint32_t id;

	memset(&cd, 0, sizeof(cd));
	cd.width = w;
	cd.height = h;
	cd.bpp = 32;
	drm_ioctl(&dev, DRM_IOCTL_MODE_CREATE_DUMB, &cd, "CREATE_DUMB");
	if (fourcc == 0) {
		memset(&fc, 0, sizeof(fc));
		fc.width = w;
		fc.height = h;
		fc.pitch = cd.pitch;
		fc.bpp = 32;
		fc.depth = 24;
		fc.handle = cd.handle;
		drm_ioctl(&dev, DRM_IOCTL_MODE_ADDFB, &fc, "ADDFB");
		id = fc.fb_id;
	} else {
		memset(&fc2, 0, sizeof(fc2));
		fc2.width = w;
		fc2.height = h;
		fc2.pixel_format = fourcc;
		fc2.handles[0] = cd.handle;
		fc2.pitches[0] = cd.pitch;
		drm_ioctl(&dev, DRM_IOCTL_MODE_ADDFB2, &fc2, "ADDFB2");
		id = fc2.fb_id;
	}
	memset(&md, 0, sizeof(md));
	md.handle = cd.handle;
	drm_ioctl(&dev, DRM_IOCTL_MODE_MAP_DUMB, &md, "MAP_DUMB");
	f->map = mmap(NULL, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED,
	    dev.fd, (off_t)md.offset);
	if (f->map == MAP_FAILED)
		err(EXIT_FAILURE, "%s: mmap", dev.path);
	if ((f->shadow = calloc((size_t)w * h, 4)) == NULL)
		err(EXIT_FAILURE, "calloc");
	f->handle = cd.handle;
	f->id = id;
	f->pitch = cd.pitch;
	f->size = cd.size;
	f->width = w;
	f->height = h;
}

void
fb_create(struct fb *f, uint32_t w, uint32_t h)
{

	fb_create_format(f, w, h, 0);
}

void
fb_destroy(struct fb *f)
{
	struct drm_mode_destroy_dumb dd;

	free(f->shadow);
	munmap(f->map, f->size);
	(void)drm_ioctl_try(&dev, DRM_IOCTL_MODE_RMFB, &f->id);
	memset(&dd, 0, sizeof(dd));
	dd.handle = f->handle;
	(void)drm_ioctl_try(&dev, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
}

/* Copy the clean image to the buffer, a row at a time.  */
void
fb_flush(struct fb *f)
{
	uint32_t y;

	for (y = 0; y < f->height; y++)
		memcpy((char *)f->map + (size_t)y * f->pitch,
		    f->shadow + (size_t)y * f->width, f->width * 4);
}

void
fb_draw(struct fb *f, const char *pattern, const struct drmconn *c,
    int frame)
{
	struct pattern_target t;

	memset(&t, 0, sizeof(t));
	t.map = f->shadow;
	t.width = f->width;
	t.height = f->height;
	t.pitch = f->width * 4;
	t.mm_width = c->mm_width;
	t.mm_height = c->mm_height;
	t.frame = frame;
	if (pattern_draw(pattern, &t) == -1)
		errx(EXIT_FAILURE, "unknown pattern `%s' (%s)", pattern,
		    pattern_names());
	fb_flush(f);
}

/* The monitor's name, for -i; empty if its EDID gives none.  */
const char *
monitor_name(const struct drmconn *c)
{
	static char name[16];
	static uint32_t cached = 0;
	struct drmobj o;
	uint32_t blob, len;
	uint8_t *data;

	if (cached == c->id)
		return name;
	cached = c->id;
	name[0] = '\0';
	memset(&o, 0, sizeof(o));
	o.id = c->id;
	o.type = DRM_MODE_OBJECT_CONNECTOR;
	if ((blob = drm_find_prop_blob(&dev, &o, "EDID")) != 0) {
		data = drm_get_blob(&dev, blob, &len);
		(void)edid_name(data, len, name, sizeof(name));
		free(data);
	}
	return name;
}

/*
 * -i: a box with the output, the mode and a status line.
 */
void
fb_info(struct fb *f, const struct display *dp,
    const struct drm_mode_modeinfo *m, const char *status)
{
	struct pattern_target t;
	char l0[128], l1[128];
	const char *lines[3];
	size_t n = 0;

	if (!opt_info)
		return;
	snprintf(l0, sizeof(l0), "%s %ux%u%s @ %.3f Hz", dp->conn->name,
	    m->hdisplay, m->vdisplay,
	    (m->flags & DRM_MODE_FLAG_INTERLACE) ? "i" : "",
	    drm_mode_refresh(m));
	snprintf(l1, sizeof(l1), "%s crtc%d%s%s", dev.driver,
	    drm_crtc_index(&dev, dp->crtc),
	    monitor_name(dp->conn)[0] ? "  " : "", monitor_name(dp->conn));
	lines[n++] = l0;
	lines[n++] = l1;
	if (status != NULL)
		lines[n++] = status;
	memset(&t, 0, sizeof(t));
	t.map = f->map;
	t.width = f->width;
	t.height = f->height;
	t.pitch = f->pitch;
	t.mm_width = dp->conn->mm_width;
	t.mm_height = dp->conn->mm_height;
	t.under = f->shadow;
	t.under_pitch = f->width * 4;
	text_box(&t, lines, n);
}

void
check_pattern(const char *pattern)
{

	if (!pattern_valid(pattern))
		errx(EXIT_FAILURE, "unknown pattern `%s' (%s)", pattern,
		    pattern_names());
}

void
display_open(struct display *dp, struct drmconn *c)
{
	struct drm_mode_get_encoder ge;
	uint32_t i;

	memset(dp, 0, sizeof(*dp));
	dp->conn = c;
	if (c->status != 1 || c->nmodes == 0)
		errx(EXIT_FAILURE, "%s: not connected", c->name);
	drm_master(&dev, true);
	dp->crtc = drm_conn_crtc(&dev, c);
	dp->saved.crtc_id = dp->crtc;
	drm_ioctl(&dev, DRM_IOCTL_MODE_GETCRTC, &dp->saved, "GETCRTC");
	for (i = 0; i < dev.res.count_connectors && dp->nsaved < 32; i++) {
		if (dev.conn[i].encoder == 0)
			continue;
		memset(&ge, 0, sizeof(ge));
		ge.encoder_id = dev.conn[i].encoder;
		if (drm_ioctl_try(&dev, DRM_IOCTL_MODE_GETENCODER, &ge) == 0 &&
		    ge.crtc_id == dp->crtc)
			dp->saved_conns[dp->nsaved++] = dev.conn[i].id;
	}
	signal(SIGINT, onsignal);
	signal(SIGTERM, onsignal);
	signal(SIGHUP, onsignal);
}

int
display_set(struct display *dp, const struct drm_mode_modeinfo *m,
    uint32_t fb)
{
	struct drm_mode_crtc sc;

	memset(&sc, 0, sizeof(sc));
	sc.crtc_id = dp->crtc;
	sc.fb_id = fb;
	sc.set_connectors_ptr = (uintptr_t)&dp->conn->id;
	sc.count_connectors = 1;
	sc.mode = *m;
	sc.mode_valid = 1;
	return drm_ioctl_try(&dev, DRM_IOCTL_MODE_SETCRTC, &sc);
}

void
display_close(struct display *dp)
{
	struct drm_mode_crtc sc;

	sc = dp->saved;
	if (sc.mode_valid && dp->nsaved > 0) {
		sc.set_connectors_ptr = (uintptr_t)dp->saved_conns;
		sc.count_connectors = dp->nsaved;
	} else {
		sc.fb_id = 0;
		sc.mode_valid = 0;
		sc.set_connectors_ptr = 0;
		sc.count_connectors = 0;
	}
	if (drm_ioctl_try(&dev, DRM_IOCTL_MODE_SETCRTC, &sc) == -1)
		warn("%s: restoring crtc%d", dev.path,
		    drm_crtc_index(&dev, dp->crtc));
	drm_master(&dev, false);
}

/* Sleep for secs, or until a signal when secs < 0.  */
void
hold(int secs)
{
	double end = now() + secs;

	while (!interrupted && (secs < 0 || now() < end))
		(void)poll(NULL, 0, 100);
}

/*
 * Wait for the display's next vertical blank (DRM_IOCTL_WAIT_VBLANK,
 * the CRTC given by index).  -1 if the driver does not deliver them.
 */
int
wait_vblank(const struct display *dp)
{
	union drm_wait_vblank wv;
	int idx = drm_crtc_index(&dev, dp->crtc);

	memset(&wv, 0, sizeof(wv));
	wv.request.type = _DRM_VBLANK_RELATIVE |
	    (((uint32_t)idx << _DRM_VBLANK_HIGH_CRTC_SHIFT) &
	     _DRM_VBLANK_HIGH_CRTC_MASK);
	wv.request.sequence = 1;
	return drm_ioctl_try(&dev, DRM_IOCTL_WAIT_VBLANK, &wv);
}

/*
 * show [pattern]
 */
static int
cmd_show(int argc, char **argv)
{
	const char *pattern = argc > 1 ? argv[1] : "flag";
	const struct drm_mode_modeinfo *m;
	struct display dp;
	struct fb f;
	double t0;

	check_pattern(pattern);
	m = target_mode(target_conn(opt_conn));
	display_open(&dp, target_conn(opt_conn));
	fb_create(&f, m->hdisplay, m->vdisplay);
	fb_draw(&f, pattern, dp.conn, 0);
	fb_info(&f, &dp, m, pattern);
	t0 = now();
	if (display_set(&dp, m, f.id) == -1)
		err(EXIT_FAILURE, "%s: setting %ux%u@%.2f", dp.conn->name,
		    m->hdisplay, m->vdisplay, drm_mode_refresh(m));
	printf("%s: %ux%u@%.2f on crtc%d (%.0f ms), %s; ", dp.conn->name,
	    m->hdisplay, m->vdisplay, drm_mode_refresh(m),
	    drm_crtc_index(&dev, dp.crtc), (now() - t0) * 1000, pattern);
	if (opt_time < 0)
		printf("interrupt to end\n");
	else
		printf("%d s\n", opt_time);
	fflush(stdout);
	hold(opt_time);
	display_close(&dp);
	fb_destroy(&f);
	return EXIT_SUCCESS;
}

/*
 * cycle [pattern]: every distinct mode in turn.
 */
static int
cmd_cycle(int argc, char **argv)
{
	const char *pattern = argc > 1 ? argv[1] : "grid";
	const struct drm_mode_modeinfo *m, *prev = NULL;
	struct display dp;
	struct fb f;
	uint32_t i;
	int failed = 0;
	double t0;

	check_pattern(pattern);
	display_open(&dp, target_conn(opt_conn));
	for (i = 0; i < dp.conn->nmodes && !interrupted; i++) {
		m = &dp.conn->modes[i];
		if (prev != NULL && m->hdisplay == prev->hdisplay &&
		    m->vdisplay == prev->vdisplay &&
		    m->vrefresh == prev->vrefresh && m->flags == prev->flags)
			continue;
		prev = m;
		fb_create(&f, m->hdisplay, m->vdisplay);
		fb_draw(&f, pattern, dp.conn, (int)i);
		if (opt_info) {
			char st[64];

			snprintf(st, sizeof(st), "mode %u of %u, %s", i,
			    dp.conn->nmodes, pattern);
			fb_info(&f, &dp, m, st);
		}
		t0 = now();
		if (display_set(&dp, m, f.id) == -1) {
			warn("%2u: %ux%u@%.2f", i, m->hdisplay, m->vdisplay,
			    drm_mode_refresh(m));
			failed++;
		} else {
			printf("%2u: %ux%u%s@%.2f: set in %.0f ms\n", i,
			    m->hdisplay, m->vdisplay,
			    (m->flags & DRM_MODE_FLAG_INTERLACE) ? "i" : "",
			    drm_mode_refresh(m), (now() - t0) * 1000);
			fflush(stdout);
			hold(opt_time < 0 ? 2 : opt_time);
		}
		fb_destroy(&f);
	}
	display_close(&dp);
	return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

/*
 * flip: page flips between two buffers for a while, timed by the
 * vblank timestamps in the completion events.
 */
static int
cmd_flip(int argc, char **argv)
{
	const struct drm_mode_modeinfo *m;
	struct drm_mode_crtc_page_flip pf;
	struct display dp;
	struct fb f[2];
	struct pollfd pfd;
	char buf[1024];
	double first = 0, last = 0, ts, dt, dtmin = 1e9, dtmax = 0, end;
	uint32_t seq0 = 0, seqlast = 0;
	int n = 0, timeouts = 0, skipped = 0, secs;
	ssize_t len;

	secs = opt_time < 0 ? 5 : opt_time;
	m = target_mode(target_conn(opt_conn));
	display_open(&dp, target_conn(opt_conn));
	fb_create(&f[0], m->hdisplay, m->vdisplay);
	fb_create(&f[1], m->hdisplay, m->vdisplay);
	fb_draw(&f[0], "bars", dp.conn, 0);
	fb_draw(&f[1], "bars", dp.conn, 4);
	if (display_set(&dp, m, f[0].id) == -1)
		err(EXIT_FAILURE, "%s: setting mode", dp.conn->name);

	end = now() + secs;
	while (!interrupted && now() < end) {
		if (opt_info) {
			char st[96];

			/* Fixed width, so the box never shrinks.  */
			if (n >= 2 && last > first)
				snprintf(st, sizeof(st), "flip %-6d %8.3f Hz "
				    "%4d missed", n, (n - 1) / (last - first),
				    skipped);
			else
				snprintf(st, sizeof(st), "flip %-6d %8s Hz "
				    "%4s missed", n, "-", "-");
			fb_info(&f[(n + 1) & 1], &dp, m, st);
		}
		memset(&pf, 0, sizeof(pf));
		pf.crtc_id = dp.crtc;
		pf.fb_id = f[(n + 1) & 1].id;
		pf.flags = DRM_MODE_PAGE_FLIP_EVENT;
		if (drm_ioctl_try(&dev, DRM_IOCTL_MODE_PAGE_FLIP, &pf) == -1)
			err(EXIT_FAILURE, "%s: PAGE_FLIP", dp.conn->name);
		pfd.fd = dev.fd;
		pfd.events = POLLIN;
		if (poll(&pfd, 1, 1000) <= 0) {
			timeouts++;
			break;
		}
		len = read(dev.fd, buf, sizeof(buf));
		if (len < (ssize_t)sizeof(struct drm_event_vblank))
			continue;
		{
			struct drm_event_vblank *ev = (void *)buf;

			if (ev->base.type != DRM_EVENT_FLIP_COMPLETE)
				continue;
			ts = ev->tv_sec + ev->tv_usec / 1e6;
			if (n == 0) {
				first = ts;
				seq0 = ev->sequence;
			} else {
				dt = ts - last;
				if (dt < dtmin) dtmin = dt;
				if (dt > dtmax) dtmax = dt;
				if (ev->sequence - seqlast > 1)
					skipped += ev->sequence - seqlast - 1;
			}
			last = ts;
			seqlast = ev->sequence;
		}
		n++;
	}
	display_close(&dp);
	fb_destroy(&f[0]);
	fb_destroy(&f[1]);

	printf("%s: %ux%u@%.3f (mode)\n", dp.conn->name, m->hdisplay,
	    m->vdisplay, drm_mode_refresh(m));
	if (n < 2) {
		printf("flips: %d, %d timeouts\n", n, timeouts);
		return EXIT_FAILURE;
	}
	printf("flips: %d over %u vblanks in %.3f s = %.3f Hz\n", n,
	    seqlast - seq0, last - first, (n - 1) / (last - first));
	printf("interval: %.3f to %.3f ms; %d vblanks missed, %d "
	    "timeouts\n", dtmin * 1000, dtmax * 1000, skipped, timeouts);
	return timeouts ? EXIT_FAILURE : EXIT_SUCCESS;
}

static const struct {
	const char	*name;
	int		(*fn)(int, char **);
} cmds[] = {
	{ "list",	cmd_list },
	{ "modes",	cmd_modes },
	{ "edid",	cmd_edid },
	{ "get",	cmd_get },
	{ "set",	cmd_set },
	{ "show",	cmd_show },
	{ "cycle",	cmd_cycle },
	{ "flip",	cmd_flip },
	{ "color",	cmd_color },
	{ "overlay",	cmd_overlay },
	{ "cursor",	cmd_cursor },
};

int
main(int argc, char **argv)
{
	char path[64];
	const char *device = "/dev/dri/card0";
	size_t i;
	int ch;

	setprogname(argv[0]);
	while ((ch = getopt(argc, argv, "c:d:im:t:")) != -1)
		switch (ch) {
		case 'c':
			opt_conn = optarg;
			break;
		case 'd':
			/* "card1" or "1" for /dev/dri/card1.  */
			if (strchr(optarg, '/') == NULL) {
				snprintf(path, sizeof(path), "/dev/dri/%s%s",
				    strncmp(optarg, "card", 4) ? "card" : "",
				    optarg);
				device = path;
			} else
				device = optarg;
			break;
		case 'i':
			opt_info = true;
			break;
		case 'm':
			opt_mode = optarg;
			break;
		case 't':
			opt_time = atoi(optarg);
			break;
		default:
			usage();
		}
	argc -= optind;
	argv += optind;
	if (argc == 0)
		usage();
	for (i = 0; i < __arraycount(cmds); i++)
		if (strcmp(argv[0], cmds[i].name) == 0) {
			drm_open(&dev, device);
			return cmds[i].fn(argc, argv);
		}
	usage();
}
