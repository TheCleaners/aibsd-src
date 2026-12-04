/*	$NetBSD: backlight.h,v 1.3 2021/12/19 10:40:03 riastradh Exp $	*/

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

#ifndef _LINUX_BACKLIGHT_H_
#define _LINUX_BACKLIGHT_H_

#include <sys/queue.h>

#include <linux/device.h>
#include <linux/mutex.h>

/*
 * Backlights: a driver registers a backlight device with its brightness
 * range and the methods to apply and read the brightness.  Here the
 * device exists and the methods work through backlight_update_status;
 * XXX nothing outside the driver sets the brightness yet (it should be
 * wsdisplay's brightness parameter, with the console bridge).
 */
enum backlight_type {
	BACKLIGHT_RAW = 1,	/* the hardware's own register */
	BACKLIGHT_PLATFORM,
	BACKLIGHT_FIRMWARE,
	BACKLIGHT_TYPE_MAX,
};

enum backlight_scale {
	BACKLIGHT_SCALE_UNKNOWN = 0,
	BACKLIGHT_SCALE_LINEAR,
	BACKLIGHT_SCALE_NON_LINEAR,
};

#define	BACKLIGHT_POWER_ON	0
#define	BACKLIGHT_POWER_REDUCED	1
#define	BACKLIGHT_POWER_OFF	4

/* Why the brightness changed behind the driver's back.  */
enum backlight_update_reason {
	BACKLIGHT_UPDATE_HOTKEY,
	BACKLIGHT_UPDATE_SYSFS,
};

#define	BL_CORE_SUSPENDED	__BIT(0)
#define	BL_CORE_FBBLANK		__BIT(1)
#define	BL_CORE_SUSPENDRESUME	__BIT(0)	/* ops->options */

struct backlight_properties {
	int			brightness;
	int			max_brightness;
	int			power;		/* BACKLIGHT_POWER_* */
	enum backlight_type	type;
	unsigned int		state;		/* BL_CORE_* */
	enum backlight_scale	scale;
};

struct backlight_device;

struct backlight_ops {
	unsigned int	options;
	int	(*update_status)(struct backlight_device *);
	int	(*get_brightness)(struct backlight_device *);
	bool	(*controls_device)(struct backlight_device *, struct device *);
};

struct backlight_device {
	struct backlight_properties	props;
	const struct backlight_ops	*ops;
	struct mutex			ops_lock;
	struct mutex			update_lock;
	struct device			dev;
	LIST_ENTRY(backlight_device)	nbsd_entry;	/* registered */
};

#define	backlight_device_register	linux_backlight_device_register
#define	backlight_device_unregister	linux_backlight_device_unregister
#define	backlight_disable		linux_backlight_disable
#define	backlight_enable		linux_backlight_enable
#define	backlight_device_set_brightness	linux_backlight_device_set_brightness
#define	backlight_update_status		linux_backlight_update_status
#define	backlight_force_update		linux_backlight_force_update

struct backlight_device *
	backlight_device_register(const char *, struct device *, void *,
	    const struct backlight_ops *, const struct backlight_properties *);
void	backlight_device_unregister(struct backlight_device *);
int	backlight_update_status(struct backlight_device *);
void	backlight_force_update(struct backlight_device *,
	    enum backlight_update_reason);
int	backlight_device_set_brightness(struct backlight_device *,
	    unsigned long);
int	backlight_disable(struct backlight_device *);
int	backlight_enable(struct backlight_device *);

/*
 * NetBSD's side: the panel's brightness for wscons (genfb's brightness
 * parameter and keys), on a 0-255 scale; the first backlight registered
 * is the panel's.  Errors are error(2) numbers, ENODEV with none.
 */
void	linux_backlight_init(void);
void	linux_backlight_fini(void);
bool	linux_backlight_present(void);
int	linux_backlight_get(int *);
int	linux_backlight_set(int);
int	linux_backlight_step(int);

static inline void *
bl_get_data(struct backlight_device *bd)
{

	return dev_get_drvdata(&bd->dev);
}

static inline int
backlight_get_brightness(const struct backlight_device *bd)
{

	return bd->props.power == BACKLIGHT_POWER_ON ? bd->props.brightness :
	    0;
}

#endif  /* _LINUX_BACKLIGHT_H_ */
