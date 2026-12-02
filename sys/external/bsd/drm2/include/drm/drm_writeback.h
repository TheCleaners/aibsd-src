/*	$NetBSD: drm_writeback.h,v 1.6 2021/12/19 10:46:03 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef	_DRM_DRM_WRITEBACK_H_
#define	_DRM_DRM_WRITEBACK_H_

/*
 * BSD replacement for Linux's drm_writeback.h (GPL-2.0), for kernels
 * built without GPL DRM code: the same structures and functions,
 * declared from their documentation and how DRM uses them.  Without the
 * GPL implementation, writeback connectors cannot be created (see
 * drm/drm_writeback.c); drivers then run without writeback.
 */

#include <linux/list.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/workqueue.h>

#include <drm/drm_connector.h>
#include <drm/drm_encoder.h>

struct dma_fence;
struct drm_connector_state;
struct drm_encoder_helper_funcs;
struct drm_framebuffer;
struct drm_property_blob;

struct drm_writeback_connector {
	struct drm_connector		base;
	struct drm_encoder		encoder;
	struct drm_property_blob	*pixel_formats_blob_ptr;
	spinlock_t			job_lock;	/* protects job_queue */
	struct list_head		job_queue;	/* oldest first */
	uint64_t			fence_context;
	spinlock_t			fence_lock;
	unsigned long			fence_seqno;
	char				timeline_name[32];
};

struct drm_writeback_job {
	struct drm_writeback_connector	*connector;
	bool				prepared;
	struct work_struct		cleanup_work;
	struct list_head		list_entry;
	struct drm_framebuffer		*fb;
	struct dma_fence		*out_fence;
	void				*priv;
};

static inline struct drm_writeback_connector *
drm_connector_to_writeback(struct drm_connector *connector)
{

	return container_of(connector, struct drm_writeback_connector, base);
}

int	drm_writeback_connector_init(struct drm_device *,
	    struct drm_writeback_connector *,
	    const struct drm_connector_funcs *,
	    const struct drm_encoder_helper_funcs *, const u32 *, int, u32);
int	drm_writeback_connector_init_with_encoder(struct drm_device *,
	    struct drm_writeback_connector *, struct drm_encoder *,
	    const struct drm_connector_funcs *, const u32 *, int);
int	drmm_writeback_connector_init(struct drm_device *,
	    struct drm_writeback_connector *,
	    const struct drm_connector_funcs *, struct drm_encoder *,
	    const u32 *, int);

int	drm_writeback_set_fb(struct drm_connector_state *,
	    struct drm_framebuffer *);
int	drm_writeback_prepare_job(struct drm_writeback_job *);
void	drm_writeback_queue_job(struct drm_writeback_connector *,
	    struct drm_connector_state *);
void	drm_writeback_cleanup_job(struct drm_writeback_job *);
void	drm_writeback_signal_completion(struct drm_writeback_connector *, int);
struct dma_fence *
	drm_writeback_get_out_fence(struct drm_writeback_connector *);

#endif	/* _DRM_DRM_WRITEBACK_H_ */
