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
 * vkms, Linux's virtual KMS driver, on a real kernel: a mode set with a
 * dumb buffer, vblanks at the refresh rate, page-flip events, and the
 * writeback connector capturing the composed output, checked pixel by
 * pixel.  Display tests without a GPU.  Skipped when no vkms device
 * exists (modload vkms), unless drm_devices_required is set.
 */

#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "drm.h"
#include "drm_fourcc.h"
#include "drm_mode.h"

#define	PTR(p)	((uint64_t)(uintptr_t)(p))

/* Values of a plane's "type" property (ABI; the enum is kernel-side). */
#define	PLANE_TYPE_PRIMARY	1

/*
 * A missing device skips the test, unless the configuration variable
 * drm_devices_required is set (kyua -v
 * test_suites.NetBSD.drm_devices_required=yes test), as for a test
 * kernel that has the device built in: then it fails.
 */
static void
no_device(const atf_tc_t *tc, const char *why)
{

	if (atf_tc_has_config_var(tc, "drm_devices_required"))
		atf_tc_fail("%s", why);
	atf_tc_skip("%s", why);
}

static int
vkms_open(const atf_tc_t *tc)
{
	struct drm_version v;
	char path[32], name[64];
	int i, fd;

	for (i = 0; i < 16; i++) {
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		if ((fd = open(path, O_RDWR | O_CLOEXEC)) == -1)
			continue;
		memset(&v, 0, sizeof(v));
		v.name = name;
		v.name_len = sizeof(name) - 1;
		if (ioctl(fd, DRM_IOCTL_VERSION, &v) == 0) {
			name[v.name_len] = '\0';
			if (strcmp(name, "vkms") == 0)
				return fd;
		}
		close(fd);
	}
	no_device(tc, "no vkms device (modload vkms)");
	return -1;
}

static void
set_cap(int fd, uint64_t cap)
{
	struct drm_set_client_cap c = { .capability = cap, .value = 1 };

	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_SET_CLIENT_CAP, &c) == 0,
	    "client cap %llu: %s", (unsigned long long)cap, strerror(errno));
}

/* The display: its CRTC, its connector (not writeback) and that mode. */
struct output {
	uint32_t		crtc, connector, writeback;
	struct drm_mode_modeinfo mode;
};

static void
output_find(int fd, struct output *o)
{
	struct drm_mode_card_res r;
	struct drm_mode_get_connector c;
	struct drm_mode_modeinfo modes[64];
	uint32_t crtcs[8], conns[8];
	unsigned i;

	memset(o, 0, sizeof(*o));
	memset(&r, 0, sizeof(r));
	r.crtc_id_ptr = PTR(crtcs);
	r.count_crtcs = 8;
	r.connector_id_ptr = PTR(conns);
	r.count_connectors = 8;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r) == 0);
	ATF_REQUIRE(r.count_crtcs >= 1);
	o->crtc = crtcs[0];
	for (i = 0; i < r.count_connectors && i < 8; i++) {
		memset(&c, 0, sizeof(c));
		c.connector_id = conns[i];
		c.modes_ptr = PTR(modes);
		c.count_modes = 64;
		ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) == 0);
		if (c.connector_type == DRM_MODE_CONNECTOR_WRITEBACK) {
			o->writeback = c.connector_id;
		} else if (o->connector == 0 && c.count_modes > 0) {
			o->connector = c.connector_id;
			o->mode = modes[0];
		}
	}
	ATF_REQUIRE_MSG(o->connector != 0, "no connected output");
}

struct fb {
	uint32_t	handle, id, pitch;
	size_t		size;
	uint32_t	*map;
};

