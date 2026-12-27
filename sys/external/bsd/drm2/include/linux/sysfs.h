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

#ifndef _LINUX_SYSFS_H_
#define _LINUX_SYSFS_H_

/*
 * sysfs: Linux's file system of kernel object attributes.  NetBSD has
 * none, so creating attributes, groups and links succeeds and does
 * nothing.  The attribute types exist for code that defines them, and
 * sysfs_emit/sysfs_emit_at/sysfs_streq work, for show functions.
 */

#include <sys/types.h>
#include <sys/cdefs.h>

#include <linux/stat.h>
#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/stringify.h>

struct file;
struct kobject;

struct attribute {
	const char	*name;
	umode_t		mode;
};

struct vm_area_struct;

struct bin_attribute {
	struct attribute	attr;
	size_t			size;
	void			*private;
	ssize_t			(*read)(struct file *, struct kobject *,
				    const struct bin_attribute *, char *,
				    loff_t, size_t);
	ssize_t			(*write)(struct file *, struct kobject *,
				    const struct bin_attribute *, char *,
				    loff_t, size_t);
	int			(*mmap)(struct file *, struct kobject *,
				    const struct bin_attribute *,
				    struct vm_area_struct *);
};

struct attribute_group {
	const char		*name;
	umode_t			(*is_visible)(struct kobject *,
				    struct attribute *, int);
	umode_t			(*is_bin_visible)(struct kobject *,
				    const struct bin_attribute *, int);
	struct attribute	**attrs;
	const struct bin_attribute *const *bin_attrs;
};

struct sysfs_ops {
	ssize_t	(*show)(struct kobject *, struct attribute *, char *);
	ssize_t	(*store)(struct kobject *, struct attribute *, const char *,
		    size_t);
};

struct kobj_attribute {
	struct attribute	attr;
	ssize_t	(*show)(struct kobject *, struct kobj_attribute *, char *);
	ssize_t	(*store)(struct kobject *, struct kobj_attribute *,
		    const char *, size_t);
};

