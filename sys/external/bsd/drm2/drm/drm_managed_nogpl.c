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

/*
 * Managed resources of a DRM device: BSD implementation of
 * <drm/drm_managed.h> for GPL-free DRM builds (see there).
 *
 * Each release action and each allocation is a record on the device's
 * managed.resources list, under managed.lock.  New records go at the
 * tail; drm_managed_release takes them from the tail, so the newest is
 * released first.  An allocation is its record's payload and has no
 * action.  Records are removed from the list before their action runs,
 * so an action may add or release other resources.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#include <drm/drm_device.h>
#include <drm/drm_managed.h>
#include <drm/drm_print.h>

#include "../dist/drm/drm_internal.h"

struct drmm_record {
	struct list_head	dr_entry;
	drmres_release_t	dr_action;	/* NULL for memory */
	void			*dr_data;	/* action's argument */
	size_t			dr_size;	/* payload bytes, for memory */
	/* Memory: the allocation itself.  */
	char			dr_payload[]
	    __attribute__((__aligned__(__BIGGEST_ALIGNMENT__)));
};

static struct drmm_record *
drmm_record_alloc(size_t size, gfp_t gfp)
{
	struct drmm_record *dr;

	if (size > SIZE_MAX - sizeof(*dr))
		return NULL;
	dr = kmalloc(sizeof(*dr) + size, gfp);
	if (dr == NULL)
		return NULL;
	memset(dr, 0, sizeof(*dr));
	INIT_LIST_HEAD(&dr->dr_entry);
	dr->dr_size = size;
	return dr;
}

static void
drmm_record_insert(struct drm_device *dev, struct drmm_record *dr)
{
	unsigned long flags;

	spin_lock_irqsave(&dev->managed.lock, flags);
	list_add_tail(&dr->dr_entry, &dev->managed.resources);
	spin_unlock_irqrestore(&dev->managed.lock, flags);
}

/*
 * Run every release action and free every allocation, newest first.
 * Called by the final drm_dev_put, and when drm_dev_init fails.
 */
void
drm_managed_release(struct drm_device *dev)
{
	struct drmm_record *dr;
	unsigned long flags;

	for (;;) {
		spin_lock_irqsave(&dev->managed.lock, flags);
		if (list_empty(&dev->managed.resources)) {
			spin_unlock_irqrestore(&dev->managed.lock, flags);
			break;
		}
		dr = list_last_entry(&dev->managed.resources,
		    struct drmm_record, dr_entry);
		list_del_init(&dr->dr_entry);
		spin_unlock_irqrestore(&dev->managed.lock, flags);

		if (dr->dr_action != NULL)
			(*dr->dr_action)(dev, dr->dr_data);
		kfree(dr);
	}
}

/*
 * The allocation the device is embedded in, freed by drm_dev_release
 * after everything else (devm_drm_dev_alloc and drm_dev_alloc).
 */
void
drmm_add_final_kfree(struct drm_device *dev, void *container)
{

	WARN_ON(dev->managed.final_kfree != NULL);
	WARN_ON((char *)dev < (char *)container);
	dev->managed.final_kfree = container;
}

int
drmm_add_action(struct drm_device *dev, drmres_release_t action, void *data)
{
	struct drmm_record *dr;

	dr = drmm_record_alloc(0, GFP_KERNEL);
	if (dr == NULL)
		return -ENOMEM;
	dr->dr_action = action;
	dr->dr_data = data;
	drmm_record_insert(dev, dr);
	return 0;
}

int
drmm_add_action_or_reset(struct drm_device *dev, drmres_release_t action,
    void *data)
{
	int error;

	error = drmm_add_action(dev, action, data);
	if (error)
		(*action)(dev, data);
	return error;
}

/*
 * Run a release action now, the newest one added with this function
 * and argument, rather than at the final drm_dev_put.
 */
void
drmm_release_action(struct drm_device *dev, drmres_release_t action,
    void *data)
{
	struct drmm_record *dr, *found = NULL;
	unsigned long flags;

	spin_lock_irqsave(&dev->managed.lock, flags);
	list_for_each_entry_reverse(dr, &dev->managed.resources, dr_entry) {
		if (dr->dr_action == action && dr->dr_data == data) {
			list_del_init(&dr->dr_entry);
			found = dr;
			break;
		}
	}
	spin_unlock_irqrestore(&dev->managed.lock, flags);

	if (WARN_ON(found == NULL))
		return;
	(*action)(dev, data);
	kfree(found);
}

void *
drmm_kmalloc(struct drm_device *dev, size_t size, gfp_t gfp)
{
	struct drmm_record *dr;

	dr = drmm_record_alloc(size, gfp & ~__GFP_ZERO);
	if (dr == NULL) {
		drm_err(dev, "managed allocation of %zu bytes failed\n",
		    size);
		return NULL;
	}
	if (gfp & __GFP_ZERO)
		memset(dr->dr_payload, 0, size);
	drmm_record_insert(dev, dr);
	return dr->dr_payload;
}

char *
drmm_kstrdup(struct drm_device *dev, const char *s, gfp_t gfp)
{
	size_t size;
	char *p;

	if (s == NULL)
		return NULL;
	size = strlen(s) + 1;
	p = drmm_kmalloc(dev, size, gfp);
	if (p != NULL)
		memcpy(p, s, size);
	return p;
}

/* Free a managed allocation before the final drm_dev_put.  */
void
drmm_kfree(struct drm_device *dev, void *data)
{
	struct drmm_record *dr, *found = NULL;
	unsigned long flags;

	if (data == NULL)
		return;

	spin_lock_irqsave(&dev->managed.lock, flags);
	list_for_each_entry(dr, &dev->managed.resources, dr_entry) {
		if (dr->dr_action == NULL && (void *)dr->dr_payload == data) {
			list_del_init(&dr->dr_entry);
			found = dr;
			break;
		}
	}
	spin_unlock_irqrestore(&dev->managed.lock, flags);

	if (WARN_ON(found == NULL))
		return;
	kfree(found);
}

void
drmm_mutex_destroy_action(struct drm_device *dev, void *lock)
{

	mutex_destroy(lock);
}

void
drmm_workqueue_destroy_action(struct drm_device *dev, void *wq)
{

	destroy_workqueue(wq);
}
