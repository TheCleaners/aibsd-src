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

/*
 * x86 CPU identification for Linux code: struct cpuinfo_x86 for the
 * boot CPU (boot_cpu_data, cpu_data) and x86_match_cpu, which drivers
 * use for CPU-specific quirks.  See <asm/processor.h>,
 * <asm/cpu_device_id.h>.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>

#if defined(__i386__) || defined(__x86_64__)

#include <machine/cpu.h>
#include <machine/cpufunc.h>
#include <x86/cputypes.h>
#include <x86/cpuvar.h>
#include <x86/specialreg.h>

#include <asm/cpu_device_id.h>
#include <asm/intel-family.h>
#include <asm/processor.h>

struct cpuinfo_x86 linux_boot_cpu_data;

static uint8_t
linux_x86_vendor(int vendor)
{

	switch (vendor) {
	case CPUVENDOR_INTEL:	return X86_VENDOR_INTEL;
	case CPUVENDOR_AMD:	return X86_VENDOR_AMD;
#ifdef CPUVENDOR_HYGON
	case CPUVENDOR_HYGON:	return X86_VENDOR_HYGON;
#endif
	case CPUVENDOR_CYRIX:	return X86_VENDOR_CYRIX;
	case CPUVENDOR_IDT:	return X86_VENDOR_CENTAUR;
	case CPUVENDOR_TRANSMETA: return X86_VENDOR_TRANSMETA;
	case CPUVENDOR_VORTEX86: return X86_VENDOR_VORTEX;
	default:		return X86_VENDOR_UNKNOWN;
	}
}

void
linux_x86_init(void)
{
	struct cpuinfo_x86 *c = &linux_boot_cpu_data;
	const uint32_t sig = cpu_info_primary.ci_signature;

	c->x86_vendor = linux_x86_vendor(cpu_vendor);
	c->x86 = CPUID_TO_FAMILY(sig);
	c->x86_model = CPUID_TO_MODEL(sig);
	c->x86_stepping = CPUID_TO_STEPPING(sig);
	c->x86_vfm = VFM_MAKE(c->x86_vendor, c->x86, c->x86_model);
	c->x86_clflush_size = cpu_info_primary.ci_cflush_lsize;
	c->topo.apicid = cpu_info_primary.ci_cpuid;
}

/*
 * The first entry of the table that matches the boot CPU, or NULL.
 * Fields left at their "any" value match every CPU; steppings is a
 * mask of the steppings that match.
 */
const struct x86_cpu_id *
x86_match_cpu(const struct x86_cpu_id *m)
{
	const struct cpuinfo_x86 *c = &linux_boot_cpu_data;

	for (; m->flags & X86_CPU_ID_FLAG_ENTRY_VALID; m++) {
		if (m->vendor != X86_VENDOR_ANY && m->vendor != c->x86_vendor)
			continue;
		if (m->family != X86_FAMILY_ANY && m->family != c->x86)
			continue;
		if (m->model != X86_MODEL_ANY && m->model != c->x86_model)
			continue;
		if (m->steppings != X86_STEPPING_ANY &&
		    !(m->steppings & (1U << c->x86_stepping)))
			continue;
		if (m->feature != X86_FEATURE_ANY)
			continue;	/* CPU features: not supported */
		return m;
	}
	return NULL;
}

#endif	/* __i386__ || __x86_64__ */
