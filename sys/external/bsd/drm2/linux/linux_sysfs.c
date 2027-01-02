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
 * Linux's sysfs calls, on NetBSD's sysfs (sys/fs/sysfs): where a
 * kobject, a device and their attributes appear in the tree.
 *
 * A kobject's directory is in kobj->sd.  A kobject that was never added,
 * or whose parent was not, has none; adding attributes to it succeeds
 * and shows nothing, so that drivers work for devices that NetBSD glue
 * makes up.
 *
 * What Linux promises drivers holds: once a call here that removes
 * something returns, its show functions are not running and will not be
 * called.  Files keep the modes the drivers give them, but nothing can
 * be written yet: the store functions are handed on, and sysfs calls
 * none.
 *
 * Written from the interface's documentation (Documentation/ABI and
 * filesystems/sysfs.rst) and what programs read, not from Linux's code.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/kdev_t.h>
#include <linux/kernel.h>
#include <linux/kernfs.h>
#include <linux/kobject.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

#include <fs/sysfs/sysfs.h>

/*
 * Directories that belong to no kobject (class/drm, bus/pci/devices,
 * ...).  They stay until this module goes.
 */
struct linux_sysfs_shared {
	SLIST_ENTRY(linux_sysfs_shared)	lss_entry;
	struct sysfs_node		*lss_node;	/* referenced */
	bool				lss_ours;	/* made here */
};
static SLIST_HEAD(, linux_sysfs_shared) linux_sysfs_shareds =
    SLIST_HEAD_INITIALIZER(linux_sysfs_shareds);
static kmutex_t linux_sysfs_shared_lock;

void
linux_sysfs_init(void)
{

	mutex_init(&linux_sysfs_shared_lock, MUTEX_DEFAULT, IPL_NONE);
}

void
linux_sysfs_fini(void)
{
	struct linux_sysfs_shared *lss;

	while ((lss = SLIST_FIRST(&linux_sysfs_shareds)) != NULL) {
		SLIST_REMOVE_HEAD(&linux_sysfs_shareds, lss_entry);
		/* Others' directories, as PCI's, stay with what is in.  */
		if (lss->lss_ours)
			sysfs_node_remove(lss->lss_node);
		sysfs_node_rele(lss->lss_node);
		kmem_free(lss, sizeof(*lss));
	}
	mutex_destroy(&linux_sysfs_shared_lock);
}

/*
 * The directory a/b/c, made as needed; NULL if that fails.  b and c may
 * be NULL.  Not referenced: it stays.  a is always one that sysfs has.
 */
static struct sysfs_node *
linux_sysfs_shared_dir(const char *a, const char *b, const char *c)
{
	const char *const names[] = { b, c };
	struct linux_sysfs_shared *lss;
	struct sysfs_node *dir, *sub;
	unsigned i;
	bool ours;
	int error;

	if ((dir = sysfs_node_lookup(sysfs_node_root(), a)) == NULL)
		return NULL;
	sysfs_node_rele(dir);
	mutex_enter(&linux_sysfs_shared_lock);
	for (i = 0; i < __arraycount(names) && names[i] != NULL; i++) {
		error = sysfs_node_dir(dir, names[i], &sub);
		ours = error == 0;
		if (error == EEXIST) {
			sub = sysfs_node_lookup(dir, names[i]);
			if (sub == NULL)
				error = ENOENT;
			else
				error = 0;
		}
		if (error) {
			printf("sysfs: %s/%s: error %d\n", a, names[i], error);
			dir = NULL;
			break;
		}
		SLIST_FOREACH(lss, &linux_sysfs_shareds, lss_entry) {
			if (lss->lss_node == sub)
				break;
		}
		if (lss != NULL) {
			sysfs_node_rele(sub);	/* the list has one */
		} else {
			lss = kmem_alloc(sizeof(*lss), KM_SLEEP);
			lss->lss_node = sub;
			lss->lss_ours = ours;
			SLIST_INSERT_HEAD(&linux_sysfs_shareds, lss,
			    lss_entry);
		}
		dir = sub;
	}
	mutex_exit(&linux_sysfs_shared_lock);
	return dir;
}

/* Remove dir's child of that name, if there is one.  */
static void
linux_sysfs_remove_name(struct sysfs_node *dir, const char *name)
{
	struct sysfs_node *sn;

	if (dir == NULL || (sn = sysfs_node_lookup(dir, name)) == NULL)
		return;
	sysfs_node_remove(sn);
	sysfs_node_rele(sn);
}

