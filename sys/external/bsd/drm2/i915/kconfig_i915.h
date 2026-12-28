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


#ifndef _I915_KCONFIG_I915_H_
#define _I915_KCONFIG_I915_H_

/*
 * The Linux configuration i915 is built with: its part of Linux's
 * autoconf.h, on top of the DRM core's <linux/kconfig_netbsd.h>.
 * Included into every i915 source and read by the Kbuild reader
 * (tools/import/nbimport/kbuild.py), which evaluates i915's Makefile
 * with it to choose the sources.  Off is undefined, never 0.
 */

#define	CONFIG_DRM_I915				1
#define	CONFIG_DRM_I915_FORCE_PROBE		""

/* Kconfig.profile's defaults.  */
#define	CONFIG_DRM_I915_REQUEST_TIMEOUT		20000	/* ms */
#define	CONFIG_DRM_I915_FENCE_TIMEOUT		10000	/* ms */
#define	CONFIG_DRM_I915_USERFAULT_AUTOSUSPEND	250	/* ms */
#define	CONFIG_DRM_I915_HEARTBEAT_INTERVAL	2500	/* ms */
#define	CONFIG_DRM_I915_PREEMPT_TIMEOUT		640	/* ms */
#define	CONFIG_DRM_I915_PREEMPT_TIMEOUT_COMPUTE	7500	/* ms */
#define	CONFIG_DRM_I915_MAX_REQUEST_BUSYWAIT	8000	/* ns */
#define	CONFIG_DRM_I915_STOP_TIMEOUT		100	/* ms */
#define	CONFIG_DRM_I915_TIMESLICE_DURATION	1	/* ms */

/*
 * All of i915's tracepoints, the low-level ones too: they do nothing
 * here (<linux/tracepoint.h>), and the GPL-free build supplies all of
 * them the same way (i915_trace_nogpl.h).
 */
#define	CONFIG_DRM_I915_LOW_LEVEL_TRACEPOINTS	1

/*
 * ACPI: the OpRegion (the video BIOS tables, backlight and lid
 * requests of laptops) and the _DSM methods.
 */
#define	CONFIG_ACPI				1

/* Buffers on a process's memory, for Vulkan and OpenCL.  */
#define	CONFIG_MMU_NOTIFIER			1

#endif	/* _I915_KCONFIG_I915_H_ */
