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
 * Kernel-side tests of drm2's dma-bufs and sync files on Linux files
 * (linux_dma_buf.c, linux_sync_file.c); see drm_linux_tests.h.  Run in
 * a rump process of their own, for its descriptor table.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/kthread.h>
#include <sys/poll.h>
#include <sys/stat.h>
#include <sys/systm.h>
#include <sys/unistd.h>

#include <linux/dma-buf.h>
#include <linux/dma-fence.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/iosys-map.h>
#include <linux/module.h>
#include <linux/sync_file.h>

#include <rump/rump.h>
#include <rump-sys/kern_if.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

struct exporter {
	unsigned	released, attached, mapped, vmapped;
	char		mem[64];
	struct sg_table	sgt;
};

static int
ex_attach(struct dma_buf *d, struct dma_buf_attachment *a)
{
	struct exporter *e = d->priv;

	e->attached++;
	return 0;
}

static void
ex_detach(struct dma_buf *d, struct dma_buf_attachment *a)
{
	struct exporter *e = d->priv;

	e->attached--;
}

static struct sg_table *
ex_map(struct dma_buf_attachment *a, enum dma_data_direction dir)
{
	struct exporter *e = a->dmabuf->priv;

	e->mapped++;
	return &e->sgt;
}

static void
ex_unmap(struct dma_buf_attachment *a, struct sg_table *sgt,
    enum dma_data_direction dir)
{
	struct exporter *e = a->dmabuf->priv;

	e->mapped--;
}

static void
ex_release(struct dma_buf *d)
{
	struct exporter *e = d->priv;

	e->released++;
}

static int
ex_vmap(struct dma_buf *d, struct iosys_map *map)
{
	struct exporter *e = d->priv;

	e->vmapped++;
	iosys_map_set_vaddr(map, e->mem);
	return 0;
}

static void
ex_vunmap(struct dma_buf *d, struct iosys_map *map)
{
	struct exporter *e = d->priv;

	e->vmapped--;
}

static const struct dma_buf_ops ex_ops = {
	.attach = ex_attach,
	.detach = ex_detach,
	.map_dma_buf = ex_map,
	.unmap_dma_buf = ex_unmap,
	.release = ex_release,
	.vmap = ex_vmap,
	.vunmap = ex_vunmap,
};

static const char *
test_name(struct dma_fence *f)
{
	return "dmabuftest";
}

static const struct dma_fence_ops test_fence_ops = {
	.get_driver_name = test_name,
	.get_timeline_name = test_name,
};

/* Hold the descriptor and close it, as close(2) does.  */
static int
close_fd(int fd)
{

	if (fd_getfile(fd) == NULL)
		return EBADF;
	return fd_close(fd);
}

