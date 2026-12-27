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

#ifndef _DRM2_COMPAT_ACPI_ACPI_BUS_H_
#define _DRM2_COMPAT_ACPI_ACPI_BUS_H_

#include <linux/acpi.h>

#ifdef LINUX_ACPI

#include <linux/types.h>

struct notifier_block;

#define	ACPI_ID_LEN		16	/* a _HID or _CID, with its NUL */

typedef char acpi_bus_id[8];
typedef char acpi_device_class[20];

/*
 * An ACPI event as Linux's ACPI drivers broadcast it to the chain of
 * register_acpi_notifier: the class of the driver that saw it (e.g.
 * "video", "ac_adapter"), the notify value, and its datum.
 */
struct acpi_bus_event {
	acpi_device_class	device_class;
	acpi_bus_id		bus_id;
	uint32_t		type;
	uint32_t		data;
};

#define	register_acpi_notifier		linux_register_acpi_notifier
#define	unregister_acpi_notifier	linux_unregister_acpi_notifier
#define	acpi_notifier_call_chain	linux_acpi_notifier_call_chain
#define	acpi_dev_get_first_match_dev	linux_acpi_dev_get_first_match_dev

int	register_acpi_notifier(struct notifier_block *);
int	unregister_acpi_notifier(struct notifier_block *);
int	acpi_notifier_call_chain(const char *, const char *, uint32_t,
	    uint32_t);

struct acpi_device *acpi_dev_get_first_match_dev(const char *, const char *,
	    int64_t);

/* NetBSD's ACPI device nodes live as long as the ACPI driver: no refs.  */
static inline void
acpi_dev_put(struct acpi_device *adev)
{
	(void)adev;
}

static inline acpi_handle
acpi_device_handle(struct acpi_device *adev)
{
	return adev == NULL ? NULL :
	    ((struct acpi_devnode *)adev)->ad_handle;
}

#define	acpi_find_child_device		linux_acpi_find_child_device
#define	acpi_dev_get_resources		linux_acpi_dev_get_resources

struct acpi_resource;
struct fwnode_handle;
struct list_head;

struct acpi_device *acpi_find_child_device(struct acpi_device *, uint64_t,
    bool);
int	acpi_dev_get_resources(struct acpi_device *, struct list_head *,
	    int (*)(struct acpi_resource *, void *), void *);

/* acpi_dev_get_resources puts nothing on the list: nothing to free.  */
static inline void
acpi_dev_free_resource_list(struct list_head *list)
{
	(void)list;
}

/* ACPI nodes have no firmware-node handles (<linux/property.h>).  */
static inline struct fwnode_handle *
acpi_fwnode_handle(struct acpi_device *adev)
{
	(void)adev;
	return NULL;
}

#endif	/* LINUX_ACPI */

#endif	/* _DRM2_COMPAT_ACPI_ACPI_BUS_H_ */
