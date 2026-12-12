/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* callout(9) cases that run in the kernel: see callout_tester.  */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/callout_tester/callout_tester.kmod"
#define	MODULE_NAME	"callout_tester"

static void
run(int n)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[128];
	size_t len = sizeof(result);

	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.callout_test.result", NULL, &len, NULL, 0) != 0
	    && modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));

	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.callout_test.run", NULL, NULL,
		&n, sizeof(n)), 0, "run: %s", strerror(errno));
	len = sizeof(result);
	ATF_REQUIRE_EQ(sysctlbyname("kern.callout_test.result", result, &len,
		NULL, 0), 0);
	(void)modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME));
	if (strncmp(result, "skipped", 7) == 0)
		atf_tc_skip("%s", result);
	ATF_CHECK_MSG(strcmp(result, "ok") == 0, "%s", result);
}

ATF_TC(halt_moved);
ATF_TC_HEAD(halt_moved, tc)
{
	atf_tc_set_md_var(tc, "descr", "callout_halt waits for a running "
	    "function after the callout was scheduled again from another CPU");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(halt_moved, tc)
{

	run(1);
}

/* Callouts with a lock: tests 100 and up of the module, in its order. */
/*
 * The counts that a LOCKDEBUG kernel has of sleeps under the wait
 * message, entered with an adaptive mutex held: without a timeout and
 * with one, over all places.
 */
static void
sleepheld_counts(const char *wmesg, unsigned long long *untimed,
    unsigned long long *timed)
{
	const char *name = "kern.lockdebug.sleepheld";
	unsigned long long u, t;
	char *buf, *line, *last, w[32];
	size_t len;

	*untimed = *timed = 0;
	if (sysctlbyname(name, NULL, &len, NULL, 0) != 0)
		atf_tc_skip("no %s: not a LOCKDEBUG kernel", name);
	len += 4096;
	ATF_REQUIRE((buf = malloc(len)) != NULL);
	ATF_REQUIRE_EQ_MSG(sysctlbyname(name, buf, &len, NULL, 0), 0,
	    "%s: %s", name, strerror(errno));
	for (line = strtok_r(buf, "\n", &last); line != NULL;
	    line = strtok_r(NULL, "\n", &last)) {
		if (sscanf(line, "%llu %llu %31s", &u, &t, w) == 3 &&
		    strcmp(w, wmesg) == 0) {
			*untimed += u;
			*timed += t;
		}
	}
	free(buf);
}

ATF_TC(sleepheld);
ATF_TC_HEAD(sleepheld, tc)
{
	atf_tc_set_md_var(tc, "descr", "a LOCKDEBUG kernel counts the "
	    "sleeps entered with an adaptive mutex held, those with a "
	    "timeout apart from those without");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(sleepheld, tc)
{
	unsigned long long tu0, tt0, wu0, wt0, tu1, tt1, wu1, wt1;

	sleepheld_counts("slhtimed", &tu0, &tt0);
	sleepheld_counts("slhwait", &wu0, &wt0);
	run(2);
	sleepheld_counts("slhtimed", &tu1, &tt1);
	sleepheld_counts("slhwait", &wu1, &wt1);

	/*
	 * One sleep of each kind, each with two mutexes held: the
	 * test's, and the one the tester holds while a test runs.
	 */
	ATF_CHECK_EQ_MSG(tt1 - tt0, 2, "timed %llu -> %llu", tt0, tt1);
	ATF_CHECK_EQ_MSG(tu1 - tu0, 0, "untimed %llu -> %llu", tu0, tu1);
	ATF_CHECK_EQ_MSG(wu1 - wu0, 2, "untimed %llu -> %llu", wu0, wu1);
	ATF_CHECK_EQ_MSG(wt1 - wt0, 0, "timed %llu -> %llu", wt0, wt1);
}

#define	LOCK_TC(tname, num, tdescr)					      \
ATF_TC(tname);								      \
ATF_TC_HEAD(tname, tc)							      \
{									      \
	atf_tc_set_md_var(tc, "descr", tdescr);				      \
	atf_tc_set_md_var(tc, "require.user", "root");			      \
	atf_tc_set_md_var(tc, "timeout", "300");			      \
}									      \
ATF_TC_BODY(tname, tc)							      \
{									      \
									      \
	run(num);							      \
}

LOCK_TC(fire_mtx, 100,
    "The function of a callout with a mutex runs with it held and schedules itself")
LOCK_TC(fire_mtx_unlocked, 101,
    "The function of a callout with a mutex runs with it held and schedules itself (the function releases the lock)")
LOCK_TC(fire_rec, 102,
    "The function of a callout with a recursive mutex runs with it held and schedules itself")
LOCK_TC(fire_rec_unlocked, 103,
    "The function of a callout with a recursive mutex runs with it held and schedules itself (the function releases the lock)")
LOCK_TC(stop_mtx, 104,
    "callout_stop by the holder of a mutex prevents a call that was due")
LOCK_TC(stop_rec, 105,
    "callout_stop by the holder of a recursive mutex prevents a call that was due")
LOCK_TC(stop_rec_recursed, 106,
    "callout_stop by the holder of a recursive mutex prevents a call that was due, from a recursed section")
LOCK_TC(schedule_mtx, 107,
    "callout_schedule by the holder of a mutex replaces a call that was due")
LOCK_TC(schedule_rec, 108,
    "callout_schedule by the holder of a recursive mutex replaces a call that was due")
LOCK_TC(schedule_rec_recursed, 109,
    "callout_schedule by the holder of a recursive mutex replaces a call that was due, from a recursed section")
LOCK_TC(halt_mtx, 110,
    "callout_halt by the holder of a mutex prevents a call that was due")
LOCK_TC(halt_rec, 111,
    "callout_halt by the holder of a recursive mutex prevents a call that was due")
LOCK_TC(stress_mtx, 112,
    "Threads schedule, stop and halt a callout with a mutex; no call that was not asked for")
LOCK_TC(stress_mtx_unlocked, 113,
    "Threads schedule, stop and halt a callout with a mutex; no call that was not asked for (the function releases the lock)")
LOCK_TC(stress_rec, 114,
    "Threads schedule, stop and halt a callout with a recursive mutex; no call that was not asked for")
LOCK_TC(stress_rec_unlocked, 115,
    "Threads schedule, stop and halt a callout with a recursive mutex; no call that was not asked for (the function releases the lock)")
LOCK_TC(destroy_mtx, 116,
    "A callout with a mutex is destroyed right after callout_stop")
LOCK_TC(destroy_rec, 117,
    "A callout with a recursive mutex is destroyed right after callout_stop")
LOCK_TC(halt_stopped, 118,
    "callout_halt after callout_stop waits for a soft interrupt that has the lock to take")
LOCK_TC(barrier_mtx, 119,
    "After callout_lock_barrier the mutex of a stopped and freed callout is destroyed")
LOCK_TC(barrier_rec, 120,
    "After callout_lock_barrier the recursive mutex of a stopped and freed callout is destroyed")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, halt_moved);
	ATF_TP_ADD_TC(tp, sleepheld);
	ATF_TP_ADD_TC(tp, fire_mtx);
	ATF_TP_ADD_TC(tp, fire_mtx_unlocked);
	ATF_TP_ADD_TC(tp, fire_rec);
	ATF_TP_ADD_TC(tp, fire_rec_unlocked);
	ATF_TP_ADD_TC(tp, stop_mtx);
	ATF_TP_ADD_TC(tp, stop_rec);
	ATF_TP_ADD_TC(tp, stop_rec_recursed);
	ATF_TP_ADD_TC(tp, schedule_mtx);
	ATF_TP_ADD_TC(tp, schedule_rec);
	ATF_TP_ADD_TC(tp, schedule_rec_recursed);
	ATF_TP_ADD_TC(tp, halt_mtx);
	ATF_TP_ADD_TC(tp, halt_rec);
	ATF_TP_ADD_TC(tp, stress_mtx);
	ATF_TP_ADD_TC(tp, stress_mtx_unlocked);
	ATF_TP_ADD_TC(tp, stress_rec);
	ATF_TP_ADD_TC(tp, stress_rec_unlocked);
	ATF_TP_ADD_TC(tp, destroy_mtx);
	ATF_TP_ADD_TC(tp, destroy_rec);
	ATF_TP_ADD_TC(tp, halt_stopped);
	ATF_TP_ADD_TC(tp, barrier_mtx);
	ATF_TP_ADD_TC(tp, barrier_rec);
	return atf_no_error();
}