static void
fb_create(int fd, struct fb *f, unsigned w, unsigned h)
{
	struct drm_mode_create_dumb cd;
	struct drm_mode_map_dumb md;
	struct drm_mode_fb_cmd2 fc;

	memset(&cd, 0, sizeof(cd));
	cd.width = w;
	cd.height = h;
	cd.bpp = 32;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) == 0);
	memset(&md, 0, sizeof(md));
	md.handle = cd.handle;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) == 0);
	f->map = mmap(NULL, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
	    md.offset);
	ATF_REQUIRE(f->map != MAP_FAILED);
	memset(&fc, 0, sizeof(fc));
	fc.width = w;
	fc.height = h;
	fc.pixel_format = DRM_FORMAT_XRGB8888;
	fc.handles[0] = cd.handle;
	fc.pitches[0] = cd.pitch;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_MODE_ADDFB2, &fc) == 0,
	    "addfb2: %s", strerror(errno));
	f->handle = cd.handle;
	f->id = fc.fb_id;
	f->pitch = cd.pitch;
	f->size = cd.size;
}

static void
fb_fill(struct fb *f, unsigned w, unsigned h, uint32_t seed)
{
	unsigned x, y;

	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			f->map[y * (f->pitch / 4) + x] =
			    ((x * 7 + y * 13 + seed) * 2654435761u) & 0xffffff;
		}
	}
}

static void
setcrtc(int fd, const struct output *o, uint32_t fb)
{
	struct drm_mode_crtc c;
	uint32_t conn = o->connector;

	memset(&c, 0, sizeof(c));
	c.crtc_id = o->crtc;
	c.fb_id = fb;
	c.set_connectors_ptr = PTR(&conn);
	c.count_connectors = 1;
	c.mode = o->mode;
	c.mode_valid = 1;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &c) == 0,
	    "setcrtc: %s", strerror(errno));
}

static double
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

ATF_TC(modeset_vblank);
ATF_TC_HEAD(modeset_vblank, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A mode set with a dumb buffer; vblanks then arrive at the "
	    "mode's refresh rate (vkms's timer)");
}
ATF_TC_BODY(modeset_vblank, tc)
{
	union drm_wait_vblank vb;
	struct output o;
	struct fb f;
	double t0, dt, want;
	unsigned first = 0, i, n = 30;
	int fd;

	fd = vkms_open(tc);
	output_find(fd, &o);
	fb_create(fd, &f, o.mode.hdisplay, o.mode.vdisplay);
	fb_fill(&f, o.mode.hdisplay, o.mode.vdisplay, 1);
	setcrtc(fd, &o, f.id);

	t0 = now();
	for (i = 0; i < n; i++) {
		memset(&vb, 0, sizeof(vb));
		vb.request.type = _DRM_VBLANK_RELATIVE;
		vb.request.sequence = 1;
		ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_WAIT_VBLANK, &vb) == 0,
		    "wait vblank: %s", strerror(errno));
		if (i == 0)
			first = vb.reply.sequence;
	}
	dt = now() - t0;
	ATF_CHECK_EQ_MSG(vb.reply.sequence - first, n - 1,
	    "sequence advanced %u over %u waits",
	    vb.reply.sequence - first, n);
	want = n / (double)o.mode.vrefresh;
	ATF_CHECK_MSG(dt > want * 0.6 && dt < want * 2.5,
	    "%u vblanks took %.3f s, expected about %.3f s at %u Hz",
	    n, dt, want, o.mode.vrefresh);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(page_flip_event);
