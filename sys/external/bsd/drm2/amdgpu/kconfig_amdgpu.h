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

#ifndef _AMDGPU_KCONFIG_AMDGPU_H_
#define _AMDGPU_KCONFIG_AMDGPU_H_

/*
 * The Linux configuration amdgpu is built with: its part of Linux's
 * autoconf.h, on top of the DRM core's <linux/kconfig_netbsd.h>.
 * Included into every amdgpu source and read by the Kbuild reader
 * (tools/import/nbimport/kbuild.py), which evaluates amdgpu's Kbuild
 * makefiles with it to choose the sources.  Off is undefined, never 0.
 */

#define	CONFIG_DRM_AMDGPU			1

/*
 * Display Core: the display driver for every GPU since GCN 1.2
 * (DCE 10 on); without it only virtual displays work.
 */
#define	CONFIG_DRM_AMD_DC			1

/*
 * DC's bandwidth and mode calculations (DML) are floating-point code,
 * compiled with FPU flags and run between kernel_fpu_begin/end; Linux
 * enables it on x86 and arm64.  The DCN display engines (Raven, 2018,
 * and later) need it.
 */
#if defined(__x86_64__) || defined(__i386__) || defined(__aarch64__)
#define	CONFIG_DRM_AMD_DC_FP			1
#endif

/*
 * ACPI, for amdgpu only: the VBIOS of APUs from the VFCT table (they
 * have no PCI ROM), and of discrete GPUs in hybrid laptops from ATRM;
 * the ATIF/ATCS methods for power and backlight.  No DRM header changes
 * layout with it, so the other drivers can stay without.
 */
#if defined(__x86_64__) || defined(__i386__) || defined(__aarch64__)
#define	CONFIG_ACPI				1
#endif

/*
 * amdkfd, the compute interface: /dev/kfd, which AMD's ROCm runtime
 * uses.  For 64-bit kernels only, as in Linux's Kconfig.
 */
#if defined(__x86_64__) || defined(__aarch64__)
#define	CONFIG_HSA_AMD				1
#endif

/*
 * Buffers on a process's memory, for Vulkan, OpenCL and ROCm
 * (uvm_mirror(9)).  Linux selects the others with the first.
 */
#define	CONFIG_DRM_AMDGPU_USERPTR		1
#define	CONFIG_HMM_MIRROR			1
#define	CONFIG_MMU_NOTIFIER			1

/*
 * Not (yet):
 *  - CONFIG_HSA_AMD_SVM: shared virtual memory, which needs memory of
 *    the device with struct pages (Linux's DEVICE_PRIVATE);
 *  - CONFIG_HSA_AMD_P2P: GPUs reaching each other's memory over PCIe;
 *  - CONFIG_DRM_AMDGPU_SI, _CIK: GCN 1.0/1.1 (2012-13), which Linux
 *    also drives with radeon by default;
 *  - CONFIG_DRM_AMD_ACP, CONFIG_DRM_AMD_ISP: audio coprocessor, camera
 *    image processor (APUs);
 *  - CONFIG_VGA_SWITCHEROO: ATPX, GPU switching on hybrid laptops.
 */

#endif	/* _AMDGPU_KCONFIG_AMDGPU_H_ */
