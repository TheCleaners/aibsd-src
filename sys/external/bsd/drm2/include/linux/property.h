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

#ifndef	_LINUX_PROPERTY_H_
#define	_LINUX_PROPERTY_H_

#include <linux/device_netbsd.h>
#include <sys/errno.h>
#include <sys/null.h>
#include <sys/stdbool.h>

#include <linux/err.h>

/*
 * Firmware nodes (device tree or ACPI _DSD properties).  Not wired to
 * NetBSD's ACPI or FDT yet: nothing has properties or references.
 */
struct device;
struct fwnode_operations;

/* Linux's layout; nothing creates firmware nodes yet.  */
struct fwnode_handle {
	struct fwnode_handle		*secondary;
	const struct fwnode_operations	*ops;
	struct device			*dev;
	unsigned long			flags;
};

static inline struct fwnode_handle *
dev_fwnode(const struct device *dev)
{
	(void)dev;
	return NULL;
}
struct fwnode_handle;

static inline void
fwnode_handle_put(struct fwnode_handle *fwnode)
{
	(void)fwnode;
}

static inline bool
fwnode_device_is_available(const struct fwnode_handle *fwnode)
{
	(void)fwnode;
	return false;
}

static inline struct fwnode_handle *
fwnode_find_reference(const struct fwnode_handle *fwnode, const char *name,
    unsigned index)
{
	(void)fwnode;
	(void)name;
	(void)index;
	return ERR_PTR(-ENOENT);
}

static inline bool
device_property_present(const struct device *dev, const char *name)
{
	(void)dev;
	(void)name;
	return false;
}

/* Firmware nodes are not counted: none exist (see above).  */
static inline struct fwnode_handle *
fwnode_handle_get(struct fwnode_handle *fwnode)
{
	return fwnode;
}

/* The device's next child node after child (NULL: the first).  */
static inline struct fwnode_handle *
device_get_next_child_node(const struct device *dev,
    struct fwnode_handle *child)
{
	(void)dev;
	(void)child;
	return NULL;
}

#endif	/* _LINUX_PROPERTY_H_ */
