/*	$NetBSD: hwmon.h,v 1.1 2014/07/16 20:59:58 riastradh Exp $	*/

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

#ifndef	_LINUX_HWMON_H_
#define	_LINUX_HWMON_H_

#include <linux/device.h>

/*
 * Hardware monitoring: a driver registers a hwmon device whose sensor
 * attributes (temp1_input, fan1_input, power1_average, ...) Linux shows
 * in sysfs.  Here the device is created so that drivers work, and its
 * attributes are not shown yet.  XXX They should appear in envsys(4),
 * as envstat(8) sensors.
 */
#define	hwmon_device_register_with_groups	linux_hwmon_device_register_with_groups
#define	devm_hwmon_device_register_with_groups	linux_devm_hwmon_device_register_with_groups
#define	hwmon_device_unregister			linux_hwmon_device_unregister

struct device *
	hwmon_device_register_with_groups(struct device *, const char *,
	    void *, const struct attribute_group **);
struct device *
	devm_hwmon_device_register_with_groups(struct device *, const char *,
	    void *, const struct attribute_group **);
void	hwmon_device_unregister(struct device *);

#endif	/* _LINUX_HWMON_H_ */
