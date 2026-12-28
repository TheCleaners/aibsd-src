/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Two files whose ioctl writes its argument and then fails, one of a Linux
 * driver and one that is not: kern.linux_ioctl_test.linuxfd and .plainfd
 * give the reader a descriptor each.  See linux_ioctl_test.h.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/ioccom.h>
#include <sys/module.h>
#include <sys/sysctl.h>

#include <linux/anon_inodes.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#define	T_IOWR(n, t)	_IOWR('d', n, t)
#define	T_IOR(n, t)	_IOR('d', n, t)
#include "linux_ioctl_test.h"

static volatile unsigned nfiles;

static long
t_linux_ioctl(struct file *f, unsigned cmd, unsigned long arg)
{
	void __user *u = (void __user *)arg;
	struct t_arg a;

	switch (cmd) {
	case T_FAIL:
	case T_RESTART:
		if (copy_from_user(&a, u, sizeof(a)))
			return -EFAULT;
		if (cmd == T_RESTART && a.ta_left == 0)
			return 0;
		a.ta_out = a.ta_in + 1;
		a.ta_left--;
		if (copy_to_user(u, &a, sizeof(a)))
			return -EFAULT;
		if (cmd == T_FAIL)
			return -a.ta_error;
		/* Without the copy it would go on for ever. */
		if ((uintptr_t)f->private_data > 1000)
			return -ELOOP;
		f->private_data = (void *)((uintptr_t)f->private_data + 1);
		return -ERESTARTSYS;
	case T_BIGOUT:
	case T_BIGINOUT:
	case T_SMALLOUT:
	case T_SMALLINOUT:
		return -EIO;
	default:
		return -ENOTTY;
	}
}

static int
t_linux_release(struct inode *ip, struct file *f)
{

	atomic_dec_uint(&nfiles);
	return 0;
}

static const struct file_operations t_linux_fops = {
	.owner = THIS_MODULE,
	.release = t_linux_release,
	.unlocked_ioctl = t_linux_ioctl,
	.compat_ioctl = t_linux_ioctl,
};

static int
t_plain_ioctl(file_t *fp, u_long cmd, void *data)
{
	struct t_arg *a = data;

	switch (cmd) {
	case T_FAIL:
		a->ta_out = a->ta_in + 1;
		a->ta_left--;
		return a->ta_error;
	case T_BIGOUT:
		memset(data, 0x77, sizeof(struct t_big));
		return EIO;
	default:
		return ENOTTY;
	}
}

static int
t_plain_close(file_t *fp)
{

	atomic_dec_uint(&nfiles);
	return 0;
}

static const struct fileops t_plain_fileops = {
	.fo_name = "plain",
	.fo_read = fbadop_read,
	.fo_write = fbadop_write,
	.fo_ioctl = t_plain_ioctl,
	.fo_fcntl = fnullop_fcntl,
	.fo_poll = fnullop_poll,
	.fo_stat = fbadop_stat,
	.fo_close = t_plain_close,
	.fo_kqfilter = fnullop_kqfilter,
	.fo_restart = fnullop_restart,
};

static int
sysctl_newfd(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	file_t *fp;
	int fd, error;

	if (newp != NULL)
		return EPERM;
	if (oldp == NULL)
		return sysctl_lookup(SYSCTLFN_CALL(&node));

	atomic_inc_uint(&nfiles);
	if (rnode->sysctl_data == NULL) {
		fd = anon_inode_getfd("ioctl_test", &t_linux_fops, NULL,
		    O_RDWR);
		error = fd < 0 ? -fd : 0;
	} else if ((error = fd_allocfile(&fp, &fd)) == 0) {
		fp->f_flag = FREAD | FWRITE;
		fp->f_type = DTYPE_MISC;
		fp->f_ops = &t_plain_fileops;
		fd_affix(curproc, fp, fd);
	}
	if (error) {
		atomic_dec_uint(&nfiles);
		return error;
	}
	node.sysctl_data = &fd;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, linux_ioctl_tester, "drmkms_linux");

static int
linux_ioctl_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "linux_ioctl_test",
		    SYSCTL_DESCR("Files with an ioctl that fails"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_INT, "linuxfd",
			    SYSCTL_DESCR("New file of a Linux driver"),
			    sysctl_newfd, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_INT, "plainfd",
			    SYSCTL_DESCR("New file of another"),
			    sysctl_newfd, 0, (void *)1, 0, CTL_CREATE,
			    CTL_EOL);
		if (error)
			sysctl_teardown(&clog);
		return error;
	case MODULE_CMD_FINI:
		if (nfiles != 0)
			return EBUSY;
		sysctl_teardown(&clog);
		return 0;
	default:
		return ENOTTY;
	}
}
