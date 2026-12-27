/*	$NetBSD: vgaarb.h,v 1.4 2021/12/19 09:47:10 riastradh Exp $	*/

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

#ifndef _LINUX_VGAARB_H_
#define _LINUX_VGAARB_H_

#include <sys/types.h>
#include <sys/errno.h>
#include <sys/stdbool.h>

struct pci_dev;

/*
 * The VGA arbiter shares the legacy VGA ranges among several VGA
 * devices.  Not provided: NetBSD's console owns VGA, and no device is
 * the arbiter's default.
 */
#define	VGA_RSRC_NONE		0x00
#define	VGA_RSRC_LEGACY_IO	0x01
#define	VGA_RSRC_LEGACY_MEM	0x02
#define	VGA_RSRC_LEGACY_MASK	(VGA_RSRC_LEGACY_IO | VGA_RSRC_LEGACY_MEM)
#define	VGA_RSRC_NORMAL_IO	0x04
#define	VGA_RSRC_NORMAL_MEM	0x08

static inline int
vga_client_register(struct pci_dev *pdev __unused,
    unsigned int (*set_decode)(struct pci_dev *, bool) __unused)
{
	return 0;
}

static inline void
vga_client_unregister(struct pci_dev *pdev __unused)
{
}

static inline struct pci_dev *
vga_default_device(void)
{
	return NULL;
}

static inline int
vga_remove_vgacon(struct pci_dev *pdev)
{
	return 0;
}

/*
 * Locking the legacy VGA resources (I/O ports, the 0xa0000 window)
 * against other VGA devices: NetBSD has no VGA arbiter, so there is
 * nothing to take.
 */
static inline int
vga_get_interruptible(struct pci_dev *pdev __unused, unsigned int rsrc __unused)
{
	return 0;
}

static inline int
vga_get_uninterruptible(struct pci_dev *pdev __unused,
    unsigned int rsrc __unused)
{
	return 0;
}

static inline void
vga_put(struct pci_dev *pdev __unused, unsigned int rsrc __unused)
{
}

/*
 * Tell the arbiter which legacy ranges the card still decodes.  There
 * is no arbiter here: nothing switches other cards' decoding off, so
 * there is nobody to tell.
 */
static inline void
vga_set_legacy_decoding(struct pci_dev *pdev __unused,
    unsigned int decodes __unused)
{
}

#endif  /* _LINUX_VGAARB_H_ */
