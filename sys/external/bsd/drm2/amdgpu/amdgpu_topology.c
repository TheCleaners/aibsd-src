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
 * What programs find of the GPUs in class/kfd/kfd/topology in sysfs:
 * a node for each, with its shader engines, its address and its render
 * node.
 *
 * It comes from KFD, amdgpu's interface for compute (kfd_topology.c).
 * This is for kernels without it (kconfig_amdgpu.h).  AMD's management library finds GPUs in no other
 * way, though, and all it needs to know of them the graphics driver
 * knows as well.  A node here has only what is known: the directories
 * of memory banks, caches and links are empty, and there is no proc
 * directory, which would list KFD's processes.  There is no /dev/kfd.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>

#include <linux/ctype.h>
#include <linux/device.h>
#include <linux/idr.h>
#include <linux/kobject.h>
#include <linux/pci.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

/* As amdgpu_netbsd.c.  */
#include <drm/amdgpu_drm.h>
#include <drm/drm_drv.h>
#include <drm/drm_file.h>
#include <drm/drm_gem.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <linux/suspend.h>

#include "amdgpu.h"
#include "amdgpu_netbsd.h"

#ifndef CONFIG_HSA_AMD

struct topology_node {
	struct kobject		tn_kobj;
	struct list_head	tn_entry;
	struct amdgpu_device	*tn_adev;
	int			tn_number;
};

/* Under topology_lock.  The device is there while there is a node.  */
static DEFINE_MUTEX(topology_lock);
static LIST_HEAD(topology_nodes);
static struct device *topology_kfd;
static struct kobject *topology_dir, *topology_nodes_dir;

static const struct class kfd_class = {
	.name = "kfd",
};

/*
 * The instruction set, as compilers name it: gfx1036 is 100306.  Mostly
 * the graphics block's version, but not always; 0 if not known.
 */
static unsigned
topology_gfx_target(const struct amdgpu_device *adev)
{
	static const struct {
		uint32_t	ip;
		unsigned	target;
	} differs[] = {
		{ IP_VERSION(9, 0, 1), 90000 },
		{ IP_VERSION(9, 1, 0), 90002 },
		{ IP_VERSION(9, 2, 1), 90004 },
		{ IP_VERSION(9, 2, 2), 90002 },
		{ IP_VERSION(9, 3, 0), 90012 },
		{ IP_VERSION(9, 4, 0), 90006 },
		{ IP_VERSION(9, 4, 1), 90008 },
		{ IP_VERSION(9, 4, 2), 90010 },
		{ IP_VERSION(9, 4, 3), 90402 },
		{ IP_VERSION(9, 4, 4), 90402 },
		{ IP_VERSION(10, 1, 10), 100100 },
		{ IP_VERSION(10, 1, 1), 100102 },
		{ IP_VERSION(10, 1, 2), 100101 },
		{ IP_VERSION(10, 1, 4), 100103 },
		{ IP_VERSION(10, 3, 1), 100303 },
		{ IP_VERSION(10, 3, 2), 100301 },
		{ IP_VERSION(10, 3, 3), 100305 },
		{ IP_VERSION(10, 3, 4), 100302 },
		{ IP_VERSION(10, 3, 5), 100304 },
		{ IP_VERSION(10, 3, 7), 100306 },
		{ IP_VERSION(11, 0, 1), 110003 },
		{ IP_VERSION(11, 0, 3), 110001 },
		{ IP_VERSION(11, 0, 4), 110003 },
		{ IP_VERSION(11, 5, 6), 110504 },
		{ IP_VERSION(12, 1, 0), 120500 },
	};
	const uint32_t ip = amdgpu_ip_version(adev, GC_HWIP, 0);
	unsigned i;

	switch (adev->asic_type) {
	case CHIP_KAVERI:	return 70000;
	case CHIP_HAWAII:	return 70001;
	case CHIP_CARRIZO:	return 80001;
	case CHIP_TONGA:	return 80002;
	case CHIP_FIJI:
	case CHIP_POLARIS10:
	case CHIP_POLARIS11:
	case CHIP_POLARIS12:
	case CHIP_VEGAM:	return 80003;
	default:
		break;
	}
	if (IP_VERSION_MAJ(ip) < 9)
		return 0;
	for (i = 0; i < __arraycount(differs); i++) {
		if (differs[i].ip == ip)
			return differs[i].target;
	}
	return IP_VERSION_MAJ(ip) * 10000 + IP_VERSION_MIN(ip) * 100 +
	    IP_VERSION_REV(ip);
}

