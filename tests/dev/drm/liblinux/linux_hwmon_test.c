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
 * Linux drivers' sensors in envsys(4) (linux_hwmon.c): names, units,
 * limits, what a driver hides or cannot read, and that nothing is left
 * after the driver is gone.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <dev/sysmon/sysmonvar.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/hwmon-sysfs.h>
#include <linux/kernel.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

/* What envsys has under a device's and a sensor's name. */
struct look {
	const char	*device;
	const char	*desc;
	unsigned	n;		/* of the device */
	bool		found;
	envsys_data_t	edata;
	sysmon_envsys_lim_t lim;
	uint32_t	props;
};

static bool
look_cb(const struct sysmon_envsys *sme, const envsys_data_t *edata, void *arg)
{
	struct look *l = arg;

	if (strcmp(sme->sme_name, l->device) != 0)
		return false;
	l->n++;
	if (strcmp(edata->desc, l->desc) == 0) {
		l->found = true;
		l->edata = *edata;
		if (sme->sme_get_limits != NULL)
			(*sme->sme_get_limits)(__UNCONST(sme),
			    __UNCONST(edata), &l->lim, &l->props);
	}
	return true;
}

static struct look
look(const char *device, const char *desc)
{
	struct look l = { .device = device, .desc = desc };

	sysmon_envsys_foreach_sensor(look_cb, &l, true);
	return l;
}

static bool
is(const char *device, const char *desc, uint32_t units, int32_t value)
{
	struct look l = look(device, desc);

	if (l.found && l.edata.state == ENVSYS_SVALID &&
	    l.edata.units == units && l.edata.value_cur == value)
		return true;
	printf("%s \"%s\": found %d state %u units %u value %d, "
	    "not units %u value %d\n", device, desc, l.found, l.edata.state,
	    l.edata.units, l.edata.value_cur, units, value);
	return false;
}

static int asleep, calls;

/* The value is the attribute's index: the driver's data scales it. */
static ssize_t
number_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	const int *scale = dev_get_drvdata(dev);

	calls++;
	if (asleep)
		return -EPERM;
	return sysfs_emit(buf, "%lld\n",
	    (long long)to_sensor_dev_attr(attr)->index * *scale);
}

static ssize_t
label_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	static const char *const labels[] = { "edge", "PPT", "sclk" };

	return sysfs_emit(buf, "%s\n", labels[to_sensor_dev_attr(attr)->index]);
}

static SENSOR_DEVICE_ATTR_RO(temp1_input, number, 45000);
static SENSOR_DEVICE_ATTR_RO(temp1_crit, number, 100000);
static SENSOR_DEVICE_ATTR_RO(temp1_crit_hyst, number, 1);
static SENSOR_DEVICE_ATTR_RO(temp1_emergency, number, 105000);
static SENSOR_DEVICE_ATTR_RO(temp1_label, label, 0);
static SENSOR_DEVICE_ATTR_RO(temp1_auto_point1_temp, number, 1);
static SENSOR_DEVICE_ATTR_RO(temp2_input, number, 50000);
static SENSOR_DEVICE_ATTR_RO(temp2_crit, number, 0);
static SENSOR_DEVICE_ATTR_RO(temp3_input, number, 7);
static SENSOR_DEVICE_ATTR_RO(in0_input, number, 1100);
static SENSOR_DEVICE_ATTR_RO(power1_input, number, 200000000);
static SENSOR_DEVICE_ATTR_RO(power1_average, number, 150000000);
static SENSOR_DEVICE_ATTR_RO(power1_cap, number, 300000000);
static SENSOR_DEVICE_ATTR_RO(power1_label, label, 1);
static SENSOR_DEVICE_ATTR_RO(fan1_input, number, 1500);
static SENSOR_DEVICE_ATTR_RO(pwm1, number, 51);
static SENSOR_DEVICE_ATTR_RO(pwm1_max, number, 255);
static SENSOR_DEVICE_ATTR_RO(freq1_input, number, 2100000000);
static SENSOR_DEVICE_ATTR_RO(freq1_label, label, 2);

