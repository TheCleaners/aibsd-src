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
 * What Linux drivers' devices, attributes and kobjects look like in
 * sysfs (linux_sysfs.c), looked at in the tree itself, and that a
 * device's functions are not running once it is unregistered.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/kthread.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/kdev_t.h>
#include <linux/kernel.h>
#include <linux/kernfs.h>
#include <linux/kobject.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

#include <fs/sysfs/sysfs.h>

#include "drm_linux_tests.h"

bool sysfs_test_nodrain;

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

/*
 * The node at path, through links as the file system goes; referenced,
 * or NULL.
 */
static struct sysfs_node *
find(const char *path)
{
	struct sysfs_node *sn = sysfs_node_root(), *next;
	char name[64];
	size_t n;

	sysfs_node_hold(sn);
	while (sn != NULL && *path != '\0') {
		for (n = 0; path[n] != '/' && path[n] != '\0'; n++)
			name[n] = path[n];
		name[n] = '\0';
		path += path[n] == '/' ? n + 1 : n;
		next = strcmp(name, "..") == 0 ? sysfs_node_parent(sn) :
		    sysfs_node_lookup(sn, name);
		sysfs_node_rele(sn);
		sn = next;
		if (sn != NULL && sn->sn_type == VLNK) {
			next = sysfs_node_target(sn);
			sysfs_node_rele(sn);
			sn = next;
		}
	}
	return sn;
}

static bool
there(const char *path)
{
	struct sysfs_node *sn = find(path);

	if (sn == NULL)
		return false;
	sysfs_node_rele(sn);
	return true;
}

static int
mode_of(const char *path)
{
	struct sysfs_node *sn = find(path);
	int mode;

	if (sn == NULL)
		return -1;
	mode = sn->sn_mode;
	sysfs_node_rele(sn);
	return mode;
}

/* Read the file as the file system does; an error is negative.  */
static int
get(const char *path, char *buf)
{
	struct sysfs_node *sn = find(path);
	char *page;
	size_t len = 0;
	int error;

	if (sn == NULL)
		return -ENOENT;
	error = sysfs_node_enter(sn);
	if (error == 0) {
		page = sysfs_page_get();
		error = (*sn->sn_ops->sfo_show)(sn->sn_arg0, sn->sn_arg1,
		    page, &len);
		sysfs_node_exit(sn);
		len = MIN(len, 255);
		memcpy(buf, page, len);
		buf[len] = '\0';
		sysfs_page_put(page);
	}
	sysfs_node_rele(sn);
	return error ? -error : (int)len;
}

static bool
reads(const char *path, const char *text)
{
	char buf[256];
	int n;

	n = get(path, buf);
	if (n >= 0 && strcmp(buf, text) == 0)
		return true;
	printf("%s: %d \"%s\", not \"%s\"\n", path, n, n < 0 ? "" : buf,
	    text);
	return false;
}

/*
 * Attributes: they show the device's name, or its driver's data
 */

static ssize_t
who_show(struct device *dev, struct device_attribute *attr, char *buf)
{

	return sysfs_emit(buf, "%s\n", dev_name(dev));
}
static DEVICE_ATTR_RO(who);
static struct device_attribute dev_attr_secret =
    __ATTR(secret, 0400, who_show, NULL);

static ssize_t
asleep_show(struct device *dev, struct device_attribute *attr, char *buf)
{

	return -EPERM;
}
static DEVICE_ATTR_RO(asleep);

static struct attribute *plain_attrs[] = {
	&dev_attr_who.attr,
	&dev_attr_secret.attr,
	&dev_attr_asleep.attr,
	NULL
};
static const struct attribute_group plain_group = {
	.attrs = plain_attrs,
};

static bool group_shown = true;

static umode_t
named_visible(struct kobject *kobj, struct attribute *attr, int n)
{

	if (attr == &dev_attr_asleep.attr)
		return 0;
	return group_shown ? attr->mode : 0;
}
static const struct attribute_group named_group = {
	.name = "named",
	.attrs = plain_attrs,
	.is_visible = named_visible,
};
static const struct attribute_group *test_groups[] = {
	&plain_group,
	&named_group,
	NULL
};

