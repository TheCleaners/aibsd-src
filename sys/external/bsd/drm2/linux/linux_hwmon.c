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
 * Hardware monitoring devices, shown in envsys(4).  See
 * <linux/hwmon.h>.
 *
 * Linux's limits map to envsys's by what they mean to a graphics card:
 * past "crit" it slows itself down, which is a warning; past
 * "emergency" it is about to switch itself off, which is critical
 * (and makes powerd(8) shut the machine down).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <uvm/uvm_extern.h>

#include <dev/sysmon/sysmonvar.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/kernel.h>
#include <linux/slab.h>

/* What a channel can tell us: two readings, its name and its limits. */
enum hwmon_what {
	HWMON_INPUT,
	HWMON_AVERAGE,
#define	HWMON_NREADINGS	(HWMON_AVERAGE + 1)
	HWMON_LABEL,
	HWMON_CRIT,
	HWMON_EMERGENCY,
	HWMON_NWHAT
};

/* Where to get one of them: a sysfs attribute, or through hwmon_ops. */
struct hwmon_source {
	struct device_attribute	*attr;
	const struct hwmon_ops	*ops;
	u32			opattr;
};

struct hwmon_channel {
	TAILQ_ENTRY(hwmon_channel)	hc_entry;
	enum hwmon_sensor_types		hc_type;
	int				hc_channel;
	struct hwmon_source		hc_source[HWMON_NWHAT];
	struct hwmon_reading {
		envsys_data_t		hr_edata;
		struct hwmon_channel	*hr_channel;
		enum hwmon_what		hr_what;
		int32_t			hr_warnmax;
		int32_t			hr_critmax;
		uint32_t		hr_props;
	}				hc_reading[HWMON_NREADINGS];
};

struct hwmon_device {
	struct device			hd_dev;
	struct sysmon_envsys		*hd_sme;
	TAILQ_HEAD(, hwmon_channel)	hd_channels;
	char				*hd_buf;	/* a page */
};

#define	NOATTR		UINT32_MAX

static const struct hwmon_kind {
	const char	*prefix;	/* of an attribute's name */
	const char	*desc;
	uint32_t	units;
	u32		opattr[HWMON_NWHAT];
} hwmon_kinds[] = {
#define	KIND(_type, _desc, _units, _in, _avg, _label, _crit, _emerg)	      \
	[hwmon_##_type] = {						      \
		.prefix = #_type, .desc = _desc, .units = _units,	      \
		.opattr = {						      \
			[HWMON_INPUT] = _in,				      \
			[HWMON_AVERAGE] = _avg,				      \
			[HWMON_LABEL] = _label,				      \
			[HWMON_CRIT] = _crit,				      \
			[HWMON_EMERGENCY] = _emerg,			      \
		},							      \
	}
	KIND(temp, "temperature", ENVSYS_STEMP, hwmon_temp_input, NOATTR,
	    hwmon_temp_label, hwmon_temp_crit, hwmon_temp_emergency),
	KIND(in, "voltage", ENVSYS_SVOLTS_DC, hwmon_in_input, NOATTR,
	    hwmon_in_label, NOATTR, NOATTR),
	KIND(curr, "current", ENVSYS_SAMPS, hwmon_curr_input, NOATTR,
	    hwmon_curr_label, hwmon_curr_crit, NOATTR),
	KIND(power, "power", ENVSYS_SWATTS, hwmon_power_input,
	    hwmon_power_average, hwmon_power_label, hwmon_power_crit, NOATTR),
	KIND(fan, "fan", ENVSYS_SFANRPM, hwmon_fan_input, NOATTR,
	    hwmon_fan_label, NOATTR, NOATTR),
	KIND(pwm, "fan duty", ENVSYS_INTEGER, hwmon_pwm_input, NOATTR,
	    NOATTR, NOATTR, NOATTR),
	KIND(freq, "clock", ENVSYS_SFREQ, NOATTR, NOATTR,
	    NOATTR, NOATTR, NOATTR),
#undef	KIND
};

