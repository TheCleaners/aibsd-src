/*	$NetBSD: agp_backend.h,v 1.3 2021/12/19 01:49:28 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_AGP_BACKEND_H_
#define _LINUX_AGP_BACKEND_H_

/*
 * Linux's AGP backend interface: its types only.  Drivers are built
 * without CONFIG_AGP (no backend joins Linux drivers to agp(4) yet), so
 * their AGP code, all under IS_ENABLED(CONFIG_AGP), is left out and an
 * AGP graphics card runs as a PCI card, as on Linux without AGP.  The
 * types stay because drivers embed them in their own structures.
 */

#include <linux/types.h>

struct agp_bridge_data;
struct agp_memory;
struct pci_dev;
struct vm_operations_struct;

enum chipset_type {
	NOT_SUPPORTED,
	SUPPORTED,
};

struct agp_version {
	u16	major;
	u16	minor;
};

struct agp_kern_info {
	struct agp_version	version;
	struct pci_dev		*device;
	enum chipset_type	chipset;
	unsigned long		mode;
	unsigned long		aper_base;
	size_t			aper_size;
	int			max_memory;	/* pages */
	int			current_memory;
	bool			cant_use_aperture;
	unsigned long		page_mask;
	const struct vm_operations_struct *vm_ops;
};

/* Memory types of the user-space AGP interface, used by intel-gtt.  */
#define	AGP_USER_TYPES		(1 << 16)
#define	AGP_USER_MEMORY		(AGP_USER_TYPES)
#define	AGP_USER_CACHED_MEMORY	(AGP_USER_TYPES + 1)

#endif  /* _LINUX_AGP_BACKEND_H_ */
