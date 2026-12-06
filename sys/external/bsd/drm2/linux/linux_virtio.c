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
 * The Linux half of the Linux virtio bridge: driver registration, the
 * autoconf glue's match/attach/detach, and the virtqueue and
 * configuration calls of <linux/virtio.h> and <linux/virtio_config.h>,
 * in terms of linux_virtio_netbsd.c (see linux_virtio_impl.h).
 *
 * As a Linux virtio core does: features are negotiated before probe
 * (the driver's feature table, the ring features virtio(4) offers);
 * the device's parent is its transport's PCI function, as a Linux pci_dev
 * whose NetBSD device is the glue device (so DRM's console bridge
 * attaches under it); probe runs once the root file system is mounted,
 * as for Linux PCI drivers.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/systm.h>
#include <uvm/uvm_extern.h>

#include <linux/dma-mapping.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/pci.h>
#include <linux/scatterlist.h>
#include <linux/slab.h>
#include <linux/virtio.h>
#include <linux/virtio_config.h>
#include <linux/virtio_ring.h>

#include "linux_virtio_impl.h"

static DEFINE_MUTEX(virtio_drivers_lock);
static LIST_HEAD(virtio_drivers);

int
register_virtio_driver(struct virtio_driver *drv)
{

	if (drv->driver.name == NULL)
		return -EINVAL;
	mutex_lock(&virtio_drivers_lock);
	list_add_tail(&drv->nb_link, &virtio_drivers);
	mutex_unlock(&virtio_drivers_lock);
	return 0;
}

/* Devices are detached by autoconf before a driver's module goes.  */
void
unregister_virtio_driver(struct virtio_driver *drv)
{

	mutex_lock(&virtio_drivers_lock);
	list_del(&drv->nb_link);
	mutex_unlock(&virtio_drivers_lock);
}

static struct virtio_driver *
linux_virtio_driver_find(const char *name)
{
	struct virtio_driver *drv;

	mutex_lock(&virtio_drivers_lock);
	list_for_each_entry(drv, &virtio_drivers, nb_link) {
		if (strcmp(drv->driver.name, name) == 0)
			goto out;
	}
	drv = NULL;
out:	mutex_unlock(&virtio_drivers_lock);
	return drv;
}

static bool
linux_virtio_match_id(const struct virtio_driver *drv, uint32_t devid)
{
	const struct virtio_device_id *id;

	for (id = drv->id_table; id != NULL && id->device != 0; id++) {
		if (id->device == devid || id->device == VIRTIO_DEV_ANY_ID)
			return true;
	}
	return false;
}

/*
 * linux_virtio_driver_match(name, aux)
 *
 *	True if the registered Linux virtio driver name takes the virtio
 *	device whose virtio(4) attach arguments are aux: for a cfattach's
 *	match.
 */
int
linux_virtio_driver_match(const char *name, const void *aux)
{
	struct virtio_driver *drv = linux_virtio_driver_find(name);

	return drv != NULL &&
	    linux_virtio_match_id(drv, lvio_attach_args_device_id(aux));
}

/*
 * linux_virtio_evict(name)
 *
 *	Module glue, before config_init_component: NetBSD's own driver
 *	(and genfb on the PCI function) leaves the devices the Linux
 *	virtio driver name takes, and genfb stays off them (also during
 *	autoconf, for a module loaded at boot) until linux_virtio_unevict.
 */
void
linux_virtio_evict(const char *name)
{
	struct virtio_driver *drv = linux_virtio_driver_find(name);
	const struct virtio_device_id *id;
	char cfname[32];

	if (drv == NULL || drv->id_table == NULL)
		return;
	/* The glue device is named after the driver, without '_' or '-'.  */
	strlcpy(cfname, name, sizeof(cfname));
	for (char *p = cfname; *p != '\0'; p++) {
		if (*p == '_' || *p == '-')
			memmove(p, p + 1, strlen(p));
	}
	for (id = drv->id_table; id->device != 0; id++) {
		if (id->device == VIRTIO_DEV_ANY_ID)
			continue;
		lvio_exclude_genfb(id->device, true);
		lvio_evict_native(id->device, cfname);
	}
}

/*
 * linux_virtio_unevict(name)
 *
 *	Module glue, after config_fini_component: undo linux_virtio_evict's
 *	hold on the devices (genfb may take them again).
 */
void
linux_virtio_unevict(const char *name)
{
	struct virtio_driver *drv = linux_virtio_driver_find(name);
	const struct virtio_device_id *id;

	if (drv == NULL || drv->id_table == NULL)
		return;
	for (id = drv->id_table; id->device != 0; id++) {
		if (id->device != VIRTIO_DEV_ANY_ID)
			lvio_exclude_genfb(id->device, false);
	}
}

/*
 * Queues.
 */

static struct linux_virtio_softc *
vdev_softc(struct virtio_device *vdev)
{
	return container_of(vdev, struct linux_virtio_softc, lvs_vdev);
}

static void
linux_virtio_vq_cb(void *cookie, unsigned i)
{
	struct virtio_device *vdev = cookie;
	struct virtqueue *vq = &vdev->nb_vqs[i];

	if (vq->callback != NULL)
		(*vq->callback)(vq);
}

static void
linux_virtio_del_vqs(struct virtio_device *vdev)
{

	if (vdev->nb_vqs == NULL)
		return;
	lvio_free_vqs(vdev->nb_lvio);
	kfree(vdev->nb_vqs);
	vdev->nb_vqs = NULL;
	vdev->nb_nvqs = 0;
	INIT_LIST_HEAD(&vdev->vqs);
}

static const struct virtio_config_ops linux_virtio_config_ops = {
	.del_vqs = linux_virtio_del_vqs,
};

int
virtio_find_vqs(struct virtio_device *vdev, unsigned int nvqs,
    struct virtqueue *vqs[], struct virtqueue_info vqs_info[],
    struct irq_affinity *desc)
{
	const char **names;
	unsigned i;
	int error;

	(void)desc;
	if (vdev->nb_vqs != NULL)
		return -EBUSY;
	names = kcalloc(nvqs, sizeof(names[0]), GFP_KERNEL);
	vdev->nb_vqs = kcalloc(nvqs, sizeof(vdev->nb_vqs[0]), GFP_KERNEL);
	if (names == NULL || vdev->nb_vqs == NULL) {
		kfree(names);
		kfree(vdev->nb_vqs);
		vdev->nb_vqs = NULL;
		return -ENOMEM;
	}
	for (i = 0; i < nvqs; i++)
		names[i] = vqs_info[i].name != NULL ? vqs_info[i].name : "vq";
	error = lvio_alloc_vqs(vdev->nb_lvio, nvqs, names, linux_virtio_vq_cb,
	    vdev);
	kfree(names);
	if (error) {
		kfree(vdev->nb_vqs);
		vdev->nb_vqs = NULL;
		return -error;
	}
	vdev->nb_nvqs = nvqs;
	for (i = 0; i < nvqs; i++) {
		struct virtqueue *vq = &vdev->nb_vqs[i];

		vq->callback = vqs_info[i].callback;
		vq->name = vqs_info[i].name;
		vq->vdev = vdev;
		vq->index = i;
		vq->num_max = lvio_vq_size(vdev->nb_lvio, i);
		vq->num_free = vq->num_max;
		list_add_tail(&vq->list, &vdev->vqs);
		vqs[i] = vq;
	}
	return 0;
}

static void
linux_virtio_config_changed(void *cookie)
{
	struct virtio_device *vdev = cookie;
	struct linux_virtio_softc *sc = vdev_softc(vdev);

	if (sc->lvs_probed && sc->lvs_driver->config_changed != NULL)
		(*sc->lvs_driver->config_changed)(vdev);
}

void
virtio_device_ready(struct virtio_device *vdev)
{
	int error;

	error = lvio_ready(vdev->nb_lvio, linux_virtio_config_changed, vdev);
	if (error)
		dev_err(&vdev->dev, "unable to start device: %d\n", error);
}

void
virtio_reset_device(struct virtio_device *vdev)
{

	lvio_reset(vdev->nb_lvio);
}

void
virtio_config_read(struct virtio_device *vdev, unsigned off, void *buf,
    unsigned len)
{

	lvio_config_read(vdev->nb_lvio, off, buf, len);
}

void
virtio_config_write(struct virtio_device *vdev, unsigned off,
    const void *buf, unsigned len)
{

	lvio_config_write(vdev->nb_lvio, off, buf, len);
}

/* Append [pa, pa + len) to segs[0..*kp), merged with the last if adjacent. */
static int
seg_append(struct lvio_seg *segs, unsigned max, unsigned *kp, paddr_t pa,
    uint32_t len)
{
	unsigned k = *kp;

	if (k > 0 && segs[k - 1].ls_pa + segs[k - 1].ls_len == pa &&
	    segs[k - 1].ls_len <= UINT32_MAX - len) {
		segs[k - 1].ls_len += len;
		return 0;
	}
	if (k == max)
		return -E2BIG;
	segs[k].ls_pa = pa;
	segs[k].ls_len = len;
	*kp = k + 1;
	return 0;
}

/*
 * The physical segments of the scatterlists sgs[0..n).  An entry made
 * for a kernel buffer (sg_set_buf) is followed page by page: kmem(9)
 * memory over a page boundary is not physically contiguous, as
 * Linux's kmalloc memory is.
 */
static int
sgs_to_segs(struct scatterlist *sgs[], unsigned n, struct lvio_seg *segs,
    unsigned max, unsigned *nsegsp)
{
	struct scatterlist *sg;
	unsigned i, k = 0;
	int error;

	for (i = 0; i < n; i++) {
		for (sg = sgs[i]; sg != NULL; sg = sg_next(sg)) {
			vaddr_t va, end;
			paddr_t pa;
			uint32_t len;

			if (sg->length == 0)
				continue;
			if (sg->nb_kva == 0) {
				error = seg_append(segs, max, &k, sg_phys(sg),
				    sg->length);
				if (error)
					return error;
				continue;
			}
			for (va = sg->nb_kva, end = va + sg->length; va < end;
			     va += len) {
				len = MIN(end, trunc_page(va) + PAGE_SIZE) - va;
				if (!pmap_extract(pmap_kernel(), va, &pa))
					panic("%s: %#jx not mapped", __func__,
					    (uintmax_t)va);
				error = seg_append(segs, max, &k, pa, len);
				if (error)
					return error;
			}
		}
	}
	*nsegsp = k;
	return 0;
}

int
virtqueue_add_sgs(struct virtqueue *vq, struct scatterlist *sgs[],
    unsigned int out_sgs, unsigned int in_sgs, void *data, gfp_t gfp)
{
	struct lvio_seg *out = lvio_vq_segs(vq->vdev->nb_lvio, vq->index);
	struct lvio_seg *in = out + LVIO_MAXSEGS;
	unsigned nout, nin, used;
	int error;

	(void)gfp;
	error = sgs_to_segs(sgs, out_sgs, out, LVIO_MAXSEGS, &nout);
	if (error)
		return error;
	error = sgs_to_segs(sgs + out_sgs, in_sgs, in, LVIO_MAXSEGS, &nin);
	if (error)
		return error;
	error = lvio_vq_add(vq->vdev->nb_lvio, vq->index, out, nout, in, nin,
	    data, &used);
	if (error)
		return error == EAGAIN ? -ENOSPC : -error;
	KASSERT(vq->num_free >= used);
	vq->num_free -= used;
	return 0;
}

/* The device is told of new buffers in virtqueue_notify.  */
bool
virtqueue_kick_prepare(struct virtqueue *vq)
{
	(void)vq;
	return true;
}

bool
virtqueue_notify(struct virtqueue *vq)
{

	lvio_vq_kick(vq->vdev->nb_lvio, vq->index);
	return true;
}

bool
virtqueue_kick(struct virtqueue *vq)
{

	if (virtqueue_kick_prepare(vq))
		return virtqueue_notify(vq);
	return true;
}

void *
virtqueue_get_buf(struct virtqueue *vq, unsigned int *len)
{
	unsigned freed = 0, l = 0;
	void *data;

	data = lvio_vq_get(vq->vdev->nb_lvio, vq->index, &l, &freed);
	if (data == NULL)
		return NULL;
	vq->num_free += freed;
	if (len != NULL)
		*len = l;
	return data;
}

void
virtqueue_disable_cb(struct virtqueue *vq)
{

	lvio_vq_disable_cb(vq->vdev->nb_lvio, vq->index);
}

bool
virtqueue_enable_cb(struct virtqueue *vq)
{

	return lvio_vq_enable_cb(vq->vdev->nb_lvio, vq->index);
}

void *
virtqueue_detach_unused_buf(struct virtqueue *vq)
{
	unsigned freed = 0;
	void *data;

	data = lvio_vq_detach_unused(vq->vdev->nb_lvio, vq->index, &freed);
	if (data != NULL)
		vq->num_free += freed;
	return data;
}

unsigned int
virtqueue_get_vring_size(const struct virtqueue *vq)
{

	return vq->num_max;
}

/*
 * Autoconf glue.
 */

/* After the root file system is mounted: probe, as Linux would.  */
static void
linux_virtio_attach_real(device_t self)
{
	struct linux_virtio_softc *sc = device_private(self);
	struct virtio_device *vdev = &sc->lvs_vdev;
	int ret;

	ret = (*sc->lvs_driver->probe)(vdev);
	if (ret) {
		aprint_error_dev(self, "%s: probe failed: %d\n",
		    sc->lvs_driver->driver.name, -ret);
		return;
	}
	sc->lvs_probed = true;
}

/*
 * linux_virtio_driver_attach(self, parent, name)
 *
 *	A cfattach's attach for the Linux virtio driver name (which
 *	matched) under the virtio(4) device parent: self's softc is a
 *	struct linux_virtio_softc.
 */
void
linux_virtio_driver_attach(device_t self, device_t parent, const char *name)
{
	struct linux_virtio_softc *sc = device_private(self);
	struct virtio_device *vdev = &sc->lvs_vdev;
	const struct pci_attach_args *pa;
	struct virtio_driver *drv;
	uint64_t features;
	unsigned i;

	sc->lvs_dev = self;
	sc->lvs_driver = drv = linux_virtio_driver_find(name);
	KASSERTMSG(drv != NULL, "%s: driver %s not registered",
	    device_xname(self), name);

	/* The driver's features and the ring features a Linux core offers. */
	features = BIT_ULL(VIRTIO_F_VERSION_1) |
	    BIT_ULL(VIRTIO_RING_F_EVENT_IDX);
	for (i = 0; i < drv->feature_table_size; i++) {
		if (drv->feature_table[i] < 64)
			features |= BIT_ULL(drv->feature_table[i]);
	}
	sc->lvs_lvio = lvio_attach_start(parent, self, features);
	if (sc->lvs_lvio == NULL)
		return;

	/*
	 * The transport's PCI function, as a Linux pci_dev whose NetBSD
	 * device is ours.  The console marker MD code gave the function
	 * travels with it.
	 */
	pa = lvio_pci_attach_args(sc->lvs_lvio);
	if (pa != NULL) {
		linux_pci_dev_init(&sc->lvs_pdev, self, parent, pa, 0);
		sc->lvs_pdev_valid = true;
		/* As Linux's virtio_pci: the device addresses 64 bits.  */
		if (dma_set_mask_and_coherent(&sc->lvs_pdev.dev,
			DMA_BIT_MASK(64)) != 0)
			(void)dma_set_mask_and_coherent(&sc->lvs_pdev.dev,
			    DMA_BIT_MASK(32));
		if (device_getprop_bool(parent, "is_console"))
			device_setprop_bool(self, "is_console", true);
	}

	memset(vdev, 0, sizeof(*vdev));
	vdev->index = device_unit(self);
	vdev->id.device = lvio_device_id(parent);
	vdev->id.vendor = VIRTIO_DEV_ANY_ID;
	vdev->config = &linux_virtio_config_ops;
	vdev->features = lvio_features(sc->lvs_lvio);
	vdev->nb_lvio = sc->lvs_lvio;
	INIT_LIST_HEAD(&vdev->vqs);
	device_initialize(&vdev->dev);
	vdev->dev.parent = sc->lvs_pdev_valid ? &sc->lvs_pdev.dev : NULL;
	vdev->dev.bsddev = self;
	dev_set_name(&vdev->dev, "virtio%d", vdev->index);

	config_mountroot(self, linux_virtio_attach_real);
}

int
linux_virtio_driver_detach(device_t self, int flags)
{
	struct linux_virtio_softc *sc = device_private(self);
	struct virtio_device *vdev = &sc->lvs_vdev;
	int error;

	error = config_detach_children(self, flags);
	if (error)
		return error;
	if (sc->lvs_lvio == NULL)	/* never attached */
		return 0;
	if (sc->lvs_probed) {
		if (sc->lvs_driver->remove != NULL)
			(*sc->lvs_driver->remove)(vdev);
		sc->lvs_probed = false;
	}
	linux_virtio_del_vqs(vdev);
	lvio_detach(sc->lvs_lvio);
	sc->lvs_lvio = NULL;
	put_device(&vdev->dev);
	if (sc->lvs_pdev_valid) {
		linux_pci_dev_destroy(&sc->lvs_pdev);
		sc->lvs_pdev_valid = false;
	}
	return 0;
}
