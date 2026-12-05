/*	$NetBSD: drm_writeback.c,v 1.1 2021/12/19 10:46:02 riastradh Exp $	*/

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: drm_writeback.c,v 1.1 2021/12/19 10:46:02 riastradh Exp $");

#include <sys/systm.h>

#include <linux/errno.h>

#include <drm/drm_framebuffer.h>
#include <drm/drm_writeback.h>

/*
 * GPL-free fallback for Linux's drm_writeback.c (GPL-2.0): built only
 * by a GPL-free build (options DRM_NO_GPL, MKDRM_GPL=no; see
 * tools/import/nbimport/kbuild.py), which otherwise uses Linux's.
 * Creating a writeback connector fails with -ENODEV, which drivers
 * treat as no writeback support; so no writeback jobs can exist, and
 * the job functions are never reached.  They assert as much.
 */

int
drm_writeback_connector_init(struct drm_device *dev,
    struct drm_writeback_connector *wb_connector,
    const struct drm_connector_funcs *con_funcs,
    const struct drm_encoder_helper_funcs *enc_helper_funcs,
    const u32 *formats, int n_formats, u32 possible_crtcs)
{

	return -ENODEV;
}

int
drmm_writeback_connector_init(struct drm_device *dev,
    struct drm_writeback_connector *wb_connector,
    const struct drm_connector_funcs *con_funcs,
    struct drm_encoder *encoder, const u32 *formats, int n_formats)
{

	return -ENODEV;
}

int
drm_writeback_set_fb(struct drm_connector_state *state,
    struct drm_framebuffer *fb)
{

	panic("%s: no writeback connectors", __func__);
}

int
drm_writeback_prepare_job(struct drm_writeback_job *job)
{

	panic("%s: no writeback connectors", __func__);
}

void
drm_writeback_queue_job(struct drm_writeback_connector *wb_connector,
    struct drm_connector_state *conn_state)
{

	panic("%s: no writeback connectors", __func__);
}

void
drm_writeback_cleanup_job(struct drm_writeback_job *job)
{

	panic("%s: no writeback connectors", __func__);
}

void
drm_writeback_signal_completion(struct drm_writeback_connector *wb_connector,
    int status)
{

	panic("%s: no writeback connectors", __func__);
}

struct dma_fence *
drm_writeback_get_out_fence(struct drm_writeback_connector *wb_connector)
{

	panic("%s: no writeback connectors", __func__);
}
