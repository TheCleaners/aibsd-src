/*	$NetBSD: linux_dma_buf.c,v 1.17 2024/05/20 11:35:10 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_dma_buf.c,v 1.17 2024/05/20 11:35:10 riastradh Exp $");

/*
 * dma-bufs on Linux files.
 *
 * A dma-buf owns a Linux file made with its own file_operations
 * (dma_buf_fops): get_dma_buf/dma_buf_put are the file's references,
 * and when the last goes, the file's release calls the exporter's
 * ops->release and frees the dma-buf.  dma_buf_fd installs the file
 * in a descriptor; dma_buf_get finds it again by its file_operations.
 * poll and kqueue wait on the reservation object (dma_resv_do_poll,
 * dma_resv_kqfilter); lseek(SEEK_END) reports the size (libdrm
 * relies on it); mmap calls the exporter (linux_mmap.c for VMAs).
 * The ioctls (<uapi/linux/dma-buf.h>) bracket CPU access, move fences
 * out to and in from sync files, and name the buffer.
 *
 * Locking, as in Linux: dma_buf_map_attachment and dma_buf_vmap
 * require the reservation lock; the _unlocked variants take it.
 */

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/fcntl.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/systm.h>

#include <linux/anon_inodes.h>
#include <linux/mm.h>
#include <linux/dma-buf.h>
#include <linux/dma-fence-unwrap.h>
#include <linux/dma-resv.h>
#include <linux/err.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/sync_file.h>
#include <linux/uaccess.h>

#include <uapi/linux/dma-buf.h>

static const struct file_operations dma_buf_fops;

static size_t
dma_buf_alloc_size(bool internal_resv)
{

	return internal_resv ? offsetof(struct dma_buf, db_resv_int[1]) :
	    sizeof(struct dma_buf);
}

static bool
dma_buf_has_internal_resv(struct dma_buf *dmabuf)
{

	return dmabuf->resv == &dmabuf->db_resv_int[0];
}

/* The file's release: the last reference is gone.  */
static int
dma_buf_file_release(struct inode *inode, struct file *file)
{
	struct dma_buf *dmabuf = file->private_data;
	struct module *owner = dmabuf->owner;
	bool internal = dma_buf_has_internal_resv(dmabuf);

	KASSERTMSG(list_empty(&dmabuf->attachments),
	    "dma-buf %p released with attachments", dmabuf);
	KASSERT(dmabuf->vmapping_counter == 0);

	(*dmabuf->ops->release)(dmabuf);

	kfree(dmabuf->name);
	dma_resv_poll_fini(&dmabuf->db_resv_poll);
	mutex_destroy(&dmabuf->db_lock);
	if (internal)
		dma_resv_fini(dmabuf->resv);
	kmem_free(dmabuf, dma_buf_alloc_size(internal));
	module_put(owner);
	return 0;
}

static __poll_t
dma_buf_file_poll(struct file *file, poll_table *pt)
{
	struct dma_buf *dmabuf = file->private_data;

	return dma_resv_do_poll(dmabuf->resv, pt ? pt->pt_events : 0,
	    &dmabuf->db_resv_poll);
}

static int
dma_buf_file_kqfilter(struct file *file, struct knote *kn)
{
	struct dma_buf *dmabuf = file->private_data;

	return dma_resv_kqfilter(dmabuf->resv, kn, &dmabuf->db_resv_poll);
}

/* Only offset 0 from the start or the end: how user space gets the size. */
static loff_t
dma_buf_file_llseek(struct file *file, loff_t offset, int whence)
{
	struct dma_buf *dmabuf = file->private_data;

	if (offset != 0)
		return -EINVAL;
	switch (whence) {
	case SEEK_SET:
		return 0;
	case SEEK_END:
		return dmabuf->size;
	default:
		return -EINVAL;
	}
}

