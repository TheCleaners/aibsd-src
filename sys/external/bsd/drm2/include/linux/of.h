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

#ifndef	_LINUX_OF_H_
#define	_LINUX_OF_H_

#include <linux/device_netbsd.h>
#include <sys/errno.h>
#include <sys/null.h>
#include <sys/stdbool.h>
#include <sys/types.h>

#include <linux/property.h>

#include <linux/cleanup.h>

/*
 * Linux's device-tree API.  CONFIG_OF is not set: DRM drivers here
 * attach through NetBSD autoconf (and NetBSD's own FDT code on arm),
 * so lookups find nothing.
 */

struct device_node;

/* A graph endpoint (port and endpoint number).  No device tree here.  */
struct of_endpoint {
	unsigned int			port;
	unsigned int			id;
	const struct device_node	*local_node;
};
struct property;

static inline struct device_node *
of_node_get(struct device_node *np)
{
	return np;
}

static inline void
of_node_put(struct device_node *np)
{
	(void)np;
}

DEFINE_FREE(device_node, struct device_node *, if (_T) of_node_put(_T))

static inline bool
of_device_is_available(const struct device_node *np)
{
	(void)np;
	return false;
}

static inline bool
of_property_present(const struct device_node *np, const char *name)
{
	(void)np;
	(void)name;
	return false;
}

static inline bool
of_property_read_bool(const struct device_node *np, const char *name)
{
	(void)np;
	(void)name;
	return false;
}

static inline int
of_property_read_u32(const struct device_node *np, const char *name,
    uint32_t *valuep)
{
	(void)np;
	(void)name;
	(void)valuep;
	return -ENOSYS;
}

static inline int
of_property_read_string(const struct device_node *np, const char *name,
    const char **valuep)
{
	(void)np;
	(void)name;
	(void)valuep;
	return -ENOSYS;
}

#define	for_each_child_of_node(parent, child)				      \
	for ((child) = NULL; (child) != NULL; )
#define	for_each_available_child_of_node(parent, child)			      \
	for_each_child_of_node(parent, child)

#endif	/* _LINUX_OF_H_ */
