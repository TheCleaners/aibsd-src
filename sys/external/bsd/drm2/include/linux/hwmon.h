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
 * Hardware monitoring: a driver registers a hwmon device with its
 * sensors, either as sysfs attributes (temp1_input, power1_average,
 * ...) or as channels read through hwmon_ops.  They appear in
 * envsys(4), under the name of the driver's device, where envstat(8)
 * shows them, and in sysfs as the files Linux has.  Units are Linux's: millidegrees Celsius, millivolts,
 * milliamperes, microwatts, microjoules, Hz, rpm, and 0-255 for a
 * fan's duty (pwm).
 */

enum hwmon_sensor_types {
	hwmon_chip,
	hwmon_temp,
	hwmon_in,
	hwmon_curr,
	hwmon_power,
	hwmon_energy,
	hwmon_fan,
	hwmon_pwm,
	hwmon_freq,		/* an attribute's only; no channels */
};

/* The attributes of each type, and the bits that say a channel has them. */

enum hwmon_chip_attributes {
	hwmon_chip_update_interval,
};
#define	HWMON_C_UPDATE_INTERVAL	__BIT(hwmon_chip_update_interval)

enum hwmon_temp_attributes {
	hwmon_temp_input,
	hwmon_temp_label,
	hwmon_temp_max,
	hwmon_temp_max_hyst,
	hwmon_temp_crit,
	hwmon_temp_crit_hyst,
	hwmon_temp_emergency,
	hwmon_temp_emergency_hyst,
};
#define	HWMON_T_INPUT		__BIT(hwmon_temp_input)
#define	HWMON_T_LABEL		__BIT(hwmon_temp_label)
#define	HWMON_T_MAX		__BIT(hwmon_temp_max)
#define	HWMON_T_MAX_HYST	__BIT(hwmon_temp_max_hyst)
#define	HWMON_T_CRIT		__BIT(hwmon_temp_crit)
#define	HWMON_T_CRIT_HYST	__BIT(hwmon_temp_crit_hyst)
#define	HWMON_T_EMERGENCY	__BIT(hwmon_temp_emergency)
#define	HWMON_T_EMERGENCY_HYST	__BIT(hwmon_temp_emergency_hyst)

enum hwmon_in_attributes {
	hwmon_in_input,
	hwmon_in_label,
	hwmon_in_min,
	hwmon_in_max,
};
#define	HWMON_I_INPUT		__BIT(hwmon_in_input)
#define	HWMON_I_LABEL		__BIT(hwmon_in_label)
#define	HWMON_I_MIN		__BIT(hwmon_in_min)
#define	HWMON_I_MAX		__BIT(hwmon_in_max)

enum hwmon_curr_attributes {
	hwmon_curr_input,
	hwmon_curr_label,
	hwmon_curr_crit,
};
#define	HWMON_C_INPUT		__BIT(hwmon_curr_input)
#define	HWMON_C_LABEL		__BIT(hwmon_curr_label)
#define	HWMON_C_CRIT		__BIT(hwmon_curr_crit)

enum hwmon_power_attributes {
	hwmon_power_input,
	hwmon_power_average,
	hwmon_power_label,
	hwmon_power_cap,
	hwmon_power_cap_max,
	hwmon_power_max,
	hwmon_power_rated_max,
	hwmon_power_crit,
};
#define	HWMON_P_INPUT		__BIT(hwmon_power_input)
#define	HWMON_P_AVERAGE		__BIT(hwmon_power_average)
#define	HWMON_P_LABEL		__BIT(hwmon_power_label)
#define	HWMON_P_CAP		__BIT(hwmon_power_cap)
#define	HWMON_P_CAP_MAX		__BIT(hwmon_power_cap_max)
#define	HWMON_P_MAX		__BIT(hwmon_power_max)
#define	HWMON_P_RATED_MAX	__BIT(hwmon_power_rated_max)
#define	HWMON_P_CRIT		__BIT(hwmon_power_crit)

enum hwmon_energy_attributes {
	hwmon_energy_input,
	hwmon_energy_label,
};
#define	HWMON_E_INPUT		__BIT(hwmon_energy_input)
#define	HWMON_E_LABEL		__BIT(hwmon_energy_label)

enum hwmon_fan_attributes {
	hwmon_fan_input,
	hwmon_fan_label,
};
#define	HWMON_F_INPUT		__BIT(hwmon_fan_input)
#define	HWMON_F_LABEL		__BIT(hwmon_fan_label)

enum hwmon_pwm_attributes {
	hwmon_pwm_input,
	hwmon_pwm_enable,
};
#define	HWMON_PWM_INPUT		__BIT(hwmon_pwm_input)
#define	HWMON_PWM_ENABLE	__BIT(hwmon_pwm_enable)

struct hwmon_ops {
	umode_t	(*is_visible)(const void *, enum hwmon_sensor_types, u32,
		    int);
	int	(*read)(struct device *, enum hwmon_sensor_types, u32, int,
		    long *);
	int	(*read_string)(struct device *, enum hwmon_sensor_types, u32,
		    int, const char **);
	int	(*write)(struct device *, enum hwmon_sensor_types, u32, int,
		    long);
};

/* The channels of one type: each one's attribute bits, then 0. */
struct hwmon_channel_info {
	enum hwmon_sensor_types		type;
	const u32			*config;
};

#define	HWMON_CHANNEL_INFO(_type, ...)					      \
	(&(const struct hwmon_channel_info){				      \
		.type = hwmon_##_type,					      \
		.config = (const u32 []){ __VA_ARGS__, 0 },		      \
	})

struct hwmon_chip_info {
	const struct hwmon_ops			*ops;
	const struct hwmon_channel_info *const	*info;
};

#define	hwmon_device_register_with_groups	linux_hwmon_device_register_with_groups
#define	devm_hwmon_device_register_with_groups	linux_devm_hwmon_device_register_with_groups
#define	hwmon_device_register_with_info		linux_hwmon_device_register_with_info
#define	devm_hwmon_device_register_with_info	linux_devm_hwmon_device_register_with_info
#define	hwmon_device_unregister			linux_hwmon_device_unregister

struct device *
	hwmon_device_register_with_groups(struct device *, const char *,
	    void *, const struct attribute_group **);
struct device *
	devm_hwmon_device_register_with_groups(struct device *, const char *,
	    void *, const struct attribute_group **);
struct device *
	hwmon_device_register_with_info(struct device *, const char *,
	    void *, const struct hwmon_chip_info *,
	    const struct attribute_group **);
struct device *
	devm_hwmon_device_register_with_info(struct device *, const char *,
	    void *, const struct hwmon_chip_info *,
	    const struct attribute_group **);
void	hwmon_device_unregister(struct device *);

/* NetBSD glue */
void	linux_hwmon_init(void);
void	linux_hwmon_fini(void);

#endif	/* _LINUX_HWMON_H_ */