/* The same for a link, unless it is another device's of that name.  */
static void
linux_sysfs_remove_link_to(struct sysfs_node *dir, const char *name,
    struct sysfs_node *target)
{
	struct sysfs_node *sn, *t;

	if (dir == NULL || (sn = sysfs_node_lookup(dir, name)) == NULL)
		return;
	if ((t = sysfs_node_target(sn)) != NULL)
		sysfs_node_rele(t);
	if (t == target)
		sysfs_node_remove(sn);
	sysfs_node_rele(sn);
}

/* An error number from sysfs, as Linux code wants it.  */
static int
linux_sysfs_result(const struct sysfs_node *dir, const char *name, int error)
{

	if (error)
		printf("sysfs: unable to add %s to %s: error %d\n",
		    name != NULL ? name : "(no name)", dir->sn_name, error);
	return -error;
}

/*
 * Attributes
 */

static int
linux_sysfs_attr_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{
	struct kobject *kobj = arg0;
	struct attribute *attr = arg1;
	const struct sysfs_ops *ops = kobj->ktype->sysfs_ops;
	ssize_t n;

	if (ops == NULL || ops->show == NULL)
		return EIO;
	n = (*ops->show)(kobj, attr, buf);
	if (n < 0)
		return -n;
	*lenp = n;
	return 0;
}

static int
linux_sysfs_attr_store(void *arg0, void *arg1, const char *buf, size_t len)
{
	struct kobject *kobj = arg0;
	struct attribute *attr = arg1;
	const struct sysfs_ops *ops = kobj->ktype->sysfs_ops;
	ssize_t n;

	if (ops == NULL || ops->store == NULL)
		return EIO;
	n = (*ops->store)(kobj, attr, buf, len);
	return n < 0 ? -n : 0;
}

static const struct sysfs_file_ops linux_sysfs_attr_ops = {
	.sfo_show = linux_sysfs_attr_show,
	.sfo_store = linux_sysfs_attr_store,
};

static int
linux_sysfs_bin_read(void *arg0, void *arg1, void *buf, off_t off,
    size_t *lenp)
{
	struct kobject *kobj = arg0;
	const struct bin_attribute *attr = arg1;
	ssize_t n;

	if (attr->read == NULL)
		return EIO;
	/* The file is Linux's, of which there is none.  */
	n = (*attr->read)(NULL, kobj, attr, buf, off, *lenp);
	if (n < 0)
		return -n;
	*lenp = n;
	return 0;
}

static const struct sysfs_file_ops linux_sysfs_bin_ops = {
	.sfo_read = linux_sysfs_bin_read,
};

static int
linux_sysfs_add_attr(struct sysfs_node *dir, struct kobject *kobj,
    const struct attribute *attr, umode_t mode)
{

	return linux_sysfs_result(dir, attr->name,
	    sysfs_node_file(dir, attr->name, mode & 0777, PAGE_SIZE,
	    &linux_sysfs_attr_ops, kobj, __UNCONST(attr), NULL));
}

static int
linux_sysfs_add_bin_attr(struct sysfs_node *dir, struct kobject *kobj,
    const struct bin_attribute *attr, umode_t mode)
{

	return linux_sysfs_result(dir, attr->attr.name,
	    sysfs_node_file(dir, attr->attr.name, mode & 0777, attr->size,
	    &linux_sysfs_bin_ops, kobj, __UNCONST(attr), NULL));
}

int
sysfs_create_file(struct kobject *kobj, const struct attribute *attr)
{

	if (kobj->sd == NULL)
		return 0;
	return linux_sysfs_add_attr(kobj->sd, kobj, attr, attr->mode);
}

void
sysfs_remove_file(struct kobject *kobj, const struct attribute *attr)
{

	linux_sysfs_remove_name(kobj->sd, attr->name);
}

int
sysfs_create_files(struct kobject *kobj, const struct attribute *const *attrs)
{
	unsigned i;
	int error;

	for (i = 0; attrs[i] != NULL; i++) {
		error = sysfs_create_file(kobj, attrs[i]);
		if (error) {
			while (i-- > 0)
				sysfs_remove_file(kobj, attrs[i]);
			return error;
		}
	}
	return 0;
}

