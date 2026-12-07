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

#ifndef _LINUX_CLK_PROVIDER_H_
#define _LINUX_CLK_PROVIDER_H_

/*
 * Clock providers written against Linux's common clock framework.
 * Registering one is not supported (devm_clk_hw_register fails with
 * -EOPNOTSUPP): the only user is vc4's DSI, which no supported board
 * has.  NetBSD's own providers (dev/clk) serve the device tree.
 */

#include <sys/errno.h>

#include <linux/clk.h>
#include <linux/device_netbsd.h>
#include <linux/of.h>

struct clk;
struct clk_hw;
struct device;
struct of_phandle_args;

struct clk_ops;

struct clk_init_data {
	const char		*name;
	const struct clk_ops	*ops;
	const char * const	*parent_names;
	const void		*parent_data;
	const struct clk_hw	**parent_hws;
	unsigned		num_parents;
	unsigned long		flags;
};

struct clk_hw {
	struct clk		*clk;
	const struct clk_init_data *init;
};

struct clk_hw_onecell_data {
	unsigned int		num;
	struct clk_hw		*hws[];
};

struct clk_fixed_factor {
	struct clk_hw		hw;
	unsigned int		mult;
	unsigned int		div;
	unsigned long		flags;
};

struct clk_ops {
	int	(*enable)(struct clk_hw *);
	void	(*disable)(struct clk_hw *);
	unsigned long (*recalc_rate)(struct clk_hw *, unsigned long);
};

extern const struct clk_ops clk_fixed_factor_ops;

static inline int
devm_clk_hw_register(struct device *dev, struct clk_hw *hw)
{
	return -EOPNOTSUPP;
}

static inline struct clk_hw *
of_clk_hw_onecell_get(struct of_phandle_args *spec, void *data)
{
	return NULL;
}

static inline int
of_clk_add_hw_provider(struct device_node *np,
    struct clk_hw *(*get)(struct of_phandle_args *, void *), void *data)
{
	return -EOPNOTSUPP;
}

static inline const char *
__clk_get_name(const struct clk *clk)
{
	return clk != NULL ? clk->name : NULL;
}

#endif	/* _LINUX_CLK_PROVIDER_H_ */
