/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Counters of a program's progress on x86: APERF and MPERF, and on AMD the
 * free-running count of completed instructions.  None of these is one of the
 * CPU's performance counters, which stay free for who measures with those.
 *
 * How long a program waits for data, and from where that comes, takes two of
 * them: the last of the six that newer AMD CPUs have, while tprof(4) uses the
 * first four.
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

#define	MSR_PERF_CTL4	0xc0010208
#define	MSR_PERF_CTR4	0xc0010209

/*
 * Lines that the L1 data cache got from memory or from the caches of other
 * CPUs that share no L3 cache with this one, and from the L3 cache; and the
 * cycles without an instruction that retires, as the oldest waits for data.
 * Another L3 cache is about as far away as memory, and it has the lines of a
 * program that just came from there.
 *
 * Only those of the program itself: when the kernel clears or copies pages
 * for it the lines come from memory, however large the cache is.
 */
#define	EVENT(e, u)	((e) | (u) << 8 | __BIT(16) | __BIT(22))
#define	EVENT_MEM	EVENT(0x44, 0x5c)
#define	EVENT_NEAR	EVENT(0x44, 0x02)
#define	EVENT_STALL	EVENT(0xd6, 0xa2)

static bool x86_progress_mem __read_mostly;
static bool x86_progress_ok __read_mostly;

static void
x86_progress_setup(struct cpu_info *ci)
{

	wrmsr(MSR_HWCR, rdmsr(MSR_HWCR) | HWCR_IRPERFEN);
	if (x86_progress_mem) {
		wrmsr(MSR_PERF_CTL4, EVENT_STALL);
		wrmsr(MSR_PERF_CTL5, EVENT_MEM);
		ci->ci_pg_near = false;
		ci->ci_pg_last = rdmsr(MSR_PERF_CTR5);
		ci->ci_pg_act = rdmsr(MSR_APERF);
		ci->ci_pg_rate[false] = ci->ci_pg_rate[true] = 0;
	}
}

static void
x86_progress_enable(void)
{
	const int s = splhigh();

	x86_progress_setup(curcpu());
	splx(s);
}

/*
 * This CPU slept (S3) and lost its registers.  What the firmware set up
 * again meanwhile is no sign that the counters run.
 */
void
x86_progress_resume(struct cpu_info *ci)
{

	if (x86_progress_ok && atomic_load_relaxed(&progress_on) != 0)
		x86_progress_setup(ci);
}

/*
 * One counter does for both kinds of lines, in turns from tick to tick, as
 * others want some too.  While it counts one kind, take it that the other
 * kind came as often as in the turn before.  To count each line twice won't
 * do: in the five ticks that a trial measures, one kind has three turns and
 * the other two.  Only in the first tick of a program that is counted may
 * the turn before have been partly another program's.
 */
static void
x86_progress_lines(struct progress *pg)
{
	struct cpu_info * const ci = curcpu();
	const uint64_t now = rdmsr(MSR_PERF_CTR5);
	const uint64_t act = pg->pg_act - ci->ci_pg_act;
	const bool near = ci->ci_pg_near;

	/*
	 * Less than before: the CPU slept, or the counter is full.  After a
	 * long idle time leave it at the rates of before, too.
	 */
	if (now >= ci->ci_pg_last && now - ci->ci_pg_last < __BIT(40) &&
	    act != 0 && act < __BIT(40)) {
		ci->ci_pg_lines[near] += now - ci->ci_pg_last;
		ci->ci_pg_rate[near] = ((now - ci->ci_pg_last) << 20) / act;
		ci->ci_pg_lines[!near] += (act >> 10) *
		    ci->ci_pg_rate[!near] >> 10;
	}
	ci->ci_pg_last = now;
	ci->ci_pg_act = pg->pg_act;
	ci->ci_pg_near = !ci->ci_pg_near;
	wrmsr(MSR_PERF_CTL5, ci->ci_pg_near ? EVENT_NEAR : EVENT_MEM);
	pg->pg_mem = ci->ci_pg_lines[false];
	pg->pg_near = ci->ci_pg_lines[true];
}

static void
x86_progress_read(struct progress *pg)
{

	pg->pg_ins = rdmsr(MSR_IRPERF);
	pg->pg_act = rdmsr(MSR_APERF);
	pg->pg_ref = rdmsr(MSR_MPERF);
	if (x86_progress_mem) {
		pg->pg_stall = rdmsr(MSR_PERF_CTR4);
		x86_progress_lines(pg);
	} else
		pg->pg_stall = pg->pg_mem = pg->pg_near = 0;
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
	u_int regs[4], family, model;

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
	model = CPUID_TO_MODEL(cpu_info_primary.ci_signature);
	if (family < 0x17 || (family == 0x17 && model < 0x30))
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

	/* Zen 4 and 5 have these events; Zen 3 can't tell loads apart. */
	x86_cpuid(0x80000001, regs);
	if (((family == 0x19 && model >= 0x10 &&
	    (model < 0x20 || model >= 0x60)) || family == 0x1a) &&
	    (regs[2] & CPUID_PCEC) != 0 &&
	    rdmsr_safe(MSR_PERF_CTL4, &a) == 0 &&
	    wrmsr_safe(MSR_PERF_CTL5, EVENT_MEM) == 0) {
		if (rdmsr_safe(MSR_PERF_CTL5, &a) == 0 && a == EVENT_MEM)
			x86_progress_mem = true;
		(void)wrmsr_safe(MSR_PERF_CTL5, 0);
	}

	x86_progress_ops.po_mem = x86_progress_mem;
	x86_progress_ok = true;
	progress_attach(&x86_progress_ops);
}
