/* $NetBSD: acpi_cppc.c,v 1.3 2025/01/31 12:29:19 jmcneill Exp $ */

/*-
 * Copyright (c) 2020 Jared McNeill <jmcneill@invisible.ca>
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

/*
 * ACPI Collaborative Processor Performance Control support.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: acpi_cppc.c,v 1.3 2025/01/31 12:29:19 jmcneill Exp $");

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/cpu.h>
#include <sys/cpufreq.h>
#include <sys/device.h>
#include <sys/kcpuset.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/xcall.h>

#include <dev/acpi/acpireg.h>
#include <dev/acpi/acpivar.h>
#include <dev/acpi/acpi_cppcvar.h>
#include <dev/acpi/acpi_pcc.h>

#include <external/bsd/acpica/dist/include/amlresrc.h>

/* _CPC package elements */
typedef enum CPCPackageElement {
	CPCNumEntries,
	CPCRevision,
	CPCHighestPerformance,
	CPCNominalPerformance,
	CPCLowestNonlinearPerformance,
	CPCLowestPerformance,
	CPCGuaranteedPerformanceReg,
	CPCDesiredPerformanceReg,
	CPCMinimumPerformanceReg,
	CPCMaximumPerformanceReg,
	CPCPerformanceReductionToleranceReg,
	CPCTimeWindowReg,
	CPCCounterWraparoundTime,
	CPCReferencePerformanceCounterReg,
	CPCDeliveredPerformanceCounterReg,
	CPCPerformanceLimitedReg,
	CPCCPPCEnableReg,
	CPCAutonomousSelectionEnable,
	CPCAutonomousActivityWindowReg,
	CPCEnergyPerformancePreferenceReg,
	CPCReferencePerformance,
	CPCLowestFrequency,
	CPCNominalFrequency,
} CPCPackageElement;

/* PCC command numbers */
#define	CPPC_PCC_READ	0x00
#define	CPPC_PCC_WRITE	0x01

/*
 * The CPUs that take the same range, where the platform chooses the
 * level itself.
 */
struct cppc_domain {
	struct cpufreq_domain	*cd_domain;
	kcpuset_t		*cd_cpus;
	u_int			cd_rates[2];
	u_int			cd_nonlinear, cd_nominal, cd_guaranteed; /* kHz */
	char			cd_name[16];
	kmutex_t		cd_lock;	/* one measurement at a time */
	/* The range last handed down, for cppc_range_cpu.  */
	u_int			cd_lo, cd_hi, cd_pref;
};

static ACPI_STATUS 	cppc_parse_cpc(struct cppc_softc *);
static ACPI_STATUS 	cppc_cpufreq_init(struct cppc_softc *);
static ACPI_STATUS	cppc_read(struct cppc_softc *, CPCPackageElement,
				  ACPI_INTEGER *);
static ACPI_STATUS	cppc_write(struct cppc_softc *, CPCPackageElement,
				   ACPI_INTEGER);
static const ACPI_GENERIC_ADDRESS *
			cppc_reg(struct cppc_softc *, CPCPackageElement,
				 ACPI_GENERIC_ADDRESS *);
static bool		cppc_start(struct cppc_softc *);
static int		cppc_finalize(device_t);
static bool		cppc_suspend(device_t, const pmf_qual_t *);
static bool		cppc_resume(device_t, const pmf_qual_t *);

static struct cppc_softc **cppc_scs;		/* by cpu_index() */
static struct cppc_domain *cppc_domains;
static u_int		cppc_ndomains;
static bool		cppc_unusable;	/* the levels make no sense */

bool
acpicppc_attached(struct cpu_info *ci)
{

	return cppc_scs != NULL && cppc_scs[cpu_index(ci)] != NULL;
}

/*
 * acpicppc_attach_common --
 *
 *	The part of attaching that does not depend on where the
 *	processor's device was found.
 */