static const char *const hwmon_suffixes[HWMON_NWHAT] = {
	[HWMON_INPUT] = "_input",
	[HWMON_AVERAGE] = "_average",
	[HWMON_LABEL] = "_label",
	[HWMON_CRIT] = "_crit",
	[HWMON_EMERGENCY] = "_emergency",
};

static void
hwmon_device_release(struct device *dev)
{
	struct hwmon_device *hd = container_of(dev, struct hwmon_device,
	    hd_dev);
	struct hwmon_channel *hc;

	KASSERT(hd->hd_sme == NULL);
	while ((hc = TAILQ_FIRST(&hd->hd_channels)) != NULL) {
		TAILQ_REMOVE(&hd->hd_channels, hc, hc_entry);
		kmem_free(hc, sizeof(*hc));
	}
	if (hd->hd_buf != NULL)
		uvm_km_free(kernel_map, (vaddr_t)hd->hd_buf, PAGE_SIZE,
		    UVM_KMF_WIRED);
	kfree(hd);
}

/* The driver has something: note where to get it. */
static void
hwmon_found(struct hwmon_device *hd, enum hwmon_sensor_types type,
    int channel, enum hwmon_what what, const struct hwmon_source *src)
{
	struct hwmon_channel *hc;

	TAILQ_FOREACH(hc, &hd->hd_channels, hc_entry) {
		if (hc->hc_type == type && hc->hc_channel == channel)
			break;
	}
	if (hc == NULL) {
		hc = kmem_zalloc(sizeof(*hc), KM_SLEEP);
		hc->hc_type = type;
		hc->hc_channel = channel;
		TAILQ_INSERT_TAIL(&hd->hd_channels, hc, hc_entry);
	}
	hc->hc_source[what] = *src;
}

/* An attribute: <type><number>[_<what>], or nothing for us. */
static void
hwmon_scan_attr(struct hwmon_device *hd, struct attribute *attr)
{
	const struct hwmon_source src = {
		.attr = container_of(attr, struct device_attribute, attr),
	};
	const char *p;
	unsigned type, what;
	size_t len;
	int channel;

	for (type = 0; type < __arraycount(hwmon_kinds); type++) {
		if (hwmon_kinds[type].prefix == NULL)
			continue;
		len = strlen(hwmon_kinds[type].prefix);
		p = attr->name + len;
		if (strncmp(attr->name, hwmon_kinds[type].prefix, len) == 0 &&
		    *p >= '0' && *p <= '9')
			break;
	}
	if (type == __arraycount(hwmon_kinds) || src.attr->show == NULL)
		return;
	for (channel = 0; *p >= '0' && *p <= '9' && channel < 1000; p++)
		channel = channel * 10 + (*p - '0');
	/* Voltages count from 0, everything else from 1. */
	if (type != hwmon_in)
		channel--;

	if (type == hwmon_pwm) {
		if (*p == '\0')
			hwmon_found(hd, type, channel, HWMON_INPUT, &src);
		return;
	}
	for (what = 0; what < HWMON_NWHAT; what++) {
		if (strcmp(p, hwmon_suffixes[what]) == 0) {
			hwmon_found(hd, type, channel, what, &src);
			return;
		}
	}
}

static void
hwmon_scan_groups(struct hwmon_device *hd,
    const struct attribute_group **groups)
{
	const struct attribute_group *g;
	umode_t mode;
	int i;

	for (; groups != NULL && (g = *groups) != NULL; groups++) {
		for (i = 0; g->attrs != NULL && g->attrs[i] != NULL; i++) {
			mode = g->is_visible != NULL ?
			    g->is_visible(&hd->hd_dev.kobj, g->attrs[i], i) :
			    g->attrs[i]->mode;
			if (mode & 0444)
				hwmon_scan_attr(hd, g->attrs[i]);
		}
	}
}

