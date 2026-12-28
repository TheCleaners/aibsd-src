/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Intel Hardware-Controlled Performance States (HWP, "Speed Shift").
 *
 * The processor chooses its own performance level from what it sees
 * of the load, between a lowest and a highest level that the system
 * gives it, leaning towards speed or towards saving by a preference
 * the system gives it too.  That makes it a clock domain whose
 * hardware follows the load itself (cpufreq_domain_register with
 * ca_range): the common layer hands down the range and the
 * preference, and measures no load.
 *
 * Levels are abstract.  One level is 100 MHz, except on the
 * performance cores of a hybrid processor, where the level is scaled
 * so that equal levels mean equal work on both kinds of core.  CPUs
 * with the same levels and the same scale share a domain.
 *
 * Once switched on, HWP stays on until reset, and the P-state
 * controls of old (MSR_PERF_CTL) are ignored: acpicpu(4) leaves its
 * P-states alone when this driver has attached (x86_selfgov_present).
 * To keep the old controls, disable hwp at boot.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/cpu.h>
#include <sys/cpufreq.h>
#include <sys/device.h>
#include <sys/kcpuset.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/systm.h>
#include <sys/xcall.h>

#include <machine/cpufunc.h>
#include <machine/cpuvar.h>
#include <machine/specialreg.h>

#include <x86/cputypes.h>

/* kHz for one level.  */
#define	HWP_UNIT		100000U
#define	HWP_UNIT_HYBRID_CORE	78741U

/* Why a CPU is in no clock domain: hc_why.  */
#define	HWP_WHY_NONE	0
#define	HWP_WHY_NOHWP	1	/* this CPU has no HWP */
#define	HWP_WHY_LEVELS	2	/* its levels make no sense */

struct hwp_cpu {
	device_t	hc_dev;
	bool		hc_attached;
	bool		hc_ok;
	uint8_t		hc_why;
	uint8_t		hc_lowest;
	uint8_t		hc_efficient;
	uint8_t		hc_guaranteed;
	uint8_t		hc_highest;
	u_int		hc_unit;
	u_int		hc_domain;	/* index into hwp_domains */
	uint64_t	hc_request;	/* the request last written */
	uint64_t	hc_aperf, hc_mperf;
	u_int		hc_khz;		/* the rate since the last look */
};

struct hwp_domain {
	struct cpufreq_domain	*hd_domain;
	kcpuset_t		*hd_cpus;
	u_int			hd_rates[2];
	u_int			hd_efficient, hd_guaranteed;	/* kHz */
	char			hd_name[16];
	kmutex_t		hd_lock;	/* one measurement at a time */
	/* The range last handed down, for hwp_range_xc.  */
	u_int			hd_lo, hd_hi, hd_pref;
};

struct hwp_softc {
	device_t		sc_dev;
	struct cpu_info		*sc_ci;
	struct cpufreq_domain	*sc_suspended;	/* told of the suspend */
};

static int	hwp_match(device_t, cfdata_t, void *);
static void	hwp_attach(device_t, device_t, void *);
static int	hwp_detach(device_t, int);
static int	hwp_finalize(device_t);
static bool	hwp_suspend(device_t, const pmf_qual_t *);
static bool	hwp_resume(device_t, const pmf_qual_t *);

static struct hwp_cpu	*hwp_cpus;		/* by cpu_index() */
static struct hwp_domain *hwp_domains;
static u_int		hwp_ndomains;
static bool		hwp_epp, hwp_epb;
static bool		hwp_unusable;	/* the levels make no sense */

CFATTACH_DECL_NEW(hwp, sizeof(struct hwp_softc),
    hwp_match, hwp_attach, hwp_detach, NULL);

static bool
hwp_capable(struct cpu_info *ci)
{
	u_int regs[4];

	if (cpu_vendor != CPUVENDOR_INTEL || cpuid_level < 6)
		return false;
	if ((ci->ci_feat_val[1] & CPUID2_RAZ) != 0)	/* a guest */
		return false;
	x86_cpuid(6, regs);
	return (regs[0] & CPUID_DSPM_HWP) != 0;
}