void
acpicppc_attach_common(device_t self, struct cpu_info *ci, ACPI_HANDLE handle,
    const struct acpicppc_md *md)
{
	struct cppc_softc * const sc = device_private(self);
	ACPI_GENERIC_ADDRESS ga;
	ACPI_INTEGER val;
	ACPI_STATUS rv;
	CPCPackageElement i;
	int bound;

	aprint_naive("\n");
	aprint_normal(": Processor Performance Control (%s)\n", cpu_name(ci));

	sc->sc_dev = self;
	sc->sc_cpuinfo = ci;
	sc->sc_handle = handle;
	sc->sc_md = md;

	if (cppc_scs == NULL)
		cppc_scs = kmem_zalloc(maxcpus * sizeof(*cppc_scs), KM_SLEEP);
	cppc_scs[cpu_index(ci)] = sc;

	rv = cppc_parse_cpc(sc);
	if (ACPI_FAILURE(rv)) {
		aprint_error_dev(self, "failed to parse CPC package: %s\n",
		    AcpiFormatException(rv));
		return;
	}

	for (i = CPCHighestPerformance; i < sc->sc_ncpc; i++) {
		if (cppc_reg(sc, i, &ga) != NULL &&
		    ga.SpaceId == ACPI_ADR_SPACE_FIXED_HARDWARE)
			sc->sc_oncpu = true;
	}

	/*
	 * Where the platform can choose the level itself, between a
	 * lowest and a highest one given to it, it is a clock domain
	 * that governs itself.  The rate of a level must be known for
	 * that: _CPC (revision 3) or the port says what the nominal
	 * level runs at.
	 */
	if (sc->sc_ncpc > CPCNominalFrequency &&
	    sc->sc_cpc->Package.Elements[CPCNominalFrequency].Type ==
	    ACPI_TYPE_INTEGER) {
		val = sc->sc_cpc->Package.Elements[CPCNominalFrequency].
		    Integer.Value;
		if (val != 0 && val < UINT_MAX / 1000)
			sc->sc_nominal_khz = val * 1000;	/* MHz */
	}
	if (sc->sc_nominal_khz == 0 && md != NULL &&
	    md->cm_nominal_khz != NULL)
		sc->sc_nominal_khz = (*md->cm_nominal_khz)(ci);

	if (sc->sc_ncpc > CPCAutonomousSelectionEnable) {
		const ACPI_OBJECT * const obj =
		    &sc->sc_cpc->Package.Elements[CPCAutonomousSelectionEnable];

		sc->sc_auto = (obj->Type == ACPI_TYPE_INTEGER) ?
		    obj->Integer.Value != 0 :
		    cppc_reg(sc, CPCAutonomousSelectionEnable, &ga) != NULL;
	}
	if (cppc_reg(sc, CPCMinimumPerformanceReg, &ga) == NULL ||
	    cppc_reg(sc, CPCMaximumPerformanceReg, &ga) == NULL ||
	    sc->sc_nominal_khz == 0 || cppc_unusable)
		sc->sc_auto = false;
	if (sc->sc_oncpu && (md == NULL || md->cm_ffh_read == NULL ||
	    md->cm_ffh_write == NULL)) {
		aprint_error_dev(self,
		    "registers of the processor not supported\n");
		return;
	}

	if (!sc->sc_auto) {
		/*
		 * The level is set from outside, through sysctl.  Not
		 * with registers that only the CPU itself reaches.
		 */
		if (sc->sc_oncpu) {
			aprint_error_dev(self,
			    "no autonomous selection: not supported\n");
			return;
		}
		cppc_cpufreq_init(sc);
		return;
	}

	/*
	 * The other frequency drivers stand back once this one says it
	 * is here, so first see that the levels can be used, where the
	 * registers can be reached from here.  The rest waits for every
	 * CPU to run.
	 */
	bound = curlwp_bind();	/* a register elsewhere may sleep */
	if (ci == curcpu() && sc->sc_oncpu) {
		sc->sc_ok = cppc_start(sc);
		sc->sc_started = true;
	}
	curlwp_bindx(bound);
	if (!sc->sc_oncpu) {
		sc->sc_ok = cppc_start(sc);
		sc->sc_started = true;
	}
	if (sc->sc_started && !sc->sc_ok) {
		aprint_error_dev(self, "%s\n", sc->sc_why);
		if (cppc_ndomains == 0)
			cppc_unusable = true;
		sc->sc_auto = false;
		return;
	}
	if (!sc->sc_started)
		sc->sc_ok = true;
	if (md != NULL && md->cm_taken != NULL)
		(*md->cm_taken)();

	config_finalize_register(self, cppc_finalize);
	(void)pmf_device_register(self, cppc_suspend, cppc_resume);
}

/*
 * cppc_parse_cpc --
 *
 *	Read and verify the contents of the _CPC package.
 */
static ACPI_STATUS
cppc_parse_cpc(struct cppc_softc *sc)
{
	ACPI_BUFFER buf;
	ACPI_STATUS rv;

	buf.Pointer = NULL;
	buf.Length = ACPI_ALLOCATE_BUFFER;
	rv = AcpiEvaluateObjectTyped(sc->sc_handle, "_CPC", NULL, &buf,
	    ACPI_TYPE_PACKAGE);
	if (ACPI_FAILURE(rv)) {
		return rv;
	}

	sc->sc_cpc = (ACPI_OBJECT *)buf.Pointer;
	if (sc->sc_cpc->Package.Count == 0) {
		return AE_NOT_EXIST;
	}
	if (sc->sc_cpc->Package.Elements[CPCNumEntries].Type !=
	    ACPI_TYPE_INTEGER) {
		return AE_TYPE;
	}
	/* No more entries than the package holds, whatever it says.  */
	sc->sc_ncpc = MIN(sc->sc_cpc->Package.Count,
	    sc->sc_cpc->Package.Elements[CPCNumEntries].Integer.Value);

	return AE_OK;
}

/*
 * cppc_perf_to_freq, cppc_freq_to_perf --
 *
 *	Convert between abstract performance values and CPU frequencies,
 *	when possible.
 */
