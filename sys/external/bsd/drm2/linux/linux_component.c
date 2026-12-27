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
 * The component framework (Linux's drivers/base/component.c
 * interface): aggregates and their parts, bound when all are present.
 * One lock covers all of it and is held across binds and unbinds, as
 * on Linux: an aggregate's bind calls component_bind_all under it, and
 * binds must not add or remove components.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <linux/aperture.h>
#include <linux/component.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/kconfig_netbsd.h>
#include <linux/of.h>

struct component {
	TAILQ_ENTRY(component)	c_list;
	struct aggregate	*c_agg;		/* claimed by */
	bool			c_bound;
	const struct component_ops *c_ops;
	struct device		*c_dev;
	int			c_subcomponent;	/* 0: not typed */
};

struct component_match_entry {
	int			(*cme_compare)(struct device *, void *);
	int			(*cme_compare_typed)(struct device *, int,
				    void *);
	void			(*cme_release)(struct device *, void *);
	void			*cme_data;
	struct component	*cme_comp;
};

struct component_match {
	struct device		*cm_parent;
	unsigned		cm_n, cm_alloc;
	struct component_match_entry *cm_e;
};

struct aggregate {
	TAILQ_ENTRY(aggregate)	a_list;
	bool			a_bound;
	const struct component_master_ops *a_ops;
	struct device		*a_parent;
	struct component_match	*a_match;
};

static kmutex_t component_lock;
static TAILQ_HEAD(, component) components =
    TAILQ_HEAD_INITIALIZER(components);
static TAILQ_HEAD(, aggregate) aggregates =
    TAILQ_HEAD_INITIALIZER(aggregates);
static ONCE_DECL(component_once);

static int
component_init(void)
{
	mutex_init(&component_lock, MUTEX_DEFAULT, IPL_NONE);
	return 0;
}

static void
component_lock_enter(void)
{
	RUN_ONCE(&component_once, component_init);
	mutex_enter(&component_lock);
}

/* Matches.  */

static void
component_match_free(struct component_match *match)
{
	unsigned i;

	for (i = 0; i < match->cm_n; i++) {
		struct component_match_entry *e = &match->cm_e[i];

		if (e->cme_release != NULL)
			(*e->cme_release)(match->cm_parent, e->cme_data);
	}
	if (match->cm_e != NULL)
		kmem_free(match->cm_e, match->cm_alloc * sizeof(*match->cm_e));
	kmem_free(match, sizeof(*match));
}

/* Freed with the parent's managed resources, as on Linux.  */
static void
component_match_devm_free(void *cookie)
{
	component_match_free(cookie);
}

static void
component_match_add1(struct device *parent,
    struct component_match **matchp, void (*release)(struct device *, void *),
    int (*compare)(struct device *, void *),
    int (*compare_typed)(struct device *, int, void *), void *data)
{
	struct component_match *match = *matchp;
	struct component_match_entry *e;

	if (IS_ERR(match))
		return;
	if (match == NULL) {
		match = kmem_zalloc(sizeof(*match), KM_SLEEP);
		match->cm_parent = parent;
		if (devm_add_action(parent, component_match_devm_free,
			match) != 0) {
			kmem_free(match, sizeof(*match));
			*matchp = ERR_PTR(-ENOMEM);
			return;
		}
		*matchp = match;
	}
	if (match->cm_n == match->cm_alloc) {
		unsigned nalloc = MAX(16, 2 * match->cm_alloc);

		e = kmem_zalloc(nalloc * sizeof(*e), KM_SLEEP);
		if (match->cm_e != NULL) {
			memcpy(e, match->cm_e, match->cm_n * sizeof(*e));
			kmem_free(match->cm_e,
			    match->cm_alloc * sizeof(*match->cm_e));
		}
		match->cm_e = e;
		match->cm_alloc = nalloc;
	}
	e = &match->cm_e[match->cm_n++];
	e->cme_compare = compare;
	e->cme_compare_typed = compare_typed;
	e->cme_release = release;
	e->cme_data = data;
	e->cme_comp = NULL;
}

void
component_match_add_release(struct device *parent,
    struct component_match **matchp, void (*release)(struct device *, void *),
    int (*compare)(struct device *, void *), void *data)
{

	component_match_add1(parent, matchp, release, compare, NULL, data);
}

/*
 * An entry for a typed component: compare_typed also gets the
 * subcomponent the component was added with.
 */