/* mmap of the dma-buf's own descriptor: the exporter maps it.  */
static int
dma_buf_file_mmap(struct file *file, struct vm_area_struct *vma)
{
	struct dma_buf *dmabuf = file->private_data;

	if (dmabuf->ops->mmap == NULL)
		return -EINVAL;
	if (vma->vm_pgoff + vma_pages(vma) < vma->vm_pgoff ||
	    vma->vm_pgoff + vma_pages(vma) > dmabuf->size >> PAGE_SHIFT)
		return -EINVAL;
	return (*dmabuf->ops->mmap)(dmabuf, vma);
}

/* DMA_BUF_IOCTL_SYNC: begin or end CPU access in the given directions.  */
static long
dma_buf_ioctl_sync(struct dma_buf *dmabuf, const struct dma_buf_sync *sync)
{
	enum dma_data_direction dir;

	if (sync->flags & ~(uint64_t)DMA_BUF_SYNC_VALID_FLAGS_MASK)
		return -EINVAL;
	switch (sync->flags & DMA_BUF_SYNC_RW) {
	case DMA_BUF_SYNC_READ:
		dir = DMA_FROM_DEVICE;
		break;
	case DMA_BUF_SYNC_WRITE:
		dir = DMA_TO_DEVICE;
		break;
	case DMA_BUF_SYNC_RW:
		dir = DMA_BIDIRECTIONAL;
		break;
	default:
		return -EINVAL;
	}
	if (sync->flags & DMA_BUF_SYNC_END)
		return dma_buf_end_cpu_access(dmabuf, dir);
	return dma_buf_begin_cpu_access(dmabuf, dir);
}

/*
 * DMA_BUF_SET_NAME: a name for the buffer, from the user string at
 * uname (the ioctl's argument itself; see <uapi/linux/dma-buf.h>).
 * Refused while devices are attached, as Linux documents.
 */
static long
dma_buf_set_name(struct dma_buf *dmabuf, const char __user *uname)
{
	char *name, *old;
	long len;

	name = kmalloc(DMA_BUF_NAME_LEN, GFP_KERNEL);
	if (name == NULL)
		return -ENOMEM;
	len = strncpy_from_user(name, uname, DMA_BUF_NAME_LEN);
	if (len < 0 || len == DMA_BUF_NAME_LEN) {
		kfree(name);
		return len < 0 ? len : -EINVAL;
	}

	mutex_enter(&dmabuf->db_lock);
	if (!list_empty(&dmabuf->attachments)) {
		mutex_exit(&dmabuf->db_lock);
		kfree(name);
		return -EBUSY;
	}
	old = __UNCONST(dmabuf->name);
	dmabuf->name = name;
	mutex_exit(&dmabuf->db_lock);
	kfree(old);
	return 0;
}

/*
 * DMA_BUF_IOCTL_EXPORT_SYNC_FILE: a sync file for the fences a reader
 * (DMA_BUF_SYNC_READ) or a writer (DMA_BUF_SYNC_WRITE) of the buffer
 * would wait for now; already signalled if there are none.
 */
static long
dma_buf_export_sync_file(struct dma_buf *dmabuf,
    struct dma_buf_export_sync_file *arg)
{
	struct dma_fence *fence;
	struct sync_file *sf;
	int fd, ret;

	if ((arg->flags & ~DMA_BUF_SYNC_RW) != 0 ||
	    (arg->flags & DMA_BUF_SYNC_RW) == 0)
		return -EINVAL;

	if ((fd = get_unused_fd_flags(O_CLOEXEC)) < 0)
		return fd;
	ret = dma_resv_get_singleton(dmabuf->resv,
	    dma_resv_usage_rw(arg->flags & DMA_BUF_SYNC_WRITE), &fence);
	if (ret)
		goto fail;
	if (fence == NULL)
		fence = dma_fence_get_stub();
	sf = sync_file_create(fence);
	dma_fence_put(fence);
	if (sf == NULL) {
		ret = -ENOMEM;
		goto fail;
	}
	arg->fd = fd;
	fd_install(fd, sf->file);
	return 0;

fail:	put_unused_fd(fd);
	return ret;
}

/*
 * DMA_BUF_IOCTL_IMPORT_SYNC_FILE: add the sync file's fences to the
 * buffer, as a writer's (DMA_BUF_SYNC_WRITE: everyone waits for them)
 * or a reader's (only writers wait).
 */