ATF_TC_HEAD(page_flip_event, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A page flip with an event delivers DRM_EVENT_FLIP_COMPLETE "
	    "with the user data on the file");
}
ATF_TC_BODY(page_flip_event, tc)
{
	struct drm_mode_crtc_page_flip pf;
	struct drm_event_vblank ev;
	struct pollfd p;
	struct output o;
	struct fb a, b;
	int fd;

	fd = vkms_open(tc);
	output_find(fd, &o);
	fb_create(fd, &a, o.mode.hdisplay, o.mode.vdisplay);
	fb_create(fd, &b, o.mode.hdisplay, o.mode.vdisplay);
	setcrtc(fd, &o, a.id);

	memset(&pf, 0, sizeof(pf));
	pf.crtc_id = o.crtc;
	pf.fb_id = b.id;
	pf.flags = DRM_MODE_PAGE_FLIP_EVENT;
	pf.user_data = 0xfeedface;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_MODE_PAGE_FLIP, &pf) == 0,
	    "page flip: %s", strerror(errno));
	p.fd = fd;
	p.events = POLLIN;
	ATF_REQUIRE_MSG(poll(&p, 1, 2000) == 1, "no flip event in 2 s");
	ATF_REQUIRE(read(fd, &ev, sizeof(ev)) == sizeof(ev));
	ATF_CHECK_EQ(ev.base.type, DRM_EVENT_FLIP_COMPLETE);
	ATF_CHECK_EQ(ev.user_data, 0xfeedface);
	ATF_CHECK_EQ(ev.crtc_id, o.crtc);
	ATF_REQUIRE(close(fd) == 0);
}

/* Property ids of an object, by name.  */
static uint32_t
prop(int fd, uint32_t obj, uint32_t type, const char *name)
{
	struct drm_mode_obj_get_properties op;
	struct drm_mode_get_property gp;
	uint32_t ids[64];
	uint64_t vals[64];
	unsigned i;

	memset(&op, 0, sizeof(op));
	op.obj_id = obj;
	op.obj_type = type;
	op.props_ptr = PTR(ids);
	op.prop_values_ptr = PTR(vals);
	op.count_props = 64;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &op) == 0);
	for (i = 0; i < op.count_props && i < 64; i++) {
		memset(&gp, 0, sizeof(gp));
		gp.prop_id = ids[i];
		ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_GETPROPERTY, &gp) == 0);
		if (strcmp(gp.name, name) == 0)
			return ids[i];
	}
	atf_tc_fail("object %u has no property %s", obj, name);
	return 0;
}

static uint32_t
primary_plane(int fd)
{
	struct drm_mode_get_plane_res pr;
	struct drm_mode_obj_get_properties op;
	uint32_t planes[16], ids[64];
	uint64_t vals[64];
	uint32_t type;
	unsigned i, j;

	memset(&pr, 0, sizeof(pr));
	pr.plane_id_ptr = PTR(planes);
	pr.count_planes = 16;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &pr) == 0);
	for (i = 0; i < pr.count_planes && i < 16; i++) {
		type = prop(fd, planes[i], DRM_MODE_OBJECT_PLANE, "type");
		memset(&op, 0, sizeof(op));
		op.obj_id = planes[i];
		op.obj_type = DRM_MODE_OBJECT_PLANE;
		op.props_ptr = PTR(ids);
		op.prop_values_ptr = PTR(vals);
		op.count_props = 64;
		ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &op)
		    == 0);
		for (j = 0; j < op.count_props && j < 64; j++) {
			if (ids[j] == type && vals[j] == PLANE_TYPE_PRIMARY)
				return planes[i];
		}
	}
	atf_tc_fail("no primary plane");
	return 0;
}

ATF_TC(writeback_capture);
ATF_TC_HEAD(writeback_capture, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An atomic commit with the writeback connector: when its out "
	    "fence signals, the captured frame equals the scanned-out one");
}
ATF_TC_BODY(writeback_capture, tc)
{
	struct drm_mode_create_blob blob;
	struct drm_mode_atomic at;
	struct output o;
	struct fb src, cap;
	struct pollfd p;
	uint32_t objs[4], counts[4], props[16], plane, w, h, x, y, bad = 0;
	uint64_t vals[16];
	int32_t fence = -1;
	unsigned k = 0;
	int fd;

	fd = vkms_open(tc);
	set_cap(fd, DRM_CLIENT_CAP_ATOMIC);
	set_cap(fd, DRM_CLIENT_CAP_WRITEBACK_CONNECTORS);
	output_find(fd, &o);
	if (o.writeback == 0)
		no_device(tc,
		    "no writeback connector (hw.drm2.enable_writeback)");
	plane = primary_plane(fd);
	w = o.mode.hdisplay;
	h = o.mode.vdisplay;
	fb_create(fd, &src, w, h);
	fb_fill(&src, w, h, 7);
	fb_create(fd, &cap, w, h);
	memset(cap.map, 0, cap.size);

	memset(&blob, 0, sizeof(blob));
	blob.data = PTR(&o.mode);
	blob.length = sizeof(o.mode);
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_MODE_CREATEPROPBLOB, &blob) == 0);

