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
 * Linux virtio drivers' view of their device: features, configuration
 * space, finding queues, readiness.  See <linux/virtio.h>.
 */

#ifndef _LINUX_VIRTIO_CONFIG_H_
#define _LINUX_VIRTIO_CONFIG_H_

#include <linux/bits.h>
#include <linux/stddef.h>
#include <linux/types.h>
#include <linux/virtio.h>

#include <uapi/linux/virtio_config.h>

typedef void vq_callback_t(struct virtqueue *);

/* A queue to find: its name and the function its interrupts call.  */
struct virtqueue_info {
	const char	*name;
	vq_callback_t	*callback;
	bool		ctx;
};

struct virtio_shm_region {
	u64	addr;
	u64	len;
};

struct irq_affinity;

struct virtio_config_ops {
	void	(*del_vqs)(struct virtio_device *);
};

#define	virtio_find_vqs		linux_virtio_find_vqs
#define	virtio_device_ready	linux_virtio_device_ready
#define	virtio_reset_device	linux_virtio_reset_device
#define	virtio_config_read	linux_virtio_config_read
#define	virtio_config_write	linux_virtio_config_write

int	virtio_find_vqs(struct virtio_device *, unsigned int,
	    struct virtqueue *[], struct virtqueue_info [],
	    struct irq_affinity *);
void	virtio_device_ready(struct virtio_device *);
void	virtio_reset_device(struct virtio_device *);
void	virtio_config_read(struct virtio_device *, unsigned, void *,
	    unsigned);
void	virtio_config_write(struct virtio_device *, unsigned, const void *,
	    unsigned);

static inline bool
virtio_has_feature(const struct virtio_device *vdev, unsigned int fbit)
{
	return fbit < 64 && (vdev->features & BIT_ULL(fbit)) != 0;
}

/* Without VIRTIO_F_ACCESS_PLATFORM, the device sees physical memory.  */
static inline bool
virtio_has_dma_quirk(const struct virtio_device *vdev)
{
	return !virtio_has_feature(vdev, VIRTIO_F_ACCESS_PLATFORM);
}

/*
 * Shared memory regions (host-visible memory) are not available:
 * NetBSD's virtio_pci does not map them.
 */
static inline bool
virtio_get_shm_region(struct virtio_device *vdev,
    struct virtio_shm_region *region, u8 id)
{
	(void)vdev; (void)region; (void)id;
	return false;
}

/*
 * Configuration fields, by structure and member; little-endian fields
 * (virtio 1.0) are converted.
 */
#define	virtio_cread_le(vdev, structname, member, ptr)			      \
	virtio_config_read((vdev), offsetof(structname, member), (ptr),     \
	    sizeof(*(ptr)))
#define	virtio_cwrite_le(vdev, structname, member, ptr)			      \
	virtio_config_write((vdev), offsetof(structname, member), (ptr),    \
	    sizeof(*(ptr)))
#define	virtio_cread(vdev, structname, member, ptr)			      \
	virtio_cread_le(vdev, structname, member, ptr)
#define	virtio_cwrite(vdev, structname, member, ptr)			      \
	virtio_cwrite_le(vdev, structname, member, ptr)

#endif	/* _LINUX_VIRTIO_CONFIG_H_ */
