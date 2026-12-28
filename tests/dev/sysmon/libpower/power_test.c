/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/cpu.h>
#include <sys/cpufreq.h>
#include <sys/device.h>
#include <sys/kernel.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/power.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/xcall.h>

#include <dev/sysmon/sysmonvar.h>

#include <prop/proplib.h>

#include "power_test.h"

static kmutex_t			ptest_lock;
static unsigned			ptest_nevents;
static char			ptest_last[128];
static struct sysmon_pswitch	ptest_pswitch[PTEST_ADAPTERS];
static struct cpufreq_domain	*ptest_cd;
static struct cpufreq_req	*ptest_fw;
static unsigned			ptest_lo, ptest_hi, ptest_pref;
static volatile unsigned	ptest_temp = 40;
static struct lwp		ptest_idle;	/* nobody runs it */
static volatile bool		ptest_disturbing;

static int
ptest_insert(const char *event, prop_dictionary_t ev)
{
	const char *profile = "?", *effective = "?", *degraded = "?";
	char was[32];

	if (strcmp(event, "power-profile") != 0)
		return EOPNOTSUPP;
	(void)prop_dictionary_get_string(ev, "PROFILE", &profile);
	(void)prop_dictionary_get_string(ev, "EFFECTIVE", &effective);
	(void)prop_dictionary_get_string(ev, "DEGRADED", &degraded);
	mutex_enter(&ptest_lock);
	ptest_nevents++;
	snprintf(ptest_last, sizeof(ptest_last), "%s %s %s", profile,
	    effective, degraded);
	mutex_exit(&ptest_lock);
	prop_object_release(ev);

	/* The kernel has looked at the profile, and is not done yet. */
	if (ptest_disturbing) {
		ptest_disturbing = false;
		if (ptest_sysctl_set("power.profile", "power-saver", was,
		    sizeof(was)) != 0 ||
		    ptest_sysctl_set("cpufreq.test.preference", "-1", NULL,
		    0) != 0 ||
		    ptest_sysctl_set("power.profile", was, NULL, 0) != 0)
			panic("%s", __func__);
	}
	return 0;
}

void
ptest_disturb(void)
{

	ptest_disturbing = true;
}