static ACPI_INTEGER
cppc_perf_to_freq(struct cppc_softc *sc, ACPI_INTEGER perf)
{
	return howmany(perf * sc->sc_freq_range, sc->sc_perf_range);
}
static ACPI_INTEGER
cppc_freq_to_perf(struct cppc_softc *sc, ACPI_INTEGER freq)
{
	return howmany(freq * sc->sc_perf_range, sc->sc_freq_range);
}

/*
 * cppc_cpufreq_sysctl --
 *
 *	sysctl helper function for machdep.cpu.cpuN.{target,current}
 *	nodes.
 */
static int
cppc_cpufreq_sysctl(SYSCTLFN_ARGS)
{
	struct cppc_softc * const sc = rnode->sysctl_data;
	struct sysctlnode node;
	u_int fq, oldfq = 0;
	ACPI_INTEGER val;
	ACPI_STATUS rv;
	int error;

	node = *rnode;
	node.sysctl_data = &fq;

	if (rnode->sysctl_num == sc->sc_node_target) {
		rv = cppc_read(sc, CPCDesiredPerformanceReg, &val);
	} else {
		/*
		 * XXX We should measure the delivered performance and
		 *     report it here. For now, just report the desired
		 *     performance level.
		 */
		rv = cppc_read(sc, CPCDesiredPerformanceReg, &val);
	}
	if (ACPI_FAILURE(rv)) {
		return EIO;
	}
	if (val > UINT32_MAX) {
		return ERANGE;
	}
	fq = (u_int)cppc_perf_to_freq(sc, val);

	if (rnode->sysctl_num == sc->sc_node_target) {
		oldfq = fq;
	}

	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error != 0 || newp == NULL) {
		return error;
	}

	if (fq == oldfq || rnode->sysctl_num != sc->sc_node_target) {
		return 0;
	}

	if (fq < sc->sc_min_target || fq > sc->sc_max_target) {
		return EINVAL;
	}

	rv = cppc_write(sc, CPCDesiredPerformanceReg,
	    cppc_freq_to_perf(sc, fq));
	if (ACPI_FAILURE(rv)) {
		return EIO;
	}

	return 0;
}

/*
 * cppc_cpufreq_init --
 *
 *	Create sysctl machdep.cpu.cpuN.* sysctl tree.
 */
static ACPI_STATUS
cppc_cpufreq_init(struct cppc_softc *sc)
{
	static CPCPackageElement perf_regs[4] = {
		CPCHighestPerformance,
		CPCNominalPerformance,
		CPCLowestNonlinearPerformance,
		CPCLowestPerformance
	};
	ACPI_INTEGER perf[4], min_freq = 0, nom_freq = 0, last;
	const struct sysctlnode *node, *cpunode;
	struct sysctllog *log = NULL;
	struct cpu_info *ci = sc->sc_cpuinfo;
	ACPI_STATUS rv;
	int error, i, n;

	/*
	 * Read optional nominal and lowest frequencies. These are used,
	 * when present, to scale units for display in the sysctl interface.
	 */
	cppc_read(sc, CPCLowestFrequency, &min_freq);
	cppc_read(sc, CPCNominalFrequency, &nom_freq);
	/*
	 * Read highest, nominal, lowest nonlinear, and lowest performance
	 * levels.
	 */
	for (i = 0, n = 0; i < __arraycount(perf_regs); i++) {
		rv = cppc_read(sc, perf_regs[i], &perf[i]);
		if (ACPI_FAILURE(rv)) {
			return rv;
		}
	}
	if (min_freq && nom_freq && nom_freq > min_freq &&
	    perf[1] > perf[3]) {
		sc->sc_freq_range = nom_freq - min_freq;
		sc->sc_perf_range = perf[1] - perf[3];
	} else {
		sc->sc_freq_range = 1;
		sc->sc_perf_range = 1;
	}

	/*
	 * Build a list of performance levels for the
	 * machdep.cpufreq.cpuN.available sysctl.
	 */
	sc->sc_available = kmem_zalloc(
	    strlen("########## ") * __arraycount(perf_regs), KM_SLEEP);
	last = 0;
	for (i = 0, n = 0; i < __arraycount(perf_regs); i++) {
		rv = cppc_read(sc, perf_regs[i], &perf[i]);
		if (ACPI_FAILURE(rv)) {
			return rv;
		}
		if (perf[i] != last) {
			char buf[12];
			snprintf(buf, sizeof(buf), n ? " %u" : "%u",
			    (u_int)cppc_perf_to_freq(sc, perf[i]));
			strcat(sc->sc_available, buf);
			last = perf[i];
			n++;
		}
	}
	sc->sc_max_target = cppc_perf_to_freq(sc, perf[0]);
	sc->sc_min_target = cppc_perf_to_freq(sc, perf[3]);

	error = sysctl_createv(&log, 0, NULL, &node,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, "machdep", NULL,
	    NULL, 0, NULL, 0, CTL_MACHDEP, CTL_EOL);
	if (error != 0) {
		goto sysctl_failed;
	}

	error = sysctl_createv(&log, 0, &node, &node,
	    0, CTLTYPE_NODE, "cpufreq", NULL,
	    NULL, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error != 0) {
		goto sysctl_failed;
	}

	error = sysctl_createv(&log, 0, &node, &cpunode,
	    0, CTLTYPE_NODE, cpu_name(ci), NULL,
	    NULL, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error != 0) {
		goto sysctl_failed;
	}

	error = sysctl_createv(&log, 0, &cpunode, &node,
	    CTLFLAG_READWRITE, CTLTYPE_INT, "target", NULL,
	    cppc_cpufreq_sysctl, 0, (void *)sc, 0,
	    CTL_CREATE, CTL_EOL);
	if (error != 0) {
		goto sysctl_failed;
	}
	sc->sc_node_target = node->sysctl_num;

	error = sysctl_createv(&log, 0, &cpunode, &node,
	    CTLFLAG_READONLY, CTLTYPE_INT, "current", NULL,
	    cppc_cpufreq_sysctl, 0, (void *)sc, 0,
	    CTL_CREATE, CTL_EOL);
	if (error != 0) {
		goto sysctl_failed;
	}
	sc->sc_node_current = node->sysctl_num;

	error = sysctl_createv(&log, 0, &cpunode, &node,
	    CTLFLAG_READONLY, CTLTYPE_STRING, "available", NULL,
	    NULL, 0, sc->sc_available, 0,
	    CTL_CREATE, CTL_EOL);
	if (error != 0) {
		goto sysctl_failed;
	}

	return AE_OK;

sysctl_failed:
	aprint_error_dev(sc->sc_dev, "couldn't create sysctl nodes: %d\n",
	    error);
	sysctl_teardown(&log);

	return AE_ERROR;
}

