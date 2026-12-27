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

#ifndef _LINUX_KOBJECT_H_
#define _LINUX_KOBJECT_H_

/*
 * Kernel objects: named, refcounted, with a parent and a type whose
 * release function runs when the last reference goes.  Linux exports
 * them to user space through sysfs and uevents, which NetBSD does not
 * have; here they are only the lifetime part.  See linux_device.c.
 */

#include <sys/types.h>
#include <sys/cdefs.h>
#include <sys/stdarg.h>

#include <linux/kref.h>
#include <linux/list.h>
#include <linux/spinlock.h>
#include <linux/sysfs.h>

struct kobject;

struct kobj_type {
	void				(*release)(struct kobject *);
	const struct sysfs_ops		*sysfs_ops;
	const struct attribute_group	**default_groups;
};

struct kset;
struct kernfs_node;

struct kobject {
	char			*name;
	struct kobject		*parent;
	const struct kobj_type	*ktype;
	struct kset		*kset;		/* set it belongs to, or NULL */
	struct list_head	entry;		/* in kset->list */
	struct kernfs_node	*sd;		/* no sysfs: always NULL */
	struct kref		kref;
	bool			state_initialized:1;
	bool			state_in_sysfs:1;	/* added */
};

/*
 * A kset: a kobject that groups kobjects.  A kobject whose kset is set
 * when it is added joins the kset's list, and its parent defaults to
 * the kset's own kobject.
 */
struct kset_uevent_ops;

struct kset {
	struct list_head		list;
	spinlock_t			list_lock;
	struct kobject			kobj;
	const struct kset_uevent_ops	*uevent_ops;
};

static inline struct kset *
to_kset(struct kobject *kobj)
{

	return kobj != NULL ? container_of(kobj, struct kset, kobj) : NULL;
}

#define	kset_init		linux_kset_init
#define	kset_register		linux_kset_register
#define	kset_unregister		linux_kset_unregister
#define	kobj_sysfs_ops		linux_kobj_sysfs_ops

void	kset_init(struct kset *);
int	kset_register(struct kset *);
void	kset_unregister(struct kset *);

/* Show and store through the attribute's own kobj_attribute methods.  */
extern const struct sysfs_ops kobj_sysfs_ops;

enum kobject_action {
	KOBJ_ADD,
	KOBJ_REMOVE,
	KOBJ_CHANGE,
	KOBJ_MOVE,
	KOBJ_ONLINE,
	KOBJ_OFFLINE,
	KOBJ_BIND,
	KOBJ_UNBIND,
};

#define	kobject_add		linux_kobject_add
#define	kobject_create_and_add	linux_kobject_create_and_add
#define	kobject_del		linux_kobject_del
#define	kobject_get		linux_kobject_get
#define	kobject_init		linux_kobject_init
#define	kobject_init_and_add	linux_kobject_init_and_add
#define	kobject_put		linux_kobject_put
#define	kobject_set_name	linux_kobject_set_name
#define	kobject_set_name_vargs	linux_kobject_set_name_vargs

void	kobject_init(struct kobject *, const struct kobj_type *);
int	kobject_add(struct kobject *, struct kobject *, const char *, ...)
	    __printflike(3, 4);
int	kobject_init_and_add(struct kobject *, const struct kobj_type *,
	    struct kobject *, const char *, ...) __printflike(4, 5);
struct kobject *
	kobject_create_and_add(const char *, struct kobject *);
void	kobject_del(struct kobject *);
struct kobject *
	kobject_get(struct kobject *);
void	kobject_put(struct kobject *);
int	kobject_set_name(struct kobject *, const char *, ...)
	    __printflike(2, 3);
int	kobject_set_name_vargs(struct kobject *, const char *, va_list)
	    __printflike(2, 0);

static inline const char *
kobject_name(const struct kobject *kobj)
{

	return kobj->name;
}

/* No uevents (udev) on NetBSD.  */
static inline int
kobject_uevent(struct kobject *kobj, enum kobject_action action)
{

	return 0;
}

static inline int
kobject_uevent_env(struct kobject *kobj, enum kobject_action action,
    char *envp[])
{

	return 0;
}

/*
 * The environment of a uevent, the message Linux sends user space when
 * a device comes or goes.  NetBSD announces devices itself (drvctl(4),
 * devpubd(8)); a bus's uevent method fills it and nothing reads it.
 */
#define	UEVENT_NUM_ENVP		64
#define	UEVENT_BUFFER_SIZE	2048

struct kobj_uevent_env {
	char	*envp[UEVENT_NUM_ENVP];
	int	envp_idx;
	char	buf[UEVENT_BUFFER_SIZE];
	int	buflen;
};

int	add_uevent_var(struct kobj_uevent_env *, const char *, ...)
	    __printflike(2, 3);

#endif  /* _LINUX_KOBJECT_H_ */
