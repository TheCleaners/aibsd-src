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
 * Linux files on NetBSD.
 *
 * A Linux struct file is its own object: created by Linux code
 * (anon_inode_getfile) or by NetBSD glue opening a Linux character
 * device, refcounted (get_file/fput), released through its
 * file_operations when the last reference goes.
 *
 * Installing one in a descriptor (fd_install) attaches it to a NetBSD
 * file_t whose fileops (linux_fileops, below) call the Linux
 * file_operations; the file_t holds one reference, dropped when NetBSD
 * closes it.  Descriptor numbers are reserved first, as in Linux:
 * get_unused_fd_flags() takes both a number and a file_t from NetBSD
 * (fd_allocfile), kept on the calling task until fd_install() affixes
 * it or put_unused_fd() aborts it.
 *
 * ioctl: NetBSD has already copied the argument into a kernel buffer;
 * the Linux ioctl gets that buffer's address as its "user" pointer, and
 * copy_from_user/copy_to_user serve that range from the buffer (see
 * <asm/uaccess.h>).
 *
 * poll: the file's selinfo is attached to the wait queues its poll
 * method names (poll_wait), whose wakeups selnotify it.
 *
 * Not yet: mmap (comes with GEM storage) and kqueue.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/event.h>
#include <sys/ioccom.h>
#include <sys/kmem.h>
#include <sys/poll.h>
#include <sys/proc.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/systm.h>
#include <sys/uio.h>

#include <uvm/uvm_extern.h>

#include <asm/uaccess.h>

#include <linux/anon_inodes.h>
#include <linux/cdev.h>
#include <linux/err.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/list.h>
#include <linux/poll.h>
#include <linux/pseudo_fs.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/uio.h>
#include <linux/slab.h>
#include <linux/wait.h>
#include <linux/workqueue.h>

/* A VMA now maps file (dma-buf mmap forwarding to its exporter).  */
void
vma_set_file(struct vm_area_struct *vma, struct file *file)
{
	struct file *old = vma->vm_file;

	vma->vm_file = get_file(file);
	fput(old);
}

/* mmap: the Linux file's f_op->mmap on UVM; see linux_mmap.c.  */
static int
linux_fop_mmap(file_t *fp, off_t *offp, size_t size, int prot,
    int *flagsp, int *advicep, struct uvm_object **uobjp, int *maxprotp)
{

	return linux_file_mmap(fp->f_data, offp, size, prot, flagsp, advicep,
	    uobjp, maxprotp);
}

static const struct fileops linux_fileops;

/*
 * Inodes
 */

static struct inode anon_inode;

static void
inode_init(struct inode *ip)
{

	ip->i_count = 1;
	ip->i_mapping = &ip->i_data;
	ip->i_data.host = ip;
}

struct inode *
alloc_anon_inode(struct super_block *sb)
{
	struct inode *ip;

	ip = kzalloc(sizeof(*ip), GFP_KERNEL);
	if (ip == NULL)
		return ERR_PTR(-ENOMEM);
	inode_init(ip);
	return ip;
}

struct inode *
igrab(struct inode *ip)
{

	atomic_inc_uint(&ip->i_count);
	return ip;
}

void
iput(struct inode *ip)
{

	if (ip == NULL || ip->i_static)
		return;
	if (atomic_dec_uint_nv(&ip->i_count) == 0) {
		if (ip->i_data.a_obj != NULL)	/* shmem pages */
			uao_detach(ip->i_data.a_obj);
		kfree(ip);
	}
}

/*
 * Files
 */

static fmode_t
flags_to_fmode(unsigned flags)
{

	switch (flags & O_ACCMODE) {
	case O_RDONLY:
		return FMODE_READ | FMODE_LSEEK | FMODE_PREAD | FMODE_PWRITE;
	case O_WRONLY:
		return FMODE_WRITE | FMODE_LSEEK | FMODE_PREAD | FMODE_PWRITE;
	default:
		return FMODE_READ | FMODE_WRITE | FMODE_LSEEK |
		    FMODE_PREAD | FMODE_PWRITE;
	}
}

/*
 * linux_file_alloc(fops, priv, flags, inode)
 *
 *	A new Linux file with one reference, for NetBSD glue that opens
 *	Linux character devices and for anon_inode_getfile.  Takes over
 *	the caller's reference to fops (fops_get) if it succeeds.
 */
struct file *
linux_file_alloc(const struct file_operations *fops, void *priv,
    unsigned flags, struct inode *inode)
{
	struct file *f;

	f = kzalloc(sizeof(*f), GFP_KERNEL);
	if (f == NULL)
		return NULL;
	f->f_count = 1;
	f->f_op = fops;
	f->private_data = priv;
	f->f_inode = igrab(inode);
	f->f_mapping = inode->i_mapping;
	f->f_flags = flags;
	f->f_mode = flags_to_fmode(flags);
	selinit(&f->f_sel);
	mutex_init(&f->f_lock, MUTEX_DEFAULT, IPL_NONE);
	/* Wakeups may come from interrupt context (fence callbacks).  */
	mutex_init(&f->f_sellock, MUTEX_DEFAULT, IPL_VM);
	return f;
}

