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
 * The two halves of the Linux virtio bridge.  Linux's and NetBSD's
 * virtio headers cannot meet in one file (both define struct virtqueue;
 * VIRTIO_F_* are bit numbers in one, masks in the other), so
 * linux_virtio.c sees only Linux's and linux_virtio_netbsd.c only
 * NetBSD's virtio(4), and they talk through this, in plain C types.
 */

#ifndef _LINUX_VIRTIO_IMPL_H_
#define _LINUX_VIRTIO_IMPL_H_

#include <sys/types.h>
#include <sys/device_if.h>

struct lvio;
struct pci_attach_args;

/*
 * Segments per direction of one request.  vmalloc memory comes page by
 * page: a full virgl command buffer is 65 pages, and the page list of a
 * 256 MB object's backing 256.  QEMU takes up to 1024 per request.
 */
#define	LVIO_MAXSEGS	256

/* A physically contiguous piece of a buffer.  */
struct lvio_seg {
	uint64_t	ls_pa;
	uint32_t	ls_len;
};

/*
 * The softc of a device attached by the bridge begins with its struct
 * lvio pointer, so virtio(4)'s config-change callback finds it.
 */
struct lvio_softc_head {
	struct lvio	*lsh_lvio;
};

typedef void lvio_vq_cb_t(void *, unsigned);
typedef void lvio_config_cb_t(void *);

struct lvio *	lvio_attach_start(device_t, device_t, uint64_t);
void		lvio_attach_failed(struct lvio *);
uint32_t	lvio_device_id(device_t);
uint32_t	lvio_attach_args_device_id(const void *);
uint64_t	lvio_features(const struct lvio *);
const struct pci_attach_args *
		lvio_pci_attach_args(const struct lvio *);
int		lvio_alloc_vqs(struct lvio *, unsigned, const char *const *,
		    lvio_vq_cb_t *, void *);
unsigned	lvio_vq_size(const struct lvio *, unsigned);
int		lvio_ready(struct lvio *, lvio_config_cb_t *, void *);
int		lvio_vq_add(struct lvio *, unsigned, const struct lvio_seg *,
		    unsigned, const struct lvio_seg *, unsigned, void *,
		    unsigned *);
struct lvio_seg *lvio_vq_segs(struct lvio *, unsigned);
void		lvio_vq_kick(struct lvio *, unsigned);
void *		lvio_vq_get(struct lvio *, unsigned, unsigned *, unsigned *);
void		lvio_vq_disable_cb(struct lvio *, unsigned);
bool		lvio_vq_enable_cb(struct lvio *, unsigned);
void *		lvio_vq_detach_unused(struct lvio *, unsigned, unsigned *);
void		lvio_config_read(struct lvio *, unsigned, void *, unsigned);
void		lvio_config_write(struct lvio *, unsigned, const void *,
		    unsigned);
void		lvio_reset(struct lvio *);
void		lvio_free_vqs(struct lvio *);
void		lvio_detach(struct lvio *);
void		lvio_evict_native(uint32_t, const char *);
void		lvio_exclude_genfb(uint32_t, bool);

#endif	/* _LINUX_VIRTIO_IMPL_H_ */
