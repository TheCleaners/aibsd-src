/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2020-2025 The FreeBSD Foundation
 *
 * This software was developed by Björn Zeeb under sponsorship from
 * the FreeBSD Foundation.
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * Ported to NetBSD from FreeBSD's LinuxKPI (linux_devres.c).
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Linux managed resources (devres): allocations and actions tied to a
 * device and undone, newest first, when it is released or its driver
 * detaches.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>

struct devres {
	struct list_head	entry;
	dr_release_t		release;
	/* Must come last: the caller's data.  */
	uint8_t			data[] __aligned(COHERENCY_UNIT);
};

static struct devres *
data_to_dr(void *p)
{

	return (struct devres *)((char *)p - offsetof(struct devres, data));
}

void *
devres_alloc(dr_release_t release, size_t size, gfp_t gfp)
{
	struct devres *dr;

	if (size == 0)
		return NULL;
	dr = kmalloc(sizeof(*dr) + size, gfp);
	if (dr == NULL)
		return NULL;
	INIT_LIST_HEAD(&dr->entry);
	dr->release = release;
	return dr->data;
}

void
devres_free(void *p)
{
	struct devres *dr;

	if (p == NULL)
		return;
	dr = data_to_dr(p);
	KASSERTMSG(list_empty(&dr->entry), "devres %p still on a device", dr);
	kfree(dr);
}

void
devres_add(struct device *dev, void *p)
{
	struct devres *dr;

	KASSERT(dev != NULL && p != NULL);
	dr = data_to_dr(p);
	spin_lock(&dev->devres_lock);
	list_add(&dr->entry, &dev->devres_head);	/* newest first */
	spin_unlock(&dev->devres_lock);
}

static struct devres *
devres_find_locked(struct device *dev, dr_release_t release,
    dr_match_t match, void *mp)
{
	struct devres *dr;

	assert_spin_locked(&dev->devres_lock);
	list_for_each_entry(dr, &dev->devres_head, entry) {
		if (dr->release != release)
			continue;
		if (match != NULL && !match(dev, dr->data, mp))
			continue;
		return dr;
	}
	return NULL;
}

void *
devres_find(struct device *dev, dr_release_t release, dr_match_t match,
    void *mp)
{
	struct devres *dr;

	spin_lock(&dev->devres_lock);
	dr = devres_find_locked(dev, release, match, mp);
	spin_unlock(&dev->devres_lock);
	return dr == NULL ? NULL : dr->data;
}

/* Unlink the matching resource without releasing it; return its data. */
void *
devres_remove(struct device *dev, dr_release_t release, dr_match_t match,
    void *mp)
{
	struct devres *dr;

	spin_lock(&dev->devres_lock);
	dr = devres_find_locked(dev, release, match, mp);
	if (dr != NULL)
		list_del_init(&dr->entry);
	spin_unlock(&dev->devres_lock);
	return dr == NULL ? NULL : dr->data;
}

/* Unlink and free the matching resource without releasing it.  */
int
devres_destroy(struct device *dev, dr_release_t release, dr_match_t match,
    void *mp)
{
	void *p;

	p = devres_remove(dev, release, match, mp);
	if (p == NULL)
		return -ENOENT;
	devres_free(p);
	return 0;
}

/*
 * Release every resource of dev, newest first.  Called when the device
 * is released, and by NetBSD glue when the driver detaches.
 */
void
devres_release_all(struct device *dev)
{
	struct devres *dr;

	for (;;) {
		spin_lock(&dev->devres_lock);
		if (list_empty(&dev->devres_head)) {
			spin_unlock(&dev->devres_lock);
			break;
		}
		dr = list_first_entry(&dev->devres_head, struct devres, entry);
		list_del_init(&dr->entry);
		spin_unlock(&dev->devres_lock);

		/* Release functions may sleep and use devres themselves.  */
		if (dr->release != NULL)
			(*dr->release)(dev, dr->data);
		kfree(dr);
	}
}

/* devm_kmalloc: the allocation is the resource.  */

static void
devm_kmalloc_release(struct device *dev, void *p)
{
}

static int
devm_kmalloc_match(struct device *dev, void *p, void *mp)
{

	return p == mp;
}

void *
devm_kmalloc(struct device *dev, size_t size, gfp_t gfp)
{
	void *p;

	p = devres_alloc(devm_kmalloc_release, size, gfp);
	if (p == NULL)
		return NULL;
	devres_add(dev, p);
	return p;
}

void
devm_kfree(struct device *dev, const void *p)
{

	if (p == NULL)
		return;
	if (devres_destroy(dev, devm_kmalloc_release, devm_kmalloc_match,
		__UNCONST(p)) != 0)
		dev_warn(dev, "%s: %p not managed by this device\n", __func__,
		    p);
}

char *
devm_kstrdup(struct device *dev, const char *s, gfp_t gfp)
{
	size_t len;
	char *p;

	if (s == NULL)
		return NULL;
	len = strlen(s) + 1;
	p = devm_kmalloc(dev, len, gfp);
	if (p != NULL)
		memcpy(p, s, len);
	return p;
}

/* devm_add_action: an action to run when resources are released.  */

struct devres_action {
	void	*data;
	void	(*action)(void *);
};

static void
devm_action_release(struct device *dev, void *res)
{
	struct devres_action *a = res;

	(*a->action)(a->data);
}

static int
devm_action_match(struct device *dev, void *res, void *mp)
{
	struct devres_action *a = res, *m = mp;

	return a->action == m->action && a->data == m->data;
}

int
devm_add_action(struct device *dev, void (*action)(void *), void *data)
{
	struct devres_action *a;

	KASSERT(action != NULL);
	a = devres_alloc(devm_action_release, sizeof(*a), GFP_KERNEL);
	if (a == NULL)
		return -ENOMEM;
	a->data = data;
	a->action = action;
	devres_add(dev, a);
	return 0;
}

int
devm_add_action_or_reset(struct device *dev, void (*action)(void *),
    void *data)
{
	int ret;

	ret = devm_add_action(dev, action, data);
	if (ret)
		(*action)(data);
	return ret;
}

/* Forget the action without running it.  */
void
devm_remove_action(struct device *dev, void (*action)(void *), void *data)
{
	struct devres_action m = { .data = data, .action = action };

	if (devres_destroy(dev, devm_action_release, devm_action_match, &m))
		dev_warn(dev, "%s: no such action\n", __func__);
}

/* Forget the action and run it now.  */
void
devm_release_action(struct device *dev, void (*action)(void *), void *data)
{
	struct devres_action m = { .data = data, .action = action };
	void *p;

	p = devres_remove(dev, devm_action_release, devm_action_match, &m);
	if (p == NULL) {
		dev_warn(dev, "%s: no such action\n", __func__);
		return;
	}
	(*action)(data);
	devres_free(p);
}
