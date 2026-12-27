/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Runtime power management (Linux's pm_runtime) for the devices that
 * can (platform devices: linux_pm_runtime_init gives them the state).
 *
 * A device is active or suspended.  Each pm_runtime_get counts a user;
 * the first resumes the device (its device-tree power domain on, then
 * its driver's runtime_resume) unless runtime PM is disabled
 * (disable_depth, 1 until pm_runtime_enable).  pm_runtime_put drops a
 * user; after the last, the device is suspended (runtime_suspend, then
 * the power domain off): at once by the _sync variants, else from a
 * work item, after the autosuspend delay from the last busy mark when
 * the driver asked for autosuspend.
 *
 * Transitions run under the device's lock, so a driver's callbacks
 * never overlap; they must not use runtime PM on their own device.
 *
 * Other devices are always active: users are not counted, resuming
 * succeeds and suspending is refused, as before runtime PM existed.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/jiffies.h>
#include <linux/kconfig_netbsd.h>
#include <linux/of.h>
#include <linux/pm.h>
#include <linux/pm_runtime.h>
#include <linux/workqueue.h>

#ifdef CONFIG_OF
#include <dev/fdt/fdtvar.h>
#include <dev/fdt/fdt_powerdomain.h>
#endif

struct linux_rpm {
	kmutex_t		lock;
	struct device		*dev;
	int			usage;		/* users */
	bool			active;
	bool			dying;		/* no more idle work */
	bool			autosuspend;
	bool			forced;		/* pm_runtime_force_suspend ran */
	bool			forced_active;	/* and the device was active */
	int			delay_ms;	/* autosuspend delay */
	unsigned long		last_busy;	/* jiffies */
	struct delayed_work	idle_work;	/* suspends when idle */
};

/* The device's state; NULL if it is always active.  */
static struct linux_rpm *
rpm_of(struct device *dev)
{
	return dev->power.rpm;
}

static int
rpm_callback(struct device *dev, bool resume)
{
	const struct dev_pm_ops *pm;

	if (dev->power.no_callbacks ||
	    dev->driver == NULL || (pm = dev->driver->pm) == NULL)
		return 0;
	if (resume)
		return pm->runtime_resume ? (*pm->runtime_resume)(dev) : 0;
	return pm->runtime_suspend ? (*pm->runtime_suspend)(dev) : 0;
}

/* Switch the device's power domain, if its node names one.  */
static void
rpm_domain(struct device *dev, bool on)
{
#ifdef CONFIG_OF
	int len;

	if (dev->of_node == NULL || fdtbus_get_prop(dev->of_node->phandle,
		"power-domains", &len) == NULL)
		return;
	if (on)
		(void)fdtbus_powerdomain_enable(dev->of_node->phandle);
	else
		(void)fdtbus_powerdomain_disable(dev->of_node->phandle);
#endif
}

/* Resume the device if it is suspended and may be; lock held.  */
static int
rpm_resume_locked(struct linux_rpm *rpm)
{
	struct device *dev = rpm->dev;
	int error;

	KASSERT(mutex_owned(&rpm->lock));
	if (rpm->active)
		return 0;
	if (dev->power.disable_depth > 0)
		return -EACCES;
	rpm_domain(dev, true);
	/* As on Linux: no longer "suspended" while the driver resumes. */
	dev->power.runtime_status = RPM_RESUMING;
	if ((error = rpm_callback(dev, true)) != 0) {
		dev->power.runtime_status = RPM_SUSPENDED;
		rpm_domain(dev, false);
		return error;
	}
	rpm->active = true;
	dev->power.runtime_status = RPM_ACTIVE;
	rpm->last_busy = jiffies;
	return 0;
}

/* Suspend the device if it is idle and may be; lock held.  */
static int
rpm_suspend_locked(struct linux_rpm *rpm)
{
	struct device *dev = rpm->dev;
	int error;

	KASSERT(mutex_owned(&rpm->lock));
	if (!rpm->active)
		return 0;
	if (rpm->usage > 0 || !dev->power.runtime_auto)
		return -EAGAIN;
	if (dev->power.disable_depth > 0)
		return -EACCES;
	dev->power.runtime_status = RPM_SUSPENDING;
	if ((error = rpm_callback(dev, false)) != 0) {
		dev->power.runtime_status = RPM_ACTIVE;
		return error;		/* stays active */
	}
	rpm_domain(dev, false);
	rpm->active = false;
	dev->power.runtime_status = RPM_SUSPENDED;
	return 0;
}

/* Jiffies until the device may be suspended; 0 if it may now.  */
/* A negative autosuspend delay: the driver wants it never suspended.  */
static bool
rpm_never_idle(struct linux_rpm *rpm)
{
	return rpm->autosuspend && rpm->delay_ms < 0;
}

static unsigned long
rpm_idle_wait(struct linux_rpm *rpm)
{
	unsigned long expires;

	if (!rpm->autosuspend || rpm->delay_ms == 0)
		return 0;
	expires = rpm->last_busy + msecs_to_jiffies(rpm->delay_ms);
	return time_after(expires, jiffies) ? expires - jiffies : 0;
}

static void
rpm_idle_work(struct work_struct *work)
{
	struct linux_rpm *rpm = container_of(work, struct linux_rpm,
	    idle_work.work);
	unsigned long wait;

	mutex_enter(&rpm->lock);
	if (rpm->usage == 0 && rpm->active && !rpm->dying &&
	    !rpm_never_idle(rpm)) {
		if ((wait = rpm_idle_wait(rpm)) != 0)
			schedule_delayed_work(&rpm->idle_work, wait);
		else
			(void)rpm_suspend_locked(rpm);
	}
	mutex_exit(&rpm->lock);
}

/* After the last user: suspend now (sync) or when idle long enough.  */
static int
rpm_idle_locked(struct linux_rpm *rpm, bool sync)
{
	if (rpm->usage > 0 || !rpm->active || rpm->dying ||
	    rpm_never_idle(rpm))
		return 0;
	if (sync && rpm_idle_wait(rpm) == 0)
		return rpm_suspend_locked(rpm);
	schedule_delayed_work(&rpm->idle_work, rpm_idle_wait(rpm));
	return 0;
}

/*
 * A device that can: its state from creation, so that what a driver
 * sets up before enabling (a use counted, the state it is in, the
 * autosuspend delay) holds.  Disabled once, allowed, suspended, as on
 * Linux.
 */
void
linux_pm_runtime_init(struct device *dev)
{
	struct linux_rpm *rpm;

	rpm = kmem_zalloc(sizeof(*rpm), KM_SLEEP);
	mutex_init(&rpm->lock, MUTEX_DEFAULT, IPL_NONE);
	rpm->dev = dev;
	INIT_DELAYED_WORK(&rpm->idle_work, rpm_idle_work);
	dev->power.disable_depth = 1;
	dev->power.runtime_auto = true;
	dev->power.runtime_status = RPM_SUSPENDED;
	dev->power.rpm = rpm;
}

void
pm_runtime_enable(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	mutex_enter(&rpm->lock);
	if (dev->power.disable_depth > 0)
		dev->power.disable_depth--;
	mutex_exit(&rpm->lock);
}

void
pm_runtime_disable(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	cancel_delayed_work_sync(&rpm->idle_work);
	mutex_enter(&rpm->lock);
	dev->power.disable_depth++;
	mutex_exit(&rpm->lock);
}

/*
 * System sleep for a device whose sleep is its runtime suspend
 * (DEFINE_RUNTIME_DEV_PM_OPS): suspend it now, runtime PM disabled,
 * whoever uses it; pm_runtime_force_resume brings it back if it was
 * up and is in use (else the next user resumes it).
 */
int
pm_runtime_force_suspend(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error;

	if (rpm == NULL)
		return 0;
	pm_runtime_disable(dev);
	mutex_enter(&rpm->lock);
	rpm->forced_active = rpm->active;
	if (rpm->active) {
		if ((error = rpm_callback(dev, false)) != 0) {
			mutex_exit(&rpm->lock);
			pm_runtime_enable(dev);
			return error;
		}
		rpm_domain(dev, false);
		rpm->active = false;
		dev->power.runtime_status = RPM_SUSPENDED;
	}
	rpm->forced = true;
	mutex_exit(&rpm->lock);
	return 0;
}

int
pm_runtime_force_resume(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error = 0;

	if (rpm == NULL)
		return 0;
	mutex_enter(&rpm->lock);
	if (!rpm->forced) {
		/* Not ours to undo: the driver's own disable stays.  */
		mutex_exit(&rpm->lock);
		return 0;
	}
	/* Back up only what was up and has users; idle stays down.  */
	if (rpm->forced_active && rpm->usage > 0) {
		rpm_domain(dev, true);
		if ((error = rpm_callback(dev, true)) != 0) {
			rpm_domain(dev, false);
		} else {
			rpm->active = true;
			dev->power.runtime_status = RPM_ACTIVE;
			rpm->last_busy = jiffies;
		}
	}
	rpm->forced = false;
	mutex_exit(&rpm->lock);
	pm_runtime_enable(dev);
	return error;
}

static void
rpm_devm_disable(void *cookie)
{
	pm_runtime_disable(cookie);
}

int
devm_pm_runtime_enable(struct device *dev)
{
	pm_runtime_enable(dev);
	return devm_add_action_or_reset(dev, rpm_devm_disable, dev);
}

/* The driver lets the device suspend when idle (the default).  */
void
pm_runtime_allow(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	mutex_enter(&rpm->lock);
	if (!dev->power.runtime_auto) {
		dev->power.runtime_auto = true;
		rpm->usage--;
		(void)rpm_idle_locked(rpm, false);
	}
	mutex_exit(&rpm->lock);
}

/* Not while the system runs: as a user that never goes.  */
void
pm_runtime_forbid(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	mutex_enter(&rpm->lock);
	if (dev->power.runtime_auto) {
		dev->power.runtime_auto = false;
		rpm->usage++;
		(void)rpm_resume_locked(rpm);
	}
	mutex_exit(&rpm->lock);
}

/* A user; resume the device for it.  Counted even if that fails.  */
int
pm_runtime_get_sync(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error;

	if (rpm == NULL)
		return 0;
	mutex_enter(&rpm->lock);
	rpm->usage++;
	error = rpm_resume_locked(rpm);
	mutex_exit(&rpm->lock);
	return error;
}

/*
 * Linux resumes asynchronously here; resuming at once is as good for
 * the callers, which are not in interrupt context.
 */
int
pm_runtime_get(struct device *dev)
{
	return pm_runtime_get_sync(dev);
}

/* A user, if the device can be resumed; none counted otherwise.  */
int
pm_runtime_resume_and_get(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error;

	if (rpm == NULL)
		return 0;
	mutex_enter(&rpm->lock);
	if ((error = rpm_resume_locked(rpm)) == 0)
		rpm->usage++;
	mutex_exit(&rpm->lock);
	return error;
}

void
pm_runtime_get_noresume(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	mutex_enter(&rpm->lock);
	rpm->usage++;
	mutex_exit(&rpm->lock);
}

/* If active, count a user and say so (1); else 0 (-EINVAL if off).  */
int
pm_runtime_get_if_active(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int ret;

	if (rpm == NULL)
		return 1;
	mutex_enter(&rpm->lock);
	if (dev->power.disable_depth > 0) {
		ret = -EINVAL;
	} else if (rpm->active) {
		rpm->usage++;
		ret = 1;
	} else {
		ret = 0;
	}
	mutex_exit(&rpm->lock);
	return ret;
}

/* As get_if_active, but only if it has users already.  */
int
pm_runtime_get_if_in_use(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int ret;

	if (rpm == NULL)
		return 1;
	mutex_enter(&rpm->lock);
	if (dev->power.disable_depth > 0) {
		ret = -EINVAL;
	} else if (rpm->active && rpm->usage > 0) {
		rpm->usage++;
		ret = 1;
	} else {
		ret = 0;
	}
	mutex_exit(&rpm->lock);
	return ret;
}

static int
rpm_put(struct device *dev, bool sync, bool idle)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error = 0;

	if (rpm == NULL)
		return 0;
	mutex_enter(&rpm->lock);
	KASSERTMSG(rpm->usage > 0, "%s: runtime PM put without get",
	    dev_name(dev));
	if (rpm->usage > 0 && --rpm->usage == 0 && idle)
		error = rpm_idle_locked(rpm, sync);
	mutex_exit(&rpm->lock);
	return error;
}

int
pm_runtime_put(struct device *dev)
{
	return rpm_put(dev, false, true);
}

int
pm_runtime_put_autosuspend(struct device *dev)
{
	return rpm_put(dev, false, true);
}

int
pm_runtime_put_sync(struct device *dev)
{
	return rpm_put(dev, true, true);
}

int
pm_runtime_put_sync_suspend(struct device *dev)
{
	return rpm_put(dev, true, true);
}

void
pm_runtime_put_noidle(struct device *dev)
{
	(void)rpm_put(dev, false, false);
}

void
pm_runtime_mark_last_busy(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm != NULL)
		atomic_store_relaxed(&rpm->last_busy, jiffies);
}