static long
dma_buf_import_sync_file(struct dma_buf *dmabuf,
    const struct dma_buf_import_sync_file *arg)
{
	struct dma_fence_unwrap iter;
	struct dma_fence *fence, *f;
	enum dma_resv_usage usage;
	unsigned n = 0;
	int ret;

	if ((arg->flags & ~DMA_BUF_SYNC_RW) != 0 ||
	    (arg->flags & DMA_BUF_SYNC_RW) == 0)
		return -EINVAL;
	if ((fence = sync_file_get_fence(arg->fd)) == NULL)
		return -EINVAL;
	usage = (arg->flags & DMA_BUF_SYNC_WRITE) ? DMA_RESV_USAGE_WRITE :
	    DMA_RESV_USAGE_READ;

	dma_fence_unwrap_for_each(f, &iter, fence)
		n++;
	dma_resv_lock(dmabuf->resv, NULL);
	ret = dma_resv_reserve_fences(dmabuf->resv, n);
	if (ret == 0) {
		dma_fence_unwrap_for_each(f, &iter, fence)
			dma_resv_add_fence(dmabuf->resv, f, usage);
	}
	dma_resv_unlock(dmabuf->resv);
	dma_fence_put(fence);
	return ret;
}

/*
 * The ioctls.  The argument is the kernel's copy of the user's
 * structure (see <asm/uaccess.h>), except for DMA_BUF_SET_NAME, which
 * has none: there it is the user's string pointer.
 */
static long
dma_buf_file_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct dma_buf *dmabuf = file->private_data;

	switch (cmd) {
	case DMA_BUF_IOCTL_SYNC:
		return dma_buf_ioctl_sync(dmabuf, (const void *)arg);
	case DMA_BUF_SET_NAME:
		return dma_buf_set_name(dmabuf, (const char __user *)arg);
	case DMA_BUF_IOCTL_EXPORT_SYNC_FILE:
		return dma_buf_export_sync_file(dmabuf, (void *)arg);
	case DMA_BUF_IOCTL_IMPORT_SYNC_FILE:
		return dma_buf_import_sync_file(dmabuf, (const void *)arg);
	default:
		return -ENOTTY;
	}
}

static const struct file_operations dma_buf_fops = {
	.release = dma_buf_file_release,
	.mmap = dma_buf_file_mmap,
	.poll = dma_buf_file_poll,
	.llseek = dma_buf_file_llseek,
	.unlocked_ioctl = dma_buf_file_ioctl,
	.compat_ioctl = dma_buf_file_ioctl,	/* same layouts */
	.netbsd_kqfilter = dma_buf_file_kqfilter,
};

bool
is_dma_buf_file(struct file *file)
{

	return file->f_op == &dma_buf_fops;
}

/*
 * dma_buf_export(info)
 *
 *	Make a dma-buf of the exporter's buffer info->priv, with one
 *	reference for the caller.  Uses info->resv, or a reservation
 *	object of its own.
 */
struct dma_buf *
dma_buf_export(const struct dma_buf_export_info *info)
{
	struct dma_buf *dmabuf;
	struct inode *inode;
	struct file *file;
	bool internal = (info->resv == NULL);

	if (info->ops == NULL || info->ops->map_dma_buf == NULL ||
	    info->ops->unmap_dma_buf == NULL || info->ops->release == NULL)
		return ERR_PTR(-EINVAL);
	if ((info->ops->pin == NULL) != (info->ops->unpin == NULL))
		return ERR_PTR(-EINVAL);

	/* The exporter's operations are needed as long as the buffer is.  */
	if (!try_module_get(info->owner))
		return ERR_PTR(-ENOENT);
	inode = alloc_anon_inode(NULL);
	if (IS_ERR(inode)) {
		module_put(info->owner);
		return ERR_CAST(inode);
	}
	inode->i_size = info->size;

	dmabuf = kmem_zalloc(dma_buf_alloc_size(internal), KM_SLEEP);
	dmabuf->priv = info->priv;
	dmabuf->ops = info->ops;
	dmabuf->size = info->size;
	dmabuf->exp_name = info->exp_name;
	dmabuf->owner = info->owner;
	INIT_LIST_HEAD(&dmabuf->attachments);
	mutex_init(&dmabuf->db_lock, MUTEX_DEFAULT, IPL_NONE);
	dma_resv_poll_init(&dmabuf->db_resv_poll);
	if (internal) {
		dmabuf->resv = &dmabuf->db_resv_int[0];
		dma_resv_init(dmabuf->resv);
	} else {
		dmabuf->resv = info->resv;
	}

	file = linux_file_alloc(&dma_buf_fops, dmabuf,
	    O_RDWR | (info->flags & O_NONBLOCK), inode);
	iput(inode);		/* the file holds it now */
	if (file == NULL) {
		dma_resv_poll_fini(&dmabuf->db_resv_poll);
		mutex_destroy(&dmabuf->db_lock);
		if (internal)
			dma_resv_fini(dmabuf->resv);
		kmem_free(dmabuf, dma_buf_alloc_size(internal));
		module_put(info->owner);
		return ERR_PTR(-ENOMEM);
	}
	dmabuf->file = file;
	return dmabuf;
}