void
ptest_init(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	mutex_init(&ptest_lock, MUTEX_DEFAULT, IPL_NONE);
	/* What a CPU runs is never this, so that it is always busy. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (ci->ci_data.cpu_idlelwp == NULL)
			ci->ci_data.cpu_idlelwp = &ptest_idle;
	}
	devmon_insert_vec = ptest_insert;
}

unsigned
ptest_event(char *buf, size_t len)
{
	unsigned n;

	mutex_enter(&ptest_lock);
	strlcpy(buf, ptest_last, len);
	n = ptest_nevents;
	mutex_exit(&ptest_lock);
	return n;
}

/* Finds "a.b" below kern, and reads, writes, or both. */
static int
ptest_sysctl(const char *path, char *old, size_t oldlen, const char *new)
{
	const struct sysctlnode *node = NULL;
	char name[SYSCTL_NAMELEN];
	int mib[CTL_MAXNAME], error, val, newval;
	const char *p, *dot;
	size_t len;
	u_int n = 0, i;

	mib[n++] = CTL_KERN;
	sysctl_lock(new != NULL);
	error = sysctl_locate(curlwp, mib, n, &node, NULL);
	for (p = path; error == 0; p = dot + 1) {
		dot = strchr(p, '.');
		strlcpy(name, p, dot == NULL ? sizeof(name) :
		    MIN(sizeof(name), (size_t)(dot - p) + 1));
		if (SYSCTL_TYPE(node->sysctl_flags) != CTLTYPE_NODE) {
			error = ENOENT;
			break;
		}
		for (i = 0; i < node->sysctl_clen; i++) {
			if (strcmp(node->sysctl_child[i].sysctl_name,
			    name) == 0)
				break;
		}
		if (i == node->sysctl_clen || n == CTL_MAXNAME) {
			error = ENOENT;
			break;
		}
		node = &node->sysctl_child[i];
		mib[n++] = node->sysctl_num;
		if (dot == NULL)
			break;
	}
	if (error == 0 && SYSCTL_TYPE(node->sysctl_flags) == CTLTYPE_INT) {
		newval = new != NULL ? (int)strtoll(new, NULL, 10) : 0;
		len = sizeof(val);
		error = sysctl_dispatch(mib, n, old != NULL ? &val : NULL,
		    &len, new != NULL ? &newval : NULL,
		    new != NULL ? sizeof(newval) : 0, mib, NULL, NULL);
		if (error == 0 && old != NULL)
			snprintf(old, oldlen, "%d", val);
	} else if (error == 0) {
		len = oldlen;
		error = sysctl_dispatch(mib, n, old, &len, new,
		    new != NULL ? strlen(new) + 1 : 0, mib, NULL, NULL);
	}
	sysctl_unlock();
	return error;
}

int
ptest_sysctl_get(const char *path, char *buf, size_t len)
{

	return ptest_sysctl(path, buf, len, NULL);
}

/* The old value goes to old, unless that is NULL. */
int
ptest_sysctl_set(const char *path, const char *val, char *old, size_t oldlen)
{

	return ptest_sysctl(path, old, oldlen, val);
}

void
ptest_adapter(unsigned n, int online)
{
	struct sysmon_pswitch * const smpsw = &ptest_pswitch[n];

	KASSERT(n < PTEST_ADAPTERS);
	if (smpsw->smpsw_name == NULL) {
		smpsw->smpsw_name = "testacad";
		smpsw->smpsw_type = PSWITCH_TYPE_ACADAPTER;
		if (sysmon_pswitch_register(smpsw) != 0)
			panic("%s: register", __func__);
	}
	sysmon_pswitch_event(smpsw,
	    online ? PSWITCH_EVENT_PRESSED : PSWITCH_EVENT_RELEASED);
}

void
ptest_adapter_gone(unsigned n)
{

	sysmon_pswitch_unregister(&ptest_pswitch[n]);
	ptest_pswitch[n].smpsw_name = NULL;
}

static int
ptest_set_range(void *cookie, u_int lo, u_int hi, u_int pref)
{

	mutex_enter(&ptest_lock);
	ptest_lo = lo;
	ptest_hi = hi;
	ptest_pref = pref;
	mutex_exit(&ptest_lock);
	return 0;
}

void
ptest_domain(unsigned sustained)
{
	static const u_int rates[] = { 800000, 3800000 };
	struct cpufreq_attach_args ca;

	memset(&ca, 0, sizeof(ca));
	ca.ca_name = "test";
	ca.ca_rates = rates;
	ca.ca_nrates = __arraycount(rates);
	ca.ca_range = ptest_set_range;
	ca.ca_sustained = sustained;
	ptest_cd = cpufreq_domain_register(&ca);
	if (ptest_cd == NULL)
		panic("%s", __func__);
}

void
ptest_domain_gone(void)
{

	if (ptest_fw != NULL)
		cpufreq_req_remove(ptest_fw);
	ptest_fw = NULL;
	cpufreq_domain_unregister(ptest_cd);
	ptest_cd = NULL;
}

void
ptest_firmware(unsigned khz)
{

	if (ptest_fw == NULL)
		ptest_fw = cpufreq_req_add(ptest_cd,
		    CPUFREQ_REQ_MAX | CPUFREQ_REQ_FIRMWARE, khz, "firmware");
	else
		cpufreq_req_update(ptest_fw, khz);
}

void
ptest_policy(int policy, unsigned khz)
{

	cpufreq_domain_policy(ptest_cd, policy, khz);
}

void
ptest_range(unsigned *lo, unsigned *hi, unsigned *pref)
{

	mutex_enter(&ptest_lock);
	*lo = ptest_lo;
	*hi = ptest_hi;
	*pref = ptest_pref;
	mutex_exit(&ptest_lock);
}

void
ptest_sustained(unsigned khz)
{

	cpufreq_domain_sustained(ptest_cd, khz);
}

void
ptest_sleep(void)
{

	cpufreq_domain_suspend(ptest_cd);
}

void
ptest_wake(void)
{

	cpufreq_domain_resume(ptest_cd);
}

static bool
ptest_read(void *cookie, u_int *tempp, u_int *khzp)
{
	const unsigned temp = ptest_temp;

	*tempp = temp * 1000 + 273150;
	*khzp = 0;
	return temp != 0;
}

void
ptest_sensor(void)
{
	const struct cpufreq_sensor cs = {
		.cs_limit = 105 * 1000 + 273150,
		.cs_read = ptest_read,
	};
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	for (CPU_INFO_FOREACH(cii, ci))
		cpufreq_sensor_attach(ci, &cs);
}

void
ptest_sensor_gone(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	for (CPU_INFO_FOREACH(cii, ci))
		cpufreq_sensor_detach(ci);
}

void
ptest_temperature(unsigned temp)
{

	ptest_temp = temp;
}

static void
ptest_tick(void *arg1, void *arg2)
{

	if (cpufreq_cpus != NULL)
		cpufreq_tick(curcpu(), false);
}

void
ptest_run(unsigned ms)
{
	const u_int start = getticks();

	do {
		xc_wait(xc_broadcast(0, ptest_tick, NULL, NULL));
		(void)kpause("ptest", false, 1, NULL);
	} while (getticks() - start < (u_int)mstohz(ms));
}
