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
 * Kernel-side tests of the drm2 Linux file layer (linux_kfile.c); see
 * drm_linux_tests.h.  They need a process with a descriptor table, so
 * they run in a rump process created for them, in a kthread.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/event.h>
#include <sys/filedesc.h>
#include <sys/ioccom.h>
#include <sys/kthread.h>
#include <sys/poll.h>
#include <sys/syscallargs.h>
#include <sys/systm.h>

#include <asm/uaccess.h>

#include <linux/anon_inodes.h>
#include <linux/cdev.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/wait.h>

#include <rump/rump.h>
#include <rump-sys/kern_if.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

struct tobj {
	unsigned		released;
	int			value;
	wait_queue_head_t	wq;
	bool			ready;
};

static int
t_release(struct inode *ip, struct file *f)
{
	struct tobj *o = f->private_data;

	o->released++;
	return 0;
}

#define	TIOC_ADD	_IOWR('t', 1, int)	/* *arg += value */
#define	TIOC_GET	_IOR('t', 2, int)
#define	TIOC_VOID	_IO('t', 3)		/* returns -EINVAL if arg != 7 */

static long
t_ioctl(struct file *f, unsigned cmd, unsigned long arg)
{
	struct tobj *o = f->private_data;
	int v;

	switch (cmd) {
	case TIOC_ADD:
		if (copy_from_user(&v, (void *)arg, sizeof(v)))
			return -EFAULT;
		v += o->value;
		if (copy_to_user((void *)arg, &v, sizeof(v)))
			return -EFAULT;
		return 0;
	case TIOC_GET:
		return put_user(o->value, (int *)arg) ? -EFAULT : 0;
	case TIOC_VOID:
		return arg == 7 ? 0 : -EINVAL;
	default:
		return -ENOTTY;
	}
}

static __poll_t
t_poll(struct file *f, poll_table *pt)
{
	struct tobj *o = f->private_data;

	poll_wait(f, &o->wq, pt);
	return o->ready ? (EPOLLIN | EPOLLRDNORM) : 0;
}

static const struct file_operations t_fops = {
	.release = t_release,
	.unlocked_ioctl = t_ioctl,
	.poll = t_poll,
};

static const char *
file_body(void)
{
	struct tobj o = { .value = 5 };
	struct file *f, *g;
	file_t *fp;
	int fd, fd2, v;

	init_waitqueue_head(&o.wq);

	/* An anonymous file lives by its references.  */
	f = anon_inode_getfile("test", &t_fops, &o, O_RDWR);
	CHECK(!IS_ERR(f));
	CHECK(f->private_data == &o && file_count(f) == 1);
	CHECK(file_inode(f) != NULL);
	get_file(f);
	fput(f);
	CHECK(o.released == 0);
	fput(f);
	CHECK(o.released == 1);

	/* A reserved descriptor given back leaves nothing behind.  */
	fd = get_unused_fd_flags(O_CLOEXEC);
	CHECK(fd >= 0);
	put_unused_fd(fd);
	fd2 = get_unused_fd_flags(0);
	CHECK(fd2 == fd);
	put_unused_fd(fd2);

	/* Installed: the descriptor holds the reference.  */
	o.released = 0;
	fd = anon_inode_getfd("test", &t_fops, &o, O_RDWR);
	CHECK(fd >= 0);
	g = fget(fd);
	CHECK(g != NULL && g->private_data == &o && file_count(g) == 2);

	/* ioctl through NetBSD's fileops, with the argument copied in.  */
	fp = fd_getfile(fd);
	CHECK(fp != NULL);
	v = 10;
	CHECK((*fp->f_ops->fo_ioctl)(fp, TIOC_ADD, &v) == 0);
	CHECK(v == 15);
	v = 0;
	CHECK((*fp->f_ops->fo_ioctl)(fp, TIOC_GET, &v) == 0);
	CHECK(v == 5);
	{
		void *argp = (void *)7;
		CHECK((*fp->f_ops->fo_ioctl)(fp, TIOC_VOID, &argp) == 0);
		argp = (void *)8;
		CHECK((*fp->f_ops->fo_ioctl)(fp, TIOC_VOID, &argp) == EINVAL);
	}
	{
		/* sys_ioctl always passes a buffer (holding the user arg).  */
		void *argp = NULL;
		CHECK((*fp->f_ops->fo_ioctl)(fp, _IO('t', 99), &argp) ==
		    ENOTTY);
	}
	CHECK(current->t_ioctl_buf == NULL);	/* window closed */

	/* poll: not ready, attaches our selinfo; then ready.  */
	CHECK((*fp->f_ops->fo_poll)(fp, POLLIN) == 0);
	CHECK(o.wq.selinfo == &g->f_sel);
	o.ready = true;
	wake_up_all(&o.wq);
	CHECK((*fp->f_ops->fo_poll)(fp, POLLIN | POLLOUT) == POLLIN);
	fd_putfile(fd);

	/* Closing the descriptor drops its reference, not ours.  */
	/* As close(2) does: hold it, then close (which releases).  */
	CHECK(fd_getfile(fd) != NULL);
	CHECK(fd_close(fd) == 0);
	CHECK(o.released == 0);
	CHECK(fget(fd) == NULL);
	fput(g);
	CHECK(o.released == 1);
	CHECK(o.wq.selinfo == NULL);	/* detached before release */

	/*
	 * One file at two descriptors, as a buffer that is exported
	 * twice is: each descriptor holds a reference, both lead to the
	 * same file, and it is released with the last of them.
	 */
	o.released = 0;
	f = anon_inode_getfile("test", &t_fops, &o, O_RDWR);
	CHECK(!IS_ERR(f));
	fd = get_unused_fd_flags(0);
	fd2 = get_unused_fd_flags(0);
	CHECK(fd >= 0 && fd2 >= 0 && fd != fd2);
	get_file(f);
	fd_install(fd, f);
	fd_install(fd2, f);
	CHECK(file_count(f) == 2);
	g = fget(fd2);
	CHECK(g == f);
	fput(g);
	CHECK(fd_getfile(fd) != NULL);
	CHECK(fd_close(fd) == 0);
	CHECK(o.released == 0);
	CHECK(fget(fd) == NULL);
	g = fget(fd2);
	CHECK(g == f && file_count(g) == 2);
	fput(g);
	CHECK(fd_getfile(fd2) != NULL);
	CHECK(fd_close(fd2) == 0);
	CHECK(o.released == 1);
	return NULL;
}

