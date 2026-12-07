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
 * The component framework (linux_component.c): an aggregate comes up
 * once all its parts are present, binds them in its match's order,
 * goes down when a part goes and up again when it comes back.
 */

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/component.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/platform_device.h>
#include <linux/static_init_netbsd.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static struct platform_device *part[2];
static int agg_binds, agg_unbinds, order[4], norder;
static int part_binds, part_unbinds;

static int
part_bind(struct device *dev, struct device *master, void *data)
{
	part_binds++;
	if (norder < (int)__arraycount(order))
		order[norder++] = dev == &part[0]->dev ? 0 : 1;
	return data == &agg_binds ? 0 : -EINVAL;
}

static void
part_unbind(struct device *dev, struct device *master, void *data)
{
	part_unbinds++;
}

static const struct component_ops part_ops = {
	.bind = part_bind,
	.unbind = part_unbind,
};

static int
agg_bind(struct device *dev)
{
	agg_binds++;
	return component_bind_all(dev, &agg_binds);
}

static void
agg_unbind(struct device *dev)
{
	agg_unbinds++;
	component_unbind_all(dev, &agg_binds);
}

static const struct component_master_ops agg_ops = {
	.bind = agg_bind,
	.unbind = agg_unbind,
};

const char *
drm_linux_test_component_aggregate(void)
{
	struct platform_device *agg;
	struct component_match *match = NULL;
	int i;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();
	agg_binds = agg_unbinds = norder = part_binds = part_unbinds = 0;

	agg = platform_device_register_data(NULL, "test-agg",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(agg));
	for (i = 0; i < 2; i++) {
		part[i] = platform_device_register_data(NULL, "test-part",
		    i, NULL, 0);
		CHECK(!IS_ERR(part[i]));
	}

	/* Match part 1 before part 0; part 0 is there already.  */
	component_match_add(&agg->dev, &match, component_compare_dev,
	    &part[1]->dev);
	component_match_add(&agg->dev, &match, component_compare_dev,
	    &part[0]->dev);
	CHECK(!IS_ERR_OR_NULL(match));
	CHECK(component_add(&part[0]->dev, &part_ops) == 0);
	CHECK(component_master_add_with_match(&agg->dev, &agg_ops,
	    match) == 0);
	CHECK(agg_binds == 0);		/* part 1 missing */

	/* The last part: the aggregate binds both, in match order.  */
	CHECK(component_add(&part[1]->dev, &part_ops) == 0);
	CHECK(agg_binds == 1 && part_binds == 2);
	CHECK(norder == 2 && order[0] == 1 && order[1] == 0);

	/* A part goes: the aggregate is unbound; back: bound again.  */
	component_del(&part[0]->dev, &part_ops);
	CHECK(agg_unbinds == 1 && part_unbinds == 2);
	CHECK(component_add(&part[0]->dev, &part_ops) == 0);
	CHECK(agg_binds == 2 && part_binds == 4);

	/* The aggregate goes: unbound, its parts left as components.  */
	component_master_del(&agg->dev, &agg_ops);
	CHECK(agg_unbinds == 2 && part_unbinds == 4);
	component_del(&part[0]->dev, &part_ops);
	component_del(&part[1]->dev, &part_ops);
	CHECK(agg_unbinds == 2);

	for (i = 0; i < 2; i++)
		platform_device_unregister(part[i]);
	platform_device_unregister(agg);	/* frees the match (devres) */
	return NULL;
}