void
sysfs_remove_files(struct kobject *kobj, const struct attribute *const *attrs)
{

	for (; *attrs != NULL; attrs++)
		sysfs_remove_file(kobj, *attrs);
}

int
sysfs_create_bin_file(struct kobject *kobj, const struct bin_attribute *attr)
{

	if (kobj->sd == NULL)
		return 0;
	return linux_sysfs_add_bin_attr(kobj->sd, kobj, attr,
	    attr->attr.mode);
}

void
sysfs_remove_bin_file(struct kobject *kobj, const struct bin_attribute *attr)
{

	linux_sysfs_remove_name(kobj->sd, attr->attr.name);
}

/*
 * Groups of attributes: in a directory of their own if they have a name
 */

static void
linux_sysfs_group_remove_files(struct sysfs_node *dir,
    const struct attribute_group *grp)
{
	unsigned i;

	for (i = 0; grp->attrs != NULL && grp->attrs[i] != NULL; i++)
		linux_sysfs_remove_name(dir, grp->attrs[i]->name);
	for (i = 0; grp->bin_attrs != NULL && grp->bin_attrs[i] != NULL; i++)
		linux_sysfs_remove_name(dir, grp->bin_attrs[i]->attr.name);
}

/* With update, files may be there: those now visible, or not any more.  */
static int
linux_sysfs_group_add_files(struct sysfs_node *dir, struct kobject *kobj,
    const struct attribute_group *grp, bool update)
{
	unsigned i;
	umode_t mode;
	int error = 0;

	for (i = 0; error == 0 && grp->attrs != NULL && grp->attrs[i] != NULL;
	     i++) {
		if (update)
			linux_sysfs_remove_name(dir, grp->attrs[i]->name);
		mode = grp->attrs[i]->mode;
		if (grp->is_visible != NULL) {
			mode = (*grp->is_visible)(kobj, grp->attrs[i], i);
			if (mode == 0)
				continue;
		}
		error = linux_sysfs_add_attr(dir, kobj, grp->attrs[i], mode);
	}
	for (i = 0; error == 0 && grp->bin_attrs != NULL &&
	    grp->bin_attrs[i] != NULL; i++) {
		if (update)
			linux_sysfs_remove_name(dir,
			    grp->bin_attrs[i]->attr.name);
		mode = grp->bin_attrs[i]->attr.mode;
		if (grp->is_bin_visible != NULL) {
			mode = (*grp->is_bin_visible)(kobj, grp->bin_attrs[i],
			    i);
			if (mode == 0)
				continue;
		}
		error = linux_sysfs_add_bin_attr(dir, kobj, grp->bin_attrs[i],
		    mode);
	}
	return error;
}

/* The group's directory, referenced, or NULL if it is not there.  */
static struct sysfs_node *
linux_sysfs_group_dir(struct kobject *kobj, const char *name)
{

	if (kobj->sd == NULL)
		return NULL;
	if (name != NULL)
		return sysfs_node_lookup(kobj->sd, name);
	sysfs_node_hold(kobj->sd);
	return kobj->sd;
}

int
sysfs_create_group(struct kobject *kobj, const struct attribute_group *grp)
{
	struct sysfs_node *dir;
	int error;

	if (kobj->sd == NULL)
		return 0;
	if (grp->name != NULL) {
		error = linux_sysfs_result(kobj->sd, grp->name,
		    sysfs_node_dir(kobj->sd, grp->name, &dir));
		if (error)
			return error;
	} else {
		dir = kobj->sd;
		sysfs_node_hold(dir);
	}
	error = linux_sysfs_group_add_files(dir, kobj, grp, false);
	if (error) {
		if (grp->name != NULL)
			sysfs_node_remove(dir);
		else
			linux_sysfs_group_remove_files(dir, grp);
	}
	sysfs_node_rele(dir);
	return error;
}

void
sysfs_remove_group(struct kobject *kobj, const struct attribute_group *grp)
{

	if (grp->name != NULL)
		linux_sysfs_remove_name(kobj->sd, grp->name);
	else if (kobj->sd != NULL)
		linux_sysfs_group_remove_files(kobj->sd, grp);
}

int
sysfs_create_groups(struct kobject *kobj,
    const struct attribute_group **groups)
{
	unsigned i;
	int error;

	for (i = 0; groups != NULL && groups[i] != NULL; i++) {
		error = sysfs_create_group(kobj, groups[i]);
		if (error) {
			while (i-- > 0)
				sysfs_remove_group(kobj, groups[i]);
			return error;
		}
	}
	return 0;
}

