/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What t_power_profile does inside its rump kernel: the parts of drivers
 * that power profiles hear and that they act upon.
 */

#ifndef _TESTS_DEV_SYSMON_POWER_TEST_H_
#define	_TESTS_DEV_SYSMON_POWER_TEST_H_

#ifndef _KERNEL
/* The rump kernel's symbols have a prefix. */
#define	ptest_init		rumpns_ptest_init
#define	ptest_sysctl_get	rumpns_ptest_sysctl_get
#define	ptest_sysctl_set	rumpns_ptest_sysctl_set
#define	ptest_adapter		rumpns_ptest_adapter
#define	ptest_adapter_gone	rumpns_ptest_adapter_gone
#define	ptest_event		rumpns_ptest_event
#define	ptest_disturb		rumpns_ptest_disturb
#define	ptest_domain		rumpns_ptest_domain
#define	ptest_domain_gone	rumpns_ptest_domain_gone
#define	ptest_firmware		rumpns_ptest_firmware
#define	ptest_policy		rumpns_ptest_policy
#define	ptest_range		rumpns_ptest_range
#define	ptest_sustained		rumpns_ptest_sustained
#define	ptest_sleep		rumpns_ptest_sleep
#define	ptest_wake		rumpns_ptest_wake
#define	ptest_sensor		rumpns_ptest_sensor
#define	ptest_sensor_gone	rumpns_ptest_sensor_gone
#define	ptest_temperature	rumpns_ptest_temperature
#define	ptest_run		rumpns_ptest_run
#endif

#define	PTEST_ADAPTERS	10

void	ptest_init(void);

/* A variable below kern: of a string, or of an int as a string. */
int	ptest_sysctl_get(const char *, char *, size_t);
int	ptest_sysctl_set(const char *, const char *, char *, size_t);

/* AC adapters, by number. */
void	ptest_adapter(unsigned, int);
void	ptest_adapter_gone(unsigned);

/*
 * The last event for drvctl(4): "profile effective degraded".  Returns how
 * many there have been.
 */
unsigned ptest_event(char *, size_t);

/*
 * With the next change of the profile, another one is in force for a moment
 * while the kernel acts on it, and the clock domain hears of that one last.
 */
void	ptest_disturb(void);

/*
 * A clock domain "test" of every CPU that governs itself, 800 MHz to 3.8
 * GHz, with a sustained rate (0: none), and a ceiling of the firmware's.
 */
void	ptest_domain(unsigned);
void	ptest_domain_gone(void);
void	ptest_firmware(unsigned);
void	ptest_policy(int, unsigned);
void	ptest_range(unsigned *, unsigned *, unsigned *);
void	ptest_sustained(unsigned);
void	ptest_sleep(void);
void	ptest_wake(void);

/*
 * A temperature sensor of every CPU, limit 105 degrees, and what it says, in
 * degrees; 0: nothing.
 */
void	ptest_sensor(void);
void	ptest_sensor_gone(void);
void	ptest_temperature(unsigned);

/* Keep every CPU busy, as far as its clock ticks tell, for so many ms. */
void	ptest_run(unsigned);

#endif
