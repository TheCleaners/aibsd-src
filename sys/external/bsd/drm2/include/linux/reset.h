/*	$NetBSD: reset.h,v 1.1 2018/08/27 06:36:35 riastradh Exp $	*/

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

#ifndef	_LINUX_RESET_H_
#define	_LINUX_RESET_H_

#include <linux/device_netbsd.h>
#include <linux/kconfig_netbsd.h>

struct device;
struct reset_control;

#ifdef CONFIG_OF

/*
 * Linux's reset controls over NetBSD's FDT resets (a device's
 * "resets"/"reset-names").  As on Linux, a NULL control (an optional
 * one that is absent) is valid and does nothing.
 */

#define	devm_reset_control_get			linux_devm_reset_control_get
#define	devm_reset_control_get_exclusive	linux_devm_reset_control_get
#define	devm_reset_control_get_optional_exclusive \
	linux_devm_reset_control_get_optional
#define	devm_reset_control_get_optional		linux_devm_reset_control_get_optional
#define	reset_control_assert			linux_reset_control_assert
#define	reset_control_deassert			linux_reset_control_deassert
#define	reset_control_reset			linux_reset_control_reset

struct reset_control *devm_reset_control_get(struct device *, const char *);
struct reset_control *devm_reset_control_get_optional(struct device *,
	    const char *);
int	reset_control_assert(struct reset_control *);
int	reset_control_deassert(struct reset_control *);
int	reset_control_reset(struct reset_control *);

#endif	/* CONFIG_OF */

#endif	/* _LINUX_RESET_H_ */
