/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Power profiles, sysctl kern.power, in a rump kernel: with AC adapters, a
 * clock domain and temperature sensors that are not there.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/power.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"
#include "libpower/power_test.h"

/* In the rump kernel: at most this long, ms, for a thread to act. */
#define	PATIENCE	5000

/* A rate of the test's domain, kHz. */
#define	LOWEST		800000
#define	SUSTAINED	1800000
#define	FIRMWARE	1500000
#define	HIGHEST		3800000

static void
start(void)
{

	RZ(rump_init());
	rump_schedule();
	ptest_init();
	rump_unschedule();
}

static const char *
get(const char *var)
{
	static char buf[4][1024];
	static unsigned n;
	char * const b = buf[n++ % 4];
	int error;

	rump_schedule();
	error = ptest_sysctl_get(var, b, sizeof(buf[0]));
	rump_unschedule();
	ATF_REQUIRE_EQ_MSG(error, 0, "%s: %s", var, strerror(error));
	return b;
}

static int
set(const char *var, const char *val)
{
	int error;

	rump_schedule();
	error = ptest_sysctl_set(var, val, NULL, 0);
	rump_unschedule();
	return error;
}

static void
adapter(unsigned n, int online)
{

	rump_schedule();
	ptest_adapter(n, online);
	rump_unschedule();
}

#define	CHECK_VAR(var, val)						\
	ATF_CHECK_STREQ_MSG(get(var), val, "%s is \"%s\", not \"%s\"",	\
	    var, get(var), val)
#define	SET(var, val)							\
	ATF_REQUIRE_EQ_MSG(set(var, val), 0, "%s=%s", var, val)

/* Waits until the domain has been given this range and preference. */
static void
check_range(unsigned line, unsigned lo, unsigned hi, unsigned pref)
{
	unsigned l = 0, h = 0, p = 0, i;

	for (i = 0; i < PATIENCE / 10; i++) {
		rump_schedule();
		ptest_range(&l, &h, &p);
		rump_unschedule();
		if (l == lo && h == hi && p == pref)
			return;
		usleep(10000);
	}
	atf_tc_fail_nonfatal("line %u: range %u to %u, preference %u, "
	    "expected %u to %u, %u: %s", line, l, h, p, lo, hi, pref,
	    get("cpufreq.test.requests"));
}
#define	CHECK_RANGE(lo, hi, pref)	check_range(__LINE__, lo, hi, pref)

/* Waits until the last event is this one. */
static unsigned
check_event(unsigned line, const char *expect)
{
	char buf[128] = "";
	unsigned n = 0, i;

	for (i = 0; i < PATIENCE / 10; i++) {
		rump_schedule();
		n = ptest_event(buf, sizeof(buf));
		rump_unschedule();
		if (strcmp(buf, expect) == 0)
			return n;
		usleep(10000);
	}
	atf_tc_fail_nonfatal("line %u: event \"%s\", expected \"%s\"", line,
	    buf, expect);
	return n;
}
#define	CHECK_EVENT(expect)		check_event(__LINE__, expect)

#define	KERNEL(call)	do {						\
	rump_schedule();						\
	call;								\
	rump_unschedule();						\
} while (0)

ATF_TC(bare);
ATF_TC_HEAD(bare, tc)
{

	atf_tc_set_md_var(tc, "descr", "a machine without adapter, battery "
	    "and clock control has all variables");
}
ATF_TC_BODY(bare, tc)
{

	start();
	CHECK_VAR("power.profile", "auto");
	CHECK_VAR("power.effective", "balanced");
	CHECK_VAR("power.degraded", "");
	CHECK_VAR("power.source", "unknown");
	CHECK_VAR("power.available", "auto power-saver balanced performance");

	SET("power.profile", "performance");
	CHECK_VAR("power.profile", "performance");
	CHECK_VAR("power.effective", "performance");
	CHECK_EVENT("performance performance ");

	ATF_CHECK_EQ(set("power.profile", "turbo"), EINVAL);
	ATF_CHECK_EQ(set("power.profile", ""), EINVAL);
	ATF_CHECK(set("power.profile",
	    "a-name-that-is-longer-than-any-of-the-profiles-has") != 0);
	CHECK_VAR("power.profile", "performance");
	ATF_CHECK(set("power.effective", "balanced") != 0);
	ATF_CHECK(set("power.degraded", "x") != 0);
	CHECK_VAR("power.effective", "performance");
}