static int
hwp_match(device_t parent, cfdata_t cf, void *aux)
{
	struct cpufeature_attach_args *cfaa = aux;
	struct cpu_info *ci = cfaa->ci;

	if (strcmp(cfaa->name, "selfgov") != 0)
		return 0;
	/* One for each CPU, and not a second on a later scan.  */
	if (hwp_cpus != NULL && hwp_cpus[cpu_index(ci)].hc_attached)
		return 0;
	if (hwp_unusable)
		return 0;
	/*
	 * The CPUs of a package are alike in this: ask the one at hand.
	 * Above acpicppc(4): this is the processor's own interface.
	 */
	return hwp_capable(ci) ? 2 : 0;
}

static void
hwp_attach(device_t parent, device_t self, void *aux)
{
	struct hwp_softc *sc = device_private(self);
	struct cpufeature_attach_args *cfaa = aux;

	sc->sc_dev = self;
	sc->sc_ci = cfaa->ci;

	aprint_naive("\n");
	aprint_normal(": hardware-controlled performance states\n");

	if (hwp_cpus == NULL) {
		uint64_t caps;

		/*
		 * The other frequency drivers stand back once this one
		 * says it is here, so first see, on the CPU at hand,
		 * that the levels can be used.  The registers answer
		 * only once HWP is on.
		 */
		wrmsr(MSR_PM_ENABLE, rdmsr(MSR_PM_ENABLE) | PM_ENABLE_HWP);
		caps = rdmsr(MSR_HWP_CAPABILITIES);
		if (__SHIFTOUT(caps, HWP_CAP_LOWEST) == 0 ||
		    __SHIFTOUT(caps, HWP_CAP_LOWEST) >
		    __SHIFTOUT(caps, HWP_CAP_HIGHEST)) {
			aprint_error_dev(self, "levels not usable\n");
			hwp_unusable = true;
			return;
		}
		hwp_cpus = kmem_zalloc(maxcpus * sizeof(*hwp_cpus), KM_SLEEP);
		/*
		 * The rest waits for every CPU to run: the registers
		 * are each CPU's own.
		 */
		config_finalize_register(self, hwp_finalize);
	}
	hwp_cpus[cpu_index(sc->sc_ci)].hc_dev = self;
	hwp_cpus[cpu_index(sc->sc_ci)].hc_attached = true;
	hwp_cpus[cpu_index(sc->sc_ci)].hc_ok = true;
	x86_selfgov_present = true;

	(void)pmf_device_register(self, hwp_suspend, hwp_resume);
}

static int
hwp_detach(device_t self, int flags)
{

	/* HWP cannot be switched off again short of a reset.  */
	return EBUSY;
}

/* On each CPU: switch HWP on and note what the CPU can do.  */
static void
hwp_start_xc(void *arg1, void *arg2)
{
	struct cpu_info * const ci = curcpu();
	struct hwp_cpu * const hc = &hwp_cpus[cpu_index(ci)];
	uint64_t caps;
	u_int regs[4];

	if (!hc->hc_ok)
		return;

	x86_cpuid(6, regs);
	if ((regs[0] & CPUID_DSPM_HWP) == 0) {
		hc->hc_ok = false;
		hc->hc_why = HWP_WHY_NOHWP;
		return;
	}

	/* No notifications: nothing here listens.  */
	if ((regs[0] & CPUID_DSPM_HWP_NOTIFY) != 0)
		wrmsr(MSR_HWP_INTERRUPT, 0);
	wrmsr(MSR_PM_ENABLE, rdmsr(MSR_PM_ENABLE) | PM_ENABLE_HWP);

	caps = rdmsr(MSR_HWP_CAPABILITIES);
	hc->hc_highest = __SHIFTOUT(caps, HWP_CAP_HIGHEST);
	hc->hc_lowest = __SHIFTOUT(caps, HWP_CAP_LOWEST);
	hc->hc_efficient = __SHIFTOUT(caps, HWP_CAP_EFFICIENT);
	hc->hc_guaranteed = __SHIFTOUT(caps, HWP_CAP_GUARANTEED);
	if (hc->hc_lowest == 0 || hc->hc_lowest > hc->hc_highest) {
		/*
		 * HWP is on, and stays: the CPU goes on choosing its
		 * level itself, between the limits it woke up with.
		 */
		hc->hc_ok = false;
		hc->hc_why = HWP_WHY_LEVELS;
		return;
	}

	hc->hc_unit = HWP_UNIT;
	if (cpuid_level >= 0x1a) {
		x86_cpuid2(7, 0, regs);
		if ((regs[3] & CPUID_SEF_HYBRID) != 0) {
			x86_cpuid(0x1a, regs);
			if (__SHIFTOUT(regs[0], CPUID_HYBRID_CORETYPE) ==
			    CPUID_HYBRID_CORETYPE_CORE)
				hc->hc_unit = HWP_UNIT_HYBRID_CORE;
		}
	}

	hc->hc_aperf = rdmsr(MSR_APERF);
	hc->hc_mperf = rdmsr(MSR_MPERF);
}