/* Stop poll wakeups from reaching this file's selinfo.  */
static void
file_detach_poll(struct file *f)
{
	unsigned i;

	mutex_enter(&f->f_lock);
	for (i = 0; i < __arraycount(f->f_pollwq); i++) {
		wait_queue_head_t *wq = f->f_pollwq[i];

		if (wq == NULL)
			continue;
		spin_lock(&wq->lock);
		if (wq->selinfo == &f->f_sel)
			wq->selinfo = NULL;
		spin_unlock(&wq->lock);
		f->f_pollwq[i] = NULL;
	}
	mutex_exit(&f->f_lock);
}

/*
 * Module references (see <linux/module.h>)
 */

/* A reference to m, unless it is being unloaded.  No module: always.  */
bool
linux_module_tryget(struct module *m)
{
	struct linux_module *lm = (void *)m;
	unsigned old, new;

	if (lm == NULL)
		return true;
	for (old = atomic_load_relaxed(&lm->lm_refs);; old = new) {
		if (old & LINUX_MODULE_STOPPED)
			return false;
		new = atomic_cas_uint(&lm->lm_refs, old, old + 1);
		if (new == old)
			return true;
	}
}

void
linux_module_put(struct module *m)
{
	struct linux_module *lm = (void *)m;
	unsigned refs __diagused;

	if (lm == NULL)
		return;
	membar_release();
	refs = atomic_dec_uint_nv(&lm->lm_refs);
	KASSERTMSG(refs < LINUX_MODULE_STOPPED - 1, "module %s: %#x",
	    lm->lm_name, refs);
}

int
linux_module_refcount(struct module *m)
{
	struct linux_module *lm = (void *)m;

	if (lm == NULL)
		return 0;
	return atomic_load_relaxed(&lm->lm_refs) & ~LINUX_MODULE_STOPPED;
}

/*
 * linux_module_stop(m)
 *
 *	For the unload routine of module m, before anything else: give no
 *	more references, or fail with EBUSY if there are any.
 */
int
linux_module_stop(struct module *m)
{
	struct linux_module *lm = (void *)m;

	if (atomic_cas_uint(&lm->lm_refs, 0, LINUX_MODULE_STOPPED) != 0)
		return EBUSY;
	membar_acquire();	/* matches linux_module_put */
	return 0;
}

/* The module stays after all.  */
void
linux_module_unstop(struct module *m)
{
	struct linux_module *lm = (void *)m;

	KASSERT(atomic_load_relaxed(&lm->lm_refs) == LINUX_MODULE_STOPPED);
	atomic_store_release(&lm->lm_refs, 0);
}

const struct file_operations *
fops_get(const struct file_operations *fops)
{

	return fops != NULL && try_module_get(fops->owner) ? fops : NULL;
}

void
fops_put(const struct file_operations *fops)
{

	if (fops != NULL)
		module_put(fops->owner);
}

static void
file_release(struct file *f)
{

	KASSERT(atomic_load_relaxed(&f->f_bsdfiles) == 0);
	/* Before release: it may free the wait queues we are on.  */
	file_detach_poll(f);
	if (f->f_op != NULL && f->f_op->release != NULL)
		(*f->f_op->release)(f->f_inode, f);
	fops_put(f->f_op);	/* the driver may go now */
	iput(f->f_inode);
	seldestroy(&f->f_sel);
	mutex_destroy(&f->f_sellock);
	mutex_destroy(&f->f_lock);
	/* After a grace period: see get_file_active.  */
	kfree_rcu(f, f_rcu);
}

struct file_release_work {
	struct work_struct	work;
	struct file		*file;
};

static void
file_release_work(struct work_struct *work)
{
	struct file_release_work *w = container_of(work,
	    struct file_release_work, work);

	file_release(w->file);
	kfree(w);
}

/*
 * fput(f)
 *
 *	Drop a reference.  The last one releases the file -- now, if the
 *	caller may sleep (release methods may), else from a workqueue, as
 *	Linux defers it too.
 */
void
fput(struct file *f)
{
	struct file_release_work *w;

	if (f == NULL)
		return;
	membar_release();
	if (atomic_dec_uint_nv(&f->f_count) != 0)
		return;
	membar_acquire();
	if (linux_can_sleep()) {
		file_release(f);
		return;
	}
	w = kmalloc(sizeof(*w), GFP_ATOMIC);
	if (w == NULL)
		panic("fput: no memory to defer release of %p", f);
	INIT_WORK(&w->work, file_release_work);
	w->file = f;
	schedule_work(&w->work);
}