static struct attribute *test_attrs[] = {
	&sensor_dev_attr_temp1_input.dev_attr.attr,
	&sensor_dev_attr_temp1_crit.dev_attr.attr,
	&sensor_dev_attr_temp1_crit_hyst.dev_attr.attr,
	&sensor_dev_attr_temp1_emergency.dev_attr.attr,
	&sensor_dev_attr_temp1_label.dev_attr.attr,
	&sensor_dev_attr_temp1_auto_point1_temp.dev_attr.attr,
	&sensor_dev_attr_temp2_input.dev_attr.attr,
	&sensor_dev_attr_temp2_crit.dev_attr.attr,
	&sensor_dev_attr_temp3_input.dev_attr.attr,
	&sensor_dev_attr_in0_input.dev_attr.attr,
	&sensor_dev_attr_power1_input.dev_attr.attr,
	&sensor_dev_attr_power1_average.dev_attr.attr,
	&sensor_dev_attr_power1_cap.dev_attr.attr,
	&sensor_dev_attr_power1_label.dev_attr.attr,
	&sensor_dev_attr_fan1_input.dev_attr.attr,
	&sensor_dev_attr_pwm1.dev_attr.attr,
	&sensor_dev_attr_pwm1_max.dev_attr.attr,
	&sensor_dev_attr_freq1_input.dev_attr.attr,
	&sensor_dev_attr_freq1_label.dev_attr.attr,
	NULL
};

/* This card has no third temperature. */
static umode_t
test_is_visible(struct kobject *kobj, struct attribute *attr, int i)
{

	if (test_attrs[i] != attr || dev_get_drvdata(kobj_to_dev(kobj)) == NULL)
		return 0444;	/* one too many: the test sees it */
	if (attr == &sensor_dev_attr_temp3_input.dev_attr.attr)
		return 0;
	return attr->mode;
}

static const struct attribute_group test_group = {
	.attrs = test_attrs,
	.is_visible = test_is_visible,
};
static const struct attribute_group *test_groups[] = { &test_group, NULL };

const char *
drm_linux_test_hwmon_groups(void)
{
	static int scale = 1;
	struct device *hwdev, *none;
	struct look l;
	int n;

	drm_linux_test_setup();
	hwdev = hwmon_device_register_with_groups(NULL, "testgpu", &scale,
	    test_groups);
	CHECK(!IS_ERR(hwdev));

	CHECK(is("testgpu", "edge", ENVSYS_STEMP, 45000000 + 273150000));
	CHECK(is("testgpu", "temperature", ENVSYS_STEMP,
		50000000 + 273150000));
	CHECK(is("testgpu", "voltage", ENVSYS_SVOLTS_DC, 1100000));
	CHECK(is("testgpu", "PPT", ENVSYS_SWATTS, 200000000));
	CHECK(is("testgpu", "PPT average power", ENVSYS_SWATTS, 150000000));
	CHECK(is("testgpu", "fan", ENVSYS_SFANRPM, 1500));
	CHECK(is("testgpu", "fan duty", ENVSYS_INTEGER, 51));
	CHECK(is("testgpu", "sclk", ENVSYS_SFREQ, 2100000));

	/* Those, and neither the hidden one nor limits as sensors. */
	l = look("testgpu", "fan duty");
	CHECK(l.n == 8);
	CHECK((l.edata.flags & ENVSYS_FPERCENT) != 0);
	CHECK(l.edata.value_max == 255);

	/* Slowing down is a warning, switching off is critical. */
	l = look("testgpu", "edge");
	CHECK(l.props == (PROP_WARNMAX | PROP_CRITMAX));
	CHECK(l.lim.sel_warnmax == 100000000 + 273150000);
	CHECK(l.lim.sel_critmax == 105000000 + 273150000);
	/* A limit of 0 is none. */
	l = look("testgpu", "temperature");
	CHECK(l.props == 0 && (l.edata.flags & ENVSYS_FMONLIMITS) == 0);

	/* No value while the device sleeps, and again after. */
	asleep = 1;
	l = look("testgpu", "edge");
	CHECK(l.found && l.edata.state == ENVSYS_SINVALID);
	asleep = 0;
	scale = 2;
	CHECK(is("testgpu", "edge", ENVSYS_STEMP, 90000000 + 273150000));
	/* 4.2 GHz fits, 400 W too; 2 * 2.1e9 uW would not. */
	CHECK(is("testgpu", "PPT", ENVSYS_SWATTS, 400000000));
	scale = 20;
	l = look("testgpu", "PPT");
	CHECK(l.found && l.edata.state == ENVSYS_SINVALID);
	scale = 1;

	/* Without sensors: a device all the same. */
	none = hwmon_device_register_with_groups(NULL, "none", &scale, NULL);
	CHECK(!IS_ERR(none));
	CHECK(look("none", "").n == 0);
	hwmon_device_unregister(none);

	/* Gone, and the driver is left alone. */
	hwmon_device_unregister(hwdev);
	n = calls;
	CHECK(look("testgpu", "edge").n == 0);
	CHECK(calls == n);
	return NULL;
}

