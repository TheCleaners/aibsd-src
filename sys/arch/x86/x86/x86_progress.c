/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Counters of a program's progress on x86: APERF and MPERF, and on AMD the
 * free-running count of completed instructions.  None of them is one of the
 * CPU's performance counters, which stay free for who measures with those.
 *
 * What came from memory takes one of these: the last of the six that newer
 * AMD CPUs have, while tprof(4) uses the first four.
 *
 * XXX Intel CPUs have no such count of instructions: there it would take one
 * XXX of the fixed counters.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/progress.h>
#include <sys/systm.h>

#include <machine/cpufunc.h>
#include <machine/cputypes.h>
#include <machine/cpuvar.h>
#include <machine/specialreg.h>

#define	MSR_PERF_CTL5	0xc001020a
#define	MSR_PERF_CTR5	0xc001020b

/* Lines the L1 data cache got from memory: user and system, enabled. */
#define	EVENT_MEM	(0x44 | 0x48 << 8 | __BITS(17,16) | __BIT(22))

static bool x86_progress_mem __read_mostly;

static void
x86_progress_enable(void)
{

	wrmsr(MSR_HWCR, rdmsr(MSR_HWCR) | HWCR_IRPERFEN);
	if (x86_progress_mem)
		wrmsr(MSR_PERF_CTL5, EVENT_MEM);
}

static void
x86_progress_read(struct progress *pg)
{

	pg->pg_ins = rdmsr(MSR_IRPERF);
	pg->pg_act = rdmsr(MSR_APERF);
	pg->pg_ref = rdmsr(MSR_MPERF);
	pg->pg_mem = x86_progress_mem ? rdmsr(MSR_PERF_CTR5) : 0;
}

static struct progress_ops x86_progress_ops = {
	.po_enable = x86_progress_enable,
	.po_read = x86_progress_read,
};

/*
 * On the boot CPU, once it can take a fault.
 */
void
x86_progress_init(void)
{
	uint64_t hwcr, i0, i1, a, m;
	u_int regs[4], family;

	if (cpu_vendor != CPUVENDOR_AMD || cpuid_level < 6)
		return;

	x86_cpuid(6, regs);
	if ((regs[2] & CPUID_DSPM_HWF) == 0)
		return;
	x86_cpuid(0x80000000, regs);
	if (regs[0] < 0x80000008)
		return;
	x86_cpuid(0x80000008, regs);
	if ((regs[1] & CPUID_CAPEX_IRPERF) == 0)
		return;

	/* Erratum 1054: the first models of family 17h count wrongly. */
	family = CPUID_TO_FAMILY(cpu_info_primary.ci_signature);
	if (family < 0x17 || (family == 0x17 &&
	    CPUID_TO_MODEL(cpu_info_primary.ci_signature) < 0x30))
		return;

	/* A hypervisor may announce what it doesn't provide. */
	if (rdmsr_safe(MSR_APERF, &a) != 0 || rdmsr_safe(MSR_MPERF, &m) != 0 ||
	    rdmsr_safe(MSR_HWCR, &hwcr) != 0 ||
	    wrmsr_safe(MSR_HWCR, hwcr | HWCR_IRPERFEN) != 0)
		return;
	if (rdmsr_safe(MSR_IRPERF, &i0) != 0 ||
	    rdmsr_safe(MSR_IRPERF, &i1) != 0 || i1 <= i0) {
		(void)wrmsr_safe(MSR_HWCR, hwcr);
		return;
	}

	/* The event has been like this since family 19h. */
	x86_cpuid(0x80000001, regs);
	if (family == 0x19 && (regs[2] & CPUID_PCEC) != 0 &&
	    wrmsr_safe(MSR_PERF_CTL5, EVENT_MEM) == 0) {
		if (rdmsr_safe(MSR_PERF_CTL5, &a) == 0 && a == EVENT_MEM)
			x86_progress_mem = true;
		(void)wrmsr_safe(MSR_PERF_CTL5, 0);
	}

	x86_progress_ops.po_mem = x86_progress_mem;
	progress_attach(&x86_progress_ops);
}