static void
hwmon_scan_info(struct hwmon_device *hd, const struct hwmon_chip_info *chip)
{
	const struct hwmon_channel_info *const *ip, *info;
	struct hwmon_source src = { .ops = chip->ops };
	enum hwmon_what what;
	int channel;

	for (ip = chip->info; ip != NULL && (info = *ip) != NULL; ip++) {
		if (info->type >= __arraycount(hwmon_kinds) ||
		    hwmon_kinds[info->type].prefix == NULL)
			continue;
		for (channel = 0; info->config[channel] != 0; channel++) {
			for (what = 0; what < HWMON_NWHAT; what++) {
				src.opattr =
				    hwmon_kinds[info->type].opattr[what];
				if (src.opattr == NOATTR ||
				    !(info->config[channel] &
					__BIT(src.opattr)))
					continue;
				if (what == HWMON_LABEL ?
				    chip->ops->read_string == NULL :
				    chip->ops->read == NULL)
					continue;
				if (!(chip->ops->is_visible(
						dev_get_drvdata(&hd->hd_dev),
						info->type, src.opattr,
						channel) & 0444))
					continue;
				hwmon_found(hd, info->type, channel, what,
				    &src);
			}
		}
	}
}

/*
 * An attribute's text, without its newline, in hd_buf.  The buffer is
 * the registering thread's, then the refresh's, under sme_mtx.
 */
static int
hwmon_show(struct hwmon_device *hd, const struct hwmon_source *src)
{
	ssize_t n;

	n = src->attr->show(&hd->hd_dev, src->attr, hd->hd_buf);
	if (n < 0)
		return n;
	n = MIN(n, PAGE_SIZE - 1);
	while (n > 0 && hd->hd_buf[n - 1] == '\n')
		n--;
	hd->hd_buf[n] = '\0';
	return n == 0 ? -ENODATA : 0;
}

/* A number, in Linux's units. */
static int
hwmon_get(struct hwmon_device *hd, struct hwmon_channel *hc,
    enum hwmon_what what, long *valp)
{
	const struct hwmon_source *src = &hc->hc_source[what];
	int error;

	if (src->ops != NULL)
		return src->ops->read(&hd->hd_dev, hc->hc_type, src->opattr,
		    hc->hc_channel, valp);
	if (src->attr == NULL)
		return -ENOENT;
	error = hwmon_show(hd, src);
	if (error)
		return error;
	return kstrtol(hd->hd_buf, 10, valp);
}

/* The same in envsys's units; false if it does not fit. */
static bool
hwmon_convert(enum hwmon_sensor_types type, long val, int32_t *valp)
{
	int64_t v = val;

	switch (type) {
	case hwmon_temp:	/* m(deg)C -> uK */
		v = v * 1000 + 273150000;
		if (v < 0)
			return false;
		break;
	case hwmon_in:		/* mV -> uV */
	case hwmon_curr:	/* mA -> uA */
		v *= 1000;
		break;
	case hwmon_freq:	/* Hz -> kHz */
		v /= 1000;
		break;
	default:		/* uW, rpm, 0-255 */
		break;
	}
	if (v < INT32_MIN || v > INT32_MAX)
		return false;
	*valp = v;
	return true;
}

static void
hwmon_refresh(struct sysmon_envsys *sme, envsys_data_t *edata)
{
	struct hwmon_device *hd = sme->sme_cookie;
	struct hwmon_reading *hr = container_of(edata, struct hwmon_reading,
	    hr_edata);
	struct hwmon_channel *hc = hr->hr_channel;
	long val;

	/* Fails while the device sleeps: then there is no value. */
	if (hwmon_get(hd, hc, hr->hr_what, &val) == 0 &&
	    hwmon_convert(hc->hc_type, val, &edata->value_cur))
		edata->state = ENVSYS_SVALID;
	else
		edata->state = ENVSYS_SINVALID;
}

static void
hwmon_get_limits(struct sysmon_envsys *sme, envsys_data_t *edata,
    sysmon_envsys_lim_t *limits, uint32_t *props)
{
	struct hwmon_reading *hr = container_of(edata, struct hwmon_reading,
	    hr_edata);

	limits->sel_warnmax = hr->hr_warnmax;
	limits->sel_critmax = hr->hr_critmax;
	*props = hr->hr_props;
}

