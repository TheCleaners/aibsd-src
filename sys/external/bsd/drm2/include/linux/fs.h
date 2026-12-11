/*	$NetBSD: fs.h,v 1.7 2021/12/19 11:33:49 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_FS_H_
#define _LINUX_FS_H_

/*
 * Linux files and inodes.  A struct file here is Linux's (see
 * <linux/file_netbsd.h> for the name): Linux code creates them
 * (anon_inode_getfile) and they live by their own reference count.
 * Installing one in a descriptor (fd_install) attaches it to a NetBSD
 * file_t whose fileops call the Linux file_operations; that file_t
 * holds one reference.  See linux_kfile.c.
 */

#include <asm/uaccess.h>
#include <linux/file_netbsd.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/file.h>
#include <sys/queue.h>
#include <sys/select.h>

#include <linux/capability.h>
#include <linux/err.h>
#include <linux/gfp.h>
#include <linux/kdev_t.h>
#include <linux/types.h>
#include <linux/wait_bit.h>

struct kiocb;
struct knote;
struct module;
struct poll_table_struct;
struct seq_file;
struct vm_area_struct;
struct wait_queue_head;

typedef unsigned int __poll_t;
typedef unsigned int fmode_t;
typedef unsigned int fop_flags_t;

#define	FMODE_READ	0x1
#define	FMODE_WRITE	0x2
#define	FMODE_LSEEK	0x4
#define	FMODE_PREAD	0x8
#define	FMODE_PWRITE	0x10

#define	FOP_UNSIGNED_OFFSET	0x1	/* fop_flags */

/* A writepage that did not write the page: the caller unlocks it.  */
#define	AOP_WRITEPAGE_ACTIVATE	0x80000

/*
 * Not a real file system.  A shmem file's pages live in a UVM anonymous
 * object (a_obj), which the inode holds; see linux_shmem.c.
 */
struct linux_vma;
struct uvm_object;

struct address_space {
	struct inode		*host;
	void			*private_data;
	struct uvm_object	*a_obj;		/* shmem: the pages */
	gfp_t			a_gfp;		/* mapping_gfp_mask */
	unsigned long		a_flags;	/* AS_* */
	LIST_HEAD(, linux_vma)	a_vmas;		/* mmaps; linux_mmap.c */
};

struct inode {
	volatile unsigned	i_count;
	dev_t			i_rdev;		/* character devices */
	umode_t			i_mode;
	loff_t			i_size;
	void			*i_private;
	struct address_space	*i_mapping;
	struct address_space	i_data;
	bool			i_static;	/* never freed */
};

struct file_operations {
	struct module	*owner;
	fop_flags_t	fop_flags;
	loff_t		(*llseek)(struct file *, loff_t, int);
	ssize_t		(*read)(struct file *, char __user *, size_t, loff_t *);
	ssize_t		(*write)(struct file *, const char __user *, size_t,
			    loff_t *);
	__poll_t	(*poll)(struct file *, struct poll_table_struct *);
	long		(*unlocked_ioctl)(struct file *, unsigned int,
			    unsigned long);
	long		(*compat_ioctl)(struct file *, unsigned int,
			    unsigned long);
	int		(*mmap)(struct file *, struct vm_area_struct *);
	int		(*open)(struct inode *, struct file *);
	int		(*flush)(struct file *, void *);
	int		(*release)(struct inode *, struct file *);
	int		(*fsync)(struct file *, loff_t, loff_t, int);
	int		(*fasync)(int, struct file *, int);
	unsigned long	(*get_unmapped_area)(struct file *, unsigned long,
			    unsigned long, unsigned long, unsigned long);
	void		(*show_fdinfo)(struct seq_file *, struct file *);

	/* NetBSD only (Linux has no kqueue); Linux code leaves it NULL.  */
	int		(*netbsd_kqfilter)(struct file *, struct knote *);
};

#define	LINUX_FILE_POLLWQ	4

struct file {
	volatile unsigned		f_count;
	const struct file_operations	*f_op;
	void				*private_data;
	struct inode			*f_inode;
	struct address_space		*f_mapping;
	unsigned int			f_flags;	/* O_* */
	fmode_t				f_mode;		/* FMODE_* */
	loff_t				f_pos;

	/* NetBSD */
	/*
	 * How many of NetBSD's files lead here: one for each descriptor
	 * the file was installed at (fd_install), each with a reference.
	 */
	volatile unsigned		f_bsdfiles;
	struct selinfo			f_sel;		/* poll */
	struct wait_queue_head		*f_pollwq[LINUX_FILE_POLLWQ];
	kmutex_t			f_lock;		/* f_pollwq */
	kmutex_t			f_sellock;	/* f_sel notes; spin */
};

