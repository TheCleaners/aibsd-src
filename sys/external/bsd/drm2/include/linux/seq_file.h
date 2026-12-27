/*	$NetBSD: seq_file.h,v 1.5 2021/12/19 12:30:05 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_SEQ_FILE_H_
#define _LINUX_SEQ_FILE_H_

#include <sys/types.h>
#include <sys/errno.h>

#include <linux/capability.h>
#include <linux/types.h>
#include <linux/string.h>
#include <linux/string_helpers.h>

/*
 * seq_file is how Linux writes debugfs and procfs files, which NetBSD
 * does not have: the structure exists for code that is compiled but
 * never handed one, and output goes nowhere.
 */
struct seq_file {
	void	*private;
	size_t	size;		/* of the buffer: none here */
};

/* Nothing is kept, so nothing overflows.  */
static inline bool
seq_has_overflowed(struct seq_file *m)
{
	(void)m;
	return false;
}

static inline void
seq_puts(struct seq_file *m, const char *s)
{
	(void)m; (void)s;
}

static inline void
seq_putc(struct seq_file *m, char c)
{
	(void)m; (void)c;
}

static inline void
seq_write(struct seq_file *m, const void *data, size_t len)
{
	(void)m; (void)data; (void)len;
}

static inline void __printflike(2, 3)
seq_printf(struct seq_file *m, const char *fmt, ...)
{
	(void)m; (void)fmt;
}

/*
 * The file operations of a seq_file with one record.  Nothing can open
 * such a file here (no debugfs or procfs to name it in), so these are
 * what a driver's file_operations point at and no more.
 */
struct file;
struct inode;

static inline int
single_open(struct file *file, int (*show)(struct seq_file *, void *),
    void *data)
{
	(void)file; (void)show; (void)data;
	return -ENODEV;
}

static inline int
single_open_size(struct file *file, int (*show)(struct seq_file *, void *),
    void *data, size_t size)
{
	(void)size;
	return single_open(file, show, data);
}

static inline int
single_release(struct inode *inode, struct file *file)
{
	(void)inode; (void)file;
	return 0;
}

static inline ssize_t
seq_read(struct file *file, char __user *buf, size_t len, loff_t *pos)
{
	(void)file; (void)buf; (void)len; (void)pos;
	return -ENODEV;
}

static inline loff_t
seq_lseek(struct file *file, loff_t off, int whence)
{
	(void)file; (void)off; (void)whence;
	return -ENODEV;
}

/*
 * A debugfs file showing name##_show's output.  With no debugfs, the
 * file operations exist only to be passed to debugfs_create_file, and
 * keep name##_show referenced.
 */
#define	DEFINE_SHOW_ATTRIBUTE(name)					      \
static int (*const name##_show_fn)(struct seq_file *, void *) __unused =      \
    name##_show;							      \
static const struct file_operations name##_fops __unused = {}

/* The same with a write function, name##_write.  */
#define	DEFINE_SHOW_STORE_ATTRIBUTE(name)				      \
static int (*const name##_show_fn)(struct seq_file *, void *) __unused =      \
    name##_show;							      \
static ssize_t (*const name##_write_fn)(struct file *, const char __user *,  \
    size_t, loff_t *) __unused = name##_write;				      \
static const struct file_operations name##_fops __unused = {}

#endif  /* _LINUX_SEQ_FILE_H_ */