void
sysfs_remove_groups(struct kobject *kobj,
    const struct attribute_group **groups)
{

	for (; groups != NULL && *groups != NULL; groups++)
		sysfs_remove_group(kobj, *groups);
}

/* Look again at which of a group's files are visible.  */
int
sysfs_update_group(struct kobject *kobj, const struct attribute_group *grp)
{
	struct sysfs_node *dir;
	int error;

	if (kobj->sd == NULL)
		return 0;
	if ((dir = linux_sysfs_group_dir(kobj, grp->name)) == NULL)
		return -ENOENT;
	error = linux_sysfs_group_add_files(dir, kobj, grp, true);
	sysfs_node_rele(dir);
	return error;
}

/* Add grp's files to the directory of a group that has the same name.  */
int
sysfs_merge_group(struct kobject *kobj, const struct attribute_group *grp)
{
	struct sysfs_node *dir;
	int error;

	if (kobj->sd == NULL)
		return 0;
	if ((dir = linux_sysfs_group_dir(kobj, grp->name)) == NULL)
		return -ENOENT;
	error = linux_sysfs_group_add_files(dir, kobj, grp, false);
	if (error)
		linux_sysfs_group_remove_files(dir, grp);
	sysfs_node_rele(dir);
	return error;
}

void
sysfs_unmerge_group(struct kobject *kobj, const struct attribute_group *grp)
{
	struct sysfs_node *dir;

	if ((dir = linux_sysfs_group_dir(kobj, grp->name)) == NULL)
		return;
	linux_sysfs_group_remove_files(dir, grp);
	sysfs_node_rele(dir);
}

int
sysfs_add_file_to_group(struct kobject *kobj, const struct attribute *attr,
    const char *group)
{
	struct sysfs_node *dir;
	int error;

	if (kobj->sd == NULL)
		return 0;
	if ((dir = linux_sysfs_group_dir(kobj, group)) == NULL)
		return -ENOENT;
	error = linux_sysfs_add_attr(dir, kobj, attr, attr->mode);
	sysfs_node_rele(dir);
	return error;
}

void
sysfs_remove_file_from_group(struct kobject *kobj,
    const struct attribute *attr, const char *group)
{
	struct sysfs_node *dir;

	if ((dir = linux_sysfs_group_dir(kobj, group)) == NULL)
		return;
	linux_sysfs_remove_name(dir, attr->name);
	sysfs_node_rele(dir);
}

/* Links, in kobj's directory or, without one, in the root.  */
int
sysfs_create_link(struct kobject *kobj, struct kobject *target,
    const char *name)
{
	struct sysfs_node *dir = kobj != NULL ? kobj->sd : sysfs_node_root();

	if (dir == NULL || target->sd == NULL)
		return 0;
	return linux_sysfs_result(dir, name,
	    sysfs_node_link(dir, name, target->sd, NULL));
}

void
sysfs_remove_link(struct kobject *kobj, const char *name)
{

	linux_sysfs_remove_name(kobj != NULL ? kobj->sd : sysfs_node_root(),
	    name);
}

struct sysfs_node *
kernfs_find_and_get(struct sysfs_node *dir, const char *name)
{

	return sysfs_node_lookup(dir, name);
}

void
kernfs_put(struct sysfs_node *sn)
{

	if (sn != NULL)
		sysfs_node_rele(sn);
}

/*
 * Kobjects: kobject_add and kobject_del call these, for all but devices
 */

int
linux_sysfs_kobject_add(struct kobject *kobj)
{
	struct sysfs_node *dir, *sn;
	int error;

	dir = kobj->parent != NULL ? kobj->parent->sd : sysfs_node_root();
	if (dir == NULL)
		return 0;
	error = linux_sysfs_result(dir, kobj->name,
	    sysfs_node_dir(dir, kobj->name, &sn));
	if (error)
		return error;
	kobj->sd = sn;
	error = sysfs_create_groups(kobj, kobj->ktype->default_groups);
	if (error)
		linux_sysfs_kobject_del(kobj);
	return error;
}

void
linux_sysfs_kobject_del(struct kobject *kobj)
{
	struct sysfs_node *sn;

	if ((sn = kobj->sd) == NULL)
		return;
	sysfs_node_remove(sn);
	kobj->sd = NULL;
	sysfs_node_rele(sn);
}

