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
 * Kernel-side tests of the drm2 Linux file layer (linux_file.c); see
 * drm_linux_tests.h.  They need a process with a descriptor table, so
 * they run in a rump process created for them, in a kthread.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/ioccom.h>
#include <sys/kthread.h>
#include <sys/poll.h>
#include <sys/systm.h>

#include <asm/uaccess.h>

#include <linux/anon_inodes.h>
#include <linux/file.h>
#include <linux/fs.h>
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
