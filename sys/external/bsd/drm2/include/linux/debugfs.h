/*	$NetBSD: debugfs.h,v 1.2 2014/03/18 18:20:43 riastradh Exp $	*/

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

#ifndef _LINUX_DEBUGFS_H_
#define _LINUX_DEBUGFS_H_

#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/compiler.h>

/*
 * NetBSD has no debugfs.  Register sets for dumping (drm_print_regset32
 * works with any printer) are all that is here so far.
 */

struct device;

struct debugfs_reg32 {
	char		*name;
	unsigned long	offset;
};

struct debugfs_regset32 {
	const struct debugfs_reg32	*regs;
	int				nregs;
	void __iomem			*base;
	struct device			*dev;
};

/*
 * Creating debugfs files and directories fails with -ENODEV, as in
 * Linux without CONFIG_DEBUG_FS; callers ignore it.
 */

#include <linux/err.h>
#include <linux/atomic.h>
#include <linux/types.h>

struct dentry;
struct file_operations;

static inline struct dentry *
debugfs_create_dir(const char *name, struct dentry *parent)
{
	(void)name; (void)parent;
	return ERR_PTR(-ENODEV);
}

static inline struct dentry *
debugfs_create_file(const char *name, umode_t mode, struct dentry *parent,
    void *data, const struct file_operations *fops)
{
	(void)name; (void)mode; (void)parent; (void)data; (void)fops;
	return ERR_PTR(-ENODEV);
}

static inline struct dentry *
debugfs_create_symlink(const char *name, struct dentry *parent,
    const char *target)
{
	(void)name; (void)parent; (void)target;
	return ERR_PTR(-ENODEV);
}

static inline void
debugfs_remove(struct dentry *dentry)
{
	(void)dentry;
}

#define	debugfs_remove_recursive	debugfs_remove

static inline void
debugfs_create_atomic_t(const char *name, umode_t mode, struct dentry *parent,
    atomic_t *value)
{
	(void)name; (void)mode; (void)parent; (void)value;
}

static inline void
debugfs_create_bool(const char *name, umode_t mode, struct dentry *parent,
    bool *value)
{
	(void)name; (void)mode; (void)parent; (void)value;
}

static inline void
debugfs_create_u32(const char *name, umode_t mode, struct dentry *parent,
    uint32_t *value)
{
	(void)name; (void)mode; (void)parent; (void)value;
}

static inline void
debugfs_create_x32(const char *name, umode_t mode, struct dentry *parent,
    uint32_t *value)
{
	(void)name; (void)mode; (void)parent; (void)value;
}

static inline void
debugfs_create_u64(const char *name, umode_t mode, struct dentry *parent,
    uint64_t *value)
{
	(void)name; (void)mode; (void)parent; (void)value;
}

struct debugfs_blob_wrapper {
	void		*data;
	unsigned long	size;
};

static inline void
debugfs_create_blob(const char *name, umode_t mode, struct dentry *parent,
    struct debugfs_blob_wrapper *blob)
{
	(void)name; (void)mode; (void)parent; (void)blob;
}

/* More creators that make nothing; see the comment above.  */
#define	debugfs_create_file_unsafe	debugfs_create_file

#define	__LINUX_DEBUGFS_CREATE_VALUE(NAME, TYPE)			      \
static inline void							      \
NAME(const char *name, umode_t mode, struct dentry *parent, TYPE *value)     \
{									      \
	(void)name; (void)mode; (void)parent; (void)value;		      \
}
__LINUX_DEBUGFS_CREATE_VALUE(debugfs_create_int, int)
__LINUX_DEBUGFS_CREATE_VALUE(debugfs_create_uint, unsigned int)
__LINUX_DEBUGFS_CREATE_VALUE(debugfs_create_ulong, unsigned long)
__LINUX_DEBUGFS_CREATE_VALUE(debugfs_create_charp, char *)
__LINUX_DEBUGFS_CREATE_VALUE(debugfs_create_str, char *)

#define	DEFINE_DEBUGFS_ATTRIBUTE	DEFINE_SIMPLE_ATTRIBUTE
#define	DEFINE_DEBUGFS_ATTRIBUTE_SIGNED	DEFINE_SIMPLE_ATTRIBUTE

#endif  /* _LINUX_DEBUGFS_H_ */