/*
 * get_file_active(fp)
 *
 *	A reference to the file *fp points to, for a pointer that holds
 *	no reference itself and is cleared when the file is released: or
 *	NULL, if it is NULL or that file is on its way out.  The file's
 *	memory outlives the RCU read section, so its count can be looked
 *	at; a count of zero is never raised again.
 */
struct file *
get_file_active(struct file **fp)
{
	struct file *f;
	unsigned c;

	rcu_read_lock();
	for (;;) {
		f = atomic_load_consume(fp);
		if (f == NULL)
			break;
		c = atomic_load_relaxed(&f->f_count);
		while (c != 0) {
			const unsigned c0 = atomic_cas_uint(&f->f_count, c,
			    c + 1);
			if (c0 == c)
				break;
			c = c0;
		}
		if (c == 0) {
			f = NULL;
			break;
		}
		if (f == atomic_load_relaxed(fp))
			break;
		fput(f);	/* another file's by now: again */
	}
	rcu_read_unlock();

	return f;
}

/*
 * kernel_write(file, buf, count, pos)
 *
 *	Write count bytes of kernel memory at buf to the file at *pos,
 *	through its write_iter method, advancing *pos by what was
 *	written.  The number written, or a negative error.
 */
ssize_t
kernel_write(struct file *file, const void *buf, size_t count, loff_t *pos)
{
	struct kvec kvec = { .iov_base = __UNCONST(buf), .iov_len = count };
	struct iov_iter iter;
	struct kiocb kiocb;
	ssize_t ret;

	if (!(file->f_mode & FMODE_WRITE))
		return -EBADF;
	if (file->f_op == NULL || file->f_op->write_iter == NULL)
		return -EINVAL;
	if (count > MAX_RW_COUNT)
		count = MAX_RW_COUNT;
	init_sync_kiocb(&kiocb, file);
	kiocb.ki_pos = *pos;
	iov_iter_kvec(&iter, ITER_SOURCE, &kvec, 1, count);
	ret = (*file->f_op->write_iter)(&kiocb, &iter);
	if (ret > 0)
		*pos = kiocb.ki_pos;
	return ret;
}

struct file *
anon_inode_getfile(const char *name, const struct file_operations *fops,
    void *priv, int flags)
{
	struct file *f;

	if (fops_get(fops) == NULL)
		return ERR_PTR(-ENOENT);
	f = linux_file_alloc(fops, priv, flags & (O_ACCMODE | O_NONBLOCK),
	    &anon_inode);
	if (f == NULL) {
		fops_put(fops);
		return ERR_PTR(-ENOMEM);
	}
	return f;
}

int
anon_inode_getfd(const char *name, const struct file_operations *fops,
    void *priv, int flags)
{
	struct file *f;
	int fd;

	fd = get_unused_fd_flags(flags);
	if (fd < 0)
		return fd;
	f = anon_inode_getfile(name, fops, priv, flags);
	if (IS_ERR(f)) {
		put_unused_fd(fd);
		return PTR_ERR(f);
	}
	fd_install(fd, f);
	return fd;
}

int
simple_open(struct inode *inode, struct file *f)
{

	if (inode->i_private != NULL)
		f->private_data = inode->i_private;
	return 0;
}

int
nonseekable_open(struct inode *inode, struct file *f)
{

	f->f_mode &= ~(FMODE_LSEEK | FMODE_PREAD | FMODE_PWRITE);
	return 0;
}

int
stream_open(struct inode *inode, struct file *f)
{

	return nonseekable_open(inode, f);
}

loff_t
noop_llseek(struct file *f, loff_t offset, int whence)
{

	return f->f_pos;
}

/*
 * Pseudo file systems and character devices.  Linux code mounts a
 * private pseudo file system to get inodes (DRM does, for one per
 * device); inodes here need none, so there is one shared dummy mount.
 * Linux character devices are recorded by their Linux numbers; the
 * NetBSD cdevsw glue that owns the device nodes opens them with
 * linux_chrdev_open (below).
 */

static struct super_block pseudo_sb;
static struct vfsmount pseudo_mnt = { .mnt_sb = &pseudo_sb };

struct pseudo_fs_context *
init_pseudo(struct fs_context *fc, unsigned long magic)
{
	static struct pseudo_fs_context ctx;

	ctx.magic = magic;
	return &ctx;
}

int
simple_pin_fs(struct file_system_type *type, struct vfsmount **mnt,
    int *count)
{

	*mnt = &pseudo_mnt;
	(*count)++;
	return 0;
}

void
simple_release_fs(struct vfsmount **mnt, int *count)
{

	KASSERT(*count > 0);
	if (--*count == 0)
		*mnt = NULL;
}

void
kill_anon_super(struct super_block *sb)
{
}

/*
 * Character devices: regions reserve numbers, cdevs say which file
 * operations serve them.  register_chrdev does both for a whole major.
 */
struct chrdev_region {
	struct list_head		link;
	unsigned			major;
	unsigned			minor;
	unsigned			count;
	struct cdev			cdev;	/* register_chrdev's */
};