static umode_t
chip_is_visible(const void *data, enum hwmon_sensor_types type, u32 attr,
    int channel)
{

	if (*(const int *)data != 42)
		return 0;
	/* No second fan. */
	return type == hwmon_fan && channel == 1 ? 0 : 0444;
}

static int
chip_read(struct device *dev, enum hwmon_sensor_types type, u32 attr,
    int channel, long *val)
{

	switch (type) {
	case hwmon_temp:
		*val = attr == hwmon_temp_input ? 60000 + channel * 1000 :
		    attr == hwmon_temp_crit ? 95000 : 0;
		return 0;
	case hwmon_in:
		*val = 900 + channel;
		return attr == hwmon_in_input ? 0 : -EOPNOTSUPP;
	case hwmon_curr:
		*val = 12000;
		return attr == hwmon_curr_input ? 0 : -EOPNOTSUPP;
	case hwmon_fan:
		*val = 700;
		return 0;
	case hwmon_energy:
		panic("not shown, not read");
	default:
		return -EOPNOTSUPP;
	}
}

static int
chip_read_string(struct device *dev, enum hwmon_sensor_types type, u32 attr,
    int channel, const char **str)
{

	if (type != hwmon_in || attr != hwmon_in_label)
		return -EOPNOTSUPP;
	*str = "GPU core";
	return 0;
}

static const struct hwmon_ops chip_ops = {
	.is_visible = chip_is_visible,
	.read = chip_read,
	.read_string = chip_read_string,
};

static const struct hwmon_channel_info *const chip_channels[] = {
	HWMON_CHANNEL_INFO(chip, HWMON_C_UPDATE_INTERVAL),
	HWMON_CHANNEL_INFO(temp,
	    HWMON_T_INPUT | HWMON_T_CRIT | HWMON_T_EMERGENCY,
	    HWMON_T_INPUT | HWMON_T_LABEL),
	HWMON_CHANNEL_INFO(in, HWMON_I_INPUT | HWMON_I_MIN | HWMON_I_LABEL),
	HWMON_CHANNEL_INFO(curr, HWMON_C_INPUT),
	HWMON_CHANNEL_INFO(energy, HWMON_E_INPUT),
	HWMON_CHANNEL_INFO(fan, HWMON_F_INPUT, HWMON_F_INPUT),
	NULL
};

static const struct hwmon_chip_info chip_info = {
	.ops = &chip_ops,
	.info = chip_channels,
};

