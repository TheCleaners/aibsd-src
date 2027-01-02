/*	$NetBSD: device.h,v 1.17 2022/07/29 23:50:44 riastradh Exp $	*/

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

#ifndef _LINUX_DEVICE_H_
#define _LINUX_DEVICE_H_

/*
 * Linux devices.  A struct device here is Linux's (see
 * <linux/device_netbsd.h> for the name), with the fields Linux code
 * uses, plus bsddev: the NetBSD device it stands for, if any (a PCI
 * device's, say), or NULL for devices Linux code creates for itself (a
 * DRM minor's, a connector's).  Lifetime is the embedded kobject's;
 * managed resources (devm_*) are released when the device is, or when
 * NetBSD glue detaches the driver (devres_release_all).  Modelled on
 * FreeBSD's LinuxKPI.  See linux_device.c.
 */

#include <linux/ioport.h>
#include <linux/device_netbsd.h>

#include <sys/types.h>
#include <sys/bus.h>		/* bus_dma_tag_t */
#include <sys/device.h>
#include <sys/systm.h>

#include <linux/hrtimer.h>
#include <linux/ratelimit.h>

/* Linux's <linux/device.h> pulls these in; DRM headers rely on it.  */
#include <linux/atomic.h>
#include <linux/bitmap.h>
#include <linux/cleanup.h>
#include <linux/gfp.h>
#include <linux/kobject.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/numa.h>
#include <linux/pm.h>
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/sysfs.h>

/*
 * Linux code gets these through device.h's long include chains (e.g.
 * kobject.h, bitmap.h); ours are short.
 */
#include <linux/idr.h>		/* Linux: kobject -> sysfs -> kernfs */
#include <linux/seq_file.h>
#include <linux/string.h>

struct bus_type;
struct class;
struct device_driver;
struct device_node;
struct iommu_group;
struct fwnode_handle;

struct kobj_uevent_env;
struct sysfs_node;

struct device_type {
	const char			*name;
	const struct attribute_group	**groups;
	void				(*release)(struct device *);
	const struct dev_pm_ops		*pm;
	int	(*uevent)(const struct device *, struct kobj_uevent_env *);
};

/*
 * A bus: devices added with dev->bus set are bound to the bus's
 * drivers (driver_register) that match, as in Linux (linux_bus.c).
 */
struct bus_type {
	const char			*name;
	int	(*match)(struct device *, const struct device_driver *);
	int	(*uevent)(const struct device *, struct kobj_uevent_env *);
	int	(*probe)(struct device *);
	void	(*remove)(struct device *);
	void	(*shutdown)(struct device *);
	const struct dev_pm_ops		*pm;

	/*
	 * NetBSD: a bus whose devices have their directory in sysfs
	 * already.  Claiming gives it, referenced, or NULL; what Linux
	 * adds of the device goes in there until the release, which
	 * removes just that.
	 */
	struct sysfs_node *(*nb_sysfs_claim)(struct device *);
	void	(*nb_sysfs_release)(struct device *, struct sysfs_node *);
};

struct device_driver {
	const char			*name;
	const struct bus_type		*bus;
	struct module			*owner;
	const struct of_device_id	*of_match_table;
	const struct dev_pm_ops		*pm;
	int	(*probe)(struct device *);
	int	(*remove)(struct device *);
	void	(*shutdown)(struct device *);

	/* NetBSD */
	struct list_head		nbsd_bus_entry;	/* its bus's drivers */
};

struct class {
	const char			*name;
	const struct attribute_group	**class_groups;
	const struct attribute_group	**dev_groups;
	void				(*class_release)(const struct class *);
	void				(*dev_release)(struct device *);
	const struct dev_pm_ops		*pm;
};

struct device_attribute {
	struct attribute	attr;
	ssize_t	(*show)(struct device *, struct device_attribute *, char *);
	ssize_t	(*store)(struct device *, struct device_attribute *,
		    const char *, size_t);
};

#define	DEVICE_ATTR(_name, _mode, _show, _store)			      \
	struct device_attribute dev_attr_##_name =			      \
	    __ATTR(_name, _mode, _show, _store)
#define	DEVICE_ATTR_RO(_name)						      \
	struct device_attribute dev_attr_##_name = __ATTR_RO(_name)
