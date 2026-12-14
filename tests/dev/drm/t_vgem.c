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
 * export as dma-bufs, implicit fences seen through poll(2), sharing
 * with another DRM device, the dma-buf ioctls (CPU access, fences out
 * as sync files and in from them) and the sync file ioctls.  vgem has
 * no hardware, so this is the place to test buffer sharing without a
 * GPU.  Skipped when no vgem device exists (modload vgem), unless
 * drm_devices_required is set.
 */

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <linux/dma-buf.h>
#include <linux/sync_file.h>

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

/* The name of the driver behind fd, in buf.  */
static void
drm_name(int fd, char *buf, size_t len)
{
	struct drm_version v;

	memset(&v, 0, sizeof(v));
	v.name = buf;
	v.name_len = len - 1;
	ATF_REQUIRE(ioctl(fd, DRM_IOCTL_VERSION, &v) == 0);
	/* name_len comes back as the name's whole length.  */
	buf[MIN(v.name_len, len - 1)] = '\0';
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
	    "Buffers move between vgem and every other DRM device by "
	    "PRIME, with Linux's rules for what an importer may refuse");
}
/*
 * A vgem buffer of w x h into the device behind ofd, whose driver is
 * oname.  What Linux lets an importer refuse: ENODEV, as virtio-gpu with
 * virgl and no blob resources does; and from an importer built on the
 * DMA helpers (vc4), which takes only physically contiguous buffers,
 * EINVAL for a buffer of more than one page
 * (drm_gem_dma_prime_import_sg_table).  EIO from vc4 is ours: its DMA
 * reaches the low 1 GB on BCM2711, and bus_dmamap_load_raw does not
 * bounce a page beyond that, where Linux would (core change 101).  Only
 * that is returned as true; share_vc4_reach marks it as expected.  Any
 * other refusal fails the case at once (ATF_REQUIRE): an expected
 * failure ends a case without looking at earlier ATF_CHECK failures.
 */
static bool
import_into(int vfd, int ofd, const char *oname, unsigned w, unsigned h)
{
	struct drm_prime_handle ih;
	struct drm_gem_close gc;
	struct buf vb;
	bool nobounce = false;
	int dfd, e;

	buf_create(vfd, &vb, w, h);
	dfd = buf_export(vfd, vb.handle);
	memset(&ih, 0, sizeof(ih));
	ih.fd = dfd;
	if (ioctl(ofd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &ih) == 0) {
		memset(&gc, 0, sizeof(gc));
		gc.handle = ih.handle;
		ATF_REQUIRE(ioctl(ofd, DRM_IOCTL_GEM_CLOSE, &gc) == 0);
	} else if ((e = errno) == ENODEV) {
		/* declined */
	} else if (strcmp(oname, "vc4") == 0 && e == EINVAL &&
	    vb.size > (size_t)sysconf(_SC_PAGESIZE)) {
		/* not contiguous */
	} else if (strcmp(oname, "vc4") == 0 && e == EIO) {
		nobounce = true;
	} else {
		ATF_REQUIRE_MSG(false, "import of %zu bytes into %s: %s",
		    vb.size, oname, strerror(e));
	}
	ATF_REQUIRE(close(dfd) == 0);
	buf_destroy(vfd, &vb);
	return nobounce;
}

/* A buffer of the device behind ofd into vgem, if it has dumb buffers.  */
static void
import_from(int vfd, int ofd, const char *oname)
{
	struct drm_mode_create_dumb cd;
	struct drm_prime_handle ih;
	struct drm_mode_map_dumb md;
	struct drm_gem_close gc;
	struct buf ob;
	int dfd;

	memset(&cd, 0, sizeof(cd));
	cd.width = cd.height = 64;
	cd.bpp = 32;
	if (ioctl(ofd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) == -1) {
		/* A render-only device (v3d) has no dumb buffers.  */
		ATF_CHECK_MSG(errno == ENOSYS || errno == EOPNOTSUPP,
		    "%s: create dumb: %s", oname, strerror(errno));
		return;
	}
	memset(&gc, 0, sizeof(gc));
	gc.handle = cd.handle;
	ATF_REQUIRE(ioctl(ofd, DRM_IOCTL_GEM_CLOSE, &gc) == 0);

	buf_create(ofd, &ob, 64, 64);
	dfd = buf_export(ofd, ob.handle);
	memset(&ih, 0, sizeof(ih));
	ih.fd = dfd;
	ATF_REQUIRE_MSG(ioctl(vfd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &ih) == 0,
	    "vgem import from %s: %s", oname, strerror(errno));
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
}