/*
 * Devices
 */

static ssize_t
linux_dev_attr_show(struct kobject *kobj, struct attribute *attr, char *buf)
{
	struct device_attribute *da = container_of(attr,
	    struct device_attribute, attr);

	return da->show != NULL ? (*da->show)(kobj_to_dev(kobj), da, buf) :
	    -EIO;
}

static ssize_t
linux_dev_attr_store(struct kobject *kobj, struct attribute *attr,
    const char *buf, size_t count)
{
	struct device_attribute *da = container_of(attr,
	    struct device_attribute, attr);

	return da->store != NULL ?
	    (*da->store)(kobj_to_dev(kobj), da, buf, count) : -EIO;
}

const struct sysfs_ops linux_dev_sysfs_ops = {
	.show = linux_dev_attr_show,
	.store = linux_dev_attr_store,
};

/* uevent: what Linux tells udev of the device, a variable per line.  */
static ssize_t
uevent_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct kobj_uevent_env *env;
	struct sysfs_node *link, *drv;
	ssize_t n = 0;
	int i, error = 0;

	env = kzalloc(sizeof(*env), GFP_KERNEL);
	if (env == NULL)
		return -ENOMEM;
	if (dev->devt != 0) {
		error = add_uevent_var(env, "MAJOR=%u",
		    (unsigned)MAJOR(dev->devt));
		if (error == 0)
			error = add_uevent_var(env, "MINOR=%u",
			    (unsigned)MINOR(dev->devt));
	}
	if (error == 0 && dev->type != NULL && dev->type->uevent != NULL)
		error = (*dev->type->uevent)(dev, env);
	if (error == 0 && dev->type != NULL && dev->type->name != NULL)
		error = add_uevent_var(env, "DEVTYPE=%s", dev->type->name);
	if (error == 0 &&
	    (link = sysfs_node_lookup(dev->kobj.sd, "driver")) != NULL) {
		if ((drv = sysfs_node_target(link)) != NULL) {
			error = add_uevent_var(env, "DRIVER=%s",
			    drv->sn_name);
			sysfs_node_rele(drv);
		}
		sysfs_node_rele(link);
	}
	if (error == 0 && dev->bus != NULL && dev->bus->uevent != NULL)
		error = (*dev->bus->uevent)(dev, env);
	for (i = 0; error == 0 && i < env->envp_idx; i++)
		n += sysfs_emit_at(buf, n, "%s\n", env->envp[i]);
	kfree(env);
	return error ? error : n;
}
static DEVICE_ATTR_RO(uevent);

static ssize_t
dev_show(struct device *dev, struct device_attribute *attr, char *buf)
{

	return sysfs_emit(buf, "%u:%u\n", (unsigned)MAJOR(dev->devt),
	    (unsigned)MINOR(dev->devt));
}
static DEVICE_ATTR_RO(dev);

/*
 * Where a device goes: into its parent's directory -- one of a class in
 * a directory named after the class there, unless the parent is of that
 * class too -- or, without a parent, into devices/<root>: what the bus
 * glue says, or the bus's name, or virtual/<class>.  Referenced.
 */
static struct sysfs_node *
linux_sysfs_device_dir(const struct device *dev, const char *root)
{
	struct sysfs_node *dir, *parent = NULL;

	if (dev->parent != NULL && root == NULL)
		parent = dev->parent->kobj.sd;
	if (parent != NULL) {
		if (dev->class != NULL && dev->parent->class != dev->class) {
			if (sysfs_node_subdir(parent, dev->class->name, &dir))
				return NULL;
			return dir;
		}
		dir = parent;
	} else if (root != NULL) {
		dir = linux_sysfs_shared_dir("devices", root, NULL);
	} else if (dev->class != NULL) {
		dir = linux_sysfs_shared_dir("devices", "virtual",
		    dev->class->name);
	} else {
		dir = linux_sysfs_shared_dir("devices",
		    dev->bus != NULL ? dev->bus->name : NULL, NULL);
	}
	if (dir != NULL)
		sysfs_node_hold(dir);
	return dir;
}

/* The links to a device from elsewhere, by its kind and its number.  */
static void
linux_sysfs_device_where(const struct device *dev, struct sysfs_node **kindp,
    struct sysfs_node **subsysp, struct sysfs_node **numberp)
{

