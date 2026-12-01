/*	$NetBSD: hwmon-sysfs.h,v 1.1 2014/07/16 20:59:58 riastradh Exp $	*/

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

#ifndef	_LINUX_HWMON_SYSFS_H_
#define	_LINUX_HWMON_SYSFS_H_

#include <linux/device.h>
#include <linux/kernel.h>

/*
 * Sensor attributes: a device attribute with an index (and nr), so one
 * show function serves several sensors (temp1_input, temp2_input, ...).
 */
struct sensor_device_attribute {
	struct device_attribute	dev_attr;
	int			index;
};

struct sensor_device_attribute_2 {
	struct device_attribute	dev_attr;
	uint8_t			index;
	uint8_t			nr;
};

#define	to_sensor_dev_attr(a)						      \
	container_of(a, struct sensor_device_attribute, dev_attr)
#define	to_sensor_dev_attr_2(a)						      \
	container_of(a, struct sensor_device_attribute_2, dev_attr)

#define	SENSOR_ATTR(_name, _mode, _show, _store, _index)		      \
	{ .dev_attr = __ATTR(_name, _mode, _show, _store), .index = (_index) }
#define	SENSOR_ATTR_2(_name, _mode, _show, _store, _nr, _index)		      \
	{ .dev_attr = __ATTR(_name, _mode, _show, _store),		      \
	  .index = (_index), .nr = (_nr) }

#define	SENSOR_DEVICE_ATTR(_name, _mode, _show, _store, _index)		      \
	struct sensor_device_attribute sensor_dev_attr_##_name =	      \
	    SENSOR_ATTR(_name, _mode, _show, _store, _index)
#define	SENSOR_DEVICE_ATTR_RO(_name, _func, _index)			      \
	SENSOR_DEVICE_ATTR(_name, 0444, _func##_show, NULL, _index)
#define	SENSOR_DEVICE_ATTR_RW(_name, _func, _index)			      \
	SENSOR_DEVICE_ATTR(_name, 0644, _func##_show, _func##_store, _index)
#define	SENSOR_DEVICE_ATTR_WO(_name, _func, _index)			      \
	SENSOR_DEVICE_ATTR(_name, 0200, NULL, _func##_store, _index)
#define	SENSOR_DEVICE_ATTR_2(_name, _mode, _show, _store, _nr, _index)	      \
	struct sensor_device_attribute_2 sensor_dev_attr_##_name =	      \
	    SENSOR_ATTR_2(_name, _mode, _show, _store, _nr, _index)

#endif	/* _LINUX_HWMON_SYSFS_H_ */
