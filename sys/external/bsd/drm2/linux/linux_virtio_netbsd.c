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
 * The NetBSD half of the Linux virtio bridge: a Linux virtio driver's
 * device, as a child of virtio(4).  See linux_virtio_impl.h.
 *
 * A Linux driver queues buffers as scatterlists of physical memory;
 * each request gets a virtio(4) slot and two DMA maps (what the device
 * reads, what it writes), loaded from the physical segments.  With
 * indirect descriptors (negotiated by virtio(4) when it can) every
 * request takes one ring entry, which the driver's free-space
 * accounting (virtqueue num_free) is told.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#define	VIRTIO_PRIVATE

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/kmem.h>
#include <sys/systm.h>

#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/pcidevs.h>
#include <dev/pci/genfb_pcivar.h>
#include <dev/pci/virtioreg.h>
#include <dev/pci/virtiovar.h>

#include "linux_virtio_impl.h"

#define	LVIO_MAXSIZE	(64 * 1024 * 1024)

struct lvio_slot {
	bus_dmamap_t	lsl_out;	/* device reads */
	bus_dmamap_t	lsl_in;		/* device writes */
	void		*lsl_data;	/* the driver's token */
	unsigned	lsl_used;	/* ring entries it takes */
};

struct lvio_vq {
	struct lvio		*lv_lvio;
	unsigned		lv_index;
	struct lvio_slot	*lv_slots;
	/*
	 * Scratch for one request, too large for the stack.  The driver
	 * serialises a queue's operations, as Linux requires.
	 */
	struct lvio_seg		*lv_segs;	/* 2 * LVIO_MAXSEGS */
	bus_dma_segment_t	*lv_ds;		/* LVIO_MAXSEGS */
};

struct lvio {
	struct virtio_softc	*l_vsc;
	device_t		l_child;
	struct virtqueue	*l_vqs;		/* virtio(4)'s, contiguous */
	struct lvio_vq		*l_lvqs;
	unsigned		l_nvqs;
	lvio_vq_cb_t		*l_vq_cb;
	void			*l_cb_arg;
	lvio_config_cb_t	*l_config_cb;
	void			*l_config_arg;
	bool			l_ready;
};

/* The virtio device id of the virtio(4) device dev.  */
uint32_t
lvio_device_id(device_t dev)
{
	struct virtio_softc *vsc = device_private(dev);

	return vsc->sc_childdevid;
}

/* The device id in virtio(4)'s attach arguments.  */
uint32_t
lvio_attach_args_device_id(const void *aux)
{
	const struct virtio_attach_args *va = aux;

	return va->sc_childdevid;
}

/*
 * lvio_attach_start(parent, child, features)
 *
 *	child attaches to the virtio(4) device parent and negotiates
 *	features (a mask of feature bits), as a Linux virtio core does
 *	before probe.  NULL if the device has a child already or is not
 *	virtio 1.0.
 */
struct lvio *
lvio_attach_start(device_t parent, device_t child, uint64_t features)
{
	struct virtio_softc *vsc = device_private(parent);
	struct lvio *l;

	if (virtio_child(vsc) != NULL) {
		aprint_error_dev(child, "%s has a driver already\n",
		    device_xname(parent));
		return NULL;
	}
	l = kmem_zalloc(sizeof(*l), KM_SLEEP);
	l->l_vsc = vsc;
	l->l_child = child;
	virtio_child_attach_start(vsc, child, IPL_VM, features,
	    VIRTIO_COMMON_FLAG_BITS);
	if (!virtio_version_1(vsc)) {
		aprint_error_dev(child, "needs virtio 1.0\n");
		virtio_child_attach_failed(vsc);
		kmem_free(l, sizeof(*l));
		return NULL;
	}
	/* The Linux driver probes later; lvio_ready finishes the attach. */
	virtio_child_attach_defer(vsc);
	return l;
}

void
lvio_attach_failed(struct lvio *l)
{

	lvio_free_vqs(l);
	virtio_child_attach_failed(l->l_vsc);
	kmem_free(l, sizeof(*l));
}