	*kindp = *subsysp = *numberp = NULL;
	if (dev->class != NULL) {
		*kindp = *subsysp = linux_sysfs_shared_dir("class",
		    dev->class->name, NULL);
	} else if (dev->bus != NULL) {
		*kindp = linux_sysfs_shared_dir("bus", dev->bus->name,
		    "devices");
		*subsysp = linux_sysfs_shared_dir("bus", dev->bus->name, NULL);
	}
	if (dev->devt != 0)
		*numberp = linux_sysfs_shared_dir("dev", "char", NULL);
}

/*
 * dev is being added: root and name, if not NULL, are where a bus wants
 * it and what it calls it there.  The error is from the attributes:
 * a driver that finds its own missing should know.
 */
int
linux_sysfs_device_add(struct device *dev, const char *root,
    const char *name)
{
	struct sysfs_node *dir, *sn, *kind, *subsys, *number;
	char *mangled, *p, num[32];
	int error;

	/* The bus may have the device's directory already.  */
	if (dev->bus != NULL && dev->bus->nb_sysfs_claim != NULL) {
		if ((dev->kobj.sd = (*dev->bus->nb_sysfs_claim)(dev)) == NULL)
			return 0;
		error = 0;
		if (dev->type != NULL)
			error = sysfs_create_groups(&dev->kobj,
			    dev->type->groups);
		if (error == 0)
			error = sysfs_create_groups(&dev->kobj, dev->groups);
		if (error)
			linux_sysfs_device_del(dev);
		return error;
	}

	/* A name can have a '/', which sysfs shows as '!'.  */
	mangled = kstrdup(name != NULL ? name : dev->kobj.name, GFP_KERNEL);
	if (mangled == NULL)
		return -ENOMEM;
	while ((p = strchr(mangled, '/')) != NULL)
		*p = '!';
	dir = linux_sysfs_device_dir(dev, root);
	if (dir == NULL) {
		kfree(mangled);
		return 0;
	}
	error = linux_sysfs_result(dir, mangled,
	    sysfs_node_dir(dir, mangled, &sn));
	sysfs_node_rele(dir);
	kfree(mangled);
	if (error)
		return error;
	dev->kobj.sd = sn;

	linux_sysfs_device_where(dev, &kind, &subsys, &number);
	error = device_create_file(dev, &dev_attr_uevent);
	if (error == 0 && dev->devt != 0)
		error = device_create_file(dev, &dev_attr_dev);
	if (error == 0 && subsys != NULL)
		error = -sysfs_node_link(sn, "subsystem", subsys, NULL);
	if (error == 0 && dev->class != NULL && dev->parent != NULL &&
	    dev->parent->kobj.sd != NULL)
		error = -sysfs_node_link(sn, "device", dev->parent->kobj.sd,
		    NULL);
	if (error == 0 && dev->class != NULL)
		error = sysfs_create_groups(&dev->kobj,
		    dev->class->dev_groups);
	if (error == 0 && dev->type != NULL)
		error = sysfs_create_groups(&dev->kobj, dev->type->groups);
	if (error == 0)
		error = sysfs_create_groups(&dev->kobj, dev->groups);
	/* Programs find it by these last ones, when all is there.  */
	if (error == 0 && kind != NULL)
		error = linux_sysfs_result(kind, sn->sn_name,
		    sysfs_node_link(kind, sn->sn_name, sn, NULL));
	if (error == 0 && number != NULL) {
		snprintf(num, sizeof(num), "%u:%u",
		    (unsigned)MAJOR(dev->devt), (unsigned)MINOR(dev->devt));
		error = linux_sysfs_result(number, num,
		    sysfs_node_link(number, num, sn, NULL));
	}
	if (error)
		linux_sysfs_device_del(dev);
	return error;
}

void
linux_sysfs_device_del(struct device *dev)
{
	struct sysfs_node *sn, *kind, *subsys, *number;
	char num[32];

	if ((sn = dev->kobj.sd) == NULL)
		return;
	if (dev->bus != NULL && dev->bus->nb_sysfs_release != NULL) {
		(*dev->bus->nb_sysfs_release)(dev, sn);
		dev->kobj.sd = NULL;
		sysfs_node_rele(sn);
		return;
	}
	linux_sysfs_driver_unbind(dev);
	linux_sysfs_device_where(dev, &kind, &subsys, &number);
	linux_sysfs_remove_link_to(kind, sn->sn_name, sn);
	if (number != NULL) {
		snprintf(num, sizeof(num), "%u:%u",
		    (unsigned)MAJOR(dev->devt), (unsigned)MINOR(dev->devt));
		linux_sysfs_remove_link_to(number, num, sn);
	}
	linux_sysfs_kobject_del(&dev->kobj);
}

