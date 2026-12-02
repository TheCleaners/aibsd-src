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
 * vgem, Linux's virtual GEM provider, on a real kernel: buffers, their
 * export as dma-bufs, implicit fences seen through poll(2), and
 * sharing with another DRM device.  vgem has no hardware, so this is
 * the place to test buffer sharing without a GPU.  Skipped when no
 * vgem device exists (modload vgem), unless drm_devices_required is set.
 */

#include <sys/ioctl.h>
#include <sys/mman.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "drm.h"
#include "drm_mode.h"
#include "vgem_drm.h"

/* The first DRM card whose driver is (want != NULL) or is not vgem.  */
static int
drm_open(const char *want)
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
			if (want != NULL ? strcmp(name, want) == 0 :
			    strcmp(name, "vgem") != 0)
				return fd;
		}
		close(fd);
	}
	return -1;
}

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
vgem_open(const atf_tc_t *tc)
{
	int fd = drm_open("vgem");

	if (fd == -1)
		no_device(tc, "no vgem device (modload vgem)");
	return fd;
}

struct buf {
	uint32_t	handle;
	size_t		size;
	uint32_t	*map;
};

static void
buf_create(int fd, struct buf *b, unsigned w, unsigned h)
{
	struct drm_mode_create_dumb cd;
	struct drm_mode_map_dumb md;

	memset(&cd, 0, sizeof(cd));
	cd.width = w;
	cd.height = h;
	cd.bpp = 32;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) == 0,
	    "create: %s", strerror(errno));
	memset(&md, 0, sizeof(md));
	md.handle = cd.handle;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) == 0,
	    "map: %s", strerror(errno));
	b->handle = cd.handle;
	b->size = cd.size;
	b->map = mmap(NULL, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
	    md.offset);
	ATF_REQUIRE_MSG(b->map != MAP_FAILED, "mmap: %s", strerror(errno));
}

static void
buf_destroy(int fd, struct buf *b)
{
	struct drm_gem_close gc;

	ATF_REQUIRE(munmap(b->map, b->size) == 0);
	memset(&gc, 0, sizeof(gc));
	gc.handle = b->handle;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_GEM_CLOSE, &gc) == 0);
}

static int
buf_export(int fd, uint32_t handle)
{
	struct drm_prime_handle ph;

	memset(&ph, 0, sizeof(ph));
	ph.handle = handle;
	ph.flags = DRM_CLOEXEC | DRM_RDWR;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_PRIME_HANDLE_TO_FD, &ph) == 0,
	    "export: %s", strerror(errno));
	return ph.fd;
}

static uint32_t
pattern(size_t i)
{
	return (uint32_t)i * 2654435761u;
}

static int
ready(int fd, short ev)
{
	struct pollfd p = { .fd = fd, .events = ev };

	ATF_REQUIRE(poll(&p, 1, 0) != -1);
	return (p.revents & ev) != 0;
}

