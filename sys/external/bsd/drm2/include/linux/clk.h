/*	$NetBSD: clk.h,v 1.3 2018/08/27 07:57:22 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_CLK_H_
#define	_LINUX_CLK_H_

#include <linux/kconfig_netbsd.h>

#include <linux/device_netbsd.h>

struct device;

#ifdef CONFIG_OF

/*
 * Linux's clock API over NetBSD's clocks (the same struct clk, found
 * through the device's FDT node).  As on Linux, a NULL clock (an
 * optional one that is absent) is valid and does nothing.  Preparing
 * is enabling's sleepable half; here enabling may sleep already.
 */

#include <dev/clk/clk.h>

#define	devm_clk_get		linux_devm_clk_get
#define	devm_clk_get_optional	linux_devm_clk_get_optional
#define	clk_prepare		linux_clk_prepare
#define	clk_unprepare		linux_clk_unprepare
#define	clk_prepare_enable	linux_clk_prepare_enable
#define	clk_disable_unprepare	linux_clk_disable_unprepare
#define	clk_get_rate		linux_clk_get_rate
#define	clk_set_rate		linux_clk_set_rate
#define	clk_round_rate		linux_clk_round_rate
#define	clk_set_min_rate	linux_clk_set_min_rate
#define	clk_get_parent		linux_clk_get_parent

struct clk	*devm_clk_get(struct device *, const char *);
struct clk	*devm_clk_get_optional(struct device *, const char *);
int		clk_prepare_enable(struct clk *);
void		clk_disable_unprepare(struct clk *);
unsigned long	clk_get_rate(struct clk *);
int		clk_set_rate(struct clk *, unsigned long);
long		clk_round_rate(struct clk *, unsigned long);
int		clk_set_min_rate(struct clk *, unsigned long);
struct clk	*clk_get_parent(struct clk *);

static inline int
clk_prepare(struct clk *clk)
{
	return 0;
}

static inline void
clk_unprepare(struct clk *clk)
{
}

#else	/* !CONFIG_OF */

struct clk;

/* No clocks without a device tree, so no struct clk: never called.  */
static inline unsigned
clk_get_rate(struct clk *clk)
{
	panic("unreachable");
}

static inline int
clk_set_rate(struct clk *clk, unsigned long rate)
{
	panic("unreachable");
}

static inline long
clk_round_rate(struct clk *clk, unsigned long rate)
{
	panic("unreachable");
}

#endif	/* CONFIG_OF */

#endif	/* _LINUX_CLK_H_ */
