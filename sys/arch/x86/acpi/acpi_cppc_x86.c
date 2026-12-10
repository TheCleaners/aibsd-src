/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * ACPI Collaborative Processor Performance Control on x86: found
 * from the CPU, the registers in "functional fixed hardware" are
 * bit fields of the CPU's model-specific registers.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/cpu.h>
#include <sys/device.h>

#include <machine/cpufunc.h>
#include <machine/cpuvar.h>
#include <machine/specialreg.h>

#include <x86/cputypes.h>

#include <dev/acpi/acpireg.h>
#include <dev/acpi/acpivar.h>
#include <dev/acpi/acpi_cppcvar.h>

static int	cppc_x86_match(device_t, cfdata_t, void *);
static void	cppc_x86_attach(device_t, device_t, void *);
static int	cppc_x86_detach(device_t, int);

CFATTACH_DECL_NEW(acpicppc_cpu, sizeof(struct cppc_softc),
    cppc_x86_match, cppc_x86_attach, cppc_x86_detach, NULL);

static bool	cppc_x86_taken;

static ACPI_STATUS
cppc_x86_ffh_read(const ACPI_GENERIC_ADDRESS *ga, uint64_t *val)
{
	uint64_t v;

	if (ga->BitWidth == 0 || ga->BitWidth + ga->BitOffset > 64 ||
	    ga->Address > UINT32_MAX)
		return AE_BAD_PARAMETER;
	/* The table may name a register this CPU does not have.  */
	if (rdmsr_safe((u_int)ga->Address, &v) != 0)
		return AE_NOT_EXIST;
	v >>= ga->BitOffset;
	if (ga->BitWidth < 64)
		v &= __BIT(ga->BitWidth) - 1;
	*val = v;
	return AE_OK;
}

static ACPI_STATUS
cppc_x86_ffh_write(const ACPI_GENERIC_ADDRESS *ga, uint64_t val)
{
	uint64_t v, mask = ~(uint64_t)0;

	if (ga->BitWidth == 0 || ga->BitWidth + ga->BitOffset > 64 ||
	    ga->Address > UINT32_MAX)
		return AE_BAD_PARAMETER;
	if (rdmsr_safe((u_int)ga->Address, &v) != 0)
		return AE_NOT_EXIST;
	if (ga->BitWidth < 64)
		mask = __BIT(ga->BitWidth) - 1;
	v &= ~(mask << ga->BitOffset);
	v |= (val & mask) << ga->BitOffset;
	/* Nor need a field the table has written be writable.  */
	if (wrmsr_safe((u_int)ga->Address, v) != 0)
		return AE_ACCESS;
	return AE_OK;
}

/* The counters' reference is the rate of the time stamp counter.  */
static u_int
cppc_x86_nominal_khz(struct cpu_info *ci)
{

	return (u_int)(ci->ci_data.cpu_cc_freq / 1000);
}

/*
 * AMD processors with "preferred cores" report in the highest level
 * the order in which the cores should be chosen, not what they reach;
 * the level they reach is fixed for the model.  Not so where the cores
 * are of different kinds: there it is each core's own.
 */
#define	CPPC_AMD_HIGHEST	166
#define	CPPC_AMD_HIGHEST_19_7X	196

static uint32_t
cppc_x86_highest(struct cpu_info *ci, uint32_t highest, bool differ)
{
	const u_int family = CPUID_TO_FAMILY(ci->ci_signature);
	const u_int model = CPUID_TO_MODEL(ci->ci_signature);
	u_int regs[4];

	if (cpu_vendor != CPUVENDOR_AMD || !differ)
		return highest;
	if (cpuid_level >= 7) {
		x86_cpuid2(7, 0, regs);
		if ((regs[3] & CPUID_SEF_HYBRID) != 0)
			return highest;
	}
	if (family == 0x19 && model >= 0x70 && model <= 0x7f)
		return CPPC_AMD_HIGHEST_19_7X;
	return CPPC_AMD_HIGHEST;
}

static void
cppc_x86_took(void)
{

	cppc_x86_taken = true;
	x86_selfgov_present = true;
}

static const struct acpicppc_md cppc_x86_md = {
	.cm_ffh_read = cppc_x86_ffh_read,
	.cm_ffh_write = cppc_x86_ffh_write,
	.cm_nominal_khz = cppc_x86_nominal_khz,
	.cm_highest = cppc_x86_highest,
	.cm_taken = cppc_x86_took,
};

static int
cppc_x86_match(device_t parent, cfdata_t cf, void *aux)
{
	struct cpufeature_attach_args *cfaa = aux;
	struct cpu_info *ci = cfaa->ci;
	ACPI_HANDLE handle, cpc;

	if (strcmp(cfaa->name, "selfgov") != 0)
		return 0;
	/* One for each CPU, and not a second on a later scan.  */
	if (acpicppc_attached(ci))
		return 0;
	/* Not where the processor's own driver has the CPUs.  */
	if (x86_selfgov_present && !cppc_x86_taken)
		return 0;
	if ((handle = acpi_match_cpu_info(ci)) == NULL ||
	    ACPI_FAILURE(AcpiGetHandle(handle, "_CPC", &cpc)))
		return 0;
	/* Below a driver that knows the processor's own interface.  */
	return 1;
}

static void
cppc_x86_attach(device_t parent, device_t self, void *aux)
{
	struct cpufeature_attach_args *cfaa = aux;
	ACPI_HANDLE handle = acpi_match_cpu_info(cfaa->ci);

	KASSERT(handle != NULL);
	acpicppc_attach_common(self, cfaa->ci, handle, &cppc_x86_md);
}

static int
cppc_x86_detach(device_t self, int flags)
{

	/* CPPC cannot be switched off again short of a reset.  */
	return EBUSY;
}
