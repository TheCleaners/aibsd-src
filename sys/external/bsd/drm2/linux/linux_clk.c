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
 * Linux's clock and reset-control APIs over NetBSD's clocks (dev/clk)
 * and FDT resets, for the drivers of device-tree devices: a device's
 * clocks and resets are those its FDT node names.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>

#include <dev/clk/clk.h>
#include <dev/fdt/fdtvar.h>

#include <linux/clk.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/of.h>
#include <linux/reset.h>

/* Below, the plain names are NetBSD's; the Linux API is linux_*.  */
#undef	devm_clk_get
#undef	devm_clk_get_optional
#undef	clk_prepare_enable
#undef	clk_disable_unprepare
#undef	clk_get_rate
#undef	clk_set_rate
#undef	clk_round_rate
#undef	clk_set_min_rate
#undef	clk_get_parent

/*
 * The clock id names (or the first, if id is NULL); NULL if the node
 * names none, ERR_PTR(-EPROBE_DEFER) if its controller has not come
 * yet.
 */
static struct clk *
linux_clk_lookup(struct device *dev, const char *id)
{
	struct clk *clk;
	int phandle, len;

	if (dev->of_node == NULL)
		return NULL;
	phandle = dev->of_node->phandle;
	if (fdtbus_get_prop(phandle, "clocks", &len) == NULL || len == 0)
		return NULL;
	if (id != NULL) {
		if (of_property_match_string(dev->of_node, "clock-names",
			id) < 0)
			return NULL;
		clk = fdtbus_clock_get(phandle, id);
	} else {
		clk = fdtbus_clock_get_index(phandle, 0);
	}
	return clk != NULL ? clk : ERR_PTR(-EPROBE_DEFER);
}

struct clk *
linux_devm_clk_get(struct device *dev, const char *id)
{
	struct clk *clk = linux_clk_lookup(dev, id);

	return clk != NULL ? clk : ERR_PTR(-ENOENT);
}

struct clk *
linux_devm_clk_get_optional(struct device *dev, const char *id)
{
	return linux_clk_lookup(dev, id);
}

int
linux_clk_prepare_enable(struct clk *clk)
{
	if (clk == NULL)
		return 0;
	return -clk_enable(clk);
}

void
linux_clk_disable_unprepare(struct clk *clk)
{
	if (clk != NULL)
		(void)clk_disable(clk);
}

unsigned long
linux_clk_get_rate(struct clk *clk)
{
	if (clk == NULL)
		return 0;
	return clk_get_rate(clk);
}

int
linux_clk_set_rate(struct clk *clk, unsigned long rate)
{
	if (clk == NULL)
		return 0;
	if (rate > UINT_MAX)
		return -EINVAL;
	return -clk_set_rate(clk, rate);
}

long
linux_clk_round_rate(struct clk *clk, unsigned long rate)
{
	if (clk == NULL)
		return 0;
	if (rate > UINT_MAX)
		rate = UINT_MAX;
	return clk_round_rate(clk, rate);
}

/*
 * A floor on the rate.  NetBSD's clocks have no constraints; raising
 * the rate to the floor is what the users here (a core clock fast
 * enough for the display) need.  A floor of zero lifts nothing.
 */
int
linux_clk_set_min_rate(struct clk *clk, unsigned long rate)
{
	if (clk == NULL || rate == 0)
		return 0;
	if (linux_clk_get_rate(clk) >= rate)
		return 0;
	return linux_clk_set_rate(clk, rate);
}

struct clk *
linux_clk_get_parent(struct clk *clk)
{
	if (clk == NULL)
		return NULL;
	return clk_get_parent(clk);
}

/* Resets.  */

/*
 * The reset id names (or the first, if id is NULL), released with the
 * device's managed resources; NULL if the node names none,
 * ERR_PTR(-EPROBE_DEFER) if its controller has not come yet.
 */
static void
linux_reset_devm_put(void *cookie)
{
	fdtbus_reset_put(cookie);
}

static struct reset_control *
linux_reset_lookup(struct device *dev, const char *id)
{
	struct fdtbus_reset *rst;
	int phandle, len, error;

	if (dev->of_node == NULL)
		return NULL;
	phandle = dev->of_node->phandle;
	if (fdtbus_get_prop(phandle, "resets", &len) == NULL || len == 0)
		return NULL;
	if (id != NULL) {
		if (of_property_match_string(dev->of_node, "reset-names",
			id) < 0)
			return NULL;
		rst = fdtbus_reset_get(phandle, id);
	} else {
		rst = fdtbus_reset_get_index(phandle, 0);
	}
	if (rst == NULL)
		return ERR_PTR(-EPROBE_DEFER);
	if ((error = devm_add_action_or_reset(dev, linux_reset_devm_put,
		    rst)) != 0)
		return ERR_PTR(error);
	return (struct reset_control *)rst;
}

struct reset_control *
linux_devm_reset_control_get(struct device *dev, const char *id)
{
	struct reset_control *rst = linux_reset_lookup(dev, id);

	return rst != NULL ? rst : ERR_PTR(-ENOENT);
}

struct reset_control *
linux_devm_reset_control_get_optional(struct device *dev, const char *id)
{
	return linux_reset_lookup(dev, id);
}

int
linux_reset_control_assert(struct reset_control *rst)
{
	if (rst == NULL)
		return 0;
	return -fdtbus_reset_assert((struct fdtbus_reset *)rst);
}

int
linux_reset_control_deassert(struct reset_control *rst)
{
	if (rst == NULL)
		return 0;
	return -fdtbus_reset_deassert((struct fdtbus_reset *)rst);
}

/* A pulse: assert, then deassert.  */
int
linux_reset_control_reset(struct reset_control *rst)
{
	int error;

	if ((error = linux_reset_control_assert(rst)) != 0)
		return error;
	return linux_reset_control_deassert(rst);
}