/* The channel's name: the driver's, or what it measures. */
static void
hwmon_describe(struct hwmon_device *hd, struct hwmon_channel *hc,
    enum hwmon_what what, bool longer, char *desc, size_t size)
{
	const struct hwmon_kind *k = &hwmon_kinds[hc->hc_type];
	const struct hwmon_source *src = &hc->hc_source[HWMON_LABEL];
	const char *avg = what == HWMON_AVERAGE ? "average " : "";
	const char *label = NULL;

	if (src->ops != NULL) {
		if (src->ops->read_string(&hd->hd_dev, hc->hc_type,
			src->opattr, hc->hc_channel, &label))
			label = NULL;
	} else if (src->attr != NULL && hwmon_show(hd, src) == 0) {
		label = hd->hd_buf;
	}
	if (label != NULL && *label != '\0' && !longer)
		snprintf(desc, size, "%s", label);
	else if (label != NULL && *label != '\0')
		snprintf(desc, size, "%s %s%s", label, avg, k->desc);
	else if (!longer)
		snprintf(desc, size, "%s%s", avg, k->desc);
	else
		snprintf(desc, size, "%s%s %d", avg, k->desc,
		    hc->hc_channel + 1);
}

static int
hwmon_attach_reading(struct hwmon_device *hd, struct hwmon_channel *hc,
    enum hwmon_what what)
{
	struct hwmon_reading *hr = &hc->hc_reading[what];
	envsys_data_t *edata = &hr->hr_edata;
	long val;
	int error;

	hr->hr_channel = hc;
	hr->hr_what = what;
	edata->units = hwmon_kinds[hc->hc_type].units;
	edata->state = ENVSYS_SINVALID;
	if (hc->hc_type == hwmon_pwm) {
		edata->flags |= ENVSYS_FPERCENT;
		edata->value_max = 255;
	}
	if (hwmon_get(hd, hc, HWMON_CRIT, &val) == 0 && val > 0 &&
	    hwmon_convert(hc->hc_type, val, &hr->hr_warnmax))
		hr->hr_props |= PROP_WARNMAX;
	if (hwmon_get(hd, hc, HWMON_EMERGENCY, &val) == 0 && val > 0 &&
	    hwmon_convert(hc->hc_type, val, &hr->hr_critmax))
		hr->hr_props |= PROP_CRITMAX;
	if (hr->hr_props != 0)
		edata->flags |= ENVSYS_FMONLIMITS;

	/* Names are unique in a device: say more if this one is taken. */
	hwmon_describe(hd, hc, what, false, edata->desc, sizeof(edata->desc));
	error = sysmon_envsys_sensor_attach(hd->hd_sme, edata);
	if (error == EEXIST) {
		hwmon_describe(hd, hc, what, true, edata->desc,
		    sizeof(edata->desc));
		error = sysmon_envsys_sensor_attach(hd->hd_sme, edata);
	}
	return error;
}

/*
 * Show the channels found.  The driver's device works without: a
 * failure is only reported.
 */
static void
hwmon_envsys_attach(struct hwmon_device *hd, const char *name)
{
	device_t self = linux_device_bsddev(hd->hd_dev.parent);
	struct sysmon_envsys *sme;
	struct hwmon_channel *hc;
	enum hwmon_what what;
	unsigned n = 0;
	int error;

	hd->hd_sme = sme = sysmon_envsys_create();
	TAILQ_FOREACH(hc, &hd->hd_channels, hc_entry) {
		for (what = 0; what < HWMON_NREADINGS; what++) {
			if (hc->hc_source[what].attr == NULL &&
			    hc->hc_source[what].ops == NULL)
				continue;
			if (hwmon_attach_reading(hd, hc, what) == 0)
				n++;
		}
	}
	if (n == 0)
		goto none;

	sme->sme_name = self != NULL ? device_xname(self) : name;
	sme->sme_cookie = hd;
	sme->sme_refresh = hwmon_refresh;
	sme->sme_get_limits = hwmon_get_limits;
	error = sysmon_envsys_register(sme);
	if (error == EEXIST && self != NULL) {
		/* A device's second one, as of one of its parts. */
		sme->sme_name = dev_name(&hd->hd_dev);
		error = sysmon_envsys_register(sme);
	}
	if (error == 0)
		return;
	printf("%s: sensors not shown in envsys: error %d\n", sme->sme_name,
	    error);
none:	sysmon_envsys_destroy(sme);
	hd->hd_sme = NULL;
}

