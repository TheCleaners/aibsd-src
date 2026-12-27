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

#ifndef _INCLUDE_LINUX_PINCTRL_MACHINE_H_
#define _INCLUDE_LINUX_PINCTRL_MACHINE_H_

/*
 * Pin control maps: board code's table of which function a
 * controller's pins take for a device.  There is no pin control for
 * Linux drivers here: a map cannot be registered.
 */

#include <linux/errno.h>

struct pinctrl_map {
	const char	*devname;	/* Linux: dev_name */
	const char	*name;		/* the state */
	const char	*ctrl_dev_name;
	const char	*group;
	const char	*function;
};

#define	PINCTRL_STATE_DEFAULT	"default"

#define	PIN_MAP_MUX_GROUP(dev, state, pinctrl, grp, func)		      \
	{								      \
		.devname = (dev),					      \
		.name = (state),					      \
		.ctrl_dev_name = (pinctrl),				      \
		.group = (grp),						      \
		.function = (func),					      \
	}

static inline int
pinctrl_register_mappings(const struct pinctrl_map *map, unsigned int n)
{
	(void)map;
	(void)n;
	return -ENODEV;
}

static inline void
pinctrl_unregister_mappings(const struct pinctrl_map *map)
{
	(void)map;
}

#endif	/* _INCLUDE_LINUX_PINCTRL_MACHINE_H_ */