ATF_TC(adapter);
ATF_TC_HEAD(adapter, tc)
{

	atf_tc_set_md_var(tc, "descr", "auto follows the AC adapters, a "
	    "choice does not");
}
ATF_TC_BODY(adapter, tc)
{

	start();
	adapter(0, 0);
	CHECK_VAR("power.source", "battery");
	CHECK_VAR("power.effective", "power-saver");
	CHECK_VAR("power.profile", "auto");
	CHECK_EVENT("auto power-saver ");
	adapter(0, 1);
	CHECK_VAR("power.source", "mains");
	CHECK_VAR("power.effective", "balanced");
	CHECK_EVENT("auto balanced ");

	/* A choice stays, whatever the adapter says. */
	SET("power.profile", "performance");
	adapter(0, 0);
	CHECK_VAR("power.source", "battery");
	CHECK_VAR("power.profile", "performance");
	CHECK_VAR("power.effective", "performance");
	/* What it said meanwhile is not lost. */
	SET("power.profile", "auto");
	CHECK_VAR("power.effective", "power-saver");
	SET("power.profile", "power-saver");
	adapter(0, 1);
	CHECK_VAR("power.effective", "power-saver");
	SET("power.profile", "auto");
	CHECK_VAR("power.effective", "balanced");

	/* One adapter of two is enough. */
	adapter(1, 0);
	CHECK_VAR("power.effective", "balanced");
	adapter(0, 0);
	CHECK_VAR("power.effective", "power-saver");
	adapter(1, 1);
	CHECK_VAR("power.effective", "balanced");
	KERNEL(ptest_adapter_gone(1));
	CHECK_VAR("power.effective", "power-saver");
	/* The last one gone: no battery machine any more. */
	KERNEL(ptest_adapter_gone(0));
	CHECK_VAR("power.source", "unknown");
	CHECK_VAR("power.effective", "balanced");
	CHECK_EVENT("auto balanced ");
}

ATF_TC(many_adapters);
ATF_TC_HEAD(many_adapters, tc)
{

	atf_tc_set_md_var(tc, "descr", "more adapters than there is room for");
}
ATF_TC_BODY(many_adapters, tc)
{
	unsigned i;

	start();
	for (i = 0; i < PTEST_ADAPTERS; i++)
		adapter(i, 0);
	CHECK_VAR("power.effective", "power-saver");
	adapter(0, 1);
	CHECK_VAR("power.effective", "balanced");
	for (i = 0; i < PTEST_ADAPTERS; i++)
		KERNEL(ptest_adapter_gone(i));
	CHECK_VAR("power.source", "unknown");
}

ATF_TC(hold);
ATF_TC_HEAD(hold, tc)
{

	atf_tc_set_md_var(tc, "descr", "a daemon can hold a profile and give "
	    "the old one back");
}
ATF_TC_BODY(hold, tc)
{
	char old[64];
	int error;

	start();
	adapter(0, 0);
	/* One call: nobody's change can come between. */
	rump_schedule();
	error = ptest_sysctl_set("power.profile", "performance", old,
	    sizeof(old));
	rump_unschedule();
	ATF_REQUIRE_EQ(error, 0);
	ATF_CHECK_STREQ(old, "auto");
	CHECK_EVENT("performance performance ");
	SET("power.profile", old);
	CHECK_EVENT("auto power-saver ");
}