ATF_TC(buffer_export);
ATF_TC_HEAD(buffer_export, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A vgem buffer written through its GEM mapping reads back "
	    "through its dma-buf's own mapping");
}
ATF_TC_BODY(buffer_export, tc)
{
	struct buf b;
	uint32_t *q;
	size_t i, n;
	int fd, dfd;

	fd = vgem_open(tc);
	buf_create(fd, &b, 256, 256);
	n = b.size / 4;
	for (i = 0; i < n; i++)
		b.map[i] = pattern(i);
	dfd = buf_export(fd, b.handle);
	q = mmap(NULL, b.size, PROT_READ, MAP_SHARED, dfd, 0);
	ATF_REQUIRE_MSG(q != MAP_FAILED, "dma-buf mmap: %s", strerror(errno));
	for (i = 0; i < n; i++)
		ATF_REQUIRE_EQ_MSG(q[i], pattern(i), "word %zu", i);
	ATF_REQUIRE(munmap(q, b.size) == 0);
	ATF_REQUIRE(close(dfd) == 0);
	buf_destroy(fd, &b);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(fence_poll);
ATF_TC_HEAD(fence_poll, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An unsignalled vgem write fence makes the dma-buf poll busy "
	    "for reading and writing until it is signalled");
}
ATF_TC_BODY(fence_poll, tc)
{
	struct drm_vgem_fence_attach fa;
	struct drm_vgem_fence_signal fs;
	struct buf b;
	int fd, dfd;

	fd = vgem_open(tc);
	buf_create(fd, &b, 64, 64);
	dfd = buf_export(fd, b.handle);
	ATF_CHECK(ready(dfd, POLLIN));
	ATF_CHECK(ready(dfd, POLLOUT));

	memset(&fa, 0, sizeof(fa));
	fa.handle = b.handle;
	fa.flags = VGEM_FENCE_WRITE;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_VGEM_FENCE_ATTACH, &fa) == 0,
	    "attach: %s", strerror(errno));
	ATF_CHECK(!ready(dfd, POLLIN));
	ATF_CHECK(!ready(dfd, POLLOUT));

	memset(&fs, 0, sizeof(fs));
	fs.fence = fa.out_fence;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_VGEM_FENCE_SIGNAL, &fs) == 0,
	    "signal: %s", strerror(errno));
	ATF_CHECK(ready(dfd, POLLIN));
	ATF_CHECK(ready(dfd, POLLOUT));
	/* A fence is signalled once; then its id is gone.  */
	ATF_CHECK_ERRNO(ENOENT,
	    ioctl(fd, DRM_IOCTL_VGEM_FENCE_SIGNAL, &fs) == -1);

	ATF_REQUIRE(close(dfd) == 0);
	buf_destroy(fd, &b);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(share_other_device);
ATF_TC_HEAD(share_other_device, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Buffers move between vgem and another DRM device by PRIME, "
	    "with Linux's rules for what an importer may refuse");
}
ATF_TC_BODY(share_other_device, tc)
{
	struct drm_prime_handle ih;
	struct drm_mode_map_dumb md;
	struct drm_gem_close gc;
	struct buf vb, ob;
	int vfd, ofd, dfd;

	vfd = vgem_open(tc);
	if ((ofd = drm_open(NULL)) == -1)
		atf_tc_skip("no other DRM device");

	/* vgem's buffer into the other device, which may decline.  */
	buf_create(vfd, &vb, 64, 64);
	dfd = buf_export(vfd, vb.handle);
	memset(&ih, 0, sizeof(ih));
	ih.fd = dfd;
	if (ioctl(ofd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &ih) == 0) {
		memset(&gc, 0, sizeof(gc));
		gc.handle = ih.handle;
		ATF_CHECK(ioctl(ofd, DRM_IOCTL_GEM_CLOSE, &gc) == 0);
	} else {
		/* e.g. virtio-gpu with virgl and no blob resources */
		ATF_CHECK_EQ_MSG(errno, ENODEV, "import: %s", strerror(errno));
	}
	ATF_REQUIRE(close(dfd) == 0);

	/* The other device's buffer into vgem.  */
	buf_create(ofd, &ob, 64, 64);
	dfd = buf_export(ofd, ob.handle);
	memset(&ih, 0, sizeof(ih));
	ih.fd = dfd;
	ATF_REQUIRE_MSG(ioctl(vfd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &ih) == 0,
	    "vgem import: %s", strerror(errno));
	/* Importing again gives the same handle.  */
	{
		struct drm_prime_handle ih2 = { .fd = dfd };

		ATF_REQUIRE(ioctl(vfd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &ih2)
		    == 0);
		ATF_CHECK_EQ(ih2.handle, ih.handle);
	}
	/* Imported objects are mapped through the dma-buf, not GEM.  */
	memset(&md, 0, sizeof(md));
	md.handle = ih.handle;
	ATF_CHECK_ERRNO(EINVAL, ioctl(vfd, DRM_IOCTL_MODE_MAP_DUMB, &md) == -1);
	memset(&gc, 0, sizeof(gc));
	gc.handle = ih.handle;
	ATF_CHECK(ioctl(vfd, DRM_IOCTL_GEM_CLOSE, &gc) == 0);
	ATF_REQUIRE(close(dfd) == 0);

	buf_destroy(ofd, &ob);
	buf_destroy(vfd, &vb);
	ATF_REQUIRE(close(ofd) == 0);
	ATF_REQUIRE(close(vfd) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, buffer_export);
	ATF_TP_ADD_TC(tp, fence_poll);
	ATF_TP_ADD_TC(tp, share_other_device);
	return atf_no_error();
}
