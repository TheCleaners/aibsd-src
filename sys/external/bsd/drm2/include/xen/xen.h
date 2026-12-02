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

#ifndef _LINUX_XEN_XEN_H_
#define _LINUX_XEN_XEN_H_

#include <sys/stdbool.h>

/*
 * In a kernel compile directory, -I. comes before our include paths
 * and ./xen is NetBSD's Xen headers (config links it for kernels that
 * can run under Xen), so <xen/xen.h> would find NetBSD's.  DRM files
 * there get this header force-included (files.drmkms), and NetBSD's
 * <xen/xen.h> is skipped by its guard: only XENPV kernels, which do
 * not build DRM, need it from machine headers.
 */
#ifndef XENPV
#define	_XEN_H
#endif

/*
 * Which Xen domain the kernel runs in: Linux's <xen/xen.h>, which
 * shadows NetBSD's within DRM sources.  amdgpu asks whether it is the
 * initial domain (dom0), where GPU passthrough to guests needs care.
 * Not answered yet: a module cannot tell a Xen dom0 kernel from any
 * other, so this is never dom0.
 */
static inline bool
xen_initial_domain(void)
{
	return false;
}

static inline bool
xen_domain(void)
{
	return false;
}

static inline bool
xen_pv_domain(void)
{
	return false;
}

#endif	/* _LINUX_XEN_XEN_H_ */