/* Reads an event for powerd(8) and its dictionary; NULL: there is none. */
static const char *
power_event(int fd, char *script, size_t len)
{
	static char profile[32];
	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	struct plistref pref;
	power_event_t pev;
	const char *str;
	char *xml;

	if (rump_sys_poll(&pfd, 1, 1000) != 1)
		return NULL;
	RL(rump_sys_read(fd, &pev, sizeof(pev)));
	ATF_REQUIRE_EQ(pev.pev_type, POWER_EVENT_SWITCH_STATE_CHANGE);
	memset(&pref, 0, sizeof(pref));
	RL(rump_sys_ioctl(fd, POWER_EVENT_RECVDICT, &pref));
	xml = malloc(pref.pref_len + 1);
	ATF_REQUIRE(xml != NULL);
	memcpy(xml, pref.pref_plist, pref.pref_len);
	xml[pref.pref_len] = '\0';
	/* A line of its own for each: enough to find a value by its key. */
#define	VALUE(key, buf, size)	do {					\
	str = strstr(xml, "<key>" key "</key>");			\
	ATF_REQUIRE_MSG(str != NULL, "no %s: %s", key, xml);		\
	str = strstr(str, "<string>");					\
	ATF_REQUIRE(str != NULL);					\
	strlcpy(buf, str + strlen("<string>"), size);			\
	*strchrnul(buf, '<') = '\0';					\
} while (0)
	VALUE("powerd-script-name", script, len);
	VALUE("powerd-event-name", profile, sizeof(profile));
	free(xml);
	return profile;
}

ATF_TC(powerd);
ATF_TC_HEAD(powerd, tc)
{

	atf_tc_set_md_var(tc, "descr", "powerd(8) hears of the profile in "
	    "force, once per change");
}
ATF_TC_BODY(powerd, tc)
{
	char script[32];
	const char *ev;
	int fd;

	start();
	RL(fd = rump_sys_open("/dev/power", O_RDONLY));
	SET("power.profile", "performance");
	ev = power_event(fd, script, sizeof(script));
	ATF_REQUIRE(ev != NULL);
	ATF_CHECK_STREQ(script, "power_profile");
	ATF_CHECK_STREQ(ev, "performance");

	/* The choice is another, what is in force is not. */
	SET("power.profile", "balanced");
	ev = power_event(fd, script, sizeof(script));
	ATF_REQUIRE(ev != NULL);
	ATF_CHECK_STREQ(ev, "balanced");
	SET("power.profile", "auto");
	ATF_CHECK(power_event(fd, script, sizeof(script)) == NULL);

	/* The adapter's own event is as it was, and comes first. */
	adapter(0, 0);
	ev = power_event(fd, script, sizeof(script));
	ATF_REQUIRE(ev != NULL);
	ATF_CHECK_STREQ(script, "acadapter");
	ATF_CHECK_STREQ(ev, "released");
	ev = power_event(fd, script, sizeof(script));
	ATF_REQUIRE(ev != NULL);
	ATF_CHECK_STREQ(script, "power_profile");
	ATF_CHECK_STREQ(ev, "power-saver");
}

ATF_TC(clock);
ATF_TC_HEAD(clock, tc)
{

	atf_tc_set_md_var(tc, "descr", "the clock domains follow the profile, "
	    "below what the administrator has set");
}
ATF_TC_BODY(clock, tc)
{

	start();
	adapter(0, 1);
	KERNEL(ptest_domain(SUSTAINED));
	CHECK_RANGE(LOWEST, HIGHEST, 128);
	SET("power.profile", "performance");
	CHECK_RANGE(LOWEST, HIGHEST, 0);
	SET("power.profile", "power-saver");
	CHECK_RANGE(LOWEST, SUSTAINED, 255);
	ATF_CHECK(strstr(get("cpufreq.test.requests"),
	    "max 1800000 power-saver") != NULL);
	SET("power.profile", "auto");
	CHECK_RANGE(LOWEST, HIGHEST, 128);
	ATF_CHECK(strstr(get("cpufreq.test.requests"), "power-saver") == NULL);
	adapter(0, 0);
	CHECK_RANGE(LOWEST, SUSTAINED, 255);

	/* The administrator's "not below" goes above the profile's rate. */
	SET("cpufreq.test.min", "2500000");
	CHECK_RANGE(2500000, 2500000, 255);
	ATF_CHECK(strstr(get("cpufreq.test.requests"),
	    "power-saver (set aside)") != NULL);
	/* But not above another ceiling. */
	KERNEL(ptest_firmware(FIRMWARE));
	CHECK_RANGE(FIRMWARE, FIRMWARE, 255);
	KERNEL(ptest_firmware(HIGHEST));
	SET("cpufreq.test.min", "0");
	CHECK_RANGE(LOWEST, SUSTAINED, 255);
	SET("cpufreq.test.max", "1200000");
	CHECK_RANGE(LOWEST, 1200000, 255);
	SET("cpufreq.test.max", "0");

	/* A preference that was set stays until it is given back. */
	SET("cpufreq.test.preference", "64");
	CHECK_RANGE(LOWEST, SUSTAINED, 64);
	SET("power.profile", "performance");
	CHECK_RANGE(LOWEST, HIGHEST, 64);
	SET("cpufreq.test.preference", "-1");
	CHECK_RANGE(LOWEST, HIGHEST, 0);
	ATF_CHECK_EQ(set("cpufreq.test.preference", "-2"), EINVAL);
	ATF_CHECK_EQ(set("cpufreq.test.preference", "256"), EINVAL);

	KERNEL(ptest_domain_gone());
}

