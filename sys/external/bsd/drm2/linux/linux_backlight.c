/*	$NetBSD: linux_backlight.c,v 1.1 2021/12/19 10:46:55 riastradh Exp $	*/

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_backlight.c,v 1.1 2021/12/19 10:46:55 riastradh Exp $");

#include <sys/param.h>
#include <sys/errno.h>
#include <sys/mutex.h>
#include <sys/queue.h>

#include <linux/backlight.h>
#include <linux/err.h>
#include <linux/slab.h>

static kmutex_t linux_backlight_lock;
static LIST_HEAD(, backlight_device) linux_backlights =
    LIST_HEAD_INITIALIZER(linux_backlights);

static void
backlight_device_release(struct device *dev)
{
	struct backlight_device *bd = container_of(dev,
	    struct backlight_device, dev);

	mutex_destroy(&bd->update_lock);
	mutex_destroy(&bd->ops_lock);
	kfree(bd);
}

/*
 * A backlight device named name, child of parent, with the driver's
 * data devdata, methods ops and initial properties props.
 */
struct backlight_device *
backlight_device_register(const char *name, struct device *parent,
    void *devdata, const struct backlight_ops *ops,
    const struct backlight_properties *props)
{
	struct backlight_device *bd;
	int error;

	bd = kzalloc(sizeof(*bd), GFP_KERNEL);
	if (bd == NULL)
		return ERR_PTR(-ENOMEM);
	mutex_init(&bd->ops_lock);
	mutex_init(&bd->update_lock);
	if (props != NULL)
		bd->props = *props;
	if (bd->props.type == 0)
		bd->props.type = BACKLIGHT_RAW;
	bd->ops = ops;
	device_initialize(&bd->dev);
	bd->dev.parent = parent;
	bd->dev.release = backlight_device_release;
	dev_set_drvdata(&bd->dev, devdata);
	error = dev_set_name(&bd->dev, "%s", name);
	if (error) {
		put_device(&bd->dev);
		return ERR_PTR(error);
	}
	mutex_enter(&linux_backlight_lock);
	LIST_INSERT_HEAD(&linux_backlights, bd, nbsd_entry);
	mutex_exit(&linux_backlight_lock);
	return bd;
}

void
backlight_device_unregister(struct backlight_device *bd)
{

	if (bd == NULL)
		return;
	mutex_enter(&linux_backlight_lock);
	LIST_REMOVE(bd, nbsd_entry);
	mutex_exit(&linux_backlight_lock);
	mutex_lock(&bd->ops_lock);
	bd->ops = NULL;
	mutex_unlock(&bd->ops_lock);
	put_device(&bd->dev);
}

/* Apply props through the driver.  */
int
backlight_update_status(struct backlight_device *bd)
{
	int ret = -ENXIO;

	mutex_lock(&bd->update_lock);
	mutex_lock(&bd->ops_lock);
	if (bd->ops != NULL && bd->ops->update_status != NULL)
		ret = (*bd->ops->update_status)(bd);
	mutex_unlock(&bd->ops_lock);
	mutex_unlock(&bd->update_lock);
	return ret;
}

/*
 * Firmware (a hotkey handled in ACPI) changed the brightness: read the
 * hardware's value back into props.  Linux also notifies user space; the
 * NetBSD side reads props on demand.
 */
void
backlight_force_update(struct backlight_device *bd,
    enum backlight_update_reason reason __unused)
{

	mutex_lock(&bd->ops_lock);
	if (bd->ops != NULL && bd->ops->get_brightness != NULL) {
		int brightness = (*bd->ops->get_brightness)(bd);

		if (brightness >= 0)
			bd->props.brightness = brightness;
	}
	mutex_unlock(&bd->ops_lock);
}

/* Set the brightness on behalf of a driver or firmware request.  */
int
backlight_device_set_brightness(struct backlight_device *bd,
    unsigned long brightness)
{
	int ret = -ENXIO;

	mutex_lock(&bd->ops_lock);
	if (bd->ops != NULL) {
		if (brightness > (unsigned long)bd->props.max_brightness) {
			ret = -EINVAL;
		} else {
			bd->props.brightness = brightness;
			ret = 0;
		}
	}
	mutex_unlock(&bd->ops_lock);
	if (ret == 0)
		ret = backlight_update_status(bd);
	return ret;
}

int
backlight_enable(struct backlight_device *bd)
{

	if (bd == NULL)
		return 0;
	bd->props.power = BACKLIGHT_POWER_ON;
	bd->props.state &= ~BL_CORE_FBBLANK;
	return backlight_update_status(bd);
}

int
backlight_disable(struct backlight_device *bd)
{

	if (bd == NULL)
		return 0;
	bd->props.power = BACKLIGHT_POWER_OFF;
	bd->props.state |= BL_CORE_FBBLANK;
	return backlight_update_status(bd);
}

/*
 * NetBSD's side.  The registry lock is held across a driver's
 * update_status, so a backlight cannot be unregistered underneath.
 */

void
linux_backlight_init(void)
{

	mutex_init(&linux_backlight_lock, MUTEX_DEFAULT, IPL_NONE);
}

void
linux_backlight_fini(void)
{

	KASSERT(LIST_EMPTY(&linux_backlights));
	mutex_destroy(&linux_backlight_lock);
}

bool
linux_backlight_present(void)
{
	bool present;

	mutex_enter(&linux_backlight_lock);
	present = !LIST_EMPTY(&linux_backlights);
	mutex_exit(&linux_backlight_lock);
	return present;
}

/* The first registered, LIST_INSERT_HEAD having put it last.  */
static struct backlight_device *
linux_backlight_panel(void)
{
	struct backlight_device *bd, *last = NULL;

	KASSERT(mutex_owned(&linux_backlight_lock));
	LIST_FOREACH(bd, &linux_backlights, nbsd_entry)
		last = bd;
	return last;
}

int
linux_backlight_get(int *valp)
{
	struct backlight_device *bd;
	int error = ENODEV;

	mutex_enter(&linux_backlight_lock);
	if ((bd = linux_backlight_panel()) != NULL &&
	    bd->props.max_brightness > 0) {
		*valp = howmany(bd->props.brightness * 255,
		    bd->props.max_brightness);
		error = 0;
	}
	mutex_exit(&linux_backlight_lock);
	return error;
}

static int
linux_backlight_set_locked(struct backlight_device *bd, int val)
{
	unsigned long level;

	val = MAX(0, MIN(255, val));
	level = howmany((unsigned long)val * bd->props.max_brightness, 255);
	return -backlight_device_set_brightness(bd, level);
}

int
linux_backlight_set(int val)
{
	struct backlight_device *bd;
	int error = ENODEV;

	mutex_enter(&linux_backlight_lock);
	if ((bd = linux_backlight_panel()) != NULL &&
	    bd->props.max_brightness > 0)
		error = linux_backlight_set_locked(bd, val);
	mutex_exit(&linux_backlight_lock);
	return error;
}

/* Brightness keys: delta on the 0-255 scale, at least one level.  */
int
linux_backlight_step(int delta)
{
	struct backlight_device *bd;
	int error = ENODEV, cur, max, level;

	mutex_enter(&linux_backlight_lock);
	if ((bd = linux_backlight_panel()) != NULL &&
	    (max = bd->props.max_brightness) > 0) {
		cur = bd->props.brightness;
		level = cur + (delta * max) / 255;
		if (level == cur && delta != 0)
			level = cur + (delta > 0 ? 1 : -1);
		level = MAX(0, MIN(max, level));
		error = -backlight_device_set_brightness(bd, level);
	}
	mutex_exit(&linux_backlight_lock);
	return error;
}