ATF_TC_BODY(share_other_device, tc)
{
	char path[32], oname[64];
	int i, n, vfd, ofd;

	vfd = vgem_open(tc);
	for (i = n = 0; i < 16; i++) {
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		if ((ofd = open(path, O_RDWR | O_CLOEXEC)) == -1)
			continue;
		drm_name(ofd, oname, sizeof(oname));
		if (strcmp(oname, "vgem") != 0) {
			n++;
			/*
			 * One page is contiguous: vc4 may not say EINVAL.
			 * vc4's EIO is share_vc4_reach's to report.
			 */
			(void)import_into(vfd, ofd, oname, 32, 32);
			(void)import_into(vfd, ofd, oname, 64, 64);
			import_from(vfd, ofd, oname);
		}
		ATF_REQUIRE(close(ofd) == 0);
	}
	ATF_REQUIRE(close(vfd) == 0);
	if (n == 0)
		atf_tc_skip("no other DRM device");
}

ATF_TC(share_vc4_reach);
ATF_TC_HEAD(share_vc4_reach, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "vc4 imports vgem buffers wherever their pages lie, as Linux "
	    "does by bouncing them into the reach of its DMA");
}
ATF_TC_BODY(share_vc4_reach, tc)
{
	char path[32], oname[64];
	struct buf hold[16];
	int i, n, eio, vfd, ofd;

	vfd = vgem_open(tc);
	for (i = n = eio = 0; i < 16; i++) {
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		if ((ofd = open(path, O_RDWR | O_CLOEXEC)) == -1)
			continue;
		drm_name(ofd, oname, sizeof(oname));
		if (strcmp(oname, "vc4") == 0) {
			/*
			 * Several buffers of one page and of four, for a
			 * page above the low 1 GB.  Each is followed by
			 * one kept to the end, so that the next does not
			 * get the freed pages back.  Where the pages lie
			 * varies, so some runs pass.
			 */
			for (n = 0; n < 16; n++) {
				eio += import_into(vfd, ofd, oname,
				    n & 1 ? 64 : 32, n & 1 ? 64 : 32);
				buf_create(vfd, &hold[n], 64, 64);
			}
			while (n-- > 0)
				buf_destroy(vfd, &hold[n]);
			n = 16;
		}
		ATF_REQUIRE(close(ofd) == 0);
	}
	ATF_REQUIRE(close(vfd) == 0);
	if (n == 0)
		atf_tc_skip("no vc4 device");
	if (eio > 0) {
		atf_tc_expect_fail("core change 101: bus_dmamap_load_raw "
		    "does not bounce a page beyond vc4's DMA reach");
		atf_tc_fail("vc4 refused %d of %d buffers (EIO)", eio, n);
	}
}

static uint32_t
fence_attach(int fd, uint32_t handle, uint32_t flags)
{
	struct drm_vgem_fence_attach fa;

	memset(&fa, 0, sizeof(fa));
	fa.handle = handle;
	fa.flags = flags;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_VGEM_FENCE_ATTACH, &fa) == 0,
	    "attach: %s", strerror(errno));
	return fa.out_fence;
}

static void
fence_signal(int fd, uint32_t fence)
{
	struct drm_vgem_fence_signal fs;

	memset(&fs, 0, sizeof(fs));
	fs.fence = fence;
	ATF_REQUIRE_MSG(ioctl(fd, DRM_IOCTL_VGEM_FENCE_SIGNAL, &fs) == 0,
	    "signal: %s", strerror(errno));
}

