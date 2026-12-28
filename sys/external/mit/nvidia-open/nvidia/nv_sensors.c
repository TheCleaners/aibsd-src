/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The card's temperature in envsys(4), through the Linux layer's hwmon.
 *
 * The resource manager only knows a card's sensors while something has
 * the card open; nvidia_drm does all the time.
 */

#include "nv-linux.h"

#include <linux/hwmon.h>

/* nv_sensors_rm.c */
NV_STATUS nv_temperature(nvidia_stack_t *, NvU32, long *);

struct nv_sensors {
	struct nv_sensors	*next;
	struct pci_dev		*pdev;
	struct device		*hwmon;
};

static DEFINE_MUTEX(nv_sensors_lock);
static struct nv_sensors *nv_sensors_list;

static umode_t
nv_hwmon_visible(const void *v, enum hwmon_sensor_types type, u32 attr, int ch)
{

	return 0444;
}

static int
nv_hwmon_read(struct device *dev, enum hwmon_sensor_types type, u32 attr,
    int ch, long *val)
{
	nv_linux_state_t *nvl = dev_get_drvdata(dev);
	nv_state_t *nv = NV_STATE_PTR(nvl);
	nvidia_stack_t *sp = NULL;
	NV_STATUS s;

	if (type != hwmon_temp || attr != hwmon_temp_input)
		return -EOPNOTSUPP;
	if (nv->is_shutdown || atomic64_read(&nvl->usage_count) == 0)
		return -ENODEV;
	if (nv_kmem_cache_alloc_stack(&sp) != 0)
		return -ENOMEM;
	s = nv_temperature(sp, nv->gpu_id, val);
	nv_kmem_cache_free_stack(sp);
	return s == NV_OK ? 0 : -EIO;
}

static int
nv_hwmon_string(struct device *dev, enum hwmon_sensor_types type, u32 attr,
    int ch, const char **str)
{

	*str = "GPU";
	return 0;
}

static const struct hwmon_ops nv_hwmon_ops = {
	.is_visible = nv_hwmon_visible,
	.read = nv_hwmon_read,
	.read_string = nv_hwmon_string,
};

static const struct hwmon_channel_info *const nv_hwmon_info[] = {
	HWMON_CHANNEL_INFO(temp, HWMON_T_INPUT | HWMON_T_LABEL),
	NULL
};

static const struct hwmon_chip_info nv_hwmon_chip = {
	.ops = &nv_hwmon_ops,
	.info = nv_hwmon_info,
};

void
nv_sensors_attach(struct pci_dev *pdev)
{
	nv_linux_state_t *nvl = pci_get_drvdata(pdev);
	struct nv_sensors *s;

	if (nvl == NULL || (s = kzalloc(sizeof(*s), GFP_KERNEL)) == NULL)
		return;
	s->pdev = pdev;
	s->hwmon = hwmon_device_register_with_info(&pdev->dev, "nvidia", nvl,
	    &nv_hwmon_chip, NULL);
	if (IS_ERR(s->hwmon)) {
		printf("nvidia: no sensors (error %ld)\n", -PTR_ERR(s->hwmon));
		kfree(s);
		return;
	}
	mutex_lock(&nv_sensors_lock);
	s->next = nv_sensors_list;
	nv_sensors_list = s;
	mutex_unlock(&nv_sensors_lock);
}

/* Afterwards nobody reads, or will. */
void
nv_sensors_detach(struct pci_dev *pdev)
{
	struct nv_sensors **p, *s;

	mutex_lock(&nv_sensors_lock);
	for (p = &nv_sensors_list; (s = *p) != NULL; p = &s->next)
		if (s->pdev == pdev)
			break;
	if (s != NULL)
		*p = s->next;
	mutex_unlock(&nv_sensors_lock);
	if (s == NULL)
		return;
	hwmon_device_unregister(s->hwmon);
	kfree(s);
}