static const char *
dmabuf_body(void)
{
	struct exporter e = { 0 };
	DEFINE_DMA_BUF_EXPORT_INFO(info);
	struct dma_buf *d, *d2;
	struct dma_buf_attachment *a;
	struct sg_table *sgt;
	struct iosys_map m1, m2;
	struct dma_fence *fence, *f2;
	struct sync_file *sf;
	struct device dev;
	struct stat st;
	file_t *fp;
	off_t off;
	int fd, sfd;

	info.ops = &ex_ops;
	info.size = 4096;
	info.priv = &e;

	/* The exporter's module stays as long as the buffer.  */
	d = dma_buf_export(&info);
	CHECK(!IS_ERR(d));
	CHECK(linux_module_stop(THIS_MODULE) == EBUSY);
	dma_buf_put(d);
	CHECK(linux_module_stop(THIS_MODULE) == 0);
	CHECK(dma_buf_export(&info) == ERR_PTR(-ENOENT));
	linux_module_unstop(THIS_MODULE);
	memset(&e, 0, sizeof(e));

	d = dma_buf_export(&info);
	CHECK(!IS_ERR(d));
	CHECK(d->file != NULL && d->resv != NULL && d->size == 4096);

	/*
	 * Into a descriptor and back: the same buffer, another reference.
	 * dma_buf_fd consumes a reference (it passes to the descriptor),
	 * so take one to keep.
	 */
	get_dma_buf(d);
	fd = dma_buf_fd(d, O_CLOEXEC);
	CHECK(fd >= 0);
	d2 = dma_buf_get(fd);
	CHECK(d2 == d);
	dma_buf_put(d2);

	/* Size through lseek(SEEK_END) and fstat.  */
	fp = fd_getfile(fd);
	CHECK(fp != NULL);
	CHECK((*fp->f_ops->fo_seek)(fp, 0, SEEK_END, &off, 0) == 0);
	CHECK(off == 4096);
	CHECK((*fp->f_ops->fo_seek)(fp, 1, SEEK_SET, &off, 0) == EINVAL);
	CHECK((*fp->f_ops->fo_stat)(fp, &st) == 0);
	CHECK(st.st_size == 4096);
	fd_putfile(fd);

	/* Attach, map, unmap, detach.  */
	memset(&dev, 0, sizeof(dev));
	a = dma_buf_attach(d, &dev);
	CHECK(!IS_ERR(a) && e.attached == 1);
	sgt = dma_buf_map_attachment_unlocked(a, DMA_BIDIRECTIONAL);
	CHECK(sgt == &e.sgt && e.mapped == 1);
	dma_buf_unmap_attachment_unlocked(a, sgt, DMA_BIDIRECTIONAL);
	CHECK(e.mapped == 0);
	dma_buf_detach(d, a);
	CHECK(e.attached == 0);

	/* Kernel mappings are shared and counted.  */
	CHECK(dma_buf_vmap_unlocked(d, &m1) == 0);
	CHECK(dma_buf_vmap_unlocked(d, &m2) == 0);
	CHECK(e.vmapped == 1 && m1.vaddr == e.mem && m2.vaddr == e.mem);
	dma_buf_vunmap_unlocked(d, &m2);
	CHECK(e.vmapped == 1);
	dma_buf_vunmap_unlocked(d, &m1);
	CHECK(e.vmapped == 0);

	/* A sync file, installed in a descriptor.  */
	fence = kzalloc(sizeof(*fence), GFP_KERNEL);
	dma_fence_init(fence, &test_fence_ops, NULL,
	    dma_fence_context_alloc(1), 1);
	sf = sync_file_create(fence);
	CHECK(sf != NULL && sf->file != NULL);
	sfd = get_unused_fd_flags(O_CLOEXEC);
	CHECK(sfd >= 0);
	fd_install(sfd, sf->file);
	f2 = sync_file_get_fence(sfd);
	CHECK(f2 == fence);
	dma_fence_put(f2);

	/* poll: ready once the fence signals.  */
	fp = fd_getfile(sfd);
	CHECK(fp != NULL);
	CHECK((*fp->f_ops->fo_poll)(fp, POLLIN) == 0);
	dma_fence_signal(fence);
	CHECK((*fp->f_ops->fo_poll)(fp, POLLIN) == POLLIN);
	fd_putfile(sfd);

	/* Each kind is recognized; the other is refused.  */
	CHECK(sync_file_get_fence(fd) == NULL);
	CHECK(PTR_ERR(dma_buf_get(sfd)) == -EINVAL);
	CHECK(sync_file_get_fence(-1) == NULL);

	/* The exporter's release runs once, after the last reference.  */
	CHECK(close_fd(fd) == 0);
	CHECK(e.released == 0);
	dma_buf_put(d);
	CHECK(e.released == 1);

	CHECK(close_fd(sfd) == 0);
	dma_fence_put(fence);
	return NULL;
}

static void
dmabuf_thread(void *cookie)
{
	const char **msgp = cookie;
	struct lwp *orig = rump_lwproc_curlwp();

	if (rump_lwproc_rfork(RUMP_RFCFDG) != 0) {
		*msgp = "rump_lwproc_rfork failed";
		kthread_exit(0);
	}
	*msgp = dmabuf_body();
	rump_lwproc_releaselwp();
	rump_lwproc_switch(orig);
	kthread_exit(0);
}

const char *
drm_linux_test_dmabuf_basic(void)
{
	const char *msg = "not run";
	struct lwp *l;

	drm_linux_test_setup();
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		dmabuf_thread, &msg, &l, "dmabuftest") == 0);
	CHECK(kthread_join(l) == 0);
	return msg;
}