/* A sync file for the dma-buf's fences (DMA_BUF_SYNC_READ/_WRITE).  */
static int
sync_export(int dfd, uint32_t flags)
{
	struct dma_buf_export_sync_file ex;

	memset(&ex, 0, sizeof(ex));
	ex.flags = flags;
	ex.fd = -1;
	ATF_REQUIRE_MSG(ioctl(dfd, DMA_BUF_IOCTL_EXPORT_SYNC_FILE, &ex) == 0,
	    "export sync file: %s", strerror(errno));
	ATF_REQUIRE(ex.fd >= 0);
	return ex.fd;
}

static uint32_t
sync_fences(int sfd, int32_t *status)
{
	struct sync_file_info info;

	memset(&info, 0, sizeof(info));
	ATF_REQUIRE_MSG(ioctl(sfd, SYNC_IOC_FILE_INFO, &info) == 0,
	    "file info: %s", strerror(errno));
	if (status != NULL)
		*status = info.status;
	return info.num_fences;
}

static double
since(const struct timespec *t0)
{
	struct timespec t;

	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
	return (t.tv_sec - t0->tv_sec) + (t.tv_nsec - t0->tv_nsec) / 1e9;
}

ATF_TC(dmabuf_sync);
ATF_TC_HEAD(dmabuf_sync, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "DMA_BUF_IOCTL_SYNC checks its flags, and starting CPU access "
	    "waits for the buffer's implicit fences");
}
ATF_TC_BODY(dmabuf_sync, tc)
{
	static const uint64_t bad[] = {
		0,				/* no direction */
		DMA_BUF_SYNC_START,
		DMA_BUF_SYNC_END,
		DMA_BUF_SYNC_RW | 8,		/* unknown bit */
	};
	struct dma_buf_sync sy;
	struct timespec t0;
	struct buf b;
	uint32_t fence;
	pid_t pid;
	int fd, dfd, st;
	size_t i;

	fd = vgem_open(tc);
	buf_create(fd, &b, 64, 64);
	dfd = buf_export(fd, b.handle);

	for (i = 0; i < __arraycount(bad); i++) {
		sy.flags = bad[i];
		ATF_CHECK_ERRNO(EINVAL, ioctl(dfd, DMA_BUF_IOCTL_SYNC, &sy) == -1);
	}
	sy.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_RW;
	ATF_CHECK(ioctl(dfd, DMA_BUF_IOCTL_SYNC, &sy) == 0);
	sy.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_RW;
	ATF_CHECK(ioctl(dfd, DMA_BUF_IOCTL_SYNC, &sy) == 0);

	/* A writer's fence: reading must wait until a child signals it.  */
	fence = fence_attach(fd, b.handle, VGEM_FENCE_WRITE);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		struct drm_vgem_fence_signal fs = { .fence = fence };

		usleep(300000);
		_exit(ioctl(fd, DRM_IOCTL_VGEM_FENCE_SIGNAL, &fs) == 0 ? 0 : 1);
	}
	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &t0) == 0);
	sy.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ;
	ATF_CHECK_MSG(ioctl(dfd, DMA_BUF_IOCTL_SYNC, &sy) == 0, "%s",
	    strerror(errno));
	ATF_CHECK_MSG(since(&t0) > 0.2, "returned after %.3fs, before the "
	    "fence was signalled", since(&t0));
	sy.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
	ATF_CHECK(ioctl(dfd, DMA_BUF_IOCTL_SYNC, &sy) == 0);
	ATF_REQUIRE(waitpid(pid, &st, 0) == pid);
	ATF_CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);

	ATF_REQUIRE(close(dfd) == 0);
	buf_destroy(fd, &b);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(dmabuf_export_sync_file);
