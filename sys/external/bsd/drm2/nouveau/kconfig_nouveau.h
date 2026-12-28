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

#ifndef _NOUVEAU_KCONFIG_NOUVEAU_H_
#define _NOUVEAU_KCONFIG_NOUVEAU_H_

/*
 * The Linux configuration nouveau is built with: its part of Linux's
 * autoconf.h, on top of the DRM core's <linux/kconfig_netbsd.h>.
 * Included into every nouveau source and read by the Kbuild reader
 * (tools/import/nbimport/kbuild.py), which evaluates nouveau's Kbuild
 * with it to choose the sources.  Off is undefined, never 0.
 */

#define	CONFIG_DRM_NOUVEAU			1
#define	CONFIG_DRM_NOUVEAU_BACKLIGHT		1

/* Temperature, fan, voltage and power, in envsys(4). */
#define	CONFIG_HWMON				1

/* Message levels: compiled in up to info (5), shown from warn (3).  */
#define	CONFIG_NOUVEAU_DEBUG			5
#define	CONFIG_NOUVEAU_DEBUG_DEFAULT		3

/*
 * Not (yet):
 *  - CONFIG_DRM_NOUVEAU_SVM: shared virtual memory (needs HMM, core
 *    change 3);
 *  - CONFIG_DRM_NOUVEAU_CH7006, _SIL164: the NV04-era TV and TMDS
 *    encoder chips, separate Linux modules;
 *  - CONFIG_NOUVEAU_PLATFORM_DRIVER: Tegra's integrated GPUs (FDT);
 *  - CONFIG_ACPI (core header): Optimus/_DSM methods on laptops;
 *  - CONFIG_LEDS_CLASS: the logo LED on some boards.
 */

#endif	/* _NOUVEAU_KCONFIG_NOUVEAU_H_ */