/* Install in descriptor fd (from get_unused_fd_flags), passing a ref. */
void
dma_buf_fd_install(struct dma_buf *dmabuf, int fd)
{

	fd_install(fd, dmabuf->file);
}

int
dma_buf_fd(struct dma_buf *dmabuf, int flags)
{
	int fd;

	if (dmabuf == NULL || dmabuf->file == NULL)
		return -EINVAL;
	fd = get_unused_fd_flags(flags);
	if (fd < 0)
		return fd;
	dma_buf_fd_install(dmabuf, fd);
	return fd;
}

/* The dma-buf behind descriptor fd, with a new reference.  */
struct dma_buf *
dma_buf_get(int fd)
{
	struct file *file;

	if ((file = fget(fd)) == NULL)
		return ERR_PTR(-EBADF);
	if (!is_dma_buf_file(file)) {
		fput(file);
		return ERR_PTR(-EINVAL);
	}
	return file->private_data;
}

void
get_dma_buf(struct dma_buf *dmabuf)
{

	get_file(dmabuf->file);
}

void
dma_buf_put(struct dma_buf *dmabuf)
{

	if (dmabuf == NULL)
		return;
	fput(dmabuf->file);
}

/*
 * Attachments
 */

struct dma_buf_attachment *
dma_buf_dynamic_attach(struct dma_buf *dmabuf, struct device *dev,
    const struct dma_buf_attach_ops *importer_ops, void *importer_priv)
{
	struct dma_buf_attachment *attach;
	int ret;

	if (dmabuf == NULL || dev == NULL)
		return ERR_PTR(-EINVAL);
	if (importer_ops != NULL && importer_ops->invalidate_mappings == NULL)
		return ERR_PTR(-EINVAL);

	attach = kmem_zalloc(sizeof(*attach), KM_SLEEP);
	attach->dmabuf = dmabuf;
	attach->dev = dev;
	attach->importer_ops = importer_ops;
	attach->importer_priv = importer_priv;
	attach->peer2peer = importer_ops != NULL &&
	    importer_ops->allow_peer2peer;

	if (dmabuf->ops->attach != NULL) {
		ret = (*dmabuf->ops->attach)(dmabuf, attach);
		if (ret) {
			kmem_free(attach, sizeof(*attach));
			return ERR_PTR(ret);
		}
	}
	dma_resv_lock(dmabuf->resv, NULL);
	list_add(&attach->node, &dmabuf->attachments);
	dma_resv_unlock(dmabuf->resv);
	return attach;
}

/*
 * The exporter is moving dmabuf: tell each dynamic importer to drop its
 * mappings, which it remaps on next use.  The caller holds the
 * reservation, which also protects the list of attachments here.
 */
void
dma_buf_invalidate_mappings(struct dma_buf *dmabuf)
{
	struct dma_buf_attachment *attach;

	dma_resv_assert_held(dmabuf->resv);
	list_for_each_entry(attach, &dmabuf->attachments, node) {
		if (attach->importer_ops != NULL)
			(*attach->importer_ops->invalidate_mappings)(attach);
	}
}