/* Record the state the device is in (runtime PM disabled).  */
static int
rpm_set_status(struct device *dev, bool active)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error = 0;

	if (rpm == NULL)
		return 0;
	mutex_enter(&rpm->lock);
	if (dev->power.disable_depth == 0) {
		error = -EAGAIN;
	} else if (rpm->active != active) {
		rpm_domain(dev, active);
		rpm->active = active;
		dev->power.runtime_status = active ? RPM_ACTIVE :
		    RPM_SUSPENDED;
	}
	mutex_exit(&rpm->lock);
	return error;
}

int
pm_runtime_set_active(struct device *dev)
{
	return rpm_set_status(dev, true);
}

int
pm_runtime_set_suspended(struct device *dev)
{
	return rpm_set_status(dev, false);
}

void
pm_runtime_set_autosuspend_delay(struct device *dev, int ms)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	mutex_enter(&rpm->lock);
	rpm->delay_ms = ms;
	mutex_exit(&rpm->lock);
}

static void
rpm_use_autosuspend(struct device *dev, bool use)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	mutex_enter(&rpm->lock);
	rpm->autosuspend = use;
	(void)rpm_idle_locked(rpm, false);
	mutex_exit(&rpm->lock);
}

void
pm_runtime_use_autosuspend(struct device *dev)
{
	rpm_use_autosuspend(dev, true);
}