static kmutex_t chrdev_lock;
static struct list_head chrdev_regions;
static struct list_head chrdevs;
static unsigned chrdev_next_dynamic = 512;	/* above Linux's fixed ones */

/* A region that shares a number with these, or NULL.  */
static struct chrdev_region *
chrdev_region_find(unsigned major, unsigned minor, unsigned count)
{
	struct chrdev_region *r;

	KASSERT(mutex_owned(&chrdev_lock));
	list_for_each_entry(r, &chrdev_regions, link) {
		if (r->major == major && minor < r->minor + r->count &&
		    r->minor < minor + count)
			return r;
	}
	return NULL;
}

/* Reserve minors of a major, 0 for any free major.  */
static int
chrdev_region_add(unsigned major, unsigned minor, unsigned count,
    struct chrdev_region **rp)
{
	struct chrdev_region *r;

	if (count == 0 || minor > MINORMASK || count > MINORMASK + 1 - minor)
		return -EINVAL;
	r = kmem_zalloc(sizeof(*r), KM_SLEEP);
	mutex_enter(&chrdev_lock);
	if (major == 0) {
		while (chrdev_region_find(chrdev_next_dynamic, 0,
			MINORMASK + 1) != NULL)
			chrdev_next_dynamic++;
		major = chrdev_next_dynamic++;
	} else if (chrdev_region_find(major, minor, count) != NULL) {
		mutex_exit(&chrdev_lock);
		kmem_free(r, sizeof(*r));
		return -EBUSY;
	}
	r->major = major;
	r->minor = minor;
	r->count = count;
	list_add(&r->link, &chrdev_regions);
	mutex_exit(&chrdev_lock);
	*rp = r;
	return 0;
}

/* Give up the region that is exactly this one.  */
static struct chrdev_region *
chrdev_region_remove(unsigned major, unsigned minor, unsigned count)
{
	struct chrdev_region *r;

	mutex_enter(&chrdev_lock);
	r = chrdev_region_find(major, minor, count);
	if (r != NULL && r->minor == minor && r->count == count)
		list_del(&r->link);
	else
		r = NULL;
	mutex_exit(&chrdev_lock);
	return r;
}

int
register_chrdev_region(dev_t dev, unsigned count, const char *name)
{
	struct chrdev_region *r;

	return chrdev_region_add(MAJOR(dev), MINOR(dev), count, &r);
}

int
alloc_chrdev_region(dev_t *devp, unsigned minor, unsigned count,
    const char *name)
{
	struct chrdev_region *r;
	int ret;

	ret = chrdev_region_add(0, minor, count, &r);
	if (ret == 0)
		*devp = MKDEV(r->major, r->minor);
	return ret;
}

void
unregister_chrdev_region(dev_t dev, unsigned count)
{
	struct chrdev_region *r;

	r = chrdev_region_remove(MAJOR(dev), MINOR(dev), count);
	if (r != NULL)
		kmem_free(r, sizeof(*r));
}

void
cdev_init(struct cdev *cdev, const struct file_operations *fops)
{

	memset(cdev, 0, sizeof(*cdev));
	INIT_LIST_HEAD(&cdev->list);
	cdev->ops = fops;
}

/* The caller has the numbers reserved.  */
int
cdev_add(struct cdev *cdev, dev_t dev, unsigned count)
{

	if (count == 0)
		return -EINVAL;
	cdev->dev = dev;
	cdev->count = count;
	mutex_enter(&chrdev_lock);
	list_add(&cdev->list, &chrdevs);
	mutex_exit(&chrdev_lock);
	return 0;
}

/* No new opens; open files keep their operations.  */
void
cdev_del(struct cdev *cdev)
{

	mutex_enter(&chrdev_lock);
	list_del_init(&cdev->list);
	mutex_exit(&chrdev_lock);
}

/* The operations that serve a number, or NULL.  */
static const struct file_operations *
chrdev_fops(unsigned major, unsigned minor)
{
	const struct file_operations *fops = NULL;
	struct cdev *cdev;

	KASSERT(mutex_owned(&chrdev_lock));
	list_for_each_entry(cdev, &chrdevs, list) {
		if (MAJOR(cdev->dev) == major && minor >= MINOR(cdev->dev) &&
		    minor - MINOR(cdev->dev) < cdev->count) {
			fops = cdev->ops;
			break;
		}
	}
	return fops;
}

/* Give a new file the operations of its device.  */
static int
chrdev_file_new(struct file *f, unsigned major, dev_t dev)
{

	mutex_enter(&chrdev_lock);
	f->f_op = fops_get(chrdev_fops(major, MINOR(dev)));
	mutex_exit(&chrdev_lock);
	return f->f_op == NULL ? ENXIO : 0;
}