#define	__ATTR(_name, _mode, _show, _store) {				      \
	.attr = { .name = __stringify(_name), .mode = (_mode) },	      \
	.show = (_show),						      \
	.store = (_store),						      \
}
/* Read-only and write-only attributes need only their one method.  */
#define	__ATTR_RO(_name) {						      \
	.attr = { .name = __stringify(_name), .mode = 0444 },		      \
	.show = _name##_show,						      \
}
#define	__ATTR_RO_MODE(_name, _mode) {					      \
	.attr = { .name = __stringify(_name), .mode = (_mode) },	      \
	.show = _name##_show,						      \
}
#define	__ATTR_WO(_name) {						      \
	.attr = { .name = __stringify(_name), .mode = 0200 },		      \
	.store = _name##_store,						      \
}
#define	__ATTR_RW(_name)						      \
	__ATTR(_name, 0644, _name##_show, _name##_store)
#define	__ATTR_RW_MODE(_name, _mode)					      \
	__ATTR(_name, (_mode), _name##_show, _name##_store)
#define	__ATTR_NULL		{ .attr = { .name = NULL } }

#define	__BIN_ATTR(_name, _mode, _read, _write, _size) {		      \
	.attr = { .name = __stringify(_name), .mode = (_mode) },	      \
	.read = (_read),						      \
	.write = (_write),						      \
	.size = (_size),						      \
}
#define	BIN_ATTR(_name, _mode, _read, _write, _size)			      \
	struct bin_attribute bin_attr_##_name =				      \
	    __BIN_ATTR(_name, _mode, _read, _write, _size)
#define	BIN_ATTR_RO(_name, _size)					      \
	BIN_ATTR(_name, 0444, _name##_read, NULL, _size)
#define	BIN_ATTR_WO(_name, _size)					      \
	BIN_ATTR(_name, 0200, NULL, _name##_write, _size)
#define	BIN_ATTR_RW(_name, _size)					      \
	BIN_ATTR(_name, 0644, _name##_read, _name##_write, _size)

/* For lock debugging in Linux; nothing to do here.  */
#define	sysfs_bin_attr_init(attr)	((void)(attr))

#define	__ATTRIBUTE_GROUPS(_name)					      \
	static const struct attribute_group *_name##_groups[] = {	      \
		&_name##_group,						      \
		NULL,							      \
	}
#define	ATTRIBUTE_GROUPS(_name)						      \
	static const struct attribute_group _name##_group = {		      \
		.attrs = _name##_attrs,					      \
	};								      \
	__ATTRIBUTE_GROUPS(_name)

#define	sysfs_attr_init(attr)	do {} while (0)

static inline int
sysfs_create_file(struct kobject *kobj, const struct attribute *attr)
{
	return 0;
}

static inline int
sysfs_create_files(struct kobject *kobj, const struct attribute *const *attr)
{
	return 0;
}

static inline void
sysfs_remove_file(struct kobject *kobj, const struct attribute *attr)
{
}

static inline void
sysfs_remove_files(struct kobject *kobj, const struct attribute *const *attr)
{
}

static inline int
sysfs_create_bin_file(struct kobject *kobj, const struct bin_attribute *attr)
{
	return 0;
}

static inline void
sysfs_remove_bin_file(struct kobject *kobj, const struct bin_attribute *attr)
{
}

static inline int
sysfs_create_group(struct kobject *kobj, const struct attribute_group *grp)
{
	return 0;
}

static inline int
sysfs_create_groups(struct kobject *kobj,
    const struct attribute_group **groups)
{
	return 0;
}

static inline int
sysfs_update_group(struct kobject *kobj, const struct attribute_group *grp)
{
	return 0;
}

static inline void
sysfs_remove_group(struct kobject *kobj, const struct attribute_group *grp)
{
}

static inline void
sysfs_remove_groups(struct kobject *kobj,
    const struct attribute_group **groups)
{
}

static inline int
sysfs_merge_group(struct kobject *kobj, const struct attribute_group *grp)
{
	return 0;
}

static inline void
sysfs_unmerge_group(struct kobject *kobj, const struct attribute_group *grp)
{
}

static inline int
sysfs_create_link(struct kobject *kobj, struct kobject *target,
    const char *name)
{
	return 0;
}

static inline void
sysfs_remove_link(struct kobject *kobj, const char *name)
{
}

static inline void
sysfs_notify(struct kobject *kobj, const char *dir, const char *attr)
{
}

/* Whether s1 and s2 are equal, ignoring one trailing newline on either.  */
static inline bool
sysfs_streq(const char *s1, const char *s2)
{

	while (*s1 != '\0' && *s1 == *s2)
		s1++, s2++;
	if (*s1 == *s2)
		return true;
	if (*s1 == '\0' && *s2 == '\n' && s2[1] == '\0')
		return true;
	if (*s2 == '\0' && *s1 == '\n' && s1[1] == '\0')
		return true;
	return false;
}

/* Format into a page-sized show buffer; at is an offset into it.  */
#define	sysfs_emit		linux_sysfs_emit
#define	sysfs_emit_at		linux_sysfs_emit_at
int	sysfs_emit(char *, const char *, ...) __printflike(2, 3);
int	sysfs_emit_at(char *, int, const char *, ...) __printflike(3, 4);

/* No sysfs: adding to and removing from a group succeed.  */
static inline int
sysfs_add_file_to_group(struct kobject *kobj, const struct attribute *attr,
    const char *group)
{
	(void)kobj; (void)attr; (void)group;
	return 0;
}

static inline void
sysfs_remove_file_from_group(struct kobject *kobj,
    const struct attribute *attr, const char *group)
{
	(void)kobj; (void)attr; (void)group;
}

#endif  /* _LINUX_SYSFS_H_ */
