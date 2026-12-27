/*	$NetBSD: suspend.h,v 1.4 2022/10/25 23:37:24 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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

#ifndef _LINUX_SUSPEND_H_
#define _LINUX_SUSPEND_H_

#include <linux/reboot.h>
#include <sys/cdefs.h>
#include <sys/stdbool.h>

#define	ksys_sync_helper()	__nothing

/*
 * Notifiers for system sleep and hibernation: not called (NetBSD's
 * drivers learn of sleep through pmf(9), the bridge calls dev_pm_ops).
 */
struct notifier_block;

static inline int
register_pm_notifier(struct notifier_block *nb)
{
	(void)nb;
	return 0;
}

static inline int
unregister_pm_notifier(struct notifier_block *nb)
{
	(void)nb;
	return 0;
}

#define	PM_HIBERNATION_PREPARE	0x0001
#define	PM_POST_HIBERNATION	0x0002
#define	PM_SUSPEND_PREPARE	0x0003
#define	PM_POST_SUSPEND		0x0004
#define	PM_RESTORE_PREPARE	0x0005
#define	PM_POST_RESTORE		0x0006

/*
 * System sleep states.  NetBSD suspends to RAM (ACPI S3); it has no
 * suspend-to-idle (s2idle) and no hibernation, so the target state of a
 * suspend is always PM_SUSPEND_MEM and resume always comes back through
 * the firmware.
 */
typedef int suspend_state_t;

#define	PM_SUSPEND_ON		0
#define	PM_SUSPEND_TO_IDLE	1
#define	PM_SUSPEND_STANDBY	2
#define	PM_SUSPEND_MEM		3
#define	PM_SUSPEND_MAX		4

#define	pm_suspend_target_state		PM_SUSPEND_MEM
#define	pm_resume_via_firmware()	true
#define	pm_suspend_via_firmware()	true
#define	pm_hibernate_is_recovering()	false
#define	pm_hibernation_mode_is_suspend() false

/*
 * Whether the console must leave a device's display for system sleep.
 * wscons does not switch screens then: drivers suspend and resume their
 * displays themselves (fb_set_suspend).
 */
struct device;

static inline void
pm_vt_switch_required(struct device *dev, bool required)
{
	(void)dev;
	(void)required;
}

static inline void
pm_vt_switch_unregister(struct device *dev)
{
	(void)dev;
}

#endif  /* _LINUX_SUSPEND_H_ */