/*
 * register_chrdev(major, name, fops)
 *
 *	Record fops as the file operations of Linux character device
 *	major (all its minors).  Major 0 asks for a free one, returned.
 */
int
register_chrdev(unsigned major, const char *name,
    const struct file_operations *fops)
{
	struct chrdev_region *r;
	int ret;

	ret = chrdev_region_add(major, 0, MINORMASK + 1, &r);
	if (ret)
		return ret;
	cdev_init(&r->cdev, fops);
	(void)cdev_add(&r->cdev, MKDEV(r->major, 0), MINORMASK + 1);
	return major == 0 ? (int)r->major : 0;
}

void
unregister_chrdev(unsigned major, const char *name)
{
	struct chrdev_region *r;

	r = chrdev_region_remove(major, 0, MINORMASK + 1);
	if (r != NULL) {
		cdev_del(&r->cdev);
		kmem_free(r, sizeof(*r));
	}
}

/*
 * Descriptors
 */

struct fd_reservation {
	struct list_head	link;
	file_t			*fp;
	int			fd;
	bool			cloexec;
};

static struct fd_reservation *
fd_reservation_find(unsigned fd)
{
	struct fd_reservation *r;

	list_for_each_entry(r, &current->t_fd_reserved, link) {
		if (r->fd == (int)fd)
			return r;
	}
	return NULL;
}

int
get_unused_fd_flags(unsigned flags)
{
	struct fd_reservation *r;
	file_t *fp;
	int fd, error;

	r = kmem_alloc(sizeof(*r), KM_SLEEP);
	error = fd_allocfile(&fp, &fd);
	if (error) {
		kmem_free(r, sizeof(*r));
		return -error;
	}
	r->fp = fp;
	r->fd = fd;
	r->cloexec = (flags & O_CLOEXEC) != 0;
	list_add(&r->link, &current->t_fd_reserved);
	return fd;
}

void
put_unused_fd(unsigned fd)
{
	struct fd_reservation *r = fd_reservation_find(fd);

	KASSERTMSG(r != NULL, "fd %u not reserved by this thread", fd);
	list_del(&r->link);
	fd_abort(curproc, r->fp, fd);
	kmem_free(r, sizeof(*r));
}

/*
 * fd_install(fd, f)
 *
 *	Make descriptor fd (from get_unused_fd_flags) refer to f.  The
 *	caller's reference to f passes to the descriptor.
 *
 *	A file may be installed more than once: a buffer that is exported
 *	twice gives two descriptors for its one file.  Each gets a file
 *	of NetBSD's own that leads to f and holds one reference to it, so
 *	nothing has to be known about another descriptor's file, which
 *	may be on its way out.  The private data and the release at the
 *	last reference are shared.
 *
 *	Two things that Linux keeps once, in the file, are each
 *	descriptor's own here: the offset read and write work at, and
 *	the non-blocking flag, which a descriptor starts with as the
 *	file has it at that moment and which is copied into the file
 *	before each read and write (sync_nonblock).  Seeks on two
 *	descriptors both write the file's position, each under its own
 *	lock.  None of it shows as long as the files installed twice are
 *	dma-bufs, which have no read or write and seek only to tell
 *	their size; a file with read or write that is installed twice
 *	needs the offset and the flag in one place first.
 */
void
fd_install(unsigned fd, struct file *f)
{
	struct fd_reservation *r = fd_reservation_find(fd);
	file_t *fp;

	KASSERTMSG(r != NULL, "fd %u not reserved by this thread", fd);
	list_del(&r->link);
	fp = r->fp;

	fp->f_flag = ((f->f_mode & FMODE_READ) ? FREAD : 0) |
	    ((f->f_mode & FMODE_WRITE) ? FWRITE : 0) |
	    ((f->f_flags & O_NONBLOCK) ? FNONBLOCK : 0);
	fp->f_type = DTYPE_MISC;
	fp->f_ops = &linux_fileops;
	fp->f_data = f;
	atomic_inc_uint(&f->f_bsdfiles);
	if (r->cloexec)
		fd_set_exclose(curlwp, fd, true);
	fd_affix(curproc, fp, fd);
	kmem_free(r, sizeof(*r));
}

/*
 * fget(fd)
 *
 *	A new reference to the Linux file behind descriptor fd, or NULL
 *	if there is none or it is not a Linux file.
 */
struct file *
fget(unsigned fd)
{
	file_t *fp;
	struct file *f = NULL;

	if ((fp = fd_getfile(fd)) == NULL)
		return NULL;
	if (fp->f_ops == &linux_fileops)
		f = get_file(fp->f_data);
	fd_putfile(fd);
	return f;
}

/*
 * poll_wait(f, wq, pt)
 *
 *	From a poll method: f becomes ready when wq is woken.
 */
