/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel side of t_timecounter: writing to kern.tc_test.run makes a 64-bit
 * timecounter the clock's for a while whose readings now and then are a
 * little older than earlier ones, as those of another CPU may be.  The
 * outcome, "ok" or what went wrong, is in kern.tc_test.result.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/timetc.h>

#include <machine/cpu_counter.h>

#include "../h_tester_run.h"

static char result[128];
static struct sysctllog *clog;
static volatile u_int reads;
static uint64_t back;

static uint64_t
back_get64(struct timecounter *tc)
{
	const uint64_t now = cpu_counter();

	return atomic_inc_uint_nv(&reads) % 3 == 0 ? now - back : now;
}

static u_int
back_get(struct timecounter *tc)
{

	return (u_int)back_get64(tc);
}

static struct timecounter back_tc = {
	.tc_get_timecount = back_get,
	.tc_counter_mask = ~0U,
	.tc_get_timecount64 = back_get64,
	.tc_counter_mask64 = ~(uint64_t)0,
	.tc_name = "backwards",
	.tc_quality = 1000000,
};

static void
run(void)
{
	const uint64_t f = cpu_frequency(curcpu());
	struct bintime b0, b1, last, now;
	uint64_t c0, c1, ms, want, n = 0;
	int error;

	if (!cpu_hascounter() || f == 0) {
		snprintf(result, sizeof(result), "skip: no CPU counter");
		return;
	}
	back_tc.tc_frequency = f;
	/*
	 * Further back than the last windup, at most a tick ago, or no
	 * reading would be older than that.
	 */
	back = f / hz * 2;
	reads = 0;

	c0 = cpu_counter();
	binuptime(&b0);
	tc_init(&back_tc);
	last = b0;
	do {
		binuptime(&now);
		if (now.sec - last.sec > 5)
			break;
		last = now;
		if (++n % 1000 == 0)
			kpause("tctest", false, 1, NULL);
		c1 = cpu_counter();
	} while (c1 - c0 < 2 * f);
	error = tc_detach(&back_tc);
	c1 = cpu_counter();
	binuptime(&b1);

	bintime_sub(&b1, &b0);
	ms = (uint64_t)b1.sec * 1000 + ((b1.frac >> 32) * 1000 >> 32);
	want = (c1 - c0) / (f / 1000);
	if (error)
		snprintf(result, sizeof(result), "tc_detach: %d", error);
	else if (reads < 1000)
		snprintf(result, sizeof(result), "read only %u times", reads);
	else if (ms > want + 200 || ms + 200 < want)
		snprintf(result, sizeof(result), "%" PRIu64 " ms on the "
		    "clock, %" PRIu64 " ms passed", ms, want);
	else
		snprintf(result, sizeof(result), "ok");
}

static int
run_sysctl(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int error, v = 0;

	node.sysctl_data = &v;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (!tester_begin())
		return ENXIO;
	run();
	tester_end();
	return 0;
}

MODULE(MODULE_CLASS_MISC, tc_tester, NULL);

static int
tc_tester_modcmd(modcmd_t cmd, void *arg)
{
	const struct sysctlnode *root;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		error = sysctl_createv(&clog, 0, NULL, &root, 0,
		    CTLTYPE_NODE, "tc_test", NULL, NULL, 0, NULL, 0,
		    CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &root, NULL,
			    CTLFLAG_READWRITE, CTLTYPE_INT, "run", NULL,
			    run_sysctl, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &root, NULL,
			    0, CTLTYPE_STRING, "result", NULL,
			    NULL, 0, result, sizeof(result),
			    CTL_CREATE, CTL_EOL);
		if (error)
			sysctl_teardown(&clog);
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		return 0;
	default:
		return ENOTTY;
	}
}