struct dma_buf_attachment *
dma_buf_attach(struct dma_buf *dmabuf, struct device *dev)
{

	return dma_buf_dynamic_attach(dmabuf, dev, NULL, NULL);
}

void
dma_buf_detach(struct dma_buf *dmabuf, struct dma_buf_attachment *attach)
{

	if (dmabuf == NULL || attach == NULL)
		return;
	KASSERT(attach->dmabuf == dmabuf);
	dma_resv_lock(dmabuf->resv, NULL);
	list_del(&attach->node);
	dma_resv_unlock(dmabuf->resv);
	if (dmabuf->ops->detach != NULL)
		(*dmabuf->ops->detach)(dmabuf, attach);
	kmem_free(attach, sizeof(*attach));
}

/* Keep the buffer where it is (dynamic importers).  Lock held.  */
int
dma_buf_pin(struct dma_buf_attachment *attach)
{
	struct dma_buf *dmabuf = attach->dmabuf;

	dma_resv_assert_held(dmabuf->resv);
	if (dmabuf->ops->pin == NULL)
		return 0;
	return (*dmabuf->ops->pin)(attach);
}

void
dma_buf_unpin(struct dma_buf_attachment *attach)
{
	struct dma_buf *dmabuf = attach->dmabuf;

	dma_resv_assert_held(dmabuf->resv);
	if (dmabuf->ops->unpin != NULL)
		(*dmabuf->ops->unpin)(attach);
}

/*
 * Map for the importer's device.  Caller holds the reservation lock.
 * A non-dynamic importer of a dynamic exporter's buffer cannot follow
 * moves, so the buffer is pinned while mapped.
 */
struct sg_table *
dma_buf_map_attachment(struct dma_buf_attachment *attach,
    enum dma_data_direction dir)
{
	struct dma_buf *dmabuf = attach->dmabuf;
	struct sg_table *sgt;
	bool pin = !dma_buf_attachment_is_dynamic(attach) &&
	    dma_buf_is_dynamic(dmabuf);
	int ret;

	dma_resv_assert_held(dmabuf->resv);
	if (pin) {
		ret = dma_buf_pin(attach);
		if (ret)
			return ERR_PTR(ret);
	}
	sgt = (*dmabuf->ops->map_dma_buf)(attach, dir);
	if (sgt == NULL)
		sgt = ERR_PTR(-ENOMEM);
	if (IS_ERR(sgt) && pin)
		dma_buf_unpin(attach);
	return sgt;
}

struct sg_table *
dma_buf_map_attachment_unlocked(struct dma_buf_attachment *attach,
    enum dma_data_direction dir)
{
	struct sg_table *sgt;

	dma_resv_lock(attach->dmabuf->resv, NULL);
	sgt = dma_buf_map_attachment(attach, dir);
	dma_resv_unlock(attach->dmabuf->resv);
	return sgt;
}

void
dma_buf_unmap_attachment(struct dma_buf_attachment *attach,
    struct sg_table *sgt, enum dma_data_direction dir)
{
	struct dma_buf *dmabuf = attach->dmabuf;

	dma_resv_assert_held(dmabuf->resv);
	(*dmabuf->ops->unmap_dma_buf)(attach, sgt, dir);
	if (!dma_buf_attachment_is_dynamic(attach) &&
	    dma_buf_is_dynamic(dmabuf))
		dma_buf_unpin(attach);
}

void
dma_buf_unmap_attachment_unlocked(struct dma_buf_attachment *attach,
    struct sg_table *sgt, enum dma_data_direction dir)
{

	dma_resv_lock(attach->dmabuf->resv, NULL);
	dma_buf_unmap_attachment(attach, sgt, dir);
	dma_resv_unlock(attach->dmabuf->resv);
}

/*
 * CPU access
 */

/*
 * dma_buf_begin_cpu_access(dmabuf, dir)
 *
 *	Before the CPU touches the buffer: wait for the implicit fences
 *	the access must follow (a writer's, or for writing all), then let
 *	the exporter make the memory coherent.  Interruptible.
 */
