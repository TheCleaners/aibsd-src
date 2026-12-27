/*	$NetBSD: pm.h,v 1.5 2018/08/27 06:07:20 riastradh Exp $	*/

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

#ifndef _LINUX_PM_H_
#define _LINUX_PM_H_

/* Linux's <linux/pm.h> pulls these in; DRM headers rely on it.  */
#include <linux/suspend.h>
#include <linux/device_netbsd.h>
#include <sys/stdbool.h>

/*
 * Per-device power-management state; NetBSD's pmf(9) does the work.
 * Defined before the includes: <linux/device.h> embeds it, and some of
 * them lead back there.
 */
struct linux_rpm;

/* dev_pm_info.runtime_status */
#define	RPM_ACTIVE	0
#define	RPM_RESUMING	1
#define	RPM_SUSPENDED	2
#define	RPM_SUSPENDING	3

struct dev_pm_info {
	bool		is_prepared;
	bool		is_suspended;
	bool		runtime_auto;
	int		runtime_status;
	unsigned int	disable_depth;	/* runtime PM disabled */
	bool		no_callbacks;	/* the driver's are not called */
	struct linux_rpm *rpm;		/* its state, from first enable */
};

#include <linux/completion.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/util_macros.h>
#include <linux/wait.h>
#include <linux/workqueue.h>

/* Silly stub for i915_suspend.  */

typedef struct {
	int event;
} pm_message_t;

#define	PM_EVENT_PRETHAW		0
#define	PM_EVENT_SUSPEND		1
#define	PM_EVENT_FREEZE			2

struct dev_pm_domain {
	char dummy;		/* XXX */
};

struct dev_pm_ops {
	int	(*prepare)(struct device *);
	void	(*complete)(struct device *);
	int	(*suspend_noirq)(struct device *);
	int	(*resume_noirq)(struct device *);
	int	(*freeze_noirq)(struct device *);
	int	(*thaw_noirq)(struct device *);
	int	(*poweroff_noirq)(struct device *);
	int	(*restore_noirq)(struct device *);
	int	(*runtime_idle)(struct device *);
	int	(*resume)(struct device *);
	int	(*resume_early)(struct device *);
	int	(*suspend)(struct device *);
	int	(*suspend_late)(struct device *);
	int	(*freeze)(struct device *);
	int	(*freeze_late)(struct device *);
	int	(*thaw_early)(struct device *);
	int	(*thaw)(struct device *);
	int	(*poweroff)(struct device *);
	int	(*poweroff_late)(struct device *);
	int	(*restore_early)(struct device *);
	int	(*restore)(struct device *);
	int	(*runtime_suspend)(struct device *);
	int	(*runtime_resume)(struct device *);
};

/*
 * Hints a driver gives the PM core about its system-sleep callbacks
 * (skip them if runtime-suspended, ...), set with dev_pm_set_driver_flags
 * (<linux/device.h>).  Nothing reads them here.
 */
#define	DPM_FLAG_NO_DIRECT_COMPLETE	__BIT(0)
#define	DPM_FLAG_SMART_PREPARE		__BIT(1)
#define	DPM_FLAG_SMART_SUSPEND		__BIT(2)
#define	DPM_FLAG_MAY_SKIP_RESUME	__BIT(3)


/* System sleep callbacks: suspend and resume for every sleep transition.  */
#define	SET_SYSTEM_SLEEP_PM_OPS(suspend_fn, resume_fn)			      \
	.suspend = (suspend_fn),					      \
	.resume = (resume_fn),						      \
	.freeze = (suspend_fn),						      \
	.thaw = (resume_fn),						      \
	.poweroff = (suspend_fn),					      \
	.restore = (resume_fn)
#define	SYSTEM_SLEEP_PM_OPS(suspend_fn, resume_fn)			      \
	SET_SYSTEM_SLEEP_PM_OPS(suspend_fn, resume_fn)

/* Runtime PM callbacks (<linux/pm_runtime.h>).  */
#define	SET_RUNTIME_PM_OPS(suspend_fn, resume_fn, idle_fn)		      \
	.runtime_suspend = (suspend_fn),				      \
	.runtime_resume = (resume_fn),					      \
	.runtime_idle = (idle_fn)
#define	RUNTIME_PM_OPS(suspend_fn, resume_fn, idle_fn)			      \
	SET_RUNTIME_PM_OPS(suspend_fn, resume_fn, idle_fn)

/*
 * A device whose system sleep is its runtime suspend: name, with the
 * runtime callbacks, and pm_runtime_force_* (<linux/pm_runtime.h>)
 * for sleep.
 */
#define	DEFINE_RUNTIME_DEV_PM_OPS(name, suspend_fn, resume_fn, idle_fn)	      \
	const struct dev_pm_ops name = {				      \
		SET_SYSTEM_SLEEP_PM_OPS(pm_runtime_force_suspend,	      \
		    pm_runtime_force_resume),				      \
		SET_RUNTIME_PM_OPS(suspend_fn, resume_fn, idle_fn)	      \
	}

/* CONFIG_PM and CONFIG_PM_SLEEP are on.  */
#define	pm_ptr(p)		(p)
#define	pm_sleep_ptr(p)		(p)

/* The name of the sysfs group of a device's power attributes.  */
static const char power_group_name[] __unused = "power";

/* A bus's PM operations that hand on to its device's driver's own.  */
#define	pm_generic_runtime_suspend	linux_pm_generic_runtime_suspend
#define	pm_generic_runtime_resume	linux_pm_generic_runtime_resume
#define	pm_generic_suspend	linux_pm_generic_suspend
#define	pm_generic_resume	linux_pm_generic_resume
#define	pm_generic_freeze	linux_pm_generic_freeze
#define	pm_generic_thaw	linux_pm_generic_thaw
#define	pm_generic_poweroff	linux_pm_generic_poweroff
#define	pm_generic_restore	linux_pm_generic_restore

int	pm_generic_runtime_suspend(struct device *);
int	pm_generic_runtime_resume(struct device *);
int	pm_generic_suspend(struct device *);
int	pm_generic_resume(struct device *);
int	pm_generic_freeze(struct device *);
int	pm_generic_thaw(struct device *);
int	pm_generic_poweroff(struct device *);
int	pm_generic_restore(struct device *);

#endif  /* _LINUX_PM_H_ */