/*
 * cppc_read --
 *
 *	Read a value from the CPC package that contains either an integer
 *	or indirect register reference.
 */
static ACPI_STATUS
cppc_read(struct cppc_softc *sc, CPCPackageElement index, ACPI_INTEGER *val)
{
	ACPI_OBJECT *obj;
	ACPI_GENERIC_ADDRESS addr;
	ACPI_STATUS rv;

	if (index >= sc->sc_ncpc) {
		return AE_NOT_EXIST;
	}

	obj = &sc->sc_cpc->Package.Elements[index];
	switch (obj->Type) {
	case ACPI_TYPE_INTEGER:
		*val = obj->Integer.Value;
		return AE_OK;

	case ACPI_TYPE_BUFFER:
		if (obj->Buffer.Length <
		    sizeof(AML_RESOURCE_GENERIC_REGISTER)) {
			return AE_TYPE;
		}
		memcpy(&addr, obj->Buffer.Pointer +
		    sizeof(AML_RESOURCE_LARGE_HEADER), sizeof(addr));
		if (addr.SpaceId == ACPI_ADR_SPACE_PLATFORM_COMM) {
			rv = pcc_message(&addr, CPPC_PCC_READ, PCC_READ, val);
		} else if (addr.SpaceId == ACPI_ADR_SPACE_FIXED_HARDWARE) {
			if (sc->sc_md == NULL || sc->sc_md->cm_ffh_read == NULL)
				return AE_SUPPORT;
			KASSERT(kpreempt_disabled() ||
			    (curlwp->l_pflag & LP_BOUND) != 0);
			KASSERT(curcpu() == sc->sc_cpuinfo);
			rv = (*sc->sc_md->cm_ffh_read)(&addr, val);
		} else {
			rv = AcpiRead(val, &addr);
		}
		return rv;

	default:
		return AE_SUPPORT;
	}
}

/*
 * cppc_write --
 *
 *	Write a value based on the CPC package to the specified register.
 */
static ACPI_STATUS
cppc_write(struct cppc_softc *sc, CPCPackageElement index, ACPI_INTEGER val)
{
	ACPI_OBJECT *obj;
	ACPI_GENERIC_ADDRESS addr;
	ACPI_STATUS rv;

	if (index >= sc->sc_ncpc) {
		return AE_NOT_EXIST;
	}

	obj = &sc->sc_cpc->Package.Elements[index];
	if (obj->Type != ACPI_TYPE_BUFFER ||
	    obj->Buffer.Length < sizeof(AML_RESOURCE_GENERIC_REGISTER)) {
		return AE_TYPE;
	}

	memcpy(&addr, obj->Buffer.Pointer +
	    sizeof(AML_RESOURCE_LARGE_HEADER), sizeof(addr));
	if (addr.SpaceId == ACPI_ADR_SPACE_PLATFORM_COMM) {
		rv = pcc_message(&addr, CPPC_PCC_WRITE, PCC_WRITE, &val);
	} else if (addr.SpaceId == ACPI_ADR_SPACE_FIXED_HARDWARE) {
		if (sc->sc_md == NULL || sc->sc_md->cm_ffh_write == NULL)
			return AE_SUPPORT;
		KASSERT(kpreempt_disabled() ||
		    (curlwp->l_pflag & LP_BOUND) != 0);
		KASSERT(curcpu() == sc->sc_cpuinfo);
		rv = (*sc->sc_md->cm_ffh_write)(&addr, val);
	} else {
		rv = AcpiWrite(val, &addr);
	}

	return rv;
}