uint64_t
lvio_features(const struct lvio *l)
{

	return virtio_features(l->l_vsc);
}

const struct pci_attach_args *
lvio_pci_attach_args(const struct lvio *l)
{

	return virtio_pci_attach_args(l->l_vsc->sc_dev);
}

static int
lvio_vq_intr(void *cookie)
{
	struct lvio_vq *lv = cookie;
	struct lvio *l = lv->lv_lvio;

	(*l->l_vq_cb)(l->l_cb_arg, lv->lv_index);
	return 1;
}

/*
 * lvio_alloc_vqs(l, nvqs, names, cb, arg)
 *
 *	The device's virtqueues, before it is ready; cb(arg, i) runs (in
 *	a soft interrupt) when queue i has used buffers.
 */
int
lvio_alloc_vqs(struct lvio *l, unsigned nvqs, const char *const *names,
    lvio_vq_cb_t *cb, void *arg)
{
	struct virtio_softc *vsc = l->l_vsc;
	unsigned i, s;
	int error;

	KASSERT(l->l_vqs == NULL);
	l->l_vqs = kmem_zalloc(nvqs * sizeof(l->l_vqs[0]), KM_SLEEP);
	l->l_lvqs = kmem_zalloc(nvqs * sizeof(l->l_lvqs[0]), KM_SLEEP);
	l->l_nvqs = nvqs;
	l->l_vq_cb = cb;
	l->l_cb_arg = arg;

	for (i = 0; i < nvqs; i++) {
		struct lvio_vq *lv = &l->l_lvqs[i];
		struct virtqueue *vq = &l->l_vqs[i];

		lv->lv_lvio = l;
		lv->lv_index = i;
		virtio_init_vq(vsc, vq, i, lvio_vq_intr, lv);
		/*
		 * Indirect tables of LVIO_MAXSEGS: lvio_vq_add refuses more
		 * segments than the ring holds, and a longer request on a
		 * bigger ring chains ring entries instead.
		 */
		error = virtio_alloc_vq(vsc, vq, LVIO_MAXSIZE,
		    LVIO_MAXSEGS, names[i]);
		if (error)
			goto fail;
		lv->lv_slots = kmem_zalloc(vq->vq_num * sizeof(lv->lv_slots[0]),
		    KM_SLEEP);
		lv->lv_segs = kmem_alloc(2 * LVIO_MAXSEGS *
		    sizeof(lv->lv_segs[0]), KM_SLEEP);
		/* Zeroed: bus_dmamap_load_raw reads the port's own fields. */
		lv->lv_ds = kmem_zalloc(LVIO_MAXSEGS * sizeof(lv->lv_ds[0]),
		    KM_SLEEP);
		for (s = 0; s < vq->vq_num; s++) {
			struct lvio_slot *sl = &lv->lv_slots[s];

			error = bus_dmamap_create(virtio_dmat(vsc),
			    LVIO_MAXSIZE, LVIO_MAXSEGS, LVIO_MAXSIZE, 0,
			    BUS_DMA_WAITOK, &sl->lsl_out);
			if (error == 0)
				error = bus_dmamap_create(virtio_dmat(vsc),
				    LVIO_MAXSIZE, LVIO_MAXSEGS, LVIO_MAXSIZE,
				    0, BUS_DMA_WAITOK, &sl->lsl_in);
			if (error)
				goto fail;
		}
	}
	return 0;

fail:
	lvio_free_vqs(l);
	return error;
}

unsigned
lvio_vq_size(const struct lvio *l, unsigned i)
{

	return l->l_vqs[i].vq_num;
}

static int
lvio_config_change(struct virtio_softc *vsc)
{
	device_t child = virtio_child(vsc);
	struct lvio *l;

	if (child == NULL)
		return 0;
	l = ((struct lvio_softc_head *)device_private(child))->lsh_lvio;
	if (l != NULL && l->l_config_cb != NULL)
		(*l->l_config_cb)(l->l_config_arg);
	return 1;
}