ATF_TC(disturbed);
ATF_TC_HEAD(disturbed, tc)
{

	atf_tc_set_md_var(tc, "descr", "a profile that was in force for a "
	    "moment does not stick");
}
ATF_TC_BODY(disturbed, tc)
{

	start();
	KERNEL(ptest_domain(SUSTAINED));
	CHECK_RANGE(LOWEST, HIGHEST, 128);
	KERNEL(ptest_disturb());
	SET("power.profile", "performance");
	usleep(500000);
	CHECK_VAR("power.profile", "performance");
	CHECK_RANGE(LOWEST, HIGHEST, 0);
	KERNEL(ptest_domain_gone());
}

ATF_TC(sustained);
ATF_TC_HEAD(sustained, tc)
{

	atf_tc_set_md_var(tc, "descr", "power-saver without a sustained rate "
	    "and with one that changes");
}
ATF_TC_BODY(sustained, tc)
{

	start();
	SET("power.profile", "power-saver");
	KERNEL(ptest_domain(0));
	CHECK_RANGE(LOWEST, HIGHEST, 255);
	ATF_CHECK(strstr(get("cpufreq.test.requests"), "power-saver") == NULL);
	/* The machine sleeps, and wakes up with another. */
	KERNEL(ptest_sleep());
	KERNEL(ptest_sustained(SUSTAINED));
	KERNEL(ptest_wake());
	CHECK_RANGE(LOWEST, SUSTAINED, 255);
	KERNEL(ptest_sustained(HIGHEST));	/* no news */
	CHECK_RANGE(LOWEST, HIGHEST, 255);
	KERNEL(ptest_sustained(LOWEST - 1));	/* nonsense */
	CHECK_RANGE(LOWEST, HIGHEST, 255);
	KERNEL(ptest_sustained(2000000));
	CHECK_RANGE(LOWEST, 2000000, 255);
	KERNEL(ptest_domain_gone());

	/* In force already when the domain comes. */
	KERNEL(ptest_domain(SUSTAINED));
	CHECK_RANGE(LOWEST, SUSTAINED, 255);
	KERNEL(ptest_domain_gone());
}

/* Runs until the domain may go above the firmware's ceiling. */
static bool
above(void)
{
	unsigned lo, hi = 0, pref, i;

	for (i = 0; i < 50; i++) {
		rump_schedule();
		ptest_run(100);
		ptest_range(&lo, &hi, &pref);
		rump_unschedule();
		if (hi > FIRMWARE)
			return true;
	}
	return false;
}

