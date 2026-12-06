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

#ifndef _LINUX_FPU_H_
#define _LINUX_FPU_H_

#include <linux/preempt.h>
#include <linux/percpu.h>
#include <sys/stdbool.h>

#if defined(__i386__) || defined(__x86_64__)
#include <x86/fpu.h>

/*
 * Floating point in the kernel: code compiled with FPU flags (DC's mode
 * calculations) runs between kernel_fpu_begin and kernel_fpu_end, which
 * save the user's FPU state and keep the thread on its CPU.  Not
 * nestable, as in Linux; callers count nesting themselves.  NetBSD's
 * fpu_kern_enter also raises to IPL_VM, so no sleeping in between --
 * Linux forbids it too (preemption is off).
 */
static inline bool
kernel_fpu_available(void)
{
	return true;
}

static inline void
kernel_fpu_begin(void)
{
	fpu_kern_enter();
}

static inline void
kernel_fpu_end(void)
{
	fpu_kern_leave();
}
#elif defined(__aarch64__)
#include <arm/fpu.h>

/*
 * The same on aarch64, where Linux's kernel_fpu_begin is
 * kernel_neon_begin: fpu_kern_enter saves the user's FP/SIMD state,
 * raises to IPL_VM and enables the unit (CPACR_EL1.FPEN) until
 * fpu_kern_leave.
 */
static inline bool
kernel_fpu_available(void)
{
	return true;
}

static inline void
kernel_fpu_begin(void)
{
	fpu_kern_enter();
}

static inline void
kernel_fpu_end(void)
{
	fpu_kern_leave();
}
#endif

#endif	/* _LINUX_FPU_H_ */
