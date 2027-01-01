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

#ifndef _LINUX_KCONFIG_NETBSD_H_
#define _LINUX_KCONFIG_NETBSD_H_

/*
 * The Linux kernel configuration the DRM core is built with -- what
 * Linux's Kconfig writes into include/generated/autoconf.h.  Included
 * into every DRM source (-include, files.drmkms and the module
 * Makefiles), and read by the Kbuild reader (tools/import/nbimport/
 * kbuild.py) to choose the sources to build, so that the two cannot
 * disagree.
 *
 * As in Linux, an option that is off is not defined at all: never
 * define one as 0, which #ifdef CONFIG_FOO would take as on.
 * IS_ENABLED(CONFIG_FOO) is 1 for options defined as 1 (<linux/kernel.h>).
 *
 * Driver options (amdgpu, i915, ...) are in the drivers' own
 * configuration files.
 */

/* DRM core and helpers */
#define	CONFIG_DRM				1
#define	CONFIG_DRM_BUDDY			1
#define	CONFIG_DRM_CLIENT			1
#define	CONFIG_DRM_CLIENT_LIB			1
#define	CONFIG_DRM_CLIENT_SELECTION		1
#define	CONFIG_DRM_CLIENT_SETUP			1
#define	CONFIG_DRM_CLIENT_DEFAULT_FBDEV		1
#define	CONFIG_DRM_CLIENT_DEFAULT		"fbdev"
#define	CONFIG_DRM_CLIENT_LOG			1	/* drm_console.c */
#define	CONFIG_DRM_DISPLAY_HELPER		1
#define	CONFIG_DRM_DISPLAY_DP_HELPER		1
#define	CONFIG_DRM_DISPLAY_DSC_HELPER		1
#define	CONFIG_DRM_DISPLAY_HDCP_HELPER		1
#define	CONFIG_DRM_DISPLAY_HDMI_HELPER		1
#define	CONFIG_DRM_DISPLAY_HDMI_STATE_HELPER	1
#define	CONFIG_DRM_DISPLAY_HDMI_AUDIO_HELPER	1
#define	CONFIG_DRM_EXEC				1
#define	CONFIG_DRM_FBDEV_EMULATION		1
#define	CONFIG_DRM_FBDEV_OVERALLOC		100
#define	CONFIG_DRM_GEM_DMA_HELPER		1
#define	CONFIG_DRM_GEM_SHMEM_HELPER		1
#define	CONFIG_DRM_GPUVM			1
#define	CONFIG_DRM_KMS_HELPER			1
#define	CONFIG_DRM_MIPI_DSI			1
#define	CONFIG_DRM_PANEL			1
#define	CONFIG_DRM_PANEL_BACKLIGHT_QUIRKS	1
#define	CONFIG_DRM_PANEL_ORIENTATION_QUIRKS	1
#define	CONFIG_DRM_SUBALLOC_HELPER		1
#define	CONFIG_DRM_TTM				1
#define	CONFIG_DRM_TTM_HELPER			1
#define	CONFIG_DRM_VIRTIO_GPU			1
#define	CONFIG_DRM_VIRTIO_GPU_KMS		1

/*
 * The rest of the kernel, as far as DRM asks.  Not CONFIG_ACPI yet,
 * although x86 Linux always has it: it switches on ACPI code (video,
 * backlight) that needs compat work of its own.
 */
#define	CONFIG_FB_DEFERRED_IO			1
#define	CONFIG_PCI				1
#define	CONFIG_PM				1
#define	CONFIG_PM_SLEEP				1
/*
 * Suspend to RAM (S3), which NetBSD's ACPI sleep provides.  Without it
 * amdgpu's suspend callback does nothing while its noirq callback still
 * resets the GPU, under a display that was never shut down.
 */
#define	CONFIG_SUSPEND				1

/*
 * 64-bit kernels.  CONFIG_64BIT: amdgpu maps the CPU-visible part of
 * VRAM once (ioremap_wc) and needs that mapping for PSP memory
 * training and VRAM access through the aperture.  CONFIG_COMPAT:
 * 32-bit processes (COMPAT_NETBSD32), drm_ioc32.c.
 */
#ifdef _LP64
#define	CONFIG_64BIT				1
#define	CONFIG_COMPAT				1
#endif

/* Architecture */
#if defined(__x86_64__)
#define	CONFIG_X86				1
#define	CONFIG_X86_64				1
#define	CONFIG_X86_PAT				1
#elif defined(__i386__)
#define	CONFIG_X86				1
#define	CONFIG_X86_PAT				1
#elif defined(__aarch64__)
#define	CONFIG_ARM64				1
#elif defined(__arm__)
#define	CONFIG_ARM				1
#elif defined(__powerpc__)
#define	CONFIG_PPC				1
#endif

/*
 * The device tree: the Arm kernels have FDT (evbarm), and the drivers
 * of SoC GPUs find their devices, clocks and interrupts in it
 * (<linux/of.h>, linux_of.c).
 */
#if (defined(__aarch64__) || defined(__arm__)) && !defined(_RUMPKERNEL)
#define	CONFIG_OF				1		/* rump: no fdtbus */
#endif

#endif	/* _LINUX_KCONFIG_NETBSD_H_ */