/* On each CPU of the domain: the range and the preference.  */
static void
hwp_range_xc(void *arg1, void *arg2)
{
	struct hwp_domain * const hd = arg1;
	struct cpu_info * const ci = curcpu();
	struct hwp_cpu * const hc = &hwp_cpus[cpu_index(ci)];
	u_int lo, hi;
	uint64_t req;

	if (!hc->hc_ok || !kcpuset_isset(hd->hd_cpus, cpu_index(ci)))
		return;

	/* Not below the floor: round it up; not above the ceiling.  */
	hi = hd->hd_hi / hc->hc_unit;
	hi = MAX(hc->hc_lowest, MIN(hc->hc_highest, hi));
	lo = howmany(hd->hd_lo, hc->hc_unit);
	lo = MAX(hc->hc_lowest, MIN(hi, lo));

	req = __SHIFTIN(lo, HWP_REQ_MIN) | __SHIFTIN(hi, HWP_REQ_MAX);
	if (hwp_epp)
		req |= __SHIFTIN(hd->hd_pref, HWP_REQ_EPP);
	else if (hwp_epb)
		wrmsr(MSR_ENERGY_PERF_BIAS,
		    (rdmsr(MSR_ENERGY_PERF_BIAS) & ~(uint64_t)0xf) |
		    hd->hd_pref * 15 / CPUFREQ_PREF_SAVING);
	wrmsr(MSR_HWP_REQUEST, req);
	hc->hc_request = req;
}

static int
hwp_range(void *cookie, u_int lo, u_int hi, u_int pref)
{
	struct hwp_domain * const hd = cookie;

	/* Only the domain's thread comes here.  */
	hd->hd_lo = lo;
	hd->hd_hi = hi;
	hd->hd_pref = pref;
	xc_wait(xc_broadcast(0, hwp_range_xc, hd, NULL));
	return 0;
}

/* On each CPU: the rate it ran at, while it ran, since the last look.  */
static void
hwp_get_xc(void *arg1, void *arg2)
{
	struct hwp_domain * const hd = arg1;
	struct cpu_info * const ci = curcpu();
	struct hwp_cpu * const hc = &hwp_cpus[cpu_index(ci)];
	uint64_t aperf, mperf, da, dm;

	if (!hc->hc_ok || !kcpuset_isset(hd->hd_cpus, cpu_index(ci)))
		return;

	aperf = rdmsr(MSR_APERF);
	mperf = rdmsr(MSR_MPERF);
	da = aperf - hc->hc_aperf;
	dm = mperf - hc->hc_mperf;
	hc->hc_aperf = aperf;
	hc->hc_mperf = mperf;
	/*
	 * MPERF counts at the rate of the TSC and APERF at the rate
	 * the CPU runs at, both only while it runs.
	 */
	while (dm > UINT32_MAX) {
		da >>= 1;
		dm >>= 1;
	}
	if (dm != 0)
		hc->hc_khz = (u_int)(ci->ci_data.cpu_cc_freq / 1000 * da / dm);
}