ATF_TC_HEAD(dmabuf_export_sync_file, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "DMA_BUF_IOCTL_EXPORT_SYNC_FILE: for reading, a sync file for "
	    "the writers' fences; for writing, for all fences");
}
ATF_TC_BODY(dmabuf_export_sync_file, tc)
{
	struct dma_buf_export_sync_file ex;
	struct sync_fence_info fi[2];
	struct sync_file_info info;
	struct buf b;
	uint32_t rf, wf;
	int32_t status;
	int fd, dfd, sr, sw;

	fd = vgem_open(tc);
	buf_create(fd, &b, 64, 64);
	dfd = buf_export(fd, b.handle);

	memset(&ex, 0, sizeof(ex));
	ATF_CHECK_ERRNO(EINVAL,
	    ioctl(dfd, DMA_BUF_IOCTL_EXPORT_SYNC_FILE, &ex) == -1);
	ex.flags = DMA_BUF_SYNC_RW | DMA_BUF_SYNC_END;
	ATF_CHECK_ERRNO(EINVAL,
	    ioctl(dfd, DMA_BUF_IOCTL_EXPORT_SYNC_FILE, &ex) == -1);

	/* No fences: a sync file that is already signalled.  */
	sw = sync_export(dfd, DMA_BUF_SYNC_WRITE);
	ATF_CHECK(ready(sw, POLLIN));
	ATF_CHECK_EQ(sync_fences(sw, &status), 1);
	ATF_CHECK_EQ(status, 1);
	ATF_REQUIRE(close(sw) == 0);

	/* A reader's fence holds up writers only.  */
	rf = fence_attach(fd, b.handle, 0);
	sr = sync_export(dfd, DMA_BUF_SYNC_READ);
	sw = sync_export(dfd, DMA_BUF_SYNC_WRITE);
	ATF_CHECK(ready(sr, POLLIN));
	ATF_CHECK(!ready(sw, POLLIN));
	fence_signal(fd, rf);
	ATF_CHECK(ready(sw, POLLIN));
	ATF_REQUIRE(close(sr) == 0);
	ATF_REQUIRE(close(sw) == 0);

	/*
	 * A writer's fence holds up readers too.  (vgem refuses it while
	 * another fence is unsignalled, as on Linux.)
	 */
	wf = fence_attach(fd, b.handle, VGEM_FENCE_WRITE);
	sr = sync_export(dfd, DMA_BUF_SYNC_READ);
	ATF_CHECK(!ready(sr, POLLIN));
	ATF_CHECK_EQ(sync_fences(sr, &status), 1);
	ATF_CHECK_EQ(status, 0);

	/* The fence, described.  */
	memset(&info, 0, sizeof(info));
	memset(fi, 0, sizeof(fi));
	info.num_fences = 1;
	info.sync_fence_info = (uint64_t)(uintptr_t)fi;
	ATF_REQUIRE_MSG(ioctl(sr, SYNC_IOC_FILE_INFO, &info) == 0, "%s",
	    strerror(errno));
	ATF_CHECK_EQ(info.num_fences, 1);
	ATF_CHECK_STREQ(fi[0].driver_name, "vgem");
	ATF_CHECK_EQ(fi[0].status, 0);
	ATF_CHECK_EQ(fi[0].timestamp_ns, 0);
	ATF_CHECK(info.name[0] != '\0');

	fence_signal(fd, wf);
	ATF_CHECK(ready(sr, POLLIN));
	memset(fi, 0, sizeof(fi));
	ATF_REQUIRE(ioctl(sr, SYNC_IOC_FILE_INFO, &info) == 0);
	ATF_CHECK_EQ(info.status, 1);
	ATF_CHECK_EQ(fi[0].status, 1);
	ATF_CHECK(fi[0].timestamp_ns != 0);

	/* Flags and padding must be zero.  */
	info.flags = 1;
	ATF_CHECK_ERRNO(EINVAL, ioctl(sr, SYNC_IOC_FILE_INFO, &info) == -1);

	ATF_REQUIRE(close(sr) == 0);
	ATF_REQUIRE(close(dfd) == 0);
	buf_destroy(fd, &b);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(dmabuf_import_sync_file);
ATF_TC_HEAD(dmabuf_import_sync_file, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "DMA_BUF_IOCTL_IMPORT_SYNC_FILE adds a sync file's fence to "
	    "another buffer, as a writer's or a reader's");
}
ATF_TC_BODY(dmabuf_import_sync_file, tc)
{
	struct dma_buf_import_sync_file im;
	struct buf a, b, c;
	uint32_t fence;
	int fd, da, db, dc, sfd;

	fd = vgem_open(tc);
	buf_create(fd, &a, 64, 64);
	buf_create(fd, &b, 64, 64);
	buf_create(fd, &c, 64, 64);
	da = buf_export(fd, a.handle);
	db = buf_export(fd, b.handle);
	dc = buf_export(fd, c.handle);

	fence = fence_attach(fd, a.handle, VGEM_FENCE_WRITE);
	sfd = sync_export(da, DMA_BUF_SYNC_READ);

	memset(&im, 0, sizeof(im));
	im.flags = DMA_BUF_SYNC_WRITE;
	im.fd = sfd;
	ATF_REQUIRE_MSG(ioctl(db, DMA_BUF_IOCTL_IMPORT_SYNC_FILE, &im) == 0,
	    "import: %s", strerror(errno));
	ATF_CHECK(!ready(db, POLLIN));
	ATF_CHECK(!ready(db, POLLOUT));

	im.flags = DMA_BUF_SYNC_READ;
	ATF_REQUIRE(ioctl(dc, DMA_BUF_IOCTL_IMPORT_SYNC_FILE, &im) == 0);
	ATF_CHECK(ready(dc, POLLIN));
	ATF_CHECK(!ready(dc, POLLOUT));

	fence_signal(fd, fence);
	ATF_CHECK(ready(db, POLLIN));
	ATF_CHECK(ready(db, POLLOUT));
	ATF_CHECK(ready(dc, POLLOUT));

	/* Not a sync file; no direction; unknown flags.  */
	im.fd = da;
	ATF_CHECK_ERRNO(EINVAL,
	    ioctl(db, DMA_BUF_IOCTL_IMPORT_SYNC_FILE, &im) == -1);
	im.fd = sfd;
	im.flags = 0;
	ATF_CHECK_ERRNO(EINVAL,
	    ioctl(db, DMA_BUF_IOCTL_IMPORT_SYNC_FILE, &im) == -1);
	im.flags = DMA_BUF_SYNC_RW | DMA_BUF_SYNC_END;
	ATF_CHECK_ERRNO(EINVAL,
	    ioctl(db, DMA_BUF_IOCTL_IMPORT_SYNC_FILE, &im) == -1);

	ATF_REQUIRE(close(sfd) == 0);
	ATF_REQUIRE(close(da) == 0);
	ATF_REQUIRE(close(db) == 0);
	ATF_REQUIRE(close(dc) == 0);
	buf_destroy(fd, &a);
	buf_destroy(fd, &b);
	buf_destroy(fd, &c);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(sync_file_merge);
ATF_TC_HEAD(sync_file_merge, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SYNC_IOC_MERGE: a sync file that signals when both have; "
	    "it carries the given name and both fences");
}
ATF_TC_BODY(sync_file_merge, tc)
{
	struct sync_fence_info fi[3];
	struct sync_merge_data m;
	struct sync_file_info info;
	struct buf a, b;
	uint32_t fa, fb;
	int32_t status;
	int fd, da, db, sa, sb;

	fd = vgem_open(tc);
	buf_create(fd, &a, 64, 64);
	buf_create(fd, &b, 64, 64);
	da = buf_export(fd, a.handle);
	db = buf_export(fd, b.handle);
	fa = fence_attach(fd, a.handle, VGEM_FENCE_WRITE);
	fb = fence_attach(fd, b.handle, VGEM_FENCE_WRITE);
	sa = sync_export(da, DMA_BUF_SYNC_READ);
	sb = sync_export(db, DMA_BUF_SYNC_READ);

	memset(&m, 0, sizeof(m));
	strlcpy(m.name, "both", sizeof(m.name));
	m.fd2 = sb;
	m.fence = -1;
	ATF_REQUIRE_MSG(ioctl(sa, SYNC_IOC_MERGE, &m) == 0, "merge: %s",
	    strerror(errno));
	ATF_REQUIRE(m.fence >= 0);
	ATF_CHECK(!ready(m.fence, POLLIN));

	ATF_CHECK_EQ(sync_fences(m.fence, &status), 2);
	ATF_CHECK_EQ(status, 0);
	memset(&info, 0, sizeof(info));
	memset(fi, 0, sizeof(fi));
	info.num_fences = 1;		/* too few */
	info.sync_fence_info = (uint64_t)(uintptr_t)fi;
	ATF_CHECK_ERRNO(EINVAL, ioctl(m.fence, SYNC_IOC_FILE_INFO, &info) == -1);
	info.num_fences = 3;
	ATF_REQUIRE(ioctl(m.fence, SYNC_IOC_FILE_INFO, &info) == 0);
	ATF_CHECK_EQ(info.num_fences, 2);
	ATF_CHECK_STREQ(info.name, "both");
	ATF_CHECK_STREQ(fi[0].driver_name, "vgem");
	ATF_CHECK_STREQ(fi[1].driver_name, "vgem");

	fence_signal(fd, fa);
	ATF_CHECK(ready(sa, POLLIN));
	ATF_CHECK(!ready(m.fence, POLLIN));
	fence_signal(fd, fb);
	ATF_CHECK(ready(m.fence, POLLIN));
	ATF_CHECK_EQ(sync_fences(m.fence, &status), 2);
	ATF_CHECK_EQ(status, 1);
	ATF_REQUIRE(close(m.fence) == 0);

	/* fd2 not a sync file; flags must be zero.  */
	m.fd2 = da;
	ATF_CHECK_ERRNO(ENOENT, ioctl(sa, SYNC_IOC_MERGE, &m) == -1);
	m.fd2 = sb;
	m.flags = 1;
	ATF_CHECK_ERRNO(EINVAL, ioctl(sa, SYNC_IOC_MERGE, &m) == -1);

	ATF_REQUIRE(close(sa) == 0);
	ATF_REQUIRE(close(sb) == 0);
	ATF_REQUIRE(close(da) == 0);
	ATF_REQUIRE(close(db) == 0);
	buf_destroy(fd, &a);
	buf_destroy(fd, &b);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(dmabuf_set_name);
ATF_TC_HEAD(dmabuf_set_name, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "DMA_BUF_SET_NAME takes the string's address as its argument, "
	    "as on Linux, and refuses names longer than DMA_BUF_NAME_LEN");
}
ATF_TC_BODY(dmabuf_set_name, tc)
{
	char longname[DMA_BUF_NAME_LEN + 1];
	struct buf b;
	int fd, dfd;

	fd = vgem_open(tc);
	buf_create(fd, &b, 64, 64);
	dfd = buf_export(fd, b.handle);

	ATF_CHECK_MSG(ioctl(dfd, DMA_BUF_SET_NAME, "t_vgem") == 0, "%s",
	    strerror(errno));
	ATF_CHECK(ioctl(dfd, DMA_BUF_SET_NAME_B, "renamed") == 0);
	memset(longname, 'x', DMA_BUF_NAME_LEN);
	longname[DMA_BUF_NAME_LEN] = '\0';
	ATF_CHECK_ERRNO(EINVAL, ioctl(dfd, DMA_BUF_SET_NAME, longname) == -1);
	longname[DMA_BUF_NAME_LEN - 1] = '\0';
	ATF_CHECK(ioctl(dfd, DMA_BUF_SET_NAME, longname) == 0);

	ATF_REQUIRE(close(dfd) == 0);
	buf_destroy(fd, &b);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, buffer_export);
	ATF_TP_ADD_TC(tp, fence_poll);
	ATF_TP_ADD_TC(tp, share_other_device);
	ATF_TP_ADD_TC(tp, share_vc4_reach);
	ATF_TP_ADD_TC(tp, dmabuf_sync);
	ATF_TP_ADD_TC(tp, dmabuf_export_sync_file);
	ATF_TP_ADD_TC(tp, dmabuf_import_sync_file);
	ATF_TP_ADD_TC(tp, sync_file_merge);
	ATF_TP_ADD_TC(tp, dmabuf_set_name);
	return atf_no_error();
}