static void
file_thread(void *cookie)
{
	const char **msgp = cookie;
	struct lwp *orig = rump_lwproc_curlwp();

	if (rump_lwproc_rfork(RUMP_RFCFDG) != 0) {
		*msgp = "rump_lwproc_rfork failed";
		kthread_exit(0);
	}
	*msgp = file_body();
	rump_lwproc_releaselwp();
	rump_lwproc_switch(orig);
	kthread_exit(0);
}

const char *
drm_linux_test_file_basic(void)
{
	const char *msg = "not run";
	struct lwp *l;

	drm_linux_test_setup();
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		file_thread, &msg, &l, "filetest") == 0);
	CHECK(kthread_join(l) == 0);
	return msg;
}

/*
 * Linux character devices opened from a cdevsw (linux_chrdev_open), as
 * /dev/dri is: the stub open switches to the real file operations, as
 * drm_stub_open does; poll and kqueue go through the poll method.
 */
#define	TMAJOR	230

static struct tobj chr_obj;
static unsigned chr_opened, chr_minor;

static int
chr_release(struct inode *ip, struct file *f)
{

	chr_obj.released++;
	return 0;
}

static const struct file_operations chr_real_fops = {
	.owner = THIS_MODULE,
	.release = chr_release,
	.poll = t_poll,
};

static int
chr_stub_open(struct inode *ip, struct file *f)
{

	chr_minor = iminor(ip);
	replace_fops(f, fops_get(&chr_real_fops));
	f->private_data = &chr_obj;
	chr_opened++;
	return 0;
}

static const struct file_operations chr_stub_fops = {
	.owner = THIS_MODULE,
	.open = chr_stub_open,
};

static int
chr_fail_open(struct inode *ip, struct file *f)
{

	return -EACCES;
}

static const struct file_operations chr_fail_fops = {
	.owner = THIS_MODULE,
	.open = chr_fail_open,
	.release = chr_release,		/* must not be called */
};

/* kevent1 with kernel buffers.  */
static int
k_fetch_timeout(const void *src, void *dst, size_t len)
{

	memcpy(dst, src, len);
	return 0;
}

static int
k_fetch_changes(void *ctx, const struct kevent *changelist,
    struct kevent *changes, size_t index, int n)
{

	memcpy(changes, changelist + index, n * sizeof(*changes));
	return 0;
}

static int
k_put_events(void *ctx, struct kevent *events, struct kevent *eventlist,
    size_t index, int n)
{

	memcpy(eventlist + index, events, n * sizeof(*events));
	return 0;
}