static const struct class test_class = { .name = "testclass" };
static const struct bus_type test_bus = { .name = "testbus" };

static int
test_uevent(const struct device *dev, struct kobj_uevent_env *env)
{

	return add_uevent_var(env, "DEVNAME=test/%s", dev_name(dev));
}
static const struct device_type test_type = {
	.name = "test_minor",
	.uevent = test_uevent,
};

/*
 * A bus whose devices have a directory already, as PCI's do (the
 * provider's): what Linux adds goes into it and out again, and what was
 * there stays.
 */
static struct sysfs_node *claim_dir, *claim_keep[2];
static unsigned claim_claims, claim_releases;

static bool
claim_keeps(void *cookie, struct sysfs_node *sn)
{

	return sn == claim_keep[0];
}

static struct sysfs_node *
claim_claim(struct device *dev)
{

	claim_claims++;
	if (claim_dir != NULL)
		sysfs_node_hold(claim_dir);
	return claim_dir;
}

static void
claim_release(struct device *dev, struct sysfs_node *sn)
{

	claim_releases++;
	sysfs_node_prune(sn, claim_keeps, NULL);
}

static const struct bus_type claim_bus = {
	.name = "claimbus",
	.nb_sysfs_claim = claim_claim,
	.nb_sysfs_release = claim_release,
};

static int
claim_text(void *arg0, void *arg1, char *buf, size_t *lenp)
{

	*lenp = strlcpy(buf, "mine\n", PAGE_SIZE);
	return 0;
}
static const struct sysfs_file_ops claim_text_ops = {
	.sfo_show = claim_text,
};

/* The directory the bus has, with one file of its own.  */
static bool
claim_setup(void)
{
	struct sysfs_node *devices;
	int error;

	devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	error = sysfs_node_dir(devices, "claimed", &claim_dir);
	sysfs_node_rele(devices);
	if (error)
		return false;
	return sysfs_node_file(claim_dir, "mine", 0444, PAGE_SIZE,
	    &claim_text_ops, NULL, NULL, &claim_keep[0]) == 0;
}

static void
claim_done(void)
{

	sysfs_node_rele(claim_keep[0]);
	claim_keep[0] = NULL;
	sysfs_node_remove(claim_dir);
	sysfs_node_rele(claim_dir);
	claim_dir = NULL;
}

static int released;

static void
test_release(struct device *dev)
{

	released++;
	kfree(dev);
}

static struct device *
test_device(struct device *parent, const char *name)
{
	struct device *dev = kzalloc(sizeof(*dev), GFP_KERNEL);

	device_initialize(dev);
	dev->parent = parent;
	dev->release = test_release;
	dev_set_name(dev, "%s", name);
	return dev;
}