/* The device is ready: its queues go live, interrupts on.  */
int
lvio_ready(struct lvio *l, lvio_config_cb_t *cb, void *arg)
{

	if (l->l_ready)
		return 0;
	l->l_config_cb = cb;
	l->l_config_arg = arg;
	if (virtio_child_attach_finish(l->l_vsc, l->l_vqs, l->l_nvqs,
		lvio_config_change, VIRTIO_F_INTR_MPSAFE | VIRTIO_F_INTR_SOFTINT))
		return EIO;
	l->l_ready = true;
	return 0;
}

static int
lvio_load(struct virtio_softc *vsc, bus_dmamap_t map,
    const struct lvio_seg *segs, unsigned n, bus_dma_segment_t *ds)
{
	bus_size_t size = 0;
	unsigned i;

	if (n > LVIO_MAXSEGS)
		return EFBIG;
	for (i = 0; i < n; i++) {
		ds[i].ds_addr = segs[i].ls_pa;
		ds[i].ds_len = segs[i].ls_len;
		size += segs[i].ls_len;
	}
	return bus_dmamap_load_raw(virtio_dmat(vsc), map, ds, n, size,
	    BUS_DMA_NOWAIT);
}

/* Queue i's scratch segments, 2 * LVIO_MAXSEGS: out, then in.  */
struct lvio_seg *
lvio_vq_segs(struct lvio *l, unsigned i)
{

	return l->l_lvqs[i].lv_segs;
}

/*
 * lvio_vq_add(l, i, out, nout, in, nin, data, usedp)
 *
 *	Queue on queue i a request of nout segments the device reads and
 *	nin it writes, remembered as data; *usedp is set to the ring
 *	entries it takes.  Not visible to the device until kicked.
 */
int
lvio_vq_add(struct lvio *l, unsigned i, const struct lvio_seg *out,
    unsigned nout, const struct lvio_seg *in, unsigned nin, void *data,
    unsigned *usedp)
{
	struct virtio_softc *vsc = l->l_vsc;
	struct virtqueue *vq = &l->l_vqs[i];
	struct lvio_slot *sl;
	int slot, nsegs, error;

	KASSERT(data != NULL);
	error = virtio_enqueue_prep(vsc, vq, &slot);
	if (error)
		return error;
	sl = &l->l_lvqs[i].lv_slots[slot];
	nsegs = 0;
	if (nout > 0) {
		error = lvio_load(vsc, sl->lsl_out, out, nout,
		    l->l_lvqs[i].lv_ds);
		if (error)
			goto abort;
		nsegs += sl->lsl_out->dm_nsegs;
	}
	if (nin > 0) {
		error = lvio_load(vsc, sl->lsl_in, in, nin,
		    l->l_lvqs[i].lv_ds);
		if (error) {
			if (nout > 0)
				bus_dmamap_unload(virtio_dmat(vsc),
				    sl->lsl_out);
			goto abort;
		}
		nsegs += sl->lsl_in->dm_nsegs;
	}
	/*
	 * The virtio standard caps a request (indirect table included) at
	 * the queue size.  Linux's ring sends longer indirect requests and
	 * QEMU takes them; we refuse, with an error the caller sees.
	 */
	if (nsegs > vq->vq_num) {
		if (nout > 0)
			bus_dmamap_unload(virtio_dmat(vsc), sl->lsl_out);
		if (nin > 0)
			bus_dmamap_unload(virtio_dmat(vsc), sl->lsl_in);
		error = E2BIG;
		goto abort;
	}
	error = virtio_enqueue_reserve(vsc, vq, slot, nsegs);
	if (error) {
		/* reserve freed the slot */
		if (nout > 0)
			bus_dmamap_unload(virtio_dmat(vsc), sl->lsl_out);
		if (nin > 0)
			bus_dmamap_unload(virtio_dmat(vsc), sl->lsl_in);
		return error;
	}
	if (nout > 0) {
		bus_dmamap_sync(virtio_dmat(vsc), sl->lsl_out, 0,
		    sl->lsl_out->dm_mapsize, BUS_DMASYNC_PREWRITE);
		virtio_enqueue(vsc, vq, slot, sl->lsl_out, true);
	}
	if (nin > 0) {
		bus_dmamap_sync(virtio_dmat(vsc), sl->lsl_in, 0,
		    sl->lsl_in->dm_mapsize, BUS_DMASYNC_PREREAD);
		virtio_enqueue(vsc, vq, slot, sl->lsl_in, false);
	}
	sl->lsl_data = data;
	sl->lsl_used = vq->vq_descx[slot].use_indirect ? 1 : nsegs;
	*usedp = sl->lsl_used;
	virtio_enqueue_commit(vsc, vq, slot, false);
	return 0;

abort:
	virtio_enqueue_abort(vsc, vq, slot);
	return error;
}