void
pm_runtime_dont_use_autosuspend(struct device *dev)
{
	rpm_use_autosuspend(dev, false);
}

int
pm_runtime_resume(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error;

	if (rpm == NULL)
		return 0;
	mutex_enter(&rpm->lock);
	error = rpm_resume_locked(rpm);
	mutex_exit(&rpm->lock);
	return error;
}

int
pm_runtime_suspend(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);
	int error;

	if (rpm == NULL)
		return -EAGAIN;
	mutex_enter(&rpm->lock);
	error = rpm_suspend_locked(rpm);
	mutex_exit(&rpm->lock);
	return error;
}

int
pm_runtime_autosuspend(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return -EAGAIN;
	mutex_enter(&rpm->lock);
	(void)rpm_idle_locked(rpm, false);
	mutex_exit(&rpm->lock);
	return 0;
}

bool
pm_runtime_suspended(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	return rpm != NULL && dev->power.disable_depth == 0 &&
	    !atomic_load_relaxed(&rpm->active);
}

/*
 * As on Linux, by the state recorded: a device being resumed is not
 * suspended (its driver's resume touches the hardware), one being
 * suspended is not active.
 */
bool
pm_runtime_status_suspended(struct device *dev)
{
	return rpm_of(dev) != NULL &&
	    atomic_load_relaxed(&dev->power.runtime_status) == RPM_SUSPENDED;
}

bool
pm_runtime_active(struct device *dev)
{
	return rpm_of(dev) == NULL ||
	    atomic_load_relaxed(&dev->power.runtime_status) == RPM_ACTIVE ||
	    dev->power.disable_depth > 0;
}

/* When an autosuspend would happen, in ns since boot; 0 if not set.  */
uint64_t
pm_runtime_autosuspend_expiration(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL || !rpm->autosuspend || rpm->delay_ms <= 0)
		return 0;	/* none, or never */
	return (uint64_t)jiffies_to_msecs(rpm->last_busy +
	    msecs_to_jiffies(rpm->delay_ms)) * 1000000;
}

/* Called when a capable device goes: no suspend work may remain.  */
void
linux_pm_runtime_fini(struct device *dev)
{
	struct linux_rpm *rpm = rpm_of(dev);

	if (rpm == NULL)
		return;
	/* A running idle work may not queue itself again.  */
	mutex_enter(&rpm->lock);
	rpm->dying = true;
	mutex_exit(&rpm->lock);
	cancel_delayed_work_sync(&rpm->idle_work);
	dev->power.rpm = NULL;
	mutex_destroy(&rpm->lock);
	kmem_free(rpm, sizeof(*rpm));
}