/*
 * A hwmon device, child of dev, with the driver's data drvdata and its
 * sensors, in chip, groups or both.
 */
struct device *
hwmon_device_register_with_info(struct device *dev, const char *name,
    void *drvdata, const struct hwmon_chip_info *chip,
    const struct attribute_group **groups)
{
	struct hwmon_device *hd;
	int error;

	if (name == NULL || *name == '\0')
		return ERR_PTR(-EINVAL);
	if (chip != NULL && (chip->ops == NULL ||
		chip->ops->is_visible == NULL))
		return ERR_PTR(-EINVAL);
	hd = kzalloc(sizeof(*hd), GFP_KERNEL);
	if (hd == NULL)
		return ERR_PTR(-ENOMEM);
	TAILQ_INIT(&hd->hd_channels);
	device_initialize(&hd->hd_dev);
	hd->hd_dev.parent = dev;
	hd->hd_dev.release = hwmon_device_release;
	dev_set_drvdata(&hd->hd_dev, drvdata);
	error = dev_set_name(&hd->hd_dev, "%s", name);
	if (error) {
		put_device(&hd->hd_dev);
		return ERR_PTR(error);
	}

	/* sysfs_emit wants a page. */
	hd->hd_buf = (char *)uvm_km_alloc(kernel_map, PAGE_SIZE, 0,
	    UVM_KMF_WIRED | UVM_KMF_WAITVA);
	if (chip != NULL)
		hwmon_scan_info(hd, chip);
	hwmon_scan_groups(hd, groups);
	hwmon_envsys_attach(hd, dev_name(&hd->hd_dev));
	return &hd->hd_dev;
}

struct device *
hwmon_device_register_with_groups(struct device *dev, const char *name,
    void *drvdata, const struct attribute_group **groups)
{

	return hwmon_device_register_with_info(dev, name, drvdata, NULL,
	    groups);
}

/* Afterwards the driver is not called any more. */
void
hwmon_device_unregister(struct device *hwdev)
{
	struct hwmon_device *hd;

	if (hwdev == NULL || IS_ERR(hwdev))
		return;
	hd = container_of(hwdev, struct hwmon_device, hd_dev);
	if (hd->hd_sme != NULL) {
		/* Waits for a refresh; destroys it too. */
		sysmon_envsys_unregister(hd->hd_sme);
		hd->hd_sme = NULL;
	}
	put_device(hwdev);
}

static void
hwmon_device_unregister_action(void *hwdev)
{

	hwmon_device_unregister(hwdev);
}

/* As above, unregistered when dev's driver detaches.  */
struct device *
devm_hwmon_device_register_with_info(struct device *dev, const char *name,
    void *drvdata, const struct hwmon_chip_info *chip,
    const struct attribute_group **groups)
{
	struct device *hwdev;
	int error;

	hwdev = hwmon_device_register_with_info(dev, name, drvdata, chip,
	    groups);
	if (IS_ERR(hwdev))
		return hwdev;
	error = devm_add_action_or_reset(dev, hwmon_device_unregister_action,
	    hwdev);
	if (error)
		return ERR_PTR(error);
	return hwdev;
}

struct device *
devm_hwmon_device_register_with_groups(struct device *dev, const char *name,
    void *drvdata, const struct attribute_group **groups)
{

	return devm_hwmon_device_register_with_info(dev, name, drvdata, NULL,
	    groups);
}
