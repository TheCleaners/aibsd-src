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

#ifndef _LINUX_COMPONENT_H_
#define _LINUX_COMPONENT_H_

/*
 * The component framework: a device made of several (a display
 * controller and its outputs, each a device with a driver of its own)
 * comes up when all of its parts have appeared.  The aggregate's
 * driver lists the parts it needs (a match); each part's driver adds
 * itself as a component.  Once every part is present, the aggregate's
 * bind runs and binds the parts in the match's order
 * (component_bind_all).  When a part or the aggregate goes, the
 * aggregate is unbound first.
 */

#include <linux/device_netbsd.h>

struct device;
struct component_match;

struct component_ops {
	int	(*bind)(struct device *, struct device *, void *);
	void	(*unbind)(struct device *, struct device *, void *);
};

struct component_master_ops {
	int	(*bind)(struct device *);
	void	(*unbind)(struct device *);
};

#define	component_add			linux_component_add
#define	component_add_typed		linux_component_add_typed
#define	component_match_add_typed	linux_component_match_add_typed
#define	component_del			linux_component_del
#define	component_master_add_with_match	linux_component_master_add_with_match
#define	component_master_del		linux_component_master_del
#define	component_match_add_release	linux_component_match_add_release
#define	component_bind_all		linux_component_bind_all
#define	component_unbind_all		linux_component_unbind_all
#define	component_compare_dev		linux_component_compare_dev
#define	component_compare_of		linux_component_compare_of
#define	component_release_of		linux_component_release_of

int	component_add(struct device *, const struct component_ops *);
int	component_add_typed(struct device *, const struct component_ops *,
	    int);
void	component_match_add_typed(struct device *, struct component_match **,
	    int (*)(struct device *, int, void *), void *);
void	component_del(struct device *, const struct component_ops *);
int	component_master_add_with_match(struct device *,
	    const struct component_master_ops *, struct component_match *);
void	component_master_del(struct device *,
	    const struct component_master_ops *);
void	component_match_add_release(struct device *,
	    struct component_match **, void (*)(struct device *, void *),
	    int (*)(struct device *, void *), void *);
int	component_bind_all(struct device *, void *);
void	component_unbind_all(struct device *, void *);

int	component_compare_dev(struct device *, void *);
int	component_compare_of(struct device *, void *);
void	component_release_of(struct device *, void *);

static inline void
component_match_add(struct device *parent, struct component_match **matchp,
    int (*compare)(struct device *, void *), void *data)
{
	component_match_add_release(parent, matchp, NULL, compare, data);
}

#endif	/* _LINUX_COMPONENT_H_ */