static const struct kevent_ops k_ops = {
	.keo_private = NULL,
	.keo_fetch_timeout = k_fetch_timeout,
	.keo_fetch_changes = k_fetch_changes,
	.keo_put_events = k_put_events,
};

/* Events ready on kq now (zero timeout), at most one, in *ev.  */
static int
kq_check(int kq, struct kevent *ev)
{
	static const struct timespec zero = { 0, 0 };
	register_t n;

	if (kevent1(&n, kq, NULL, 0, ev, 1, &zero, &k_ops) != 0)
		return -1;
	return (int)n;
}

static int
close_fd(int fd)
{

	if (fd_getfile(fd) == NULL)
		return EBADF;
	return fd_close(fd);
}

static const char *
chrdev_body(void)
{
	struct sys_kqueue1_args kqargs;
	struct kevent ch, ev;
	struct file *f;
	file_t *fp;
	register_t rv;
	int dyn, fd, kq;
	struct cdev cdev[2];
	dev_t dev;

	memset(&chr_obj, 0, sizeof(chr_obj));
	init_waitqueue_head(&chr_obj.wq);
	chr_opened = 0;

	/* Registration.  */
	CHECK(register_chrdev(TMAJOR, "t", &chr_stub_fops) == 0);
	CHECK(register_chrdev(TMAJOR, "t", &chr_stub_fops) == -EBUSY);
	dyn = register_chrdev(0, "dyn", &chr_fail_fops);
	CHECK(dyn >= 512);

	/* Unknown major; a failed open: no release, no descriptor.  */
	CHECK(linux_chrdev_open(TMAJOR + 1, makedev(1, 0), FREAD) == ENXIO);
	CHECK(linux_chrdev_open(dyn, makedev(1, 0), FREAD) == EACCES);
	CHECK(chr_obj.released == 0);

	/* Two devices share a major, each with its own minors.  */
	CHECK(register_chrdev_region(MKDEV(TMAJOR, 3), 1, "r") == -EBUSY);
	CHECK(register_chrdev_region(MKDEV(TMAJOR + 1, 0), 8, "r") == 0);
	CHECK(register_chrdev_region(MKDEV(TMAJOR + 1, 7), 2, "r") == -EBUSY);
	CHECK(register_chrdev_region(MKDEV(TMAJOR + 1, 8), 1, "r") == 0);
	CHECK(register_chrdev(TMAJOR + 1, "t", &chr_stub_fops) == -EBUSY);
	cdev_init(&cdev[0], &chr_fail_fops);
	cdev_init(&cdev[1], &chr_stub_fops);
	CHECK(cdev_add(&cdev[0], MKDEV(TMAJOR + 1, 0), 8) == 0);
	CHECK(linux_chrdev_open(TMAJOR + 1, makedev(1, 7), FREAD) == EACCES);
	CHECK(linux_chrdev_open(TMAJOR + 1, makedev(1, 8), FREAD) == ENXIO);
	CHECK(cdev_add(&cdev[1], MKDEV(TMAJOR + 1, 8), 1) == 0);
	CHECK(linux_chrdev_open(TMAJOR + 1, makedev(1, 8), FREAD) ==
	    EMOVEFD);
	CHECK(chr_minor == 8);

	fd = curlwp->l_dupfd;
	CHECK(close_fd(fd) == 0);
	CHECK(linux_chrdev_open(TMAJOR + 1, makedev(1, 9), FREAD) == ENXIO);
	cdev_del(&cdev[0]);
	CHECK(linux_chrdev_open(TMAJOR + 1, makedev(1, 7), FREAD) == ENXIO);
	cdev_del(&cdev[1]);
	unregister_chrdev_region(MKDEV(TMAJOR + 1, 0), 8);
	unregister_chrdev_region(MKDEV(TMAJOR + 1, 8), 1);
	CHECK(alloc_chrdev_region(&dev, 4, 2, "a") == 0);
	CHECK(MAJOR(dev) >= 512 && (int)MAJOR(dev) != dyn && MINOR(dev) == 4);
	unregister_chrdev_region(dev, 2);
	chr_opened = 0;
	chr_obj.released = 0;

	/* Open: the stub switched to the real operations.  */
	CHECK(linux_chrdev_open(TMAJOR, makedev(1, 128), FREAD | FWRITE) ==
	    EMOVEFD);
	fd = curlwp->l_dupfd;
	CHECK(chr_opened == 1);
	CHECK(chr_minor == 128);
	CHECK((f = fget(fd)) != NULL);
	CHECK(f->f_op == &chr_real_fops);
	CHECK(f->private_data == &chr_obj);
	CHECK((f->f_mode & (FMODE_READ | FMODE_WRITE)) ==
	    (FMODE_READ | FMODE_WRITE));
	fput(f);

	/* poll(2)'s path.  */
	CHECK((fp = fd_getfile(fd)) != NULL);
	CHECK((*fp->f_ops->fo_poll)(fp, POLLIN) == 0);
	fd_putfile(fd);

	/* kqueue.  */
	memset(&kqargs, 0, sizeof(kqargs));
	CHECK(sys_kqueue1(curlwp, &kqargs, &rv) == 0);
	kq = (int)rv;
	EV_SET(&ch, fd, EVFILT_READ, EV_ADD, 0, 0, 0);
	CHECK(kevent1(&rv, kq, &ch, 1, NULL, 0, NULL, &k_ops) == 0);
	CHECK(kq_check(kq, &ev) == 0);

	/* Woken but not ready: nothing.  */
	wake_up_all(&chr_obj.wq);
	CHECK(kq_check(kq, &ev) == 0);

	/* Ready and woken: the event, again while it stays ready.  */
	chr_obj.ready = true;
	wake_up_all(&chr_obj.wq);
	CHECK(kq_check(kq, &ev) == 1);
	CHECK(ev.ident == (uintptr_t)fd && ev.filter == EVFILT_READ);
	CHECK(kq_check(kq, &ev) == 1);

	/* No longer ready: gone.  */
	chr_obj.ready = false;
	CHECK(kq_check(kq, &ev) == 0);

	/* Close: release once; off the wait queue.  */
	CHECK(close_fd(kq) == 0);
	CHECK(close_fd(fd) == 0);
	CHECK(chr_obj.released == 1);
	CHECK(chr_obj.wq.selinfo == NULL);

	/*
	 * Every open file kept its module, through the switch of the
	 * operations too; failed opens and closed files keep nothing.
	 */
	CHECK(module_refcount(THIS_MODULE) == 0);
	CHECK(linux_chrdev_open(TMAJOR, makedev(1, 1), FREAD) == EMOVEFD);
	fd = curlwp->l_dupfd;
	CHECK(linux_chrdev_open(TMAJOR, makedev(1, 2), FREAD) == EMOVEFD);
	kq = curlwp->l_dupfd;
	CHECK(linux_chrdev_open(dyn, makedev(1, 0), FREAD) == EACCES);
	CHECK(module_refcount(THIS_MODULE) == 2);
	CHECK(linux_module_stop(THIS_MODULE) == EBUSY);
	CHECK(close_fd(fd) == 0);
	CHECK((f = fget(kq)) != NULL);
	CHECK(close_fd(kq) == 0);
	CHECK(linux_module_stop(THIS_MODULE) == EBUSY);
	chr_obj.released = 0;
	fput(f);
	CHECK(chr_obj.released == 1);

	/* A module on its way out: no new files.  */
	chr_opened = 0;
	CHECK(linux_module_stop(THIS_MODULE) == 0);
	CHECK(!try_module_get(THIS_MODULE));
	CHECK(try_module_get(NULL));
	CHECK(linux_chrdev_open(TMAJOR, makedev(1, 1), FREAD) == ENXIO);
	CHECK(chr_opened == 0);
	CHECK(anon_inode_getfile("t", &chr_real_fops, NULL, O_RDWR) ==
	    ERR_PTR(-ENOENT));
	CHECK(module_refcount(THIS_MODULE) == 0);
	linux_module_unstop(THIS_MODULE);
	CHECK(linux_chrdev_open(TMAJOR, makedev(1, 1), FREAD) == EMOVEFD);
	CHECK(close_fd(curlwp->l_dupfd) == 0);
	CHECK(module_refcount(THIS_MODULE) == 0);

	unregister_chrdev(dyn, "dyn");
	unregister_chrdev(TMAJOR, "t");
	return NULL;
}

static void
chrdev_thread(void *cookie)
{
	const char **msgp = cookie;
	struct lwp *orig = rump_lwproc_curlwp();

	if (rump_lwproc_rfork(RUMP_RFCFDG) != 0) {
		*msgp = "rump_lwproc_rfork failed";
		kthread_exit(0);
	}
	*msgp = chrdev_body();
	rump_lwproc_releaselwp();
	rump_lwproc_switch(orig);
	kthread_exit(0);
}

const char *
drm_linux_test_file_chrdev(void)
{
	const char *msg = "not run";
	struct lwp *l;

	drm_linux_test_setup();
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		chrdev_thread, &msg, &l, "chrdevtest") == 0);
	CHECK(kthread_join(l) == 0);
	return msg;
}