void
poll_wait(struct file *f, wait_queue_head_t *wq, poll_table *pt)
{
	struct selinfo *sel;
	unsigned i, free = __arraycount(f->f_pollwq);

	if (pt == NULL)
		return;	/* just asking (poll_does_not_wait) */

	mutex_enter(&f->f_lock);
	for (i = 0; i < __arraycount(f->f_pollwq); i++) {
		if (f->f_pollwq[i] == wq)
			break;
		if (f->f_pollwq[i] == NULL && free == __arraycount(f->f_pollwq))
			free = i;
	}
	if (i == __arraycount(f->f_pollwq)) {
		KASSERTMSG(free < __arraycount(f->f_pollwq),
		    "file %p polls more than %u wait queues", f,
		    (unsigned)__arraycount(f->f_pollwq));
		f->f_pollwq[free] = wq;
	}
	mutex_exit(&f->f_lock);

	/*
	 * Attach our selinfo unless another file's already is: wakeups
	 * notify whichever is attached, and we record on that one.
	 */
	spin_lock(&wq->lock);
	if (wq->selinfo == NULL)
		wq->selinfo = &f->f_sel;
	sel = wq->selinfo;
	spin_unlock(&wq->lock);
	if (sel != &f->f_sel && pt->pt_kqueue)
		printf("%s: file %p: wait queue %p notifies another file;"
		    " its kqueue events may be missed\n", __func__, f, wq);
	if (!pt->pt_kqueue)
		selrecord(curlwp, sel);
}

/*
 * linux_file_selnotify(sel)
 *
 *	A wait queue the file polls was woken: tell its poll and kqueue
 *	waiters.  Under f_sellock, which also guards the knote list.
 */
void
linux_file_selnotify(struct selinfo *sel)
{
	struct file *f = container_of(sel, struct file, f_sel);

	mutex_spin_enter(&f->f_sellock);
	selnotify(sel, POLLIN | POLLRDNORM, NOTE_SUBMIT);
	mutex_spin_exit(&f->f_sellock);
}

/*
 * The ioctl window (see <asm/uaccess.h>).
 */
void *
linux_ioctl_window(const void *uaddr, size_t len)
{
	struct task_struct *t;
	uintptr_t u = (uintptr_t)uaddr, b;

	/* Only kernel addresses can be in it: cheap test first.  */
	if (u < VM_MAXUSER_ADDRESS)
		return NULL;
	t = current;
	if (t->t_ioctl_buf == NULL)
		return NULL;
	b = (uintptr_t)t->t_ioctl_buf;
	if (u < b || len > t->t_ioctl_len || u - b > t->t_ioctl_len - len)
		return NULL;
	return __UNCONST(uaddr);
}

/*
 * NetBSD fileops for installed Linux files.
 */

static int
linux_errno(long ret)
{

	if (ret == -ERESTARTSYS)
		return ERESTART;
	return -ret;
}

static void
sync_nonblock(file_t *fp, struct file *f)
{

	if (fp->f_flag & FNONBLOCK)
		f->f_flags |= O_NONBLOCK;
	else
		f->f_flags &= ~O_NONBLOCK;
}

static int
linux_fop_rw(file_t *fp, off_t *offp, struct uio *uio, int flags,
    bool write)
{
	struct file *f = fp->f_data;
	loff_t pos = *offp;
	size_t done = 0;
	int error = 0;

	if (write ? f->f_op->write == NULL : f->f_op->read == NULL)
		return EINVAL;
	if (VMSPACE_IS_KERNEL_P(uio->uio_vmspace))
		return EOPNOTSUPP;	/* Linux methods take user pointers */
	sync_nonblock(fp, f);

	while (uio->uio_resid > 0) {
		struct iovec *iov = uio->uio_iov;
		ssize_t n;

		if (iov->iov_len == 0) {
			uio->uio_iov++;
			uio->uio_iovcnt--;
			continue;
		}
		n = write ?
		    (*f->f_op->write)(f, iov->iov_base, iov->iov_len, &pos) :
		    (*f->f_op->read)(f, iov->iov_base, iov->iov_len, &pos);
		if (n < 0) {
			/* Report what was transferred, if anything.  */
			if (done == 0)
				error = linux_errno(n);
			break;
		}
		KASSERT((size_t)n <= iov->iov_len);
		iov->iov_base = (char *)iov->iov_base + n;
		iov->iov_len -= n;
		uio->uio_resid -= n;
		uio->uio_offset += n;
		done += n;
		if (n == 0 || iov->iov_len != 0)
			break;		/* end of file, or short transfer */
	}
	if (flags & FOF_UPDATE_OFFSET)
		*offp = pos;
	return error;
}

static int
linux_fop_read(file_t *fp, off_t *offp, struct uio *uio, kauth_cred_t cred,
    int flags)
{

	return linux_fop_rw(fp, offp, uio, flags, false);
}

static int
linux_fop_write(file_t *fp, off_t *offp, struct uio *uio, kauth_cred_t cred,
    int flags)
{

	return linux_fop_rw(fp, offp, uio, flags, true);
}

