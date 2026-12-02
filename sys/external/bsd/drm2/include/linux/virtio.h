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
 * Linux virtio drivers on NetBSD's virtio(4): the device, driver and
 * virtqueue interfaces they use, with Linux's names and meanings.  The
 * implementation is drm2/linux/linux_virtio.c (Linux side) and
 * linux_virtio_netbsd.c (virtio(4) side); a driver's NetBSD glue
 * attaches its devices with linux_virtio_driver_attach.
 */

#ifndef _LINUX_VIRTIO_H_
#define _LINUX_VIRTIO_H_

#include <sys/types.h>
#include <sys/device_if.h>

#include <linux/device.h>
#include <linux/gfp.h>
#include <linux/list.h>
#include <linux/mod_devicetable.h>
#include <linux/pci.h>
#include <linux/scatterlist.h>
#include <linux/types.h>

struct virtio_config_ops;
struct lvio;

#define	VIRTIO_DEV_ANY_ID	0xffffffffU

struct virtio_device_id {
	__u32	device;
	__u32	vendor;
};

/* A queue of buffers for the device, and the driver's view of it.  */
struct virtqueue {
	struct list_head	list;
	void			(*callback)(struct virtqueue *);
	const char		*name;
	struct virtio_device	*vdev;
	unsigned int		index;
	unsigned int		num_free;	/* ring entries free */
	unsigned int		num_max;
	bool			reset;
	void			*priv;
};

struct virtio_device {
	int				index;
	bool				failed;
	struct device			dev;
	struct virtio_device_id		id;
	const struct virtio_config_ops	*config;
	struct list_head		vqs;
	u64				features;
	void				*priv;		/* driver's */

	/* NetBSD */
	struct lvio			*nb_lvio;
	struct virtqueue		*nb_vqs;
	unsigned			nb_nvqs;
};

struct virtio_driver {
	struct device_driver		driver;
	const struct virtio_device_id	*id_table;
	const unsigned int		*feature_table;
	unsigned int			feature_table_size;
	const unsigned int		*feature_table_legacy;
	unsigned int			feature_table_size_legacy;
	int	(*validate)(struct virtio_device *);
	int	(*probe)(struct virtio_device *);
	void	(*scan)(struct virtio_device *);
	void	(*remove)(struct virtio_device *);
	void	(*config_changed)(struct virtio_device *);
	int	(*freeze)(struct virtio_device *);
	int	(*restore)(struct virtio_device *);
	int	(*reset_prepare)(struct virtio_device *);
	int	(*reset_done)(struct virtio_device *);
	void	(*shutdown)(struct virtio_device *);

	/* NetBSD: on the list of registered drivers */
	struct list_head		nb_link;
};

/*
 * Whether dev is a virtio device (an importer that can share buffers by
 * UUID): virtio devices of other drivers have no Linux device here.
 */
static inline bool
is_virtio_device(struct device *dev)
{
	(void)dev;
	return false;
}

static inline struct virtio_device *
dev_to_virtio(struct device *dev)
{
	return container_of(dev, struct virtio_device, dev);
}

#define	register_virtio_driver		linux_register_virtio_driver
#define	unregister_virtio_driver	linux_unregister_virtio_driver
#define	virtqueue_add_sgs		linux_virtqueue_add_sgs
#define	virtqueue_kick_prepare		linux_virtqueue_kick_prepare
#define	virtqueue_notify		linux_virtqueue_notify
#define	virtqueue_kick			linux_virtqueue_kick
#define	virtqueue_get_buf		linux_virtqueue_get_buf
#define	virtqueue_disable_cb		linux_virtqueue_disable_cb
#define	virtqueue_enable_cb		linux_virtqueue_enable_cb
#define	virtqueue_detach_unused_buf	linux_virtqueue_detach_unused_buf
#define	virtqueue_get_vring_size	linux_virtqueue_get_vring_size

int	register_virtio_driver(struct virtio_driver *);
void	unregister_virtio_driver(struct virtio_driver *);

#define	module_virtio_driver(drv)					      \
	module_driver(drv, register_virtio_driver, unregister_virtio_driver)

int	virtqueue_add_sgs(struct virtqueue *, struct scatterlist *[],
	    unsigned int, unsigned int, void *, gfp_t);
bool	virtqueue_kick_prepare(struct virtqueue *);
bool	virtqueue_notify(struct virtqueue *);
bool	virtqueue_kick(struct virtqueue *);
void *	virtqueue_get_buf(struct virtqueue *, unsigned int *);
void	virtqueue_disable_cb(struct virtqueue *);
bool	virtqueue_enable_cb(struct virtqueue *);
void *	virtqueue_detach_unused_buf(struct virtqueue *);
unsigned int virtqueue_get_vring_size(const struct virtqueue *);

/*
 * NetBSD glue: a cfattach for a Linux virtio driver, as with
 * <linux/pci.h>'s linux_pci_driver_*.  The softc is a struct
 * linux_virtio_softc.
 */
struct linux_virtio_softc {
	struct lvio		*lvs_lvio;	/* first: linux_virtio_impl.h */
	device_t		lvs_dev;
	struct virtio_driver	*lvs_driver;
	struct virtio_device	lvs_vdev;
	struct pci_dev		lvs_pdev;	/* the transport's function */
	bool			lvs_pdev_valid;
	bool			lvs_probed;
};

#define	linux_virtio_driver_match	linux_linux_virtio_driver_match
#define	linux_virtio_driver_attach	linux_linux_virtio_driver_attach
#define	linux_virtio_driver_detach	linux_linux_virtio_driver_detach
#define	linux_virtio_evict		linux_linux_virtio_evict
#define	linux_virtio_unevict		linux_linux_virtio_unevict

int	linux_virtio_driver_match(const char *, const void *);
void	linux_virtio_driver_attach(device_t, device_t, const char *);
int	linux_virtio_driver_detach(device_t, int);
void	linux_virtio_evict(const char *);
void	linux_virtio_unevict(const char *);

#endif	/* _LINUX_VIRTIO_H_ */