/* Tell the device about the requests queued.  */
void
lvio_vq_kick(struct lvio *l, unsigned i)
{

	virtio_enqueue_commit(l->l_vsc, &l->l_vqs[i], -1, true);
}

static void
lvio_slot_done(struct virtio_softc *vsc, struct lvio_slot *sl)
{

	if (sl->lsl_out->dm_nsegs > 0) {
		bus_dmamap_sync(virtio_dmat(vsc), sl->lsl_out, 0,
		    sl->lsl_out->dm_mapsize, BUS_DMASYNC_POSTWRITE);
		bus_dmamap_unload(virtio_dmat(vsc), sl->lsl_out);
	}
	if (sl->lsl_in->dm_nsegs > 0) {
		bus_dmamap_sync(virtio_dmat(vsc), sl->lsl_in, 0,
		    sl->lsl_in->dm_mapsize, BUS_DMASYNC_POSTREAD);
		bus_dmamap_unload(virtio_dmat(vsc), sl->lsl_in);
	}
}

/*
 * lvio_vq_get(l, i, lenp, freedp)
 *
 *	A request the device has used, or NULL: its data; *lenp is what
 *	the device wrote, *freedp the ring entries freed.
 */
void *
lvio_vq_get(struct lvio *l, unsigned i, unsigned *lenp, unsigned *freedp)
{
	struct virtio_softc *vsc = l->l_vsc;
	struct virtqueue *vq = &l->l_vqs[i];
	struct lvio_slot *sl;
	int slot, len;
	void *data;

	if (virtio_dequeue(vsc, vq, &slot, &len) != 0)
		return NULL;
	sl = &l->l_lvqs[i].lv_slots[slot];
	lvio_slot_done(vsc, sl);
	data = sl->lsl_data;
	*freedp = sl->lsl_used;
	sl->lsl_data = NULL;
	sl->lsl_used = 0;
	virtio_dequeue_commit(vsc, vq, slot);
	if (lenp != NULL)
		*lenp = len;
	return data;
}

void
lvio_vq_disable_cb(struct lvio *l, unsigned i)
{

	virtio_stop_vq_intr(l->l_vsc, &l->l_vqs[i]);
}

/* Interrupts back on; false if used requests are waiting already.  */
bool
lvio_vq_enable_cb(struct lvio *l, unsigned i)
{

	return virtio_start_vq_intr(l->l_vsc, &l->l_vqs[i]) == 0;
}

/*
 * After a reset: the requests the device never used, one at a time,
 * with the ring entries they took.
 */
void *
lvio_vq_detach_unused(struct lvio *l, unsigned i, unsigned *freedp)
{
	struct lvio_vq *lv = &l->l_lvqs[i];
	unsigned s;
	void *data;

	for (s = 0; s < l->l_vqs[i].vq_num; s++) {
		struct lvio_slot *sl = &lv->lv_slots[s];

		if (sl->lsl_data == NULL)
			continue;
		lvio_slot_done(l->l_vsc, sl);
		data = sl->lsl_data;
		*freedp = sl->lsl_used;
		sl->lsl_data = NULL;
		sl->lsl_used = 0;
		return data;
	}
	return NULL;
}

