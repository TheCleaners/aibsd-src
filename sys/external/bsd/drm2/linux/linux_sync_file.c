/*	$NetBSD: linux_sync_file.c,v 1.4 2026/12/01 06:51:50 riastradh Exp $	*/

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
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
__KERNEL_RCSID(0, "$NetBSD: linux_sync_file.c,v 1.4 2026/12/01 06:51:50 riastradh Exp $");

#include <sys/event.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/poll.h>
#include <sys/select.h>
#include <sys/queue.h>

#include <linux/anon_inodes.h>
#include <linux/dma-fence.h>
#include <linux/dma-fence-unwrap.h>
#include <linux/err.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/sync_file.h>
#include <linux/uaccess.h>

/*
 * Sync files: a fence as a file descriptor.  Each owns a Linux file
 * (see <linux/fs.h>) made with sync_file_fops; the file's release frees
 * it.  poll and kqueue wait for the fence with a fence callback.  The
 * ioctls (<uapi/linux/sync_file.h>) merge two sync files, describe
 * one, and pass on a deadline.
 */

static const struct file_operations sync_file_fops;
static struct sync_file *sync_file_fdget(int);

/*
 * sync_file_create(fence)
 *
 *	A sync file for fence, holding a reference to it, with one
 *	reference to its file for the caller: fd_install(fd,
 *	sync_file->file) passes that to a descriptor; fput drops it.
 */
struct sync_file *
sync_file_create(struct dma_fence *fence)
{
	struct sync_file *sf;
	struct file *file;

	sf = kmem_zalloc(sizeof(*sf), KM_SLEEP);
	mutex_init(&sf->sf_lock, MUTEX_DEFAULT, IPL_VM);
	selinit(&sf->sf_selq);
	sf->sf_polling = false;
	sf->sf_signalled = false;
	sf->sf_fence = dma_fence_get(fence);

	file = anon_inode_getfile("sync_file", &sync_file_fops, sf, O_RDWR);
	if (IS_ERR(file)) {
		dma_fence_put(sf->sf_fence);
		seldestroy(&sf->sf_selq);
		mutex_destroy(&sf->sf_lock);
		kmem_free(sf, sizeof(*sf));
		return NULL;
	}
	sf->file = file;
	return sf;
}

static int
sync_file_release(struct inode *inode, struct file *file)
{
	struct sync_file *sf = file->private_data;

	if (sf->sf_polling)
		dma_fence_remove_callback(sf->sf_fence, &sf->sf_fcb);
	dma_fence_put(sf->sf_fence);
	sf->sf_fence = NULL;
	seldestroy(&sf->sf_selq);
	mutex_destroy(&sf->sf_lock);

	kmem_free(sf, sizeof(*sf));

	return 0;
}

static void
sync_file_fence_cb(struct dma_fence *fence, struct dma_fence_cb *fcb)
{
	struct sync_file *sf = container_of(fcb, struct sync_file, sf_fcb);

	mutex_enter(&sf->sf_lock);
	sf->sf_signalled = true;
	selnotify(&sf->sf_selq, POLLIN, NOTE_SUBMIT);
	mutex_exit(&sf->sf_lock);
}

static __poll_t
sync_file_poll(struct file *file, poll_table *pt)
{
	struct sync_file *sf = file->private_data;
	int events = pt ? pt->pt_events : POLLIN;
	int revents = 0;
	int ret;

	if ((events & POLLIN) == 0)
		return 0;

	mutex_enter(&sf->sf_lock);
	if (sf->sf_signalled) {
		revents |= POLLIN;
	} else if (sf->sf_polling) {
		selrecord(curlwp, &sf->sf_selq);
	} else {
		sf->sf_polling = true;
		mutex_exit(&sf->sf_lock);
		ret = dma_fence_add_callback(sf->sf_fence, &sf->sf_fcb,
		    sync_file_fence_cb);
		mutex_enter(&sf->sf_lock);
		if (ret < 0) {
			sf->sf_signalled = true;
			selnotify(&sf->sf_selq, POLLIN, NOTE_SUBMIT);
			revents |= POLLIN;
		} else {
			selrecord(curlwp, &sf->sf_selq);
		}
	}
	mutex_exit(&sf->sf_lock);

	return revents;
}

static const struct filterops sync_file_filtops;