/*
 * cppc_reg --
 *
 *	The register an element of the CPC package names, or NULL where
 *	it holds a number or says that there is no such register.
 */
static const ACPI_GENERIC_ADDRESS *
cppc_reg(struct cppc_softc *sc, CPCPackageElement index,
    ACPI_GENERIC_ADDRESS *addr)
{
	ACPI_OBJECT *obj;

	if (index >= sc->sc_ncpc)
		return NULL;
	obj = &sc->sc_cpc->Package.Elements[index];
	if (obj->Type != ACPI_TYPE_BUFFER ||
	    obj->Buffer.Length < sizeof(AML_RESOURCE_GENERIC_REGISTER))
		return NULL;
	memcpy(addr, obj->Buffer.Pointer + sizeof(AML_RESOURCE_LARGE_HEADER),
	    sizeof(*addr));
	if (addr->SpaceId == ACPI_ADR_SPACE_SYSTEM_MEMORY &&
	    addr->Address == 0 && addr->BitWidth == 0)
		return NULL;
	return addr;
}

/*
 * The platform chooses the level itself.
 */

/* Levels are in proportion to rates: the nominal level's is known.  */
static u_int
cppc_level_khz(const struct cppc_softc *sc, uint32_t level)
{

	return (u_int)((uint64_t)level * sc->sc_nominal_khz / sc->sc_nominal);
}

static uint32_t
cppc_khz_level(const struct cppc_softc *sc, u_int khz, bool up)
{
	const uint64_t n = (uint64_t)khz * sc->sc_nominal;

	return (uint32_t)(up ? howmany(n, sc->sc_nominal_khz) :
	    n / sc->sc_nominal_khz);
}

/*
 * cppc_failsafe --
 *
 *	CPPC is on at this CPU and it will not be governed from here.
 *	It is not left at whatever level the registers happened to
 *	hold: where the platform can choose the level it does, and
 *	else the CPU is asked for the level given, if any.
 */
static void
cppc_failsafe(struct cppc_softc *sc, ACPI_INTEGER level)
{
	ACPI_GENERIC_ADDRESS ga;
	const bool desired =
	    cppc_reg(sc, CPCDesiredPerformanceReg, &ga) != NULL;

	if (cppc_reg(sc, CPCAutonomousSelectionEnable, &ga) != NULL &&
	    ACPI_SUCCESS(cppc_write(sc, CPCAutonomousSelectionEnable, 1))) {
		if (desired)
			(void)cppc_write(sc, CPCDesiredPerformanceReg, 0);
		return;
	}
	if (desired && level != 0)
		(void)cppc_write(sc, CPCDesiredPerformanceReg, level);
}

/*
 * cppc_start --
 *
 *	Switch CPPC on and note what the CPU can do.  On the CPU, where
 *	its registers are reached from there only (sc_oncpu).  Also
 *	after a resume: the platform has forgotten everything.  Where
 *	it fails sc_why says at what.
 */
static bool
cppc_start(struct cppc_softc *sc)
{
	ACPI_GENERIC_ADDRESS ga;
	ACPI_INTEGER lowest, nominal, highest, val;

	sc->sc_why = NULL;
	if (cppc_reg(sc, CPCCPPCEnableReg, &ga) != NULL &&
	    ACPI_FAILURE(cppc_write(sc, CPCCPPCEnableReg, 1))) {
		/* Nothing has changed at the CPU.  */
		sc->sc_why = "CPPC cannot be switched on";
		return false;
	}

	/* The levels answer only once CPPC is on.  */
	if (ACPI_FAILURE(cppc_read(sc, CPCLowestPerformance, &lowest)) ||
	    ACPI_FAILURE(cppc_read(sc, CPCNominalPerformance, &nominal)) ||
	    ACPI_FAILURE(cppc_read(sc, CPCHighestPerformance, &highest))) {
		sc->sc_why = "levels cannot be read";
		cppc_failsafe(sc, 0);
		return false;
	}
	if (lowest == 0 || lowest > nominal || nominal > highest ||
	    highest > UINT32_MAX / 2) {
		sc->sc_why = "levels not usable";
		cppc_failsafe(sc, 0);
		return false;
	}
	sc->sc_lowest = lowest;
	sc->sc_nominal = nominal;
	if (sc->sc_reported != highest) {
		/* Kept across a resume where it was put right.  */
		sc->sc_reported = highest;
		sc->sc_highest = highest;
	}

	sc->sc_nonlinear = sc->sc_lowest;
	if (ACPI_SUCCESS(cppc_read(sc, CPCLowestNonlinearPerformance, &val)) &&
	    val >= lowest && val <= highest)
		sc->sc_nonlinear = val;
	sc->sc_guaranteed = 0;
	if (ACPI_SUCCESS(cppc_read(sc, CPCGuaranteedPerformanceReg, &val)) &&
	    val >= lowest && val <= highest)
		sc->sc_guaranteed = val;
	/* The counters count in units of the nominal level if not said. */
	sc->sc_reference = sc->sc_nominal;
	if (ACPI_SUCCESS(cppc_read(sc, CPCReferencePerformance, &val)) &&
	    val != 0 && val <= highest)
		sc->sc_reference = val;

	if (cppc_reg(sc, CPCAutonomousSelectionEnable, &ga) != NULL &&
	    ACPI_FAILURE(cppc_write(sc, CPCAutonomousSelectionEnable, 1))) {
		sc->sc_why = "autonomous selection cannot be switched on";
		cppc_failsafe(sc, nominal);
		return false;
	}
	/* No level asked for: the choice is the platform's.  */
	if (cppc_reg(sc, CPCDesiredPerformanceReg, &ga) != NULL)
		(void)cppc_write(sc, CPCDesiredPerformanceReg, 0);

	sc->sc_counters =
	    cppc_reg(sc, CPCReferencePerformanceCounterReg, &ga) != NULL &&
	    cppc_reg(sc, CPCDeliveredPerformanceCounterReg, &ga) != NULL &&
	    ACPI_SUCCESS(cppc_read(sc, CPCReferencePerformanceCounterReg,
	    &sc->sc_ref)) &&
	    ACPI_SUCCESS(cppc_read(sc, CPCDeliveredPerformanceCounterReg,
	    &sc->sc_del));
	return true;
}

