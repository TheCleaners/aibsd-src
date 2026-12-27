/*	$NetBSD: pm_runtime.h,v 1.9 2021/12/19 12:10:27 riastradh Exp $	*/

/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_PM_RUNTIME_H_
#define _LINUX_PM_RUNTIME_H_

#include <sys/types.h>
#include <sys/errno.h>
#include <sys/stdbool.h>

#include <linux/device_netbsd.h>
#include <linux/device.h>
#include <linux/notifier.h>

struct device;

/*
 * Runtime power management: powering an idle device down while the
 * system runs, through its driver's runtime_suspend/runtime_resume
 * (and its device-tree power domain).  Devices that can (platform
 * devices, given the state by linux_pm_runtime_init) count their users and are resumed
 * by the first and suspended after the last, at once or after the
 * autosuspend delay.  Others (PCI devices: a GPU's own power-down is
 * not wired up) are always active: resuming succeeds at once and they
 * are never suspended.
 */

#define	pm_runtime_enable		 linux_pm_runtime_enable
#define	devm_pm_runtime_enable		 linux_devm_pm_runtime_enable
#define	pm_runtime_disable		 linux_pm_runtime_disable
#define	pm_runtime_allow		 linux_pm_runtime_allow
#define	pm_runtime_forbid		 linux_pm_runtime_forbid
#define	pm_runtime_get			 linux_pm_runtime_get
#define	pm_runtime_get_noresume		 linux_pm_runtime_get_noresume
#define	pm_runtime_get_sync		 linux_pm_runtime_get_sync
#define	pm_runtime_resume_and_get	 linux_pm_runtime_resume_and_get
#define	pm_runtime_get_if_active	 linux_pm_runtime_get_if_active
#define	pm_runtime_get_if_in_use	 linux_pm_runtime_get_if_in_use
#define	pm_runtime_put			 linux_pm_runtime_put
#define	pm_runtime_put_sync		 linux_pm_runtime_put_sync
#define	pm_runtime_put_sync_suspend	 linux_pm_runtime_put_sync_suspend
#define	pm_runtime_put_autosuspend	 linux_pm_runtime_put_autosuspend
#define	pm_runtime_put_noidle		 linux_pm_runtime_put_noidle
#define	pm_runtime_mark_last_busy	 linux_pm_runtime_mark_last_busy
#define	pm_runtime_set_active		 linux_pm_runtime_set_active
#define	pm_runtime_set_suspended	 linux_pm_runtime_set_suspended
#define	pm_runtime_set_autosuspend_delay	 linux_pm_runtime_set_autosuspend_delay
#define	pm_runtime_use_autosuspend	 linux_pm_runtime_use_autosuspend
#define	pm_runtime_dont_use_autosuspend	 linux_pm_runtime_dont_use_autosuspend
#define	pm_runtime_resume		 linux_pm_runtime_resume
#define	pm_runtime_suspend		 linux_pm_runtime_suspend
#define	pm_runtime_autosuspend		 linux_pm_runtime_autosuspend
#define	pm_runtime_suspended		 linux_pm_runtime_suspended
#define	pm_runtime_status_suspended	 linux_pm_runtime_status_suspended
#define	pm_runtime_active		 linux_pm_runtime_active
#define	pm_runtime_autosuspend_expiration	 linux_pm_runtime_autosuspend_expiration
#define	pm_runtime_force_suspend	 linux_pm_runtime_force_suspend
#define	pm_runtime_force_resume		 linux_pm_runtime_force_resume

void	pm_runtime_enable(struct device *);
int	pm_runtime_force_suspend(struct device *);
int	pm_runtime_force_resume(struct device *);
int	devm_pm_runtime_enable(struct device *);
void	pm_runtime_disable(struct device *);
void	pm_runtime_allow(struct device *);
void	pm_runtime_forbid(struct device *);
int	pm_runtime_get(struct device *);
void	pm_runtime_get_noresume(struct device *);
int	pm_runtime_get_sync(struct device *);
int	pm_runtime_resume_and_get(struct device *);
int	pm_runtime_get_if_active(struct device *);
int	pm_runtime_get_if_in_use(struct device *);
int	pm_runtime_put(struct device *);
int	pm_runtime_put_sync(struct device *);
int	pm_runtime_put_sync_suspend(struct device *);
int	pm_runtime_put_autosuspend(struct device *);
void	pm_runtime_put_noidle(struct device *);
void	pm_runtime_mark_last_busy(struct device *);
int	pm_runtime_set_active(struct device *);
int	pm_runtime_set_suspended(struct device *);
void	pm_runtime_set_autosuspend_delay(struct device *, int);
void	pm_runtime_use_autosuspend(struct device *);
void	pm_runtime_dont_use_autosuspend(struct device *);
int	pm_runtime_resume(struct device *);
int	pm_runtime_suspend(struct device *);
int	pm_runtime_autosuspend(struct device *);
bool	pm_runtime_suspended(struct device *);
bool	pm_runtime_status_suspended(struct device *);
bool	pm_runtime_active(struct device *);
uint64_t pm_runtime_autosuspend_expiration(struct device *);

void	linux_pm_runtime_init(struct device *);	/* device can */
void	linux_pm_runtime_fini(struct device *);	/* device released */

/*
 * The device's runtime PM is bookkeeping only: its driver's runtime
 * callbacks are not called (a sub-device whose power is its parent's).
 */
static inline void
pm_runtime_no_callbacks(struct device *dev)
{
	dev->power.no_callbacks = true;
}

#endif  /* _LINUX_PM_RUNTIME_H_ */