static int
sync_file_kqfilter(struct file *file, struct knote *kn)
{
	struct sync_file *sf = file->private_data;

	switch (kn->kn_filter) {
	case EVFILT_READ:
		kn->kn_fop = &sync_file_filtops;
		kn->kn_hook = sf;
		mutex_enter(&sf->sf_lock);
		klist_insert(&sf->sf_selq.sel_klist, kn);
		mutex_exit(&sf->sf_lock);
		return 0;
	default:
		return EINVAL;
	}
}

static void
filt_sync_file_detach(struct knote *kn)
{
	struct sync_file *sf = kn->kn_hook;

	mutex_enter(&sf->sf_lock);
	klist_remove(&sf->sf_selq.sel_klist, kn);
	mutex_exit(&sf->sf_lock);
}

static int
filt_sync_file_event(struct knote *kn, long hint)
{
	struct sync_file *sf = kn->kn_hook;
	int ret;

	if (hint == NOTE_SUBMIT)
		KASSERT(mutex_owned(&sf->sf_lock));
	else
		mutex_enter(&sf->sf_lock);

	if (sf->sf_signalled) {
		kn->kn_data = 0; /* XXX Does this work??  */
		ret = 1;
	} else if (sf->sf_polling) {
		ret = 0;
	} else {
		sf->sf_polling = true;
		mutex_exit(&sf->sf_lock);
		ret = dma_fence_add_callback(sf->sf_fence, &sf->sf_fcb,
		    sync_file_fence_cb);
		mutex_enter(&sf->sf_lock);
		if (ret < 0) {
			sf->sf_signalled = true;
			selnotify(&sf->sf_selq, POLLIN, NOTE_SUBMIT);
			kn->kn_data = 0;
			ret = 1;
		} else {
			selrecord(curlwp, &sf->sf_selq);
			ret = 0;
		}
	}

	if (hint == NOTE_SUBMIT)
		KASSERT(mutex_owned(&sf->sf_lock));
	else
		mutex_exit(&sf->sf_lock);

	return ret;
}

static const struct filterops sync_file_filtops = {
	.f_flags = FILTEROP_ISFD,
	.f_attach = NULL,
	.f_detach = filt_sync_file_detach,
	.f_event = filt_sync_file_event,
};

/*
 * sync_file_get_fence(fd)
 *
 *	A reference to the fence of the sync file behind fd, or NULL if
 *	fd is not a sync file.
 */
struct dma_fence *
sync_file_get_fence(int fd)
{
	struct sync_file *sf;
	struct dma_fence *fence;

	if ((sf = sync_file_fdget(fd)) == NULL)
		return NULL;
	fence = dma_fence_get(sf->sf_fence);
	fput(sf->file);
	return fence;
}

/* The sync file behind descriptor fd, with a file reference, or NULL.  */
static struct sync_file *
sync_file_fdget(int fd)
{
	struct file *file;

	if ((file = fget(fd)) == NULL)
		return NULL;
	if (file->f_op != &sync_file_fops) {
		fput(file);
		return NULL;
	}
	return file->private_data;
}

/*
 * The name SYNC_IOC_FILE_INFO reports: the one given when merging, or
 * one made from the fence, as Linux makes it.
 */
static void
sync_file_get_name(struct sync_file *sf, char *buf, size_t len)
{
	struct dma_fence *fence = sf->sf_fence;

	if (sf->sf_name[0] != '\0') {
		strlcpy(buf, sf->sf_name, len);
		return;
	}
	snprintf(buf, len, "%s-%s%llu-%lld", dma_fence_driver_name(fence),
	    dma_fence_timeline_name(fence),
	    (unsigned long long)fence->context, (long long)fence->seqno);
}

/*
 * SYNC_IOC_MERGE: a new sync file for this one's fences and fd2's,
 * named by the caller; its descriptor is returned in data->fence.
 */