int
dma_buf_begin_cpu_access(struct dma_buf *dmabuf,
    enum dma_data_direction dir)
{
	bool write = dir == DMA_BIDIRECTIONAL || dir == DMA_TO_DEVICE;
	long ret;

	ret = dma_resv_wait_timeout(dmabuf->resv, dma_resv_usage_rw(write),
	    true, MAX_SCHEDULE_TIMEOUT);
	if (ret < 0)
		return ret;
	if (dmabuf->ops->begin_cpu_access == NULL)
		return 0;
	return (*dmabuf->ops->begin_cpu_access)(dmabuf, dir);
}

int
dma_buf_end_cpu_access(struct dma_buf *dmabuf, enum dma_data_direction dir)
{

	if (dmabuf->ops->end_cpu_access == NULL)
		return 0;
	return (*dmabuf->ops->end_cpu_access)(dmabuf, dir);
}

/*
 * dma_buf_vmap(dmabuf, map)
 *
 *	A kernel mapping of the whole buffer, shared and counted.
 *	Caller holds the reservation lock.
 */
int
dma_buf_vmap(struct dma_buf *dmabuf, struct iosys_map *map)
{
	struct iosys_map ptr;
	int ret;

	iosys_map_clear(map);
	if (dmabuf->ops->vmap == NULL)
		return -EINVAL;
	dma_resv_assert_held(dmabuf->resv);

	if (dmabuf->vmapping_counter != 0) {
		dmabuf->vmapping_counter++;
		KASSERT(!iosys_map_is_null(&dmabuf->vmap_ptr));
		*map = dmabuf->vmap_ptr;
		return 0;
	}
	ret = (*dmabuf->ops->vmap)(dmabuf, &ptr);
	if (ret)
		return ret;
	dmabuf->vmap_ptr = ptr;
	dmabuf->vmapping_counter = 1;
	*map = ptr;
	return 0;
}

void
dma_buf_vunmap(struct dma_buf *dmabuf, struct iosys_map *map)
{

	dma_resv_assert_held(dmabuf->resv);
	KASSERT(dmabuf->vmapping_counter > 0);
	KASSERT(iosys_map_is_equal(&dmabuf->vmap_ptr, map));
	if (--dmabuf->vmapping_counter == 0) {
		if (dmabuf->ops->vunmap != NULL)
			(*dmabuf->ops->vunmap)(dmabuf, map);
		iosys_map_clear(&dmabuf->vmap_ptr);
	}
}

int
dma_buf_vmap_unlocked(struct dma_buf *dmabuf, struct iosys_map *map)
{
	int ret;

	dma_resv_lock(dmabuf->resv, NULL);
	ret = dma_buf_vmap(dmabuf, map);
	dma_resv_unlock(dmabuf->resv);
	return ret;
}

void
dma_buf_vunmap_unlocked(struct dma_buf *dmabuf, struct iosys_map *map)
{

	dma_resv_lock(dmabuf->resv, NULL);
	dma_buf_vunmap(dmabuf, map);
	dma_resv_unlock(dmabuf->resv);
}

/*
 * dma_buf_mmap(dmabuf, vma, pgoff)
 *
 *	Map pages [pgoff, pgoff + vma_pages(vma)) of the dma-buf into vma
 *	(for importers whose own mmap forwards to the exporter): the VMA
 *	becomes the dma-buf file's, and the exporter's ops->mmap sets it
 *	up.  See linux_mmap.c for VMAs.
 */
int
dma_buf_mmap(struct dma_buf *dmabuf, struct vm_area_struct *vma,
    unsigned long pgoff)
{

	if (dmabuf->ops->mmap == NULL)
		return -EINVAL;
	if (pgoff + vma_pages(vma) < pgoff)
		return -EOVERFLOW;
	if (pgoff + vma_pages(vma) > dmabuf->size >> PAGE_SHIFT)
		return -EINVAL;
	vma_set_file(vma, dmabuf->file);
	vma->vm_pgoff = pgoff;
	return (*dmabuf->ops->mmap)(dmabuf, vma);
}