const char *
drm_linux_test_sysfs_device(void)
{
	struct device *bus, *card, *conn;
	char buf[256];

	drm_linux_test_setup();

	/* On a bus, where the bus wants it.  */
	bus = test_device(NULL, "dev0");
	bus->bus = &test_bus;
	CHECK(linux_device_add_at(bus, "root0", "00:01") == 0);
	CHECK(there("devices/root0/00:01"));
	CHECK(there("bus/testbus/devices/00:01/uevent"));
	CHECK(linux_sysfs_driver_bind(bus, "testdrv") == 0);
	CHECK(there("bus/testbus/drivers/testdrv/00:01/uevent"));
	CHECK(reads("devices/root0/00:01/uevent", "DRIVER=testdrv\n"));

	/* Of a class, with a number, groups and a type.  */
	card = test_device(bus, "card7");
	card->class = &test_class;
	card->type = &test_type;
	card->devt = MKDEV(226, 7);
	card->groups = test_groups;
	CHECK(device_add(card) == 0);
	CHECK(reads("devices/root0/00:01/testclass/card7/who", "card7\n"));
	CHECK(reads("class/testclass/card7/who", "card7\n"));
	CHECK(reads("dev/char/226:7/who", "card7\n"));
	CHECK(reads("class/testclass/card7/dev", "226:7\n"));
	CHECK(reads("class/testclass/card7/uevent",
		"MAJOR=226\nMINOR=7\nDEVNAME=test/card7\n"
		"DEVTYPE=test_minor\n"));
	CHECK(there("class/testclass/card7/device/driver/00:01"));
	CHECK(there("class/testclass/card7/subsystem/card7"));

	/* Modes, errors, and what is not visible.  */
	CHECK(mode_of("class/testclass/card7/who") == 0444);
	CHECK(mode_of("class/testclass/card7/secret") == 0400);
	CHECK(get("class/testclass/card7/asleep", buf) == -EPERM);
	CHECK(reads("class/testclass/card7/named/who", "card7\n"));
	CHECK(!there("class/testclass/card7/named/asleep"));
	group_shown = false;
	CHECK(sysfs_update_group(&card->kobj, &named_group) == 0);
	CHECK(!there("class/testclass/card7/named/who"));
	group_shown = true;
	CHECK(sysfs_update_group(&card->kobj, &named_group) == 0);
	CHECK(there("class/testclass/card7/named/who"));

	/* One of the parent's class is right below it.  */
	conn = test_device(card, "card7-A/B");
	conn->class = &test_class;
	CHECK(device_add(conn) == 0);
	CHECK(there("devices/root0/00:01/testclass/card7/card7-A!B/uevent"));
	CHECK(there("class/testclass/card7-A!B/device/who"));

	/* Twice the same is an error, and the first stays.  */
	CHECK(device_create_file(card, &dev_attr_who) == -EEXIST);
	CHECK(reads("class/testclass/card7/who", "card7\n"));
	device_remove_file(card, &dev_attr_who);
	CHECK(!there("class/testclass/card7/who"));

	/* A link to a sibling, and one on itself.  */
	CHECK(sysfs_create_link(&card->kobj, &bus->kobj, "home") == 0);
	CHECK(there("class/testclass/card7/home/uevent"));
	sysfs_remove_link(&card->kobj, "home");
	CHECK(!there("class/testclass/card7/home"));

	/* All goes with the device, whoever still holds it.  */
	get_device(card);
	device_unregister(conn);
	CHECK(!there("class/testclass/card7-A!B"));
	device_unregister(card);
	CHECK(released == 1);
	CHECK(!there("class/testclass/card7"));
	CHECK(!there("dev/char/226:7"));
	CHECK(!there("devices/root0/00:01/testclass/card7"));
	CHECK(device_create_file(card, &dev_attr_who) == 0);	/* nowhere */
	put_device(card);
	CHECK(released == 2);
	device_unregister(bus);
	CHECK(released == 3);
	CHECK(!there("devices/root0/00:01"));
	CHECK(!there("bus/testbus/devices/00:01"));
	CHECK(!there("bus/testbus/drivers/testdrv/00:01"));

	/* Without a parent.  */
	card = test_device(NULL, "alone");
	card->class = &test_class;
	CHECK(device_add(card) == 0);
	CHECK(there("devices/virtual/testclass/alone/uevent"));
	device_unregister(card);
	CHECK(!there("devices/virtual/testclass/alone"));
	return NULL;
}

/*
 * Kobjects of a driver's own type
 */

struct thing {
	struct kobject	kobj;
	int		value;
	bool		gone;
};

static ssize_t
thing_show(struct kobject *kobj, struct attribute *attr, char *buf)
{
	struct thing *t = container_of(kobj, struct thing, kobj);

	return sysfs_emit(buf, "%d\n", t->value);
}
static const struct sysfs_ops thing_ops = { .show = thing_show };
static struct attribute thing_value = { .name = "value", .mode = 0444 };
static struct attribute *thing_attrs[] = { &thing_value, NULL };
ATTRIBUTE_GROUPS(thing);

static void
thing_release(struct kobject *kobj)
{

	container_of(kobj, struct thing, kobj)->gone = true;
}