#define	DEVICE_ATTR_WO(_name)						      \
	struct device_attribute dev_attr_##_name = __ATTR_WO(_name)
#define	DEVICE_ATTR_RW(_name)						      \
	struct device_attribute dev_attr_##_name = __ATTR_RW(_name)
#define	DEVICE_ATTR_ADMIN_RO(_name)					      \
	struct device_attribute dev_attr_##_name =			      \
	    __ATTR_RO_MODE(_name, 0400)
#define	DEVICE_ATTR_ADMIN_RW(_name)					      \
	struct device_attribute dev_attr_##_name =			      \
	    __ATTR_RW_MODE(_name, 0600)

struct device {
	struct kobject			kobj;
	struct device			*parent;
	const char			*init_name;
	const struct device_type	*type;
	const struct bus_type		*bus;
	struct device_driver		*driver;
	void				*platform_data;
	void				*driver_data;
	struct dev_pm_info		power;
	u64				*dma_mask;
	u64				coherent_dma_mask;
	struct device_node		*of_node;
	struct fwnode_handle		*fwnode;
	struct iommu_group		*iommu_group;	/* NULL: no IOMMU */
	dev_t				devt;
	const struct class		*class;
	const struct attribute_group	**groups;
	void				(*release)(struct device *);

	/* NetBSD */
	device_t			bsddev;	/* NULL if Linux-only */
	bool				nbsd_attaching;	/* in the driver's probe */
	struct linux_dma		*dma_nb;	/* DMA tags; linux_dma.c */
	spinlock_t			devres_lock;
	struct list_head		devres_head;
	struct list_head		nbsd_entry;	/* all added devices */
	struct list_head		nbsd_bus_entry;	/* its bus's devices */
};

static inline struct device *
kobj_to_dev(struct kobject *kobj)
{

	return container_of(kobj, struct device, kobj);
}

#define	dev_name		linux_dev_name
#define	dev_set_name		linux_dev_set_name
#define	dev_driver_string	linux_dev_driver_string
#define	device_add		linux_device_add
#define	device_del		linux_device_del
#define	device_initialize	linux_device_initialize
#define	device_register		linux_device_register
#define	device_unregister	linux_device_unregister
#define	get_device		linux_get_device
#define	put_device		linux_put_device
#define	linux_device_bsddev_create	linux_linux_device_bsddev_create
#define	linux_device_bsddev_destroy	linux_linux_device_bsddev_destroy

void	device_initialize(struct device *);
int	device_add(struct device *);
/* The same, for a bus with its own ideas of the place and name in sysfs. */
int	linux_device_add_at(struct device *, const char *, const char *);
void	device_del(struct device *);
int	device_register(struct device *);
void	device_unregister(struct device *);
struct device *
	get_device(struct device *);
void	put_device(struct device *);

/*
 * A class needs no registration here: its directory is made for its first
 * device.  device_create makes a device that is only a name and a number;
 * device_destroy finds it again by the number.
 */
#define	device_create	linux_device_create
#define	device_destroy	linux_device_destroy
struct device *
	device_create(const struct class *, struct device *, dev_t, void *,
	    const char *, ...) __printflike(5, 6);
void	device_destroy(const struct class *, dev_t);

static inline int
class_register(const struct class *class __unused)
{

	return 0;
}

static inline void
class_unregister(const struct class *class __unused)
{
}

/*
 * A Linux device standing for the NetBSD device bsddev, for NetBSD glue
 * that hands Linux code a struct device (a DRM device's parent, a DP
 * AUX channel's): named after it, with devres, and DMA through dmat
 * (32- and 64-bit alike; NULL for none).  _destroy releases its devres
 * and drops it.
 */
struct device *
	linux_device_bsddev_create(device_t, bus_dma_tag_t);
void	linux_device_bsddev_destroy(struct device *);
int	dev_set_name(struct device *, const char *, ...) __printflike(2, 3);
const char *
	dev_name(const struct device *);
const char *
	dev_driver_string(const struct device *);

/* The NetBSD device dev stands for, or its nearest ancestor's.  */
static inline device_t
linux_device_bsddev(const struct device *dev)
{

	for (; dev != NULL; dev = dev->parent) {
		if (dev->bsddev != NULL)
			return dev->bsddev;
	}
	return NULL;
}

static inline bool
device_is_registered(struct device *dev)
{

	return dev->kobj.state_in_sysfs;
}