/*
 * Drivers: bus/<bus>/drivers/<name>, with links to and from the devices
 * a driver is bound to
 */

int
linux_sysfs_driver_bind(struct device *dev, const char *name)
{
	struct sysfs_node *sn = dev->kobj.sd, *drivers, *drv;
	int error;

	if (sn == NULL || dev->bus == NULL ||
	    (drivers = linux_sysfs_shared_dir("bus", dev->bus->name,
		"drivers")) == NULL)
		return 0;
	/* It is there if the driver has more devices than this.  */
	error = sysfs_node_subdir(drivers, name, &drv);
	if (error)
		return linux_sysfs_result(drivers, name, error);
	error = sysfs_node_link(drv, sn->sn_name, sn, NULL);
	if (error == 0)
		error = sysfs_node_link(sn, "driver", drv, NULL);
	sysfs_node_rele(drv);
	return linux_sysfs_result(sn, "driver", error);
}

void
linux_sysfs_driver_unbind(struct device *dev)
{
	struct sysfs_node *sn = dev->kobj.sd, *link, *drv;

	if (sn == NULL || (link = sysfs_node_lookup(sn, "driver")) == NULL)
		return;
	if ((drv = sysfs_node_target(link)) != NULL) {
		linux_sysfs_remove_link_to(drv, sn->sn_name, sn);
		sysfs_node_rele(drv);
	}
	sysfs_node_remove(link);
	sysfs_node_rele(link);
}

/* A driver with a module of its own came: module/<name> says so.  */
static int
linux_sysfs_initstate_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{

	*lenp = strlcpy(buf, "live\n", PAGE_SIZE);
	return 0;
}

static const struct sysfs_file_ops linux_sysfs_initstate_ops = {
	.sfo_show = linux_sysfs_initstate_show,
};

void
linux_sysfs_driver_add(const char *bus, const char *name)
{
	struct sysfs_node *dir, *sn;

	if ((dir = linux_sysfs_shared_dir("bus", bus, "drivers")) != NULL &&
	    sysfs_node_subdir(dir, name, &sn) == 0)
		sysfs_node_rele(sn);
	if ((dir = linux_sysfs_shared_dir("module", NULL, NULL)) != NULL &&
	    sysfs_node_dir(dir, name, &sn) == 0) {
		(void)sysfs_node_file(sn, "initstate", 0444, PAGE_SIZE,
		    &linux_sysfs_initstate_ops, NULL, NULL, NULL);
		sysfs_node_rele(sn);
	}
}

void
linux_sysfs_driver_remove(const char *bus, const char *name)
{

	linux_sysfs_remove_name(linux_sysfs_shared_dir("bus", bus, "drivers"),
	    name);
	linux_sysfs_remove_name(linux_sysfs_shared_dir("module", NULL, NULL),
	    name);
}

/*
 * Groups that go with the driver
 */

struct linux_sysfs_devm_group {
	const struct attribute_group	*grp;
};

static void
linux_sysfs_devm_group_release(struct device *dev, void *res)
{
	struct linux_sysfs_devm_group *dg = res;

	sysfs_remove_group(&dev->kobj, dg->grp);
}

int
devm_device_add_group(struct device *dev, const struct attribute_group *grp)
{
	struct linux_sysfs_devm_group *dg;
	int error;

	dg = devres_alloc(linux_sysfs_devm_group_release, sizeof(*dg),
	    GFP_KERNEL);
	if (dg == NULL)
		return -ENOMEM;
	error = sysfs_create_group(&dev->kobj, grp);
	if (error) {
		devres_free(dg);
		return error;
	}
	dg->grp = grp;
	devres_add(dev, dg);
	return 0;
}

int
devm_device_add_groups(struct device *dev,
    const struct attribute_group **groups)
{
	int error;

	for (; groups != NULL && *groups != NULL; groups++) {
		error = devm_device_add_group(dev, *groups);
		if (error)
			return error;	/* the others go with the driver */
	}
	return 0;
}
