/*	$NetBSD$	*/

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

#ifndef	_DRM_DRM_MANAGED_H_
#define	_DRM_DRM_MANAGED_H_

/*
 * BSD replacement for Linux's <drm/drm_managed.h> (GPL-2.0), used by
 * GPL-free DRM builds (DRM_NO_GPL, MKDRM_GPL=no): the same functions,
 * declared from their documentation and how DRM uses them, implemented
 * in drm/drm_managed_nogpl.c.
 *
 * Resources tied to the lifetime of a struct drm_device rather than of
 * the hardware: release actions and memory, released newest first by
 * the final drm_dev_put (drm_managed_release).
 */

#include <linux/err.h>
#include <linux/gfp.h>
#include <linux/mutex.h>
#include <linux/types.h>
#include <linux/workqueue.h>

struct drm_device;

typedef void (*drmres_release_t)(struct drm_device *, void *);

int	drmm_add_action(struct drm_device *, drmres_release_t, void *);
int	drmm_add_action_or_reset(struct drm_device *, drmres_release_t,
	    void *);
void	drmm_release_action(struct drm_device *, drmres_release_t, void *);

void	*drmm_kmalloc(struct drm_device *, size_t, gfp_t);
char	*drmm_kstrdup(struct drm_device *, const char *, gfp_t);
void	drmm_kfree(struct drm_device *, void *);

static inline void *
drmm_kzalloc(struct drm_device *dev, size_t size, gfp_t gfp)
{

	return drmm_kmalloc(dev, size, gfp | __GFP_ZERO);
}

static inline void *
drmm_kmalloc_array(struct drm_device *dev, size_t n, size_t size,
    gfp_t flags)
{

	if (size != 0 && n > SIZE_MAX / size)
		return NULL;
	return drmm_kmalloc(dev, n * size, flags);
}

static inline void *
drmm_kcalloc(struct drm_device *dev, size_t n, size_t size, gfp_t flags)
{

	return drmm_kmalloc_array(dev, n, size, flags | __GFP_ZERO);
}

/* Release actions for the two below.  */
void	drmm_mutex_destroy_action(struct drm_device *, void *);
void	drmm_workqueue_destroy_action(struct drm_device *, void *);

/* Initialize a mutex destroyed by the final drm_dev_put.  0 or -errno.  */
#define	drmm_mutex_init(dev, lock)					      \
({									      \
	mutex_init(lock);						      \
	drmm_add_action_or_reset((dev), drmm_mutex_destroy_action, (lock));   \
})

/*
 * An ordered workqueue destroyed by the final drm_dev_put: the
 * workqueue, or an ERR_PTR.
 */
#define	drmm_alloc_ordered_workqueue(dev, fmt, flags, ...)		      \
({									      \
	struct workqueue_struct *drmm_wq_ =				      \
	    alloc_ordered_workqueue(fmt, flags, ##__VA_ARGS__);		      \
	int drmm_error_ = drmm_wq_ == NULL ? -ENOMEM :			      \
	    drmm_add_action_or_reset((dev), drmm_workqueue_destroy_action,    \
		drmm_wq_);						      \
	drmm_error_ ? ERR_PTR(drmm_error_) : drmm_wq_;			      \
})

#endif	/* _DRM_DRM_MANAGED_H_ */