static long
sync_file_ioctl_merge(struct sync_file *sf, struct sync_merge_data *data)
{
	struct sync_file *sf2, *nsf;
	struct dma_fence *fence;
	int fd, ret;

	if (data->flags != 0 || data->pad != 0)
		return -EINVAL;
	if ((fd = get_unused_fd_flags(O_CLOEXEC)) < 0)
		return fd;
	if ((sf2 = sync_file_fdget(data->fd2)) == NULL) {
		ret = -ENOENT;
		goto out0;
	}
	fence = dma_fence_unwrap_merge(sf->sf_fence, sf2->sf_fence);
	if (fence == NULL) {
		ret = -ENOMEM;
		goto out1;
	}
	nsf = sync_file_create(fence);
	dma_fence_put(fence);
	if (nsf == NULL) {
		ret = -ENOMEM;
		goto out1;
	}
	data->name[sizeof(data->name) - 1] = '\0';
	strlcpy(nsf->sf_name, data->name, sizeof(nsf->sf_name));
	data->fence = fd;
	fd_install(fd, nsf->file);
	fput(sf2->file);
	return 0;

out1:	fput(sf2->file);
out0:	put_unused_fd(fd);
	return ret;
}

static void
sync_fill_fence_info(struct dma_fence *fence, struct sync_fence_info *fi)
{

	strlcpy(fi->obj_name, dma_fence_timeline_name(fence),
	    sizeof(fi->obj_name));
	strlcpy(fi->driver_name, dma_fence_driver_name(fence),
	    sizeof(fi->driver_name));
	fi->status = dma_fence_get_status(fence);
	fi->flags = 0;
	fi->timestamp_ns = fi->status != 0 ?
	    ktime_to_ns(dma_fence_timestamp(fence)) : 0;
}

/*
 * SYNC_IOC_FILE_INFO: the name and status, and the number of fences.
 * If the caller passes num_fences > 0, it must be room for all of
 * them, and each is described in the user's array.
 */
static long
sync_file_ioctl_fence_info(struct sync_file *sf, struct sync_file_info *info)
{
	struct dma_fence_unwrap iter;
	struct sync_fence_info *fi;
	struct dma_fence *f;
	unsigned n = 0, i = 0;
	int ret;

	if (info->flags != 0 || info->pad != 0)
		return -EINVAL;
	dma_fence_unwrap_for_each(f, &iter, sf->sf_fence)
		n++;

	if (info->num_fences != 0) {
		if (info->num_fences < n)
			return -EINVAL;
		fi = kcalloc(n, sizeof(*fi), GFP_KERNEL);
		if (fi == NULL)
			return -ENOMEM;
		/*
		 * A chain may drop signalled links between the two walks,
		 * so this one can find fewer; not more than counted are
		 * reported, and the walk runs to the end (stopping early
		 * would keep a link's reference).
		 */
		dma_fence_unwrap_for_each(f, &iter, sf->sf_fence) {
			if (i < n)
				sync_fill_fence_info(f, &fi[i]);
			i++;
		}
		n = MIN(n, i);
		ret = copy_to_user(u64_to_user_ptr(info->sync_fence_info), fi,
		    n * sizeof(*fi));
		kfree(fi);
		if (ret)
			return -EFAULT;
	}

	sync_file_get_name(sf, info->name, sizeof(info->name));
	info->status = dma_fence_get_status(sf->sf_fence);
	info->num_fences = n;
	return 0;
}

/* SYNC_IOC_SET_DEADLINE: tell the fence's driver when it is wanted.  */
static long
sync_file_ioctl_set_deadline(struct sync_file *sf,
    const struct sync_set_deadline *ts)
{

	if (ts->pad != 0)
		return -EINVAL;
	dma_fence_set_deadline(sf->sf_fence, ns_to_ktime(ts->deadline_ns));
	return 0;
}

/* The argument is the kernel's copy of the structure (<asm/uaccess.h>). */
static long
sync_file_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct sync_file *sf = file->private_data;

	switch (cmd) {
	case SYNC_IOC_MERGE:
		return sync_file_ioctl_merge(sf, (void *)arg);
	case SYNC_IOC_FILE_INFO:
		return sync_file_ioctl_fence_info(sf, (void *)arg);
	case SYNC_IOC_SET_DEADLINE:
		return sync_file_ioctl_set_deadline(sf, (const void *)arg);
	default:
		return -ENOTTY;
	}
}

static const struct file_operations sync_file_fops = {
	.release = sync_file_release,
	.poll = sync_file_poll,
	.unlocked_ioctl = sync_file_ioctl,
	.compat_ioctl = sync_file_ioctl,	/* same layouts */
	.netbsd_kqfilter = sync_file_kqfilter,
};