/* Device configuration space, little-endian fields of 1, 2, 4, 8 bytes.  */
void
lvio_config_read(struct lvio *l, unsigned off, void *buf, unsigned len)
{
	struct virtio_softc *vsc = l->l_vsc;

	switch (len) {
	case 1:
		*(uint8_t *)buf = virtio_read_device_config_1(vsc, off);
		break;
	case 2:
		*(uint16_t *)buf = virtio_read_device_config_le_2(vsc, off);
		break;
	case 4:
		*(uint32_t *)buf = virtio_read_device_config_le_4(vsc, off);
		break;
	case 8:
		*(uint64_t *)buf =
		    (uint64_t)virtio_read_device_config_le_4(vsc, off) |
		    (uint64_t)virtio_read_device_config_le_4(vsc, off + 4) << 32;
		break;
	default:
		panic("%s: bad length %u", __func__, len);
	}
}

void
lvio_config_write(struct lvio *l, unsigned off, const void *buf,
    unsigned len)
{
	struct virtio_softc *vsc = l->l_vsc;

	switch (len) {
	case 1:
		virtio_write_device_config_1(vsc, off, *(const uint8_t *)buf);
		break;
	case 2:
		virtio_write_device_config_le_2(vsc, off,
		    *(const uint16_t *)buf);
		break;
	case 4:
		virtio_write_device_config_le_4(vsc, off,
		    *(const uint32_t *)buf);
		break;
	case 8:
		virtio_write_device_config_le_4(vsc, off,
		    (uint32_t)*(const uint64_t *)buf);
		virtio_write_device_config_le_4(vsc, off + 4,
		    (uint32_t)(*(const uint64_t *)buf >> 32));
		break;
	default:
		panic("%s: bad length %u", __func__, len);
	}
}

void
lvio_reset(struct lvio *l)
{

	virtio_reset(l->l_vsc);
}

void
lvio_free_vqs(struct lvio *l)
{
	struct virtio_softc *vsc = l->l_vsc;
	unsigned i, s;

	if (l->l_vqs == NULL)
		return;
	for (i = 0; i < l->l_nvqs; i++) {
		struct lvio_vq *lv = &l->l_lvqs[i];
		struct virtqueue *vq = &l->l_vqs[i];

		if (lv->lv_slots != NULL) {
			for (s = 0; s < vq->vq_num; s++) {
				struct lvio_slot *sl = &lv->lv_slots[s];

				if (sl->lsl_out != NULL)
					bus_dmamap_destroy(virtio_dmat(vsc),
					    sl->lsl_out);
				if (sl->lsl_in != NULL)
					bus_dmamap_destroy(virtio_dmat(vsc),
					    sl->lsl_in);
			}
			kmem_free(lv->lv_slots,
			    vq->vq_num * sizeof(lv->lv_slots[0]));
		}
		if (lv->lv_segs != NULL)
			kmem_free(lv->lv_segs,
			    2 * LVIO_MAXSEGS * sizeof(lv->lv_segs[0]));
		if (lv->lv_ds != NULL)
			kmem_free(lv->lv_ds,
			    LVIO_MAXSEGS * sizeof(lv->lv_ds[0]));
		if (vq->vq_num != 0)
			virtio_free_vq(vsc, vq);
	}
	kmem_free(l->l_vqs, l->l_nvqs * sizeof(l->l_vqs[0]));
	kmem_free(l->l_lvqs, l->l_nvqs * sizeof(l->l_lvqs[0]));
	l->l_vqs = NULL;
	l->l_lvqs = NULL;
	l->l_nvqs = 0;
}

/* The child goes: the device is reset and free for another driver.  */
void
lvio_detach(struct lvio *l)
{

	virtio_reset(l->l_vsc);
	lvio_free_vqs(l);
	virtio_child_detach(l->l_vsc);
	kmem_free(l, sizeof(*l));
}