static const struct kobj_type thing_type = {
	.release = thing_release,
	.sysfs_ops = &thing_ops,
	.default_groups = thing_groups,
};

const char *
drm_linux_test_sysfs_claim(void)
{
	struct device *dev, *child;

	drm_linux_test_setup();
	released = 0;
	claim_claims = claim_releases = 0;
	CHECK(claim_setup());

	dev = test_device(NULL, "card0");
	dev->bus = &claim_bus;
	dev->groups = test_groups;
	CHECK(device_add(dev) == 0);
	CHECK(claim_claims == 1 && claim_releases == 0);
	CHECK(reads("devices/claimed/who", "card0\n"));
	CHECK(reads("devices/claimed/named/who", "card0\n"));
	CHECK(reads("devices/claimed/mine", "mine\n"));
	/* The directory is the bus's: none of its own, and no links.  */
	CHECK(!there("devices/claimed/uevent"));
	CHECK(!there("bus/claimbus/devices/card0"));
	CHECK(!there("devices/claimbus"));

	/* Below it, as below any parent.  */
	child = test_device(dev, "child");
	child->class = &test_class;
	CHECK(device_add(child) == 0);
	CHECK(there("devices/claimed/testclass/child/uevent"));
	CHECK(reads("class/testclass/child/device/mine", "mine\n"));
	CHECK(device_create_file(dev, &dev_attr_who) == -EEXIST);

	/* Even what is left behind goes, and only that.  */
	CHECK(sysfs_create_link(&dev->kobj, &child->kobj, "left") == 0);
	device_unregister(child);
	device_unregister(dev);
	CHECK(claim_releases == 1);
	CHECK(released == 2);
	CHECK(!there("devices/claimed/who"));
	CHECK(!there("devices/claimed/named"));
	CHECK(!there("devices/claimed/testclass"));
	CHECK(!there("devices/claimed/left"));
	CHECK(reads("devices/claimed/mine", "mine\n"));

	/* The bus has none: nothing is shown, and that is no error.  */
	sysfs_node_rele(claim_keep[0]);
	claim_keep[0] = NULL;
	sysfs_node_remove(claim_dir);
	sysfs_node_rele(claim_dir);
	claim_dir = NULL;
	dev = test_device(NULL, "card1");
	dev->bus = &claim_bus;
	dev->groups = test_groups;
	CHECK(device_add(dev) == 0);
	CHECK(!there("devices/claimed"));
	device_unregister(dev);
	CHECK(released == 3);
	return NULL;
}

const char *
drm_linux_test_sysfs_kobject(void)
{
	static struct thing top = { .value = 1 }, below = { .value = 2 };
	static struct kset set;
	struct kobject *dir;
	struct sysfs_node *sn;

	drm_linux_test_setup();
	dir = kobject_create_and_add("testdir", NULL);
	CHECK(dir != NULL);
	CHECK(there("testdir"));
	CHECK(kobject_init_and_add(&top.kobj, &thing_type, dir, "top") == 0);
	CHECK(reads("testdir/top/value", "1\n"));
	CHECK(kobject_create_and_add("top", dir) == NULL);

	/* In a set, without a parent of its own.  */
	kobject_set_name(&set.kobj, "set");
	set.kobj.parent = &top.kobj;
	set.kobj.ktype = &thing_type;
	/* Its show function is thing's, whose value it has not: unread. */
	CHECK(kset_register(&set) == 0);
	below.kobj.kset = &set;
	CHECK(kobject_init_and_add(&below.kobj, &thing_type, NULL, "%d", 0)
	    == 0);
	CHECK(reads("testdir/top/set/0/value", "2\n"));

	/* Drivers look for what is there already.  */
	sn = kernfs_find_and_get(top.kobj.sd, "set");
	CHECK(sn != NULL);
	kernfs_put(sn);
	CHECK(kernfs_find_and_get(top.kobj.sd, "none") == NULL);

	/* The last reference takes it out.  */
	kobject_put(&below.kobj);
	CHECK(below.gone);
	CHECK(!there("testdir/top/set/0"));
	kobject_del(&set.kobj);
	CHECK(!there("testdir/top/set"));
	kobject_put(&top.kobj);
	CHECK(top.gone);
	CHECK(!there("testdir/top"));
	kobject_put(dir);
	CHECK(!there("testdir"));
	return NULL;
}