void
component_match_add_typed(struct device *parent,
    struct component_match **matchp,
    int (*compare_typed)(struct device *, int, void *), void *data)
{

	component_match_add1(parent, matchp, NULL, NULL, compare_typed, data);
}

int
component_compare_dev(struct device *dev, void *data)
{
	return dev == data;
}

int
component_compare_of(struct device *dev, void *data)
{
	return dev->of_node != NULL && dev->of_node == data;
}

void
component_release_of(struct device *dev, void *data)
{
	of_node_put(data);
}

/* Aggregates.  */

static struct aggregate *
aggregate_find(struct device *parent, const struct component_master_ops *ops)
{
	struct aggregate *agg;

	TAILQ_FOREACH(agg, &aggregates, a_list) {
		if (agg->a_parent == parent && (ops == NULL ||
			agg->a_ops == ops))
			return agg;
	}
	return NULL;
}

/*
 * Claim a component for each entry of agg's match; true if all were
 * found.  A component claimed by another aggregate is not taken.
 */
static bool
aggregate_find_components(struct aggregate *agg)
{
	struct component_match *match = agg->a_match;
	struct component *c;
	unsigned i;

	KASSERT(mutex_owned(&component_lock));
	for (i = 0; i < match->cm_n; i++) {
		struct component_match_entry *e = &match->cm_e[i];

		if (e->cme_comp != NULL)
			continue;
		TAILQ_FOREACH(c, &components, c_list) {
			if (c->c_agg != NULL && c->c_agg != agg)
				continue;
			/* Typed entries take typed components only.  */
			if (e->cme_compare_typed != NULL) {
				if (c->c_subcomponent != 0 &&
				    (*e->cme_compare_typed)(c->c_dev,
					c->c_subcomponent, e->cme_data))
					break;
			} else if (c->c_subcomponent == 0 &&
			    (*e->cme_compare)(c->c_dev, e->cme_data))
				break;
		}
		if (c == NULL)
			return false;
		e->cme_comp = c;
		c->c_agg = agg;
	}
	return true;
}

/* Bring agg up if all its parts are there; error from its bind.  */
static int
aggregate_try_bind(struct aggregate *agg)
{
	u_int gen;
	int error;

	KASSERT(mutex_owned(&component_lock));
	if (agg->a_bound || !aggregate_find_components(agg))
		return 0;
	gen = linux_console_heir_gen();
	if ((error = (*agg->a_ops->bind)(agg->a_parent)) != 0) {
		linux_console_heir_drop(gen);
		if (error != -EPROBE_DEFER)
			printf("%s: aggregate bind failed: %d\n",
			    dev_name(agg->a_parent), error);
		return error;
	}
	agg->a_bound = true;
	return 0;
}

static void
aggregate_unbind(struct aggregate *agg)
{
	KASSERT(mutex_owned(&component_lock));
	if (!agg->a_bound)
		return;
	(*agg->a_ops->unbind)(agg->a_parent);
	agg->a_bound = false;
}

/* Release agg's claims on its components.  */
static void
aggregate_release_components(struct aggregate *agg)
{
	struct component_match *match = agg->a_match;
	unsigned i;

	for (i = 0; i < match->cm_n; i++) {
		struct component *c = match->cm_e[i].cme_comp;

		if (c != NULL) {
			KASSERT(c->c_agg == agg);
			c->c_agg = NULL;
			match->cm_e[i].cme_comp = NULL;
		}
	}
}

int
component_master_add_with_match(struct device *parent,
    const struct component_master_ops *ops, struct component_match *match)
{
	struct aggregate *agg;
	int error;

	if (IS_ERR_OR_NULL(match))
		return match == NULL ? -EINVAL : PTR_ERR(match);
	agg = kmem_zalloc(sizeof(*agg), KM_SLEEP);
	agg->a_ops = ops;
	agg->a_parent = parent;
	agg->a_match = match;

	component_lock_enter();
	TAILQ_INSERT_TAIL(&aggregates, agg, a_list);
	if ((error = aggregate_try_bind(agg)) != 0) {
		aggregate_release_components(agg);
		TAILQ_REMOVE(&aggregates, agg, a_list);
	}
	mutex_exit(&component_lock);
	if (error)
		kmem_free(agg, sizeof(*agg));
	return error;
}