ATF_TC(heat);
ATF_TC_HEAD(heat, tc)
{

	atf_tc_set_md_var(tc, "descr", "above the firmware's ceiling only "
	    "with a sensor that answers, and a profile or an administrator "
	    "who wants it");
	atf_tc_set_md_var(tc, "timeout", "180");
}
ATF_TC_BODY(heat, tc)
{

	start();
	KERNEL(ptest_domain(0));
	KERNEL(ptest_firmware(FIRMWARE));
	CHECK_VAR("cpufreq.test.thermal", "-1");

	/* No sensor. */
	SET("power.profile", "performance");
	ATF_CHECK(!above());
	ATF_CHECK_EQ(set("cpufreq.test.thermal", "1"), EOPNOTSUPP);
	CHECK_VAR("power.degraded", "");

	/* One comes. */
	KERNEL(ptest_sensor());
	ATF_CHECK(above());
	CHECK_VAR("power.degraded", "");
	ATF_CHECK(strstr(get("cpufreq.test.requests"), "temperature") != NULL);

	/* The other profiles leave the firmware its ceiling. */
	SET("power.profile", "balanced");
	CHECK_RANGE(LOWEST, FIRMWARE, 128);
	ATF_CHECK(!above());
	SET("power.profile", "power-saver");
	ATF_CHECK(!above());

	/* The administrator's word in both directions. */
	SET("cpufreq.test.thermal", "1");
	ATF_CHECK(above());
	SET("cpufreq.test.thermal", "0");
	SET("power.profile", "performance");
	CHECK_RANGE(LOWEST, FIRMWARE, 0);
	ATF_CHECK(!above());
	SET("cpufreq.test.thermal", "-1");
	ATF_CHECK(above());

	/* It stops answering, and answers again. */
	KERNEL(ptest_temperature(0));
	KERNEL(ptest_run(200));
	CHECK_RANGE(LOWEST, FIRMWARE, 0);
	CHECK_VAR("power.degraded", "temperature-sensor-failed");
	CHECK_EVENT("performance performance temperature-sensor-failed");
	KERNEL(ptest_temperature(40));
	ATF_CHECK(above());
	CHECK_VAR("power.degraded", "");

	/* Asleep nobody watches; afterwards it goes on. */
	KERNEL(ptest_sleep());
	CHECK_VAR("power.degraded", "");
	ATF_CHECK(strstr(get("cpufreq.test.requests"), "temperature") == NULL);
	KERNEL(ptest_wake());
	CHECK_RANGE(LOWEST, FIRMWARE, 0);
	ATF_CHECK(above());

	/* The sensor goes away, and another comes. */
	KERNEL(ptest_sensor_gone());
	CHECK_RANGE(LOWEST, FIRMWARE, 0);
	ATF_CHECK(!above());
	KERNEL(ptest_sensor());
	ATF_CHECK(above());

	/* Close to the limit. */
	KERNEL(ptest_temperature(100));
	KERNEL(ptest_run(200));
	CHECK_VAR("power.degraded", "high-operating-temperature");
	CHECK_EVENT("performance performance high-operating-temperature");
	KERNEL(ptest_temperature(40));
	KERNEL(ptest_run(200));
	/* Not at once, or it would come and go. */
	CHECK_VAR("power.degraded", "high-operating-temperature");
	KERNEL(ptest_run(12000));
	CHECK_VAR("power.degraded", "");
	KERNEL(ptest_sensor_gone());
	CHECK_VAR("power.degraded", "");
	KERNEL(ptest_domain_gone());
}

ATF_TC(gone_hot);
ATF_TC_HEAD(gone_hot, tc)
{

	atf_tc_set_md_var(tc, "descr", "a domain that goes away takes its "
	    "reason along");
}
ATF_TC_BODY(gone_hot, tc)
{

	start();
	SET("power.profile", "performance");
	KERNEL(ptest_domain(0));
	KERNEL(ptest_firmware(FIRMWARE));
	KERNEL(ptest_sensor());
	KERNEL(ptest_temperature(100));
	KERNEL(ptest_run(200));
	CHECK_VAR("power.degraded", "high-operating-temperature");
	KERNEL(ptest_domain_gone());
	CHECK_VAR("power.degraded", "");
	CHECK_EVENT("performance performance ");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, bare);
	ATF_TP_ADD_TC(tp, adapter);
	ATF_TP_ADD_TC(tp, many_adapters);
	ATF_TP_ADD_TC(tp, hold);
	ATF_TP_ADD_TC(tp, powerd);
	ATF_TP_ADD_TC(tp, clock);
	ATF_TP_ADD_TC(tp, disturbed);
	ATF_TP_ADD_TC(tp, sustained);
	ATF_TP_ADD_TC(tp, heat);
	ATF_TP_ADD_TC(tp, gone_hot);

	return atf_no_error();
}