/* Hand the CPU the range and the preference last written.  */
static void
cppc_range_write(struct cppc_softc *sc, bool maxfirst)
{
	ACPI_GENERIC_ADDRESS ga;

	if (maxfirst)
		(void)cppc_write(sc, CPCMaximumPerformanceReg, sc->sc_hi);
	(void)cppc_write(sc, CPCMinimumPerformanceReg, sc->sc_lo);
	if (!maxfirst)
		(void)cppc_write(sc, CPCMaximumPerformanceReg, sc->sc_hi);
	if (cppc_reg(sc, CPCEnergyPerformancePreferenceReg, &ga) != NULL)
		(void)cppc_write(sc, CPCEnergyPerformancePreferenceReg,
		    sc->sc_pref);
}

static void
cppc_range_cpu(struct cppc_softc *sc, struct cppc_domain *cd)
{
	uint32_t lo, hi;
	bool maxfirst;

	/* Not below the floor: round it up; not above the ceiling.  */
	hi = cppc_khz_level(sc, cd->cd_hi, false);
	hi = MAX(sc->sc_lowest, MIN(sc->sc_highest, hi));
	lo = cppc_khz_level(sc, cd->cd_lo, true);
	lo = MAX(sc->sc_lowest, MIN(hi, lo));

	/* The lowest never above the highest on the way.  */
	maxfirst = !sc->sc_written || lo > sc->sc_hi;
	sc->sc_lo = lo;
	sc->sc_hi = hi;
	/* 0 for performance to 255 for saving, as the layer has it.  */
	sc->sc_pref = cd->cd_pref;
	sc->sc_written = true;
	cppc_range_write(sc, maxfirst);
}

/* The rate the CPU ran at, while it ran, since the last look.  */
static void
cppc_get_cpu(struct cppc_softc *sc, struct cppc_domain *cd)
{
	ACPI_GENERIC_ADDRESS ga;
	uint64_t ref, del, dr, dd, mask = ~(uint64_t)0;

	if (!sc->sc_counters ||
	    ACPI_FAILURE(cppc_read(sc, CPCReferencePerformanceCounterReg,
	    &ref)) ||
	    ACPI_FAILURE(cppc_read(sc, CPCDeliveredPerformanceCounterReg,
	    &del)))
		return;
	if (cppc_reg(sc, CPCReferencePerformanceCounterReg, &ga) != NULL &&
	    ga.BitWidth != 0 && ga.BitWidth < 64)
		mask = __BIT(ga.BitWidth) - 1;
	dr = (ref - sc->sc_ref) & mask;
	dd = (del - sc->sc_del) & mask;
	sc->sc_ref = ref;
	sc->sc_del = del;
	/*
	 * The reference counter counts at the rate of the reference
	 * level and the other at the rate the CPU runs at, both only
	 * while it runs.
	 */
	while (dr > UINT32_MAX || dd > UINT32_MAX) {
		dd >>= 1;
		dr >>= 1;
	}
	if (dr != 0)
		sc->sc_khz = (u_int)((uint64_t)cppc_level_khz(sc,
		    sc->sc_reference) * dd / dr);
}

struct cppc_call {
	void			(*cc_func)(struct cppc_softc *,
				    struct cppc_domain *);
	struct cppc_domain	*cc_domain;	/* NULL: every CPU */
	bool			cc_oncpu;
};

static void
cppc_call_cpu(struct cpu_info *ci, const struct cppc_call *cc)
{
	struct cppc_softc * const sc = cppc_scs[cpu_index(ci)];

	if (sc == NULL || !sc->sc_auto || !sc->sc_ok ||
	    sc->sc_oncpu != cc->cc_oncpu)
		return;
	if (cc->cc_domain != NULL &&
	    !kcpuset_isset(cc->cc_domain->cd_cpus, cpu_index(ci)))
		return;
	(*cc->cc_func)(sc, cc->cc_domain);
}