static inline struct inode *
file_inode(const struct file *f)
{

	return f->f_inode;
}

static inline unsigned
iminor(const struct inode *inode)
{

	return minor(inode->i_rdev);
}

static inline unsigned
imajor(const struct inode *inode)
{

	return major(inode->i_rdev);
}

static inline struct file *
get_file(struct file *f)
{

	atomic_inc_uint(&f->f_count);
	return f;
}

static inline long
file_count(struct file *f)
{

	return atomic_load_relaxed(&f->f_count);
}

#define	alloc_anon_inode	linux_alloc_anon_inode
#define	fput			linux_fput
#define	igrab			linux_igrab
#define	iput			linux_iput
#define	noop_llseek		linux_noop_llseek
#define	no_llseek		NULL
#define	nonseekable_open	linux_nonseekable_open
#define	simple_open		linux_simple_open
#define	stream_open		linux_stream_open

struct super_block {
	unsigned long	s_magic;
};

struct fs_context;
struct vfsmount;

struct file_system_type {
	const char	*name;
	struct module	*owner;
	int		(*init_fs_context)(struct fs_context *);
	void		(*kill_sb)(struct super_block *);
};

struct fs_context {
	struct file_system_type	*fs_type;
	void			*fs_private;
};

#define	kill_anon_super		linux_kill_anon_super
#define	register_chrdev		linux_register_chrdev
#define	simple_pin_fs		linux_simple_pin_fs
#define	simple_release_fs	linux_simple_release_fs
#define	unregister_chrdev	linux_unregister_chrdev

void	kill_anon_super(struct super_block *);
int	simple_pin_fs(struct file_system_type *, struct vfsmount **, int *);
void	simple_release_fs(struct vfsmount **, int *);
int	register_chrdev(unsigned, const char *,
	    const struct file_operations *);
void	unregister_chrdev(unsigned, const char *);

/* Module references are NetBSD's business (module(9)): no-ops.  */
#define	fops_get(fops)		(fops)
#define	fops_put(fops)		((void)(fops))
#define	replace_fops(f, fops)	do {					      \
	struct file *__rf_file = (f);					      \
	fops_put(__rf_file->f_op);					      \
	__rf_file->f_op = (fops);					      \
} while (0)

void	fput(struct file *);

/*
 * NetBSD glue: open a Linux character device registered with
 * register_chrdev(linux_major), as the d_open of a cdevsw: returns
 * EMOVEFD with the new descriptor in curlwp->l_dupfd, or an error.
 */
#define	linux_chrdev_open	linux_linux_chrdev_open
int	linux_chrdev_open(unsigned, dev_t, int);

/* For NetBSD glue opening Linux character devices; linux_module.c.  */
#define	linux_file_alloc	linux_linux_file_alloc
struct file *
	linux_file_alloc(const struct file_operations *, void *, unsigned,
	    struct inode *);
void	linux_file_init(void);
void	linux_file_fini(void);
struct inode *
	alloc_anon_inode(struct super_block *);
struct inode *
	igrab(struct inode *);
void	iput(struct inode *);
int	simple_open(struct inode *, struct file *);
int	nonseekable_open(struct inode *, struct file *);
int	stream_open(struct inode *, struct file *);
loff_t	noop_llseek(struct file *, loff_t, int);

struct dentry;

/* The inode of a dentry: there are no dentries here.  */
static inline struct inode *
d_inode(const struct dentry *dentry)
{
	(void)dentry;
	return NULL;
}

/* Seek within a file of unknown size: any position at or after 0.  */
static inline loff_t
default_llseek(struct file *file, loff_t offset, int whence)
{
	(void)file; (void)offset; (void)whence;
	return -ESPIPE;
}

/* Copy from the buffer from, of available bytes, at *ppos, to user to.  */
static inline ssize_t
simple_read_from_buffer(void *to, size_t count, loff_t *ppos,
    const void *from, size_t available)
{
	loff_t pos = *ppos;
	size_t n;

	if (pos < 0)
		return -EINVAL;
	if ((size_t)pos >= available || count == 0)
		return 0;
	n = MIN(count, available - (size_t)pos);
	if (copy_to_user(to, (const char *)from + pos, n))
		return -EFAULT;
	*ppos = pos + n;
	return n;
}

/* A file's modification time: DRM's files have none to update.  */
static inline int
file_update_time(struct file *file)
{
	(void)file;
	return 0;
}

#endif  /* _LINUX_FS_H_ */
