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

#ifndef _RADEON_KCONFIG_RADEON_H_
#define _RADEON_KCONFIG_RADEON_H_

/*
 * The Linux configuration radeon is built with: its part of Linux's
 * autoconf.h, on top of the DRM core's <linux/kconfig_netbsd.h>.
 * Included into every radeon source and read by kbuild2netbsd, which
 * evaluates radeon's Makefile with it to choose the sources.  Off is
 * undefined, never 0.
 */

#define	CONFIG_DRM_RADEON			1

/*
 * Not (yet):
 *  - CONFIG_AGP: AGP cards (R100 to R500, 2000-2006) run as PCI cards
 *    without it; the compat layer has no AGP backend;
 *  - CONFIG_MMU_NOTIFIER: buffers on user memory (radeon_mn.c; core
 *    change 3);
 *  - CONFIG_VGA_SWITCHEROO, CONFIG_ACPI (core header): hybrid-graphics
 *    switching (ATPX) and ACPI methods on laptops.
 */

#endif	/* _RADEON_KCONFIG_RADEON_H_ */
