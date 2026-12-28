/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Power profiles (kern_power.c): one choice for the machine between speed
 * and saving energy, power_profile(9).
 */

#ifndef _SYS_POWER_PROFILE_H_
#define	_SYS_POWER_PROFILE_H_

#ifndef _KERNEL
#error "no user-serviceable parts inside"
#endif

#include <sys/types.h>

struct hook_desc;

/* The profiles that can be in force, from saving to speed. */
#define	POWER_PROFILE_SAVER		0
#define	POWER_PROFILE_BALANCED		1
#define	POWER_PROFILE_PERFORMANCE	2
#define	POWER_PROFILE_COUNT		3

/* Why the machine does not reach what its profile allows. */
#define	POWER_DEGRADED_HEAT		0	/* close to overheating */
#define	POWER_DEGRADED_SENSOR		1	/* a sensor does not answer */
#define	POWER_DEGRADED_COUNT		2

/* From a thread or a soft interrupt. */
u_int		power_profile(void);
const char	*power_profile_name(u_int);
void		power_source_set(const void *, bool);
void		power_source_gone(const void *);
void		power_degraded(u_int, bool);

/*
 * The hook runs in a thread after the profile in force may have changed, and
 * may sleep.  It asks power_profile() for the profile, and acts on that even
 * if it is the one it has seen before.
 */
struct hook_desc *power_profile_hook_establish(void (*)(void *), void *);
void		power_profile_hook_disestablish(struct hook_desc *);

#endif	/* _SYS_POWER_PROFILE_H_ */