static int
linux_fop_ioctl(file_t *fp, u_long cmd, void *data)
{
	struct file *f = fp->f_data;
	struct task_struct *t;
	long (*ioctlfn)(struct file *, unsigned int, unsigned long);
	void *obuf;
	size_t olen;
	unsigned long arg;
	long ret;

	switch (cmd) {
	case FIONBIO:
		sync_nonblock(fp, f);
		return 0;
	case FIOASYNC:
		return (*(int *)data != 0) ? EOPNOTSUPP : 0;
	}
	/* A 32-bit process's ioctls go to compat_ioctl, as on Linux.  */
	ioctlfn = f->f_op->unlocked_ioctl;
#ifdef _LP64
	if (curproc->p_flag & PK_32)
		ioctlfn = f->f_op->compat_ioctl;
#endif
	if (ioctlfn == NULL)
		return ENOTTY;

	/*
	 * Commands without a payload carry the user's argument itself,
	 * whatever their length field says: some drivers number their
	 * commands without _IO().
	 */
	if ((cmd & IOC_DIRMASK) == IOC_VOID)
		arg = (unsigned long)*(void **)data;
	else
		arg = (unsigned long)data;

	t = current;
	obuf = t->t_ioctl_buf;
	olen = t->t_ioctl_len;
	if (cmd & (IOC_IN | IOC_OUT)) {
		t->t_ioctl_buf = data;
		t->t_ioctl_len = IOCPARM_LEN(cmd);
	} else {
		t->t_ioctl_buf = NULL;
		t->t_ioctl_len = 0;
	}
	ret = (*ioctlfn)(f, cmd, arg);
	t->t_ioctl_buf = obuf;
	t->t_ioctl_len = olen;

	return ret < 0 ? linux_errno(ret) : 0;
}

static int
linux_fop_poll(file_t *fp, int events)
{
	struct file *f = fp->f_data;
	poll_table pt = { .pt_events = events };
	__poll_t mask;

	if (f->f_op->poll == NULL)
		return events & (POLLIN | POLLOUT | POLLRDNORM | POLLWRNORM);
	mask = (*f->f_op->poll)(f, &pt);
	return mask & (events | POLLERR | POLLHUP | POLLNVAL);
}

static int
linux_fop_stat(file_t *fp, struct stat *st)
{
	struct file *f = fp->f_data;
	struct inode *ip = f->f_inode;

	memset(st, 0, sizeof(*st));
	st->st_rdev = ip->i_rdev;
	st->st_mode = (ip->i_rdev != 0 ? S_IFCHR : S_IFREG) | 0600;
	st->st_size = ip->i_size;
	st->st_uid = kauth_cred_geteuid(fp->f_cred);
	st->st_gid = kauth_cred_getegid(fp->f_cred);
	return 0;
}

/*
 * kqueue on Linux files, through their poll method (Linux has no
 * kqueue; epoll uses poll).  Attaching runs poll once with a poll table
 * so that the file's selinfo is attached to the wait queues it uses;
 * a wakeup of any of them then activates the knote (NOTE_SUBMIT, under
 * f_sellock -- possibly in interrupt context, so poll is not called
 * there), and kqueue asks poll for the real state when it scans,
 * in thread context.
 */
static void
filt_linux_file_detach(struct knote *kn)
{
	struct file *f = kn->kn_hook;

	mutex_spin_enter(&f->f_sellock);
	selremove_knote(&f->f_sel, kn);
	mutex_spin_exit(&f->f_sellock);
}

static int
filt_linux_file_event(struct knote *kn, long hint)
{
	struct file *f = kn->kn_hook;
	__poll_t mask, want;

	if (hint == NOTE_SUBMIT)
		return 1;	/* woken: re-checked at scan time */

	mask = (*f->f_op->poll)(f, NULL);
	want = kn->kn_filter == EVFILT_READ ?
	    (POLLIN | POLLRDNORM) : (POLLOUT | POLLWRNORM);
	if (mask & (POLLHUP | POLLERR))
		kn->kn_flags |= EV_EOF;
	kn->kn_data = (mask & want) != 0;
	return (mask & (want | POLLHUP | POLLERR)) != 0;
}

static const struct filterops linux_file_filtops = {
	.f_flags = FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_attach = NULL,
	.f_detach = filt_linux_file_detach,
	.f_event = filt_linux_file_event,
};

static int
linux_fop_kqfilter(file_t *fp, struct knote *kn)
{
	struct file *f = fp->f_data;
	poll_table pt = { .pt_events = POLLIN | POLLOUT, .pt_kqueue = true };

	if (f->f_op->netbsd_kqfilter != NULL)
		return (*f->f_op->netbsd_kqfilter)(f, kn);
	if (f->f_op->poll == NULL)
		return fnullop_kqfilter(fp, kn);	/* always ready */
	switch (kn->kn_filter) {
	case EVFILT_READ:
	case EVFILT_WRITE:
		break;
	default:
		return EINVAL;
	}

	(void)(*f->f_op->poll)(f, &pt);	/* attach to its wait queues */
	kn->kn_fop = &linux_file_filtops;
	kn->kn_hook = f;
	mutex_spin_enter(&f->f_sellock);
	selrecord_knote(&f->f_sel, kn);
	mutex_spin_exit(&f->f_sellock);
	return 0;
}