void
component_master_del(struct device *parent,
    const struct component_master_ops *ops)
{
	struct aggregate *agg;

	component_lock_enter();
	if ((agg = aggregate_find(parent, ops)) != NULL) {
		aggregate_unbind(agg);
		aggregate_release_components(agg);
		TAILQ_REMOVE(&aggregates, agg, a_list);
	}
	mutex_exit(&component_lock);
	if (agg != NULL)
		kmem_free(agg, sizeof(*agg));
}

/* Components.  */

static int
component_add1(struct device *dev, const struct component_ops *ops,
    int subcomponent)
{
	struct component *c;
	struct aggregate *agg;
	int error = 0;

	c = kmem_zalloc(sizeof(*c), KM_SLEEP);
	c->c_ops = ops;
	c->c_dev = dev;
	c->c_subcomponent = subcomponent;

	component_lock_enter();
	TAILQ_INSERT_TAIL(&components, c, c_list);
	TAILQ_FOREACH(agg, &aggregates, a_list) {
		if ((error = aggregate_try_bind(agg)) != 0)
			break;
	}
	if (error) {
		/* Out again, unclaimed, as on Linux.  */
		aggregate_release_components(agg);
		TAILQ_REMOVE(&components, c, c_list);
	}
	mutex_exit(&component_lock);
	if (error)
		kmem_free(c, sizeof(*c));
	return error;
}

int
component_add(struct device *dev, const struct component_ops *ops)
{

	return component_add1(dev, ops, 0);
}

/*
 * A component of a kind, which the aggregate's driver names in its
 * match (component_match_add_typed); subcomponent is not 0.
 */
int
component_add_typed(struct device *dev, const struct component_ops *ops,
    int subcomponent)
{

	if (subcomponent == 0)
		return -EINVAL;
	return component_add1(dev, ops, subcomponent);
}

void
component_del(struct device *dev, const struct component_ops *ops)
{
	struct component *c;
	struct aggregate *agg;

	component_lock_enter();
	TAILQ_FOREACH(c, &components, c_list) {
		if (c->c_dev == dev && c->c_ops == ops)
			break;
	}
	if (c != NULL) {
		/* Its aggregate goes down first, and lets go of it.  */
		if ((agg = c->c_agg) != NULL) {
			aggregate_unbind(agg);
			aggregate_release_components(agg);
		}
		KASSERT(!c->c_bound);
		TAILQ_REMOVE(&components, c, c_list);
	}
	mutex_exit(&component_lock);
	if (c != NULL)
		kmem_free(c, sizeof(*c));
}

/* From the aggregate's bind: bind its parts, in the match's order.  */
int
component_bind_all(struct device *parent, void *data)
{
	struct aggregate *agg;
	struct component_match *match;
	unsigned i;
	int error;

	KASSERT(mutex_owned(&component_lock));
	if ((agg = aggregate_find(parent, NULL)) == NULL)
		return -EINVAL;
	match = agg->a_match;
	for (i = 0; i < match->cm_n; i++) {
		struct component *c = match->cm_e[i].cme_comp;

		if (c == NULL || c->c_bound)
			continue;
		if ((error = (*c->c_ops->bind)(c->c_dev, parent, data)) != 0) {
			if (error != -EPROBE_DEFER)
				printf("%s: component bind failed: %d\n",
				    dev_name(c->c_dev), error);
			while (i-- > 0) {
				c = match->cm_e[i].cme_comp;
				if (c != NULL && c->c_bound) {
					if (c->c_ops->unbind != NULL)
						(*c->c_ops->unbind)(c->c_dev,
						    parent, data);
					c->c_bound = false;
				}
			}
			return error;
		}
		c->c_bound = true;
	}
	return 0;
}

/* From the aggregate's unbind: unbind its parts, in reverse.  */
void
component_unbind_all(struct device *parent, void *data)
{
	struct aggregate *agg;
	struct component_match *match;
	unsigned i;

	KASSERT(mutex_owned(&component_lock));
	if ((agg = aggregate_find(parent, NULL)) == NULL)
		return;
	match = agg->a_match;
	for (i = match->cm_n; i-- > 0;) {
		struct component *c = match->cm_e[i].cme_comp;

		if (c != NULL && c->c_bound) {
			if (c->c_ops->unbind != NULL)
				(*c->c_ops->unbind)(c->c_dev, parent, data);
			c->c_bound = false;
		}
	}
}