/*
 * Sensors, as Linux's hwmon has them: named hwmon<n>, whichever way the
 * driver describes them
 */

static umode_t
chip_visible(const void *data, enum hwmon_sensor_types type, u32 attr,
    int channel)
{

	return type == hwmon_power && attr == hwmon_power_crit ? 0 : 0444;
}

static int
chip_read(struct device *dev, enum hwmon_sensor_types type, u32 attr,
    int channel, long *val)
{

	*val = type * 1000 + attr * 10 + channel;
	return 0;
}

static int
chip_string(struct device *dev, enum hwmon_sensor_types type, u32 attr,
    int channel, const char **str)
{

	*str = "GPU core";
	return 0;
}

static const struct hwmon_ops chip_ops = {
	.is_visible = chip_visible,
	.read = chip_read,
	.read_string = chip_string,
};
static const struct hwmon_channel_info *const chip_channels[] = {
	HWMON_CHANNEL_INFO(temp, HWMON_T_INPUT | HWMON_T_CRIT_HYST,
	    HWMON_T_INPUT),
	HWMON_CHANNEL_INFO(in, HWMON_I_INPUT | HWMON_I_LABEL),
	HWMON_CHANNEL_INFO(power, HWMON_P_CAP | HWMON_P_CRIT),
	HWMON_CHANNEL_INFO(energy, HWMON_E_INPUT),
	HWMON_CHANNEL_INFO(pwm, HWMON_PWM_INPUT | HWMON_PWM_ENABLE),
	NULL
};
static const struct hwmon_chip_info chip_info = {
	.ops = &chip_ops,
	.info = chip_channels,
};

static const struct attribute_group *plain_groups[] = { &plain_group, NULL };

const char *
drm_linux_test_sysfs_hwmon(void)
{
	struct device *parent, *a, *b;

	drm_linux_test_setup();
	parent = test_device(NULL, "gpu");
	parent->bus = &test_bus;
	CHECK(device_add(parent) == 0);
	a = hwmon_device_register_with_info(parent, "chip_a", NULL,
	    &chip_info, NULL);
	CHECK(!IS_ERR(a));
	b = hwmon_device_register_with_groups(parent, "chip_b", NULL,
	    plain_groups);
	CHECK(!IS_ERR(b));

	CHECK(reads("class/hwmon/hwmon0/name", "chip_a\n"));
	CHECK(reads("devices/testbus/gpu/hwmon/hwmon1/name", "chip_b\n"));
	CHECK(reads("class/hwmon/hwmon1/who", "hwmon1\n"));
	CHECK(there("class/hwmon/hwmon0/device/hwmon/hwmon1"));

	CHECK(there("class/hwmon/hwmon0/temp1_input"));
	CHECK(there("class/hwmon/hwmon0/temp1_crit_hyst"));
	CHECK(reads("class/hwmon/hwmon0/temp2_input", "1001\n"));
	CHECK(!there("class/hwmon/hwmon0/temp2_crit_hyst"));
	CHECK(there("class/hwmon/hwmon0/in0_input"));
	CHECK(reads("class/hwmon/hwmon0/in0_label", "GPU core\n"));
	CHECK(there("class/hwmon/hwmon0/power1_cap"));
	CHECK(!there("class/hwmon/hwmon0/power1_crit"));
	CHECK(there("class/hwmon/hwmon0/energy1_input"));
	CHECK(there("class/hwmon/hwmon0/pwm1"));
	CHECK(there("class/hwmon/hwmon0/pwm1_enable"));

	hwmon_device_unregister(a);
	CHECK(!there("class/hwmon/hwmon0"));
	hwmon_device_unregister(b);
	CHECK(!there("class/hwmon/hwmon1"));
	device_unregister(parent);
	return NULL;
}