/* A number for the GPU that stays the same: where it is.  Never 0.  */
static unsigned
topology_gpu_id(const struct amdgpu_device *adev)
{

	return (unsigned)(pci_domain_nr(adev->pdev->bus) & 0x7fff) << 16 |
	    PCI_DEVID(adev->pdev->bus->number, adev->pdev->devfn);
}

static ssize_t
topology_name_show(const struct amdgpu_device *adev, char *buf)
{
	const char *p = amdgpu_asic_name[adev->asic_type];
	ssize_t n = 0;

	for (; *p != '\0'; p++)
		buf[n++] = tolower((unsigned char)*p);
	buf[n++] = '\n';
	return n;
}

static ssize_t
topology_properties_show(const struct amdgpu_device *adev, char *buf)
{
	const struct amdgpu_gfx_config *const gfx = &adev->gfx.config;
	const struct amdgpu_cu_info *const cu = &adev->gfx.cu_info;
	const struct drm_minor *const render = adev_to_drm(
	    __UNCONST(adev))->render;
	const unsigned nxcc = MAX(NUM_XCC(adev->gfx.xcc_mask), 1);
	const unsigned target = topology_gfx_target(adev);
	ssize_t n = 0;

#define	PROP(_name, _fmt, _value)					      \
	n += sysfs_emit_at(buf, n, "%s " _fmt "\n", _name, _value)
	PROP("cpu_cores_count", "%u", 0);
	PROP("simd_count", "%u", cu->simd_per_cu * cu->number);
	PROP("max_waves_per_simd", "%u", cu->max_waves_per_simd);
	PROP("lds_size_in_kb", "%u", cu->lds_size);
	PROP("wave_front_size", "%u", cu->wave_front_size);
	PROP("array_count", "%u",
	    gfx->max_shader_engines * gfx->max_sh_per_se * nxcc);
	PROP("simd_arrays_per_engine", "%u", gfx->max_sh_per_se);
	PROP("cu_per_simd_array", "%u", gfx->max_cu_per_sh);
	PROP("simd_per_cu", "%u", cu->simd_per_cu);
	PROP("max_slots_scratch_cu", "%u", cu->max_scratch_slots_per_cu);
	if (target != 0)
		PROP("gfx_target_version", "%u", target);
	PROP("vendor_id", "%u", adev->pdev->vendor);
	PROP("device_id", "%u", adev->pdev->device);
	PROP("location_id", "%u",
	    PCI_DEVID(adev->pdev->bus->number, adev->pdev->devfn));
	PROP("domain", "%u", pci_domain_nr(adev->pdev->bus));
	if (render != NULL)
		PROP("drm_render_minor", "%u", render->index);
	PROP("hive_id", "%llu", (unsigned long long)adev->gmc.xgmi.hive_id);
	PROP("num_sdma_engines", "%u", adev->sdma.num_instances);
	PROP("unique_id", "%llu", (unsigned long long)adev->unique_id);
#undef	PROP
	return n;
}

static struct attribute topology_name = { .name = "name", .mode = 0444 };
static struct attribute topology_id = { .name = "gpu_id", .mode = 0444 };
static struct attribute topology_properties = {
	.name = "properties", .mode = 0444
};
static struct attribute *topology_attrs[] = {
	&topology_name,
	&topology_id,
	&topology_properties,
	NULL
};
static const struct attribute_group topology_group = {
	.attrs = topology_attrs,
};

/* Programs take a node without these directories for a broken one.  */
static struct attribute *topology_no_attrs[] = { NULL };
static const struct attribute_group topology_io_links = {
	.name = "io_links", .attrs = topology_no_attrs
};
static const struct attribute_group topology_mem_banks = {
	.name = "mem_banks", .attrs = topology_no_attrs
};
static const struct attribute_group topology_caches = {
	.name = "caches", .attrs = topology_no_attrs
};
static const struct attribute_group *topology_groups[] = {
	&topology_group,
	&topology_io_links,
	&topology_mem_banks,
	&topology_caches,
	NULL
};