static inline int
dev_to_node(const struct device *dev)
{
	(void)dev;
	return NUMA_NO_NODE;
}

static inline void *
dev_get_drvdata(const struct device *dev)
{

	return dev->driver_data;
}

static inline void
dev_set_drvdata(struct device *dev, void *data)
{

	dev->driver_data = data;
}

static inline void
dev_pm_set_driver_flags(struct device *dev, uint32_t flags)
{
}

static inline int
device_create_file(struct device *dev, const struct device_attribute *attr)
{
	return sysfs_create_file(&dev->kobj, &attr->attr);
}

static inline void
device_remove_file(struct device *dev, const struct device_attribute *attr)
{
	sysfs_remove_file(&dev->kobj, &attr->attr);
}

static inline int
device_create_bin_file(struct device *dev, const struct bin_attribute *attr)
{
	return sysfs_create_bin_file(&dev->kobj, attr);
}

static inline void
device_remove_bin_file(struct device *dev, const struct bin_attribute *attr)
{
	sysfs_remove_bin_file(&dev->kobj, attr);
}

static inline int
device_add_group(struct device *dev, const struct attribute_group *grp)
{
	return sysfs_create_group(&dev->kobj, grp);
}

static inline void
device_remove_group(struct device *dev, const struct attribute_group *grp)
{
	sysfs_remove_group(&dev->kobj, grp);
}

static inline int
device_add_groups(struct device *dev, const struct attribute_group **grps)
{
	return sysfs_create_groups(&dev->kobj, grps);
}

static inline void
device_remove_groups(struct device *dev,
    const struct attribute_group **grps)
{
	sysfs_remove_groups(&dev->kobj, grps);
}

/*
 * Messages: prefixed with the device's name, at the NetBSD message
 * level that matches the Linux one.
 */
#define	linux_dev_printf	linux_linux_dev_printf
enum linux_dev_level {
	LINUX_DEV_DEBUG,
	LINUX_DEV_INFO,
	LINUX_DEV_NOTICE,
	LINUX_DEV_WARN,
	LINUX_DEV_ERR,
	LINUX_DEV_CRIT,
};
void	linux_dev_printf(enum linux_dev_level, const struct device *,
	    const char *, ...) __printflike(3, 4);