/*
 * A driver's attributes against its detach.  The driver's data is marked
 * as gone when the group's removal returns; its show function sleeps
 * while it uses it.
 */

#define	RACE_READERS	3
#define	RACE_ROUNDS	100

struct race_data {
	volatile unsigned	gone;
	volatile unsigned	shows;
};

static struct race_data race_data[RACE_ROUNDS];
static volatile unsigned race_stale, race_stop, race_running;

static ssize_t
busy_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct race_data *rd = dev_get_drvdata(dev);

	if (rd->gone)
		atomic_inc_uint(&race_stale);
	atomic_inc_uint(&rd->shows);
	kpause("raceshow", false, 1, NULL);
	if (rd->gone)
		atomic_inc_uint(&race_stale);
	return sysfs_emit(buf, "busy\n");
}
static DEVICE_ATTR_RO(busy);
static struct attribute *busy_attrs[] = { &dev_attr_busy.attr, NULL };
static const struct attribute_group busy_group = { .attrs = busy_attrs };
static const struct attribute_group *busy_groups[] = { &busy_group, NULL };

static void
race_reader(void *cookie)
{
	const char *path = cookie;
	char buf[256];

	while (!race_stop) {
		if (get(path, buf) < 0)
			kpause("raceread", false, 1, NULL);
	}
	atomic_dec_uint(&race_running);
	kthread_exit(0);
}

static const char *
race(bool claimed)
{
	struct device *dev;
	unsigned i, n, met = 0;

	drm_linux_test_setup();
	for (i = 0; i < RACE_READERS; i++) {
		atomic_inc_uint(&race_running);
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
			race_reader, __UNCONST(claimed ?
			    "devices/claimed/busy" :
			    "class/testclass/racer/busy"), NULL, "race%u",
			i) == 0);
	}
	for (i = 0; i < RACE_ROUNDS; i++) {
		struct race_data *rd = &race_data[i];

		dev = test_device(NULL, "racer");
		if (claimed)
			dev->bus = &claim_bus;
		else
			dev->class = &test_class;
		dev_set_drvdata(dev, rd);
		if (i % 3 == 0)
			dev->groups = busy_groups;
		CHECK(device_add(dev) == 0);
		if (i % 3 == 1)
			CHECK(device_add_groups(dev, busy_groups) == 0);
		else if (i % 3 == 2)
			CHECK(devm_device_add_group(dev, &busy_group) == 0);
		for (n = 0; rd->shows == 0 && n < hz; n++)
			kpause("racewait", false, 1, NULL);
		if (rd->shows != 0)
			met++;
		/* With the device, before it, or with what devres has.  */
		get_device(dev);
		if (i % 3 == 0)
			device_del(dev);
		else if (i % 3 == 1)
			device_remove_groups(dev, busy_groups);
		else
			devres_release_all(dev);
		rd->gone = 1;
		device_del(dev);
		put_device(dev);
		/* A broken removal's readers may still use dev: keep it.  */
		if (!sysfs_test_nodrain)
			put_device(dev);
	}
	race_stop = 1;
	while (race_running > 0)
		kpause("racestop", false, 1, NULL);
	if (met < RACE_ROUNDS * 9 / 10)
		return "readers were there in too few rounds";
	return NULL;
}

const char *
drm_linux_test_sysfs_race(void)
{
	const char *msg = race(false);

	if (msg != NULL)
		return msg;
	return race_stale == 0 ? NULL : "a driver's data used after removal";
}

const char *
drm_linux_test_sysfs_race_claimed(void)
{
	const char *msg;

	if (!claim_setup())
		return "no directory to claim";
	msg = race(true);
	claim_done();
	if (msg != NULL)
		return msg;
	return race_stale == 0 ? NULL : "a driver's data used after release";
}

const char *
drm_linux_test_sysfs_race_broken(void)
{
	const char *msg;

	sysfs_test_nodrain = true;
	if ((msg = race(false)) != NULL)
		return msg;
	return race_stale != 0 ? NULL : "a broken removal was not noticed";
}