static ssize_t
topology_show(struct kobject *kobj, struct attribute *attr, char *buf)
{
	const struct topology_node *tn = container_of(kobj,
	    struct topology_node, tn_kobj);

	if (attr == &topology_name)
		return topology_name_show(tn->tn_adev, buf);
	if (attr == &topology_id)
		return sysfs_emit(buf, "%u\n", topology_gpu_id(tn->tn_adev));
	return topology_properties_show(tn->tn_adev, buf);
}

static const struct sysfs_ops topology_ops = {
	.show = topology_show,
};

static void
topology_release(struct kobject *kobj)
{

	kfree(container_of(kobj, struct topology_node, tn_kobj));
}

static const struct kobj_type topology_type = {
	.release = topology_release,
	.sysfs_ops = &topology_ops,
	.default_groups = topology_groups,
};

static void
topology_kfd_release(struct device *dev)
{

	kfree(dev);
}

static void
topology_kfd_remove(void)
{

	kobject_put(topology_nodes_dir);
	kobject_put(topology_dir);
	topology_nodes_dir = topology_dir = NULL;
	if (topology_kfd != NULL)
		device_unregister(topology_kfd);
	topology_kfd = NULL;
}

static int
topology_kfd_add(void)
{
	struct device *dev;
	int error;

	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (dev == NULL)
		return -ENOMEM;
	device_initialize(dev);
	dev->class = &kfd_class;
	dev->release = topology_kfd_release;
	error = dev_set_name(dev, "kfd");
	if (error == 0)
		error = device_add(dev);
	if (error) {
		put_device(dev);
		return error;
	}
	topology_kfd = dev;
	topology_dir = kobject_create_and_add("topology", &dev->kobj);
	if (topology_dir != NULL)
		topology_nodes_dir = kobject_create_and_add("nodes",
		    topology_dir);
	if (topology_nodes_dir == NULL) {
		topology_kfd_remove();
		return -ENOMEM;
	}
	return 0;
}

/* The lowest number that no node has.  */
static int
topology_number(void)
{
	const struct topology_node *tn;
	int n = 0;

again:	list_for_each_entry(tn, &topology_nodes, tn_entry) {
		if (tn->tn_number == n) {
			n++;
			goto again;
		}
	}
	return n;
}

/* The driver has set the GPU up.  */
int
amdgpu_topology_add(struct amdgpu_device *adev)
{
	struct topology_node *tn;
	int error = 0;

	tn = kzalloc(sizeof(*tn), GFP_KERNEL);
	if (tn == NULL)
		return -ENOMEM;
	tn->tn_adev = adev;
	mutex_lock(&topology_lock);
	if (list_empty(&topology_nodes))
		error = topology_kfd_add();
	if (error) {
		kfree(tn);
		goto out;
	}
	tn->tn_number = topology_number();
	error = kobject_init_and_add(&tn->tn_kobj, &topology_type,
	    topology_nodes_dir, "%d", tn->tn_number);
	if (error) {
		kobject_put(&tn->tn_kobj);
		if (list_empty(&topology_nodes))
			topology_kfd_remove();
		goto out;
	}
	list_add_tail(&tn->tn_entry, &topology_nodes);
out:	mutex_unlock(&topology_lock);
	return error;
}

/* The driver is about to take it down.  Nothing uses adev after this.  */
void
amdgpu_topology_remove(struct amdgpu_device *adev)
{
	struct topology_node *it, *tn = NULL;

	mutex_lock(&topology_lock);
	list_for_each_entry(it, &topology_nodes, tn_entry) {
		if (it->tn_adev == adev)
			tn = it;
	}
	if (tn != NULL) {
		list_del(&tn->tn_entry);
		kobject_del(&tn->tn_kobj);
		kobject_put(&tn->tn_kobj);
		if (list_empty(&topology_nodes))
			topology_kfd_remove();
	}
	mutex_unlock(&topology_lock);
}

#endif	/* CONFIG_HSA_AMD */