/* lseek(2) through the Linux llseek method, if any.  */
static int
linux_fop_seek(file_t *fp, off_t delta, int whence, off_t *newoffp,
    int flags)
{
	struct file *f = fp->f_data;
	loff_t off;

	if (f->f_op->llseek == NULL)
		return ESPIPE;
	mutex_enter(&fp->f_lock);
	f->f_pos = fp->f_offset;
	off = (*f->f_op->llseek)(f, delta, whence);
	if (off >= 0) {
		if (newoffp != NULL)
			*newoffp = off;
		if (flags & FOF_UPDATE_OFFSET)
			fp->f_offset = off;
	}
	mutex_exit(&fp->f_lock);
	return off < 0 ? linux_errno(off) : 0;
}

static int
linux_fop_close(file_t *fp)
{
	struct file *f = fp->f_data;

	fp->f_data = NULL;
	atomic_dec_uint(&f->f_bsdfiles);
	fput(f);
	return 0;
}

static const struct fileops linux_fileops = {
	.fo_name = "linux",
	.fo_flags = FO_IOCTL_COPYOUT,	/* as Linux's drivers do */
	.fo_read = linux_fop_read,
	.fo_write = linux_fop_write,
	.fo_ioctl = linux_fop_ioctl,
	.fo_fcntl = fnullop_fcntl,
	.fo_poll = linux_fop_poll,
	.fo_stat = linux_fop_stat,
	.fo_close = linux_fop_close,
	.fo_kqfilter = linux_fop_kqfilter,
	.fo_restart = fnullop_restart,
	.fo_mmap = linux_fop_mmap,
	.fo_seek = linux_fop_seek,
};

/*
 * compat_ptr_ioctl(f, cmd, arg)
 *
 *	compat_ioctl method of drivers whose structures are the same for
 *	32-bit programs.
 */
long
compat_ptr_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{

	if (f->f_op->unlocked_ioctl == NULL)
		return -ENOTTY;
	/* A user pointer is widened already, and sys_ioctl's buffer isn't one. */
	return (*f->f_op->unlocked_ioctl)(f, cmd, arg);
}

/*
 * linux_chrdev_open(linux_major, dev, fflags)
 *
 *	For the d_open of a NetBSD cdevsw whose nodes are a Linux
 *	character device: a Linux file with the registered operations
 *	and an inode for dev (iminor gives NetBSD's minor), its open
 *	method run, installed as a new descriptor with fd_clone.  fflags
 *	are d_open's (FREAD, FWRITE, ...).  Returns EMOVEFD (success, see
 *	fd_clone) or an error.  A failed open does not call release, as
 *	in Linux.
 */
int
linux_chrdev_open(unsigned linux_major, dev_t dev, int fflags)
{
	struct inode *ip;
	struct file *f;
	file_t *fp;
	int fd, error, ret;

	ip = alloc_anon_inode(NULL);
	if (IS_ERR(ip))
		return ENOMEM;
	ip->i_rdev = dev;
	ip->i_mode = S_IFCHR | 0600;
	f = linux_file_alloc(NULL, NULL,
	    OFLAGS(fflags) & (O_ACCMODE | O_NONBLOCK | O_EXCL | O_CLOEXEC),
	    ip);
	iput(ip);		/* the file holds its own reference */
	if (f == NULL)
		return ENOMEM;
	error = chrdev_file_new(f, linux_major, dev);
	if (error)
		goto fail;

	error = fd_allocfile(&fp, &fd);
	if (error)
		goto fail;
	if (f->f_op->open != NULL &&
	    (ret = (*f->f_op->open)(f->f_inode, f)) != 0) {
		fd_abort(curproc, fp, fd);
		error = linux_errno(ret);
		goto fail;
	}
	atomic_inc_uint(&f->f_bsdfiles);
	return fd_clone(fp, fd, fflags, &linux_fileops, f);

fail:	fops_put(f->f_op);
	f->f_op = NULL;		/* not opened: no release */
	fput(f);
	return error;
}

void
linux_file_init(void)
{

	inode_init(&anon_inode);
	anon_inode.i_static = true;
	mutex_init(&chrdev_lock, MUTEX_DEFAULT, IPL_NONE);
	INIT_LIST_HEAD(&chrdev_regions);
	INIT_LIST_HEAD(&chrdevs);
}

void
linux_file_fini(void)
{

	KASSERT(list_empty(&chrdevs));
	KASSERT(list_empty(&chrdev_regions));
	mutex_destroy(&chrdev_lock);
}