static void
cppc_call_xc(void *arg1, void *arg2)
{

	cppc_call_cpu(curcpu(), arg1);
}

/*
 * For each CPU of the domain: on the CPU where its registers are its
 * own, from here otherwise (that may sleep, waiting for the platform).
 */
static void
cppc_call(struct cppc_domain *cd,
    void (*func)(struct cppc_softc *, struct cppc_domain *))
{
	struct cppc_call cc = { .cc_func = func, .cc_domain = cd };
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	bool oncpu = false, others = false;

	for (CPU_INFO_FOREACH(cii, ci)) {
		const struct cppc_softc * const sc = cppc_scs[cpu_index(ci)];

		if (sc == NULL)
			continue;
		if (sc->sc_oncpu)
			oncpu = true;
		else
			others = true;
	}
	if (oncpu) {
		cc.cc_oncpu = true;
		xc_wait(xc_broadcast(0, cppc_call_xc, &cc, NULL));
	}
	if (others) {
		cc.cc_oncpu = false;
		for (CPU_INFO_FOREACH(cii, ci))
			cppc_call_cpu(ci, &cc);
	}
}

static int
cppc_range(void *cookie, u_int lo, u_int hi, u_int pref)
{
	struct cppc_domain * const cd = cookie;

	/* Only the domain's thread comes here.  */
	cd->cd_lo = lo;
	cd->cd_hi = hi;
	cd->cd_pref = pref;
	cppc_call(cd, cppc_range_cpu);
	return 0;
}

/* The highest rate any CPU of the domain ran at since the last look.  */
static u_int
cppc_get(void *cookie)
{
	struct cppc_domain * const cd = cookie;
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	u_int khz = 0;

	mutex_enter(&cd->cd_lock);
	cppc_call(cd, cppc_get_cpu);
	for (CPU_INFO_FOREACH(cii, ci)) {
		const struct cppc_softc * const sc = cppc_scs[cpu_index(ci)];

		if (sc != NULL && sc->sc_auto && sc->sc_ok &&
		    kcpuset_isset(cd->cd_cpus, cpu_index(ci)) &&
		    sc->sc_khz > khz)
			khz = sc->sc_khz;
	}
	mutex_exit(&cd->cd_lock);
	return khz;
}

static void
cppc_start_cpu(struct cppc_softc *sc, struct cppc_domain *cd)
{

	if (!sc->sc_started) {
		sc->sc_ok = cppc_start(sc);
		sc->sc_started = true;
	}
}