/* The highest rate any CPU of the domain ran at since the last look.  */
static u_int
hwp_get(void *cookie)
{
	struct hwp_domain * const hd = cookie;
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	u_int khz = 0;

	mutex_enter(&hd->hd_lock);
	xc_wait(xc_broadcast(0, hwp_get_xc, hd, NULL));
	for (CPU_INFO_FOREACH(cii, ci)) {
		const struct hwp_cpu * const hc = &hwp_cpus[cpu_index(ci)];

		if (hc->hc_ok && kcpuset_isset(hd->hd_cpus, cpu_index(ci)) &&
		    hc->hc_khz > khz)
			khz = hc->hc_khz;
	}
	mutex_exit(&hd->hd_lock);
	return khz;
}

/*
 * The guaranteed level of the domain's CPUs, the lowest where they differ,
 * in kHz: what they hold for any length of time.  0, not known, where the
 * processor has a kind of core whose levels are not steps of 100 MHz: what
 * such a step is depends on the model.
 *
 * The processor may change the level while it runs.  It is read at boot and
 * after a suspend; notifications are off, so a change between is not seen.
 */
static u_int
hwp_sustained(const struct hwp_domain *hd)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	u_int khz = UINT_MAX;

	for (CPU_INFO_FOREACH(cii, ci)) {
		const struct hwp_cpu * const hc = &hwp_cpus[cpu_index(ci)];

		if (!hc->hc_ok)
			continue;
		if (hc->hc_unit != HWP_UNIT)
			return 0;
		if (kcpuset_isset(hd->hd_cpus, cpu_index(ci)))
			khz = MIN(khz, hc->hc_guaranteed * hc->hc_unit);
	}
	return khz == UINT_MAX ? 0 : khz;
}

static int
hwp_finalize(device_t self)
{
	static bool done;
	struct cpufreq_attach_args ca;
	CPU_INFO_ITERATOR cii, cij;
	struct cpu_info *ci, *cj;
	struct hwp_domain *hd;
	u_int regs[4], n = 0;

	if (done)
		return 0;
	done = true;

	x86_cpuid(6, regs);
	hwp_epp = (regs[0] & CPUID_DSPM_HWP_EPP) != 0;
	hwp_epb = (regs[2] & CPUID_DSPM_EPB) != 0;

	xc_wait(xc_broadcast(0, hwp_start_xc, NULL, NULL));

	/* A domain for each set of CPUs with the same levels and scale.  */
	hwp_domains = kmem_zalloc(ncpu * sizeof(*hwp_domains), KM_SLEEP);
	for (CPU_INFO_FOREACH(cii, ci)) {
		struct hwp_cpu * const hc = &hwp_cpus[cpu_index(ci)];

		if (!hc->hc_ok) {
			/*
			 * The first CPU passed and the P-states were
			 * left alone for it; this one did not.  It is
			 * in no clock domain: no limit asked for and
			 * no preference reaches it.
			 */
			if (hc->hc_why == HWP_WHY_LEVELS)
				aprint_error_dev(hc->hc_dev, "levels %u to "
				    "%u not usable: the CPU chooses its rate "
				    "itself, without limits from here\n",
				    hc->hc_lowest, hc->hc_highest);
			else if (hc->hc_why == HWP_WHY_NOHWP)
				aprint_error_dev(hc->hc_dev, "no HWP on this "
				    "CPU: its rate stays as the firmware "
				    "left it\n");
			continue;
		}
		hd = NULL;
		for (CPU_INFO_FOREACH(cij, cj)) {
			const struct hwp_cpu * const ho =
			    &hwp_cpus[cpu_index(cj)];

			if (cj == ci)
				break;
			if (ho->hc_ok && ho->hc_lowest == hc->hc_lowest &&
			    ho->hc_highest == hc->hc_highest &&
			    ho->hc_unit == hc->hc_unit) {
				hd = &hwp_domains[ho->hc_domain];
				hc->hc_domain = ho->hc_domain;
				break;
			}
		}
		if (hd == NULL) {
			hc->hc_domain = n;
			hd = &hwp_domains[n++];
			kcpuset_create(&hd->hd_cpus, true);
			mutex_init(&hd->hd_lock, MUTEX_DEFAULT, IPL_NONE);
			hd->hd_rates[0] = hc->hc_lowest * hc->hc_unit;
			hd->hd_rates[1] = hc->hc_highest * hc->hc_unit;
			hd->hd_efficient = hc->hc_efficient * hc->hc_unit;
			hd->hd_guaranteed = hc->hc_guaranteed * hc->hc_unit;
			snprintf(hd->hd_name, sizeof(hd->hd_name), "%s",
			    cpu_name(ci));
		}
		kcpuset_set(hd->hd_cpus, cpu_index(ci));
	}
	hwp_ndomains = n;

	for (hd = hwp_domains; hd < hwp_domains + n; hd++) {
		const bool flat = hd->hd_rates[0] == hd->hd_rates[1];

		memset(&ca, 0, sizeof(ca));
		ca.ca_name = hd->hd_name;
		ca.ca_cpus = hd->hd_cpus;
		ca.ca_rates = hd->hd_rates;
		ca.ca_nrates = flat ? 1 : 2;
		ca.ca_range = hwp_range;
		ca.ca_get = hwp_get;
		ca.ca_cookie = hd;
		ca.ca_sustained = hwp_sustained(hd);
		hd->hd_domain = cpufreq_domain_register(&ca);
		if (hd->hd_domain == NULL) {
			aprint_error_dev(self,
			    "couldn't register clock domain %s\n",
			    hd->hd_name);
			continue;
		}
		aprint_normal_dev(self, "domain %s: %u to %u MHz, "
		    "most efficient %u, sustained %u%s\n",
		    hd->hd_name, hd->hd_rates[0] / 1000,
		    hd->hd_rates[1] / 1000, hd->hd_efficient / 1000,
		    hd->hd_guaranteed / 1000,
		    hwp_epp ? ", with a preference" : "");
	}
	return 0;
}