const char *
drm_linux_test_hwmon_info(void)
{
	static int data = 42;
	struct device *hwdev;
	struct look l;

	drm_linux_test_setup();
	hwdev = hwmon_device_register_with_info(NULL, "testchip", &data,
	    &chip_info, NULL);
	CHECK(!IS_ERR(hwdev));
	CHECK(is("testchip", "temperature", ENVSYS_STEMP,
		60000000 + 273150000));
	/* A label that cannot be read is no label. */
	CHECK(is("testchip", "temperature 2", ENVSYS_STEMP,
		61000000 + 273150000));
	CHECK(is("testchip", "GPU core", ENVSYS_SVOLTS_DC, 900000));
	CHECK(is("testchip", "current", ENVSYS_SAMPS, 12000000));
	CHECK(is("testchip", "fan", ENVSYS_SFANRPM, 700));
	l = look("testchip", "temperature");
	CHECK(l.n == 5);
	CHECK(l.props == PROP_WARNMAX);
	CHECK(l.lim.sel_warnmax == 95000000 + 273150000);

	CHECK(PTR_ERR(hwmon_device_register_with_info(NULL, "", &data,
		    &chip_info, NULL)) == -EINVAL);
	hwmon_device_unregister(hwdev);
	CHECK(look("testchip", "").n == 0);
	return NULL;
}

/*
 * Limits are watched by events that are set up later, by a thread of
 * sysmon's: the device may be gone by then.
 */
const char *
drm_linux_test_hwmon_churn(void)
{
	static int scale = 1;
	struct device *hwdev;
	unsigned i;

	drm_linux_test_setup();
	for (i = 0; i < 2000; i++) {
		hwdev = hwmon_device_register_with_groups(NULL, "testgpu",
		    &scale, test_groups);
		CHECK(!IS_ERR(hwdev));
		if (i % 4 == 1)
			yield();
		else if (i % 64 == 2)
			kpause("churn", false, 1, NULL);
		hwmon_device_unregister(hwdev);
		CHECK(look("testgpu", "").n == 0);
	}
	return NULL;
}

/* A sensor as native drivers have it, checked every second. */
#define	NTIMED	16
#define	NTIMEDSENSORS	8
static struct timed {
	struct sysmon_envsys	*sme;
	envsys_data_t		edata[NTIMEDSENSORS];
	char			name[16];
} timed[NTIMED];
static volatile unsigned refreshed;

static void
timed_refresh(struct sysmon_envsys *sme, envsys_data_t *edata)
{

	refreshed++;
	DELAY(200);
	edata->value_cur = 300000000;
	edata->state = ENVSYS_SVALID;
}

static void
timed_get_limits(struct sysmon_envsys *sme, envsys_data_t *edata,
    sysmon_envsys_lim_t *limits, uint32_t *props)
{

	limits->sel_critmax = 400000000;
	*props = PROP_CRITMAX;
}

const char *
drm_linux_test_hwmon_timer(void)
{
	struct timed *t;
	unsigned i, j, round;

	for (round = 0; round < 6; round++) {
		for (i = 0; i < NTIMED; i++) {
			t = &timed[i];
			memset(t, 0, sizeof(*t));
			t->sme = sysmon_envsys_create();
			snprintf(t->name, sizeof(t->name), "timed%u", i);
			for (j = 0; j < NTIMEDSENSORS; j++) {
				t->edata[j].units = ENVSYS_STEMP;
				t->edata[j].state = ENVSYS_SINVALID;
				t->edata[j].flags = ENVSYS_FMONLIMITS;
				snprintf(t->edata[j].desc,
				    sizeof(t->edata[j].desc), "temp%u", j);
				CHECK(sysmon_envsys_sensor_attach(t->sme,
					&t->edata[j]) == 0);
			}
			t->sme->sme_name = t->name;
			t->sme->sme_refresh = timed_refresh;
			t->sme->sme_get_limits = timed_get_limits;
			t->sme->sme_events_timeout = 1;
			CHECK(sysmon_envsys_register(t->sme) == 0);
		}
		/* They go one by one around the time of their check. */
		kpause("timer", false, hz - hz / 50, NULL);
		for (i = 0; i < NTIMED; i++) {
			sysmon_envsys_unregister(timed[i].sme);
			DELAY(1000);
		}
	}
	/* Some were caught at it, or this tested nothing. */
	CHECK(refreshed > 0);
	return NULL;
}
