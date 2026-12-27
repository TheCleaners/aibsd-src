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

#ifndef _LINUX_DEVICE_BUS_H_
#define _LINUX_DEVICE_BUS_H_

#include <linux/device.h>
#include <linux/notifier.h>

/*
 * Events of a bus's notifier chain; the data is the struct device.
 * Only the auxiliary bus has a chain (linux_auxiliary.c).
 */
#define	BUS_NOTIFY_ADD_DEVICE		0x00000001
#define	BUS_NOTIFY_DEL_DEVICE		0x00000002
#define	BUS_NOTIFY_REMOVED_DEVICE	0x00000003
#define	BUS_NOTIFY_BIND_DRIVER		0x00000004
#define	BUS_NOTIFY_BOUND_DRIVER		0x00000005
#define	BUS_NOTIFY_UNBIND_DRIVER	0x00000006
#define	BUS_NOTIFY_UNBOUND_DRIVER	0x00000007
#define	BUS_NOTIFY_DRIVER_NOT_BOUND	0x00000008

#define	bus_register_notifier		linux_bus_register_notifier
#define	bus_unregister_notifier		linux_bus_unregister_notifier

int	bus_register_notifier(const struct bus_type *,
	    struct notifier_block *);
int	bus_unregister_notifier(const struct bus_type *,
	    struct notifier_block *);

#endif	/* _LINUX_DEVICE_BUS_H_ */
