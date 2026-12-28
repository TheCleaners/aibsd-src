/*	$NetBSD: processor.h,v 1.6 2021/12/19 01:46:08 riastradh Exp $	*/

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

#ifndef _ASM_PROCESSOR_H_
#define _ASM_PROCESSOR_H_

#include <asm/cpufeature.h>
#include <sys/param.h>

#include <sys/lock.h>

#define	cpu_relax()	SPINLOCK_BACKOFF_HOOK

#if defined(__i386__) || defined(__x86_64__)
#include <machine/cpu.h>
#include <x86/specialreg.h>

#include <asm/cpufeature.h>
#include <asm/hypervisor.h>

/*
 * CPU identification, as Linux keeps it: vendor (X86_VENDOR_*), family,
 * model, stepping, and the three packed as x86_vfm (<asm/intel-family.h>).
 * Drivers use it for quirks.  Filled from the boot CPU when the compat
 * layer initializes; all CPUs are taken to be the same.
 */
struct cpuinfo_x86 {
	uint8_t		x86;		/* family */
	uint8_t		x86_vendor;
	uint8_t		x86_model;
	uint8_t		x86_stepping;
	uint32_t	x86_vfm;
	uint16_t	x86_clflush_size;	/* bytes clflush writes back */
	struct {
		uint32_t	apicid;
	}		topo;
};

#define	X86_VENDOR_INTEL	0
#define	X86_VENDOR_CYRIX	1
#define	X86_VENDOR_AMD		2
#define	X86_VENDOR_UMC		3
#define	X86_VENDOR_CENTAUR	5
#define	X86_VENDOR_TRANSMETA	7
#define	X86_VENDOR_NSC		8
#define	X86_VENDOR_HYGON	9
#define	X86_VENDOR_ZHAOXIN	10
#define	X86_VENDOR_VORTEX	11
#define	X86_VENDOR_UNKNOWN	0xff

#define	boot_cpu_data		linux_boot_cpu_data
#define	cpu_data(cpu)		(*((void)(cpu), &linux_boot_cpu_data))

extern struct cpuinfo_x86	linux_boot_cpu_data;

void	linux_x86_init(void);

static inline void
clflushopt(void *p)
{
	/* XXX Test CPUID bit, use CLFLUSHOPT...  */
	asm volatile ("clflush %0" : : "m" (*(const char *)p));
}
#endif

#endif  /* _ASM_PROCESSOR_H_ */