#define	OBJ(id, n)	(objs[k] = (id), counts[k++] = (n))
#define	SET(i, o_, t, name, v)						\
	(props[i] = prop(fd, (o_), (t), (name)), vals[i] = (v))
	OBJ(o.crtc, 2);
	SET(0, o.crtc, DRM_MODE_OBJECT_CRTC, "MODE_ID", blob.blob_id);
	SET(1, o.crtc, DRM_MODE_OBJECT_CRTC, "ACTIVE", 1);
	OBJ(o.connector, 1);
	SET(2, o.connector, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID", o.crtc);
	OBJ(plane, 10);
	SET(3, plane, DRM_MODE_OBJECT_PLANE, "FB_ID", src.id);
	SET(4, plane, DRM_MODE_OBJECT_PLANE, "CRTC_ID", o.crtc);
	SET(5, plane, DRM_MODE_OBJECT_PLANE, "SRC_X", 0);
	SET(6, plane, DRM_MODE_OBJECT_PLANE, "SRC_Y", 0);
	SET(7, plane, DRM_MODE_OBJECT_PLANE, "SRC_W", (uint64_t)w << 16);
	SET(8, plane, DRM_MODE_OBJECT_PLANE, "SRC_H", (uint64_t)h << 16);
	SET(9, plane, DRM_MODE_OBJECT_PLANE, "CRTC_X", 0);
	SET(10, plane, DRM_MODE_OBJECT_PLANE, "CRTC_Y", 0);
	SET(11, plane, DRM_MODE_OBJECT_PLANE, "CRTC_W", w);
	SET(12, plane, DRM_MODE_OBJECT_PLANE, "CRTC_H", h);
	OBJ(o.writeback, 3);
	SET(13, o.writeback, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID", o.crtc);
	SET(14, o.writeback, DRM_MODE_OBJECT_CONNECTOR, "WRITEBACK_FB_ID",
	    cap.id);
	SET(15, o.writeback, DRM_MODE_OBJECT_CONNECTOR,
	    "WRITEBACK_OUT_FENCE_PTR", PTR(&fence));
#undef	SET
#undef	OBJ

	memset(&at, 0, sizeof(at));
	at.flags = DRM_MODE_ATOMIC_ALLOW_MODESET;
	at.count_objs = k;
	at.objs_ptr = PTR(objs);
	at.count_props_ptr = PTR(counts);
	at.props_ptr = PTR(props);
	at.prop_values_ptr = PTR(vals);
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_MODE_ATOMIC, &at) == 0,
	    "atomic commit: %s", strerror(errno));
	ATF_REQUIRE_MSG(fence >= 0, "no writeback out fence");

	p.fd = fence;
	p.events = POLLIN;
	ATF_REQUIRE_MSG(poll(&p, 1, 2000) == 1,
	    "writeback fence not signalled in 2 s");

	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			uint32_t a = src.map[y * (src.pitch / 4) + x];
			uint32_t b = cap.map[y * (cap.pitch / 4) + x];

			if ((a ^ b) & 0xffffff) {
				if (bad++ == 0)
					printf("first difference at (%u,%u): "
					    "%08x vs %08x\n", x, y, a, b);
			}
		}
	}
	ATF_CHECK_EQ_MSG(bad, 0, "%u of %u pixels differ", bad, w * h);
	ATF_REQUIRE(close(fence) == 0);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, modeset_vblank);
	ATF_TP_ADD_TC(tp, page_flip_event);
	ATF_TP_ADD_TC(tp, writeback_capture);
	return atf_no_error();
}