static int
cppc_finalize(device_t self)
{
	static bool done;
	struct cpufreq_attach_args ca;
	CPU_INFO_ITERATOR cii, cij;
	struct cpu_info *ci, *cj;
	struct cppc_domain *cd;
	u_int n = 0;

	if (done)
		return 0;
	done = true;

	cppc_call(NULL, cppc_start_cpu);

	/* Where the highest level is not what it seems, the port knows. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		struct cppc_softc * const sc = cppc_scs[cpu_index(ci)];
		bool differ = false;

		if (sc == NULL || !sc->sc_auto || !sc->sc_ok ||
		    sc->sc_md == NULL || sc->sc_md->cm_highest == NULL)
			continue;
		for (CPU_INFO_FOREACH(cij, cj)) {
			const struct cppc_softc * const so =
			    cppc_scs[cpu_index(cj)];

			if (so != NULL && so->sc_auto && so->sc_ok &&
			    so->sc_reported != sc->sc_reported)
				differ = true;
		}
		sc->sc_highest = (*sc->sc_md->cm_highest)(ci,
		    sc->sc_reported, differ);
		sc->sc_highest = MAX(sc->sc_highest, sc->sc_nominal);
	}

	/* A domain for each set of CPUs with the same levels and scale.  */
	cppc_domains = kmem_zalloc(ncpu * sizeof(*cppc_domains), KM_SLEEP);
	for (CPU_INFO_FOREACH(cii, ci)) {
		struct cppc_softc * const sc = cppc_scs[cpu_index(ci)];

		if (sc == NULL || !sc->sc_auto)
			continue;
		if (!sc->sc_ok) {
			/*
			 * An earlier CPU passed and the other frequency
			 * drivers stood back for it; this one did not.
			 * It is in no clock domain: no limit asked for
			 * and no preference reaches it.
			 */
			aprint_error_dev(sc->sc_dev, "%s: the CPU's rate is "
			    "not governed from here\n",
			    sc->sc_why != NULL ? sc->sc_why : "not started");
			continue;
		}
		aprint_verbose_dev(sc->sc_dev, "levels %u to %u (reported "
		    "%u), nominal %u (%u MHz), most efficient from %u\n",
		    sc->sc_lowest, sc->sc_highest, sc->sc_reported,
		    sc->sc_nominal, sc->sc_nominal_khz / 1000,
		    sc->sc_nonlinear);
		cd = NULL;
		for (CPU_INFO_FOREACH(cij, cj)) {
			const struct cppc_softc * const so =
			    cppc_scs[cpu_index(cj)];

			if (cj == ci)
				break;
			if (so != NULL && so->sc_auto && so->sc_ok &&
			    so->sc_lowest == sc->sc_lowest &&
			    so->sc_nominal == sc->sc_nominal &&
			    so->sc_highest == sc->sc_highest &&
			    so->sc_nominal_khz == sc->sc_nominal_khz) {
				cd = &cppc_domains[so->sc_domain];
				sc->sc_domain = so->sc_domain;
				break;
			}
		}
		if (cd == NULL) {
			sc->sc_domain = n;
			cd = &cppc_domains[n++];
			kcpuset_create(&cd->cd_cpus, true);
			mutex_init(&cd->cd_lock, MUTEX_DEFAULT, IPL_NONE);
			cd->cd_rates[0] = cppc_level_khz(sc, sc->sc_lowest);
			cd->cd_rates[1] = cppc_level_khz(sc, sc->sc_highest);
			cd->cd_nonlinear = cppc_level_khz(sc, sc->sc_nonlinear);
			cd->cd_nominal = sc->sc_nominal_khz;
			cd->cd_guaranteed =
			    cppc_level_khz(sc, sc->sc_guaranteed);
			snprintf(cd->cd_name, sizeof(cd->cd_name), "%s",
			    cpu_name(ci));
		}
		kcpuset_set(cd->cd_cpus, cpu_index(ci));
	}
	cppc_ndomains = n;

	for (cd = cppc_domains; cd < cppc_domains + n; cd++) {
		const bool flat = cd->cd_rates[0] == cd->cd_rates[1];
		char sustained[32] = "";

		memset(&ca, 0, sizeof(ca));
		ca.ca_name = cd->cd_name;
		ca.ca_cpus = cd->cd_cpus;
		ca.ca_rates = cd->cd_rates;
		ca.ca_nrates = flat ? 1 : 2;
		ca.ca_range = cppc_range;
		ca.ca_get = cppc_get;
		ca.ca_cookie = cd;
		cd->cd_domain = cpufreq_domain_register(&ca);
		if (cd->cd_domain == NULL) {
			aprint_error_dev(self,
			    "couldn't register clock domain %s\n",
			    cd->cd_name);
			continue;
		}
		if (cd->cd_guaranteed != 0)
			snprintf(sustained, sizeof(sustained),
			    ", sustained %u", cd->cd_guaranteed / 1000);
		aprint_normal_dev(self, "domain %s: %u to %u MHz, "
		    "nominal %u, most efficient from %u%s\n",
		    cd->cd_name, cd->cd_rates[0] / 1000,
		    cd->cd_rates[1] / 1000, cd->cd_nominal / 1000,
		    cd->cd_nonlinear / 1000, sustained);
	}
	return 0;
}

/*
 * Across a suspend.  The platform forgets that CPPC was on, the range
 * and the counters, and until this CPU's CPPC is on again what is
 * written to its registers is lost and what is read means nothing.
 * So the domain's thread and the readers of the rate stay out, from
 * the first of the domain's devices to suspend until the last is
 * back (cpufreq_domain_suspend, cpufreq_domain_resume): cppc_start
 * below then has the softc to itself, and the range is handed down
 * anew by the thread, to every CPU of the domain, when all of them
 * are on.
 *
 * What the registers are reached through needs no waiting for.  The
 * CPU's own registers are there as soon as the CPU runs.  System
 * memory and I/O go through ACPICA, which is back before any device
 * resumes (AcpiLeaveSleepState comes before pmf_system_resume).  A
 * PCC subspace is shared memory and a doorbell with no state here to
 * bring back.
 */
static bool
cppc_suspend(device_t self, const pmf_qual_t *qual)
{
	struct cppc_softc * const sc = device_private(self);

	if (sc->sc_auto && sc->sc_ok && cppc_domains != NULL &&
	    cppc_domains[sc->sc_domain].cd_domain != NULL) {
		sc->sc_suspended = cppc_domains[sc->sc_domain].cd_domain;
		cpufreq_domain_suspend(sc->sc_suspended);
	}
	return true;
}

static void
cppc_resume_cpu(struct cppc_softc *sc)
{

	if (!sc->sc_ok)
		return;
	/* The registers hold nothing of ours: the highest level first.  */
	sc->sc_written = false;
	sc->sc_ok = cppc_start(sc);
}

static void
cppc_resume_xc(void *arg1, void *arg2)
{

	cppc_resume_cpu(arg1);
}

static bool
cppc_resume(device_t self, const pmf_qual_t *qual)
{
	struct cppc_softc * const sc = device_private(self);
	const bool was = sc->sc_ok;

	if (sc->sc_oncpu)
		xc_wait(xc_unicast(0, cppc_resume_xc, sc, NULL,
		    sc->sc_cpuinfo));
	else
		cppc_resume_cpu(sc);
	if (was && !sc->sc_ok)
		aprint_error_dev(self, "after the resume: %s: the CPU's "
		    "rate is no longer governed from here\n", sc->sc_why);
	if (sc->sc_suspended != NULL) {
		cpufreq_domain_resume(sc->sc_suspended);
		sc->sc_suspended = NULL;
	}
	return true;
}