#define	dev_crit(DEV, FMT, ...)						      \
	linux_dev_printf(LINUX_DEV_CRIT, (DEV), FMT, ##__VA_ARGS__)
#define	dev_err(DEV, FMT, ...)						      \
	linux_dev_printf(LINUX_DEV_ERR, (DEV), FMT, ##__VA_ARGS__)
#define	dev_warn(DEV, FMT, ...)						      \
	linux_dev_printf(LINUX_DEV_WARN, (DEV), FMT, ##__VA_ARGS__)
#define	dev_WARN	dev_warn
#define	dev_WARN_ONCE(DEV, COND, FMT, ...)	({			      \
	bool __dwo_cond = (COND);					      \
	if (__predict_false(__dwo_cond))				      \
		dev_warn_once((DEV), FMT, ##__VA_ARGS__);		      \
	__dwo_cond;							      \
})
#define	dev_emerg(DEV, FMT, ...)					      \
	linux_dev_printf(LINUX_DEV_CRIT, (DEV), FMT, ##__VA_ARGS__)
#define	dev_alert(DEV, FMT, ...)					      \
	linux_dev_printf(LINUX_DEV_CRIT, (DEV), FMT, ##__VA_ARGS__)
#define	dev_notice(DEV, FMT, ...)					      \
	linux_dev_printf(LINUX_DEV_NOTICE, (DEV), FMT, ##__VA_ARGS__)
#define	dev_info(DEV, FMT, ...)						      \
	linux_dev_printf(LINUX_DEV_INFO, (DEV), FMT, ##__VA_ARGS__)
#define	dev_dbg(DEV, FMT, ...)						      \
	linux_dev_printf(LINUX_DEV_DEBUG, (DEV), FMT, ##__VA_ARGS__)
#define	dev_printk(LEVEL, DEV, FMT, ...)				      \
	linux_dev_printf(LINUX_DEV_INFO, (DEV), FMT, ##__VA_ARGS__)

#define	dev_warn_ratelimited	dev_warn
#define	dev_err_ratelimited	dev_err
#define	dev_info_ratelimited	dev_info
#define	dev_notice_ratelimited	dev_notice
#define	dev_dbg_ratelimited	dev_dbg

/* Print at most once per call site.  */
#define	__dev_once(PRINT, DEV, FMT, ...)	do {			      \
	static bool __dev_once_done;					      \
	if (!__dev_once_done) {						      \
		__dev_once_done = true;					      \
		PRINT(DEV, FMT, ##__VA_ARGS__);				      \
	}								      \
} while (0)
#define	dev_err_once(DEV, FMT, ...)	__dev_once(dev_err, DEV, FMT, ##__VA_ARGS__)
#define	dev_warn_once(DEV, FMT, ...)	__dev_once(dev_warn, DEV, FMT, ##__VA_ARGS__)
#define	dev_info_once(DEV, FMT, ...)	__dev_once(dev_info, DEV, FMT, ##__VA_ARGS__)
#define	dev_dbg_once(DEV, FMT, ...)	__dev_once(dev_dbg, DEV, FMT, ##__VA_ARGS__)
#define	dev_notice_once(DEV, FMT, ...)	__dev_once(dev_notice, DEV, FMT, ##__VA_ARGS__)

/* Log ERR at error level unless it is -EPROBE_DEFER; return it.  */
#define	dev_err_probe(DEV, ERR, FMT, ...)	({			      \
	int __dep_err = (ERR);						      \
	if (__dep_err != -EPROBE_DEFER)					      \
		dev_err((DEV), FMT, ##__VA_ARGS__);			      \
	__dep_err;							      \
})

#define	DPM_FLAG_NEVER_SKIP	0

/*
 * Managed resources (devres): released, in reverse order of
 * acquisition, when the device is released or devres_release_all is
 * called (by NetBSD glue when it detaches the driver).
 */
#define	devres_add		linux_devres_add
#define	devres_alloc		linux_devres_alloc
#define	devres_open_group	linux_devres_open_group
#define	devres_close_group	linux_devres_close_group
#define	devres_release_group	linux_devres_release_group
#define	devres_remove_group	linux_devres_remove_group
#define	devres_destroy		linux_devres_destroy
#define	devres_find		linux_devres_find
#define	devres_free		linux_devres_free
#define	devres_release_all	linux_devres_release_all
#define	devres_remove		linux_devres_remove
#define	devm_add_action		linux_devm_add_action
#define	devm_add_action_or_reset linux_devm_add_action_or_reset
#define	devm_kfree		linux_devm_kfree
#define	devm_kmalloc		linux_devm_kmalloc
#define	devm_kstrdup		linux_devm_kstrdup
#define	devm_release_action	linux_devm_release_action
#define	devm_remove_action	linux_devm_remove_action

typedef void (*dr_release_t)(struct device *, void *);
typedef int (*dr_match_t)(struct device *, void *, void *);

void	*devres_alloc(dr_release_t, size_t, gfp_t);

/*
 * Groups of managed resources, released together (an initialization
 * step that can be undone without detaching the device).
 */
void	*devres_open_group(struct device *, void *, gfp_t);
void	devres_close_group(struct device *, void *);
int	devres_release_group(struct device *, void *);
void	devres_remove_group(struct device *, void *);
void	devres_free(void *);
void	devres_add(struct device *, void *);
void	*devres_find(struct device *, dr_release_t, dr_match_t, void *);
void	*devres_remove(struct device *, dr_release_t, dr_match_t, void *);
int	devres_destroy(struct device *, dr_release_t, dr_match_t, void *);
void	devres_release_all(struct device *);

int	devm_add_action(struct device *, void (*)(void *), void *);
int	devm_add_action_or_reset(struct device *, void (*)(void *), void *);
void	devm_remove_action(struct device *, void (*)(void *), void *);
void	devm_release_action(struct device *, void (*)(void *), void *);

void	*devm_kmalloc(struct device *, size_t, gfp_t);
void	devm_kfree(struct device *, const void *);
char	*devm_kstrdup(struct device *, const char *, gfp_t);

static inline void *
devm_kzalloc(struct device *dev, size_t size, gfp_t gfp)
{

	return devm_kmalloc(dev, size, gfp | __GFP_ZERO);
}

static inline void *
devm_kmalloc_array(struct device *dev, size_t n, size_t size, gfp_t gfp)
{
	size_t bytes;

	if (__builtin_mul_overflow(n, size, &bytes))
		return NULL;
	return devm_kmalloc(dev, bytes, gfp);
}

static inline void *
devm_kcalloc(struct device *dev, size_t n, size_t size, gfp_t gfp)
{

	return devm_kmalloc_array(dev, n, size, gfp | __GFP_ZERO);
}

/* Attribute groups that go when the driver detaches; linux_sysfs.c.  */
#define	devm_device_add_group	linux_devm_device_add_group
#define	devm_device_add_groups	linux_devm_device_add_groups
int	devm_device_add_group(struct device *, const struct attribute_group *);
int	devm_device_add_groups(struct device *,
	    const struct attribute_group **);

/* A device that can be unplugged (USB4/Thunderbolt): not tracked.  */
static inline bool
dev_is_removable(struct device *dev)
{
	(void)dev;
	return false;
}

/*
 * Device links make the driver core order two devices' probing and
 * power management (a GPU's audio function after the GPU).  Not
 * provided: no link is made, and callers proceed without one.
 */
#define	DL_FLAG_STATELESS		__BIT(0)
#define	DL_FLAG_AUTOREMOVE_CONSUMER	__BIT(1)
#define	DL_FLAG_PM_RUNTIME		__BIT(2)
#define	DL_FLAG_RPM_ACTIVE		__BIT(3)
#define	DL_FLAG_AUTOREMOVE_SUPPLIER	__BIT(4)

struct device_link;

static inline struct device_link *
device_link_add(struct device *consumer, struct device *supplier,
    uint32_t flags)
{
	(void)consumer; (void)supplier; (void)flags;
	return NULL;
}

static inline void
device_link_del(struct device_link *link)
{
	(void)link;
}

static inline void
device_link_remove(void *consumer, struct device *supplier)
{
	(void)consumer; (void)supplier;
}

static inline void *
devm_kmemdup(struct device *dev, const void *src, size_t len, gfp_t gfp)
{
	void *p = devm_kmalloc(dev, len, gfp);

	if (p != NULL)
		memcpy(p, src, len);
	return p;
}

/*
 * Reserving address ranges for a driver.  NetBSD's bus_space mappings
 * do their own bookkeeping, so the reservation is only recorded and
 * released with the driver.
 */
static inline struct resource *
__devm_request_region(struct device *dev, resource_size_t start,
    resource_size_t n, const char *name, unsigned long flags)
{
	struct resource *r = devm_kzalloc(dev, sizeof(*r), GFP_KERNEL);

	if (r == NULL)
		return NULL;
	r->start = start;
	r->end = start + n - 1;
	r->name = name;
	r->flags = flags;
	return r;
}

#define	devm_request_region(dev, start, n, name)			      \
	__devm_request_region((dev), (start), (n), (name), IORESOURCE_IO)
#define	devm_request_mem_region(dev, start, n, name)			      \
	__devm_request_region((dev), (start), (n), (name), IORESOURCE_MEM)

/*
 * Whether an IOMMU translates the device's DMA.  NetBSD has no DMA
 * remapping on these machines: bus addresses are physical.
 */
static inline bool
device_iommu_mapped(struct device *dev)
{
	(void)dev;
	return false;
}


#define	device_set_node			linux_device_set_node
#define	bus_register			linux_bus_register
#define	bus_unregister			linux_bus_unregister
#define	driver_register			linux_driver_register
#define	driver_unregister		linux_driver_unregister
#define	bus_find_device_by_of_node	linux_bus_find_device_by_of_node
#define	device_for_each_child		linux_device_for_each_child

void	device_set_node(struct device *, struct fwnode_handle *);
int	bus_register(const struct bus_type *);
void	bus_unregister(const struct bus_type *);
int	driver_register(struct device_driver *);
void	driver_unregister(struct device_driver *);
struct device *
	bus_find_device_by_of_node(const struct bus_type *,
	    const struct device_node *);
int	device_for_each_child(struct device *, void *,
	    int (*)(struct device *, void *));

/* linux_bus.c, for device_add and device_del */
int	linux_bus_add_device(struct device *);
void	linux_bus_del_device(struct device *);
void	linux_bus_init(void);
void	linux_bus_fini(void);

#endif  /* _LINUX_DEVICE_H_ */