/*
 * HWP is off again after a suspend, and a write to its request
 * register a fault until this CPU has switched it on again: the
 * domain's thread stays out from here until hwp_resume has run for
 * every CPU of the domain.
 */
static bool
hwp_suspend(device_t self, const pmf_qual_t *qual)
{
	struct hwp_softc *sc = device_private(self);
	const struct hwp_cpu * const hc = &hwp_cpus[cpu_index(sc->sc_ci)];

	if (hc->hc_ok && hwp_domains != NULL &&
	    hwp_domains[hc->hc_domain].hd_domain != NULL) {
		sc->sc_suspended = hwp_domains[hc->hc_domain].hd_domain;
		cpufreq_domain_suspend(sc->sc_suspended);
	}
	return true;
}

/* On the CPU: HWP on again, and the request it had until the next.  */
static void
hwp_resume_xc(void *arg1, void *arg2)
{
	struct hwp_cpu * const hc = &hwp_cpus[cpu_index(curcpu())];
	u_int regs[4];

	if (!hc->hc_ok)
		return;
	x86_cpuid(6, regs);
	if ((regs[0] & CPUID_DSPM_HWP_NOTIFY) != 0)
		wrmsr(MSR_HWP_INTERRUPT, 0);
	wrmsr(MSR_PM_ENABLE, rdmsr(MSR_PM_ENABLE) | PM_ENABLE_HWP);
	hc->hc_guaranteed = __SHIFTOUT(rdmsr(MSR_HWP_CAPABILITIES),
	    HWP_CAP_GUARANTEED);
	if (hc->hc_request != 0)
		wrmsr(MSR_HWP_REQUEST, hc->hc_request);
	/* What ran while the machine slept is no measurement.  */
	hc->hc_aperf = rdmsr(MSR_APERF);
	hc->hc_mperf = rdmsr(MSR_MPERF);
}

static bool
hwp_resume(device_t self, const pmf_qual_t *qual)
{
	struct hwp_softc *sc = device_private(self);

	xc_wait(xc_unicast(0, hwp_resume_xc, NULL, NULL, sc->sc_ci));
	/* The thread hands the range down again once all are back.  */
	if (sc->sc_suspended != NULL) {
		cpufreq_domain_sustained(sc->sc_suspended, hwp_sustained(
		    &hwp_domains[hwp_cpus[cpu_index(sc->sc_ci)].hc_domain]));
		cpufreq_domain_resume(sc->sc_suspended);
		sc->sc_suspended = NULL;
	}
	return true;
}