/*
 * lvio_exclude_genfb(devid, exclude)
 *
 *	While a Linux driver for virtio devices of type devid is
 *	registered, genfb leaves their PCI functions (virtio 1.0 product
 *	0x1040 + devid) to virtio(4) -- at boot too, where genfb carrying
 *	the console would win the match.
 */
void
lvio_exclude_genfb(uint32_t devid, bool exclude)
{

	KERNEL_LOCK(1, NULL);
	pci_genfb_exclude(PCI_VENDOR_QUMRANET,
	    PCI_PRODUCT_QUMRANET_VIRTIO_1040 + devid, exclude);
	KERNEL_UNLOCK_ONE(NULL);
}

/*
 * lvio_evict_native(devid, name)
 *
 *	Before a Linux virtio driver called name for devices of type devid
 *	attaches: genfb leaves the PCI functions of such devices (virtio
 *	1.0 product 0x1040 + devid), which are rescanned so virtio(4)
 *	attaches there; then NetBSD's own driver (any child not called
 *	name) leaves those virtio devices, a console display by force
 *	(wsdisplay_cnrelease).  The rescan that registering name's
 *	driver does attaches it.
 */
void
lvio_evict_native(uint32_t devid, const char *name)
{
	device_t devs[8], parents[8];
	static const int wildcard[2] = { -1, -1 };	/* dev, function */
	deviter_t di;
	device_t d;
	int n, i;

	KERNEL_LOCK(1, NULL);

	/* genfb on the PCI function.  */
	n = 0;
	for (d = deviter_first(&di, DEVITER_F_ROOT_FIRST); d != NULL;
	     d = deviter_next(&di)) {
		device_t parent = device_parent(d);

		if (!device_is_a(d, "genfb") || parent == NULL ||
		    !device_is_a(parent, "pci"))
			continue;
		if (n < (int)__arraycount(devs)) {
			devs[n] = d;
			/* It has a child, so it can't be gone yet. */
			device_acquire(parent);
			parents[n] = parent;
			n++;
		}
	}
	deviter_release(&di);
	for (i = 0; i < n; i++) {
		pcireg_t id;
		int dev = device_locator(devs[i], 0);	/* PCICF_DEV */
		int func = device_locator(devs[i], 1);	/* PCICF_FUNCTION */
		struct pci_softc *psc = device_private(parents[i]);
		pcitag_t tag = pci_make_tag(psc->sc_pc, psc->sc_bus, dev,
		    func);

		id = pci_conf_read(psc->sc_pc, tag, PCI_ID_REG);
		if (PCI_VENDOR(id) != PCI_VENDOR_QUMRANET ||
		    PCI_PRODUCT(id) != PCI_PRODUCT_QUMRANET_VIRTIO_1040 + devid)
			goto next;
		aprint_normal_dev(devs[i], "%s takes over the display\n",
		    name);
		/* lvio_exclude_genfb keeps genfb off it after the rescan.  */
		if (config_detach(devs[i], DETACH_FORCE) == 0)
			(void)config_rescan(parents[i], "pci", wildcard);
next:		device_release(parents[i]);
	}

	/* NetBSD's own driver for the virtio device.  */
	n = 0;
	for (d = deviter_first(&di, DEVITER_F_ROOT_FIRST); d != NULL;
	     d = deviter_next(&di)) {
		struct virtio_softc *vsc;
		device_t child;

		if (!device_is_a(d, "virtio"))
			continue;
		vsc = device_private(d);
		child = virtio_child(vsc);
		if ((uint32_t)vsc->sc_childdevid != devid || child == NULL ||
		    device_is_a(child, name))
			continue;
		if (n < (int)__arraycount(devs))
			devs[n++] = child;
	}
	deviter_release(&di);
	for (i = 0; i < n; i++) {
		aprint_normal_dev(devs[i], "%s takes over the device\n", name);
		(void)config_detach(devs[i], DETACH_FORCE);
	}

	KERNEL_UNLOCK_ONE(NULL);
}
