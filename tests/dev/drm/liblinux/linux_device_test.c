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
 * Kernel-side tests of the drm2 Linux device model (linux_device.c,
 * linux_devres.c); see drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/kobject.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static unsigned released;
static struct device *released_dev;

static void
test_release(struct device *dev)
{

	released++;
	released_dev = dev;
}

static void
type_release(struct device *dev)
{

	released += 10;
}

static const struct device_type test_type = {
	.name = "testtype",
	.release = type_release,
};

/* Lifetime, names, registration, parents.  */
const char *
drm_linux_test_device_lifetime(void)
{
	struct device parent, child, typed;
	struct device_driver drv = { .name = "testdrv" };
	struct kobject *kobj;

	drm_linux_test_setup();
	released = 0;

	memset(&parent, 0, sizeof(parent));
	parent.init_name = "parent0";
	parent.release = test_release;
	CHECK(device_register(&parent) == 0);
	CHECK(device_is_registered(&parent));
	CHECK(strcmp(dev_name(&parent), "parent0") == 0);
	CHECK(kref_read(&parent.kobj.kref) == 1);

	/* A child keeps its parent alive while added.  */
	memset(&child, 0, sizeof(child));
	device_initialize(&child);
	child.parent = &parent;
	child.release = test_release;
	CHECK(dev_set_name(&child, "child%d", 7) == 0);
	CHECK(device_add(&child) == 0);
	CHECK(strcmp(dev_name(&child), "child7") == 0);
	CHECK(kref_read(&parent.kobj.kref) == 3);	/* device and kobject */
	CHECK(linux_device_bsddev(&child) == NULL);

	/* drvdata and driver name.  */
	dev_set_drvdata(&child, &drv);
	CHECK(dev_get_drvdata(&child) == &drv);
	child.driver = &drv;
	CHECK(strcmp(dev_driver_string(&child), "testdrv") == 0);

	/* References.  */
	CHECK(get_device(&child) == &child);
	put_device(&child);
	CHECK(released == 0);

	/* Unregistering the parent first: the child still holds it.  */
	device_unregister(&parent);
	CHECK(!device_is_registered(&parent));
	CHECK(released == 0);
	device_unregister(&child);
	CHECK(released == 2);	/* child, then the parent it held */

	/* Without a release of its own, the type's is used.  */
	memset(&typed, 0, sizeof(typed));
	typed.type = &test_type;
	device_initialize(&typed);
	put_device(&typed);
	CHECK(released == 12);
	put_device(NULL);

	/* Dynamic kobjects free themselves.  */
	kobj = kobject_create_and_add("dyn", NULL);
	CHECK(kobj != NULL);
	CHECK(strcmp(kobject_name(kobj), "dyn") == 0);
	CHECK(kobject_get(kobj) == kobj);
	kobject_put(kobj);
	kobject_put(kobj);
	return NULL;
}

/* Managed resources: released newest first, with the device.  */
static int order[8], norder;

static void
action(void *cookie)
{

	order[norder++] = (int)(uintptr_t)cookie;
}

const char *
drm_linux_test_device_devres(void)
{
	struct device dev;
	char *p, *s;

	drm_linux_test_setup();
	released = 0;
	norder = 0;

	memset(&dev, 0, sizeof(dev));
	dev.init_name = "devres0";
	dev.release = test_release;
	CHECK(device_register(&dev) == 0);

	CHECK(devm_add_action(&dev, action, (void *)1) == 0);
	p = devm_kzalloc(&dev, 100, GFP_KERNEL);
	CHECK(p != NULL && p[0] == 0 && p[99] == 0);
	s = devm_kstrdup(&dev, "managed", GFP_KERNEL);
	CHECK(s != NULL && strcmp(s, "managed") == 0);
	CHECK(devm_add_action_or_reset(&dev, action, (void *)2) == 0);
	CHECK(devm_add_action(&dev, action, (void *)3) == 0);
	CHECK(devm_add_action(&dev, action, (void *)4) == 0);

	/* Removed: never runs.  Released: runs now, once.  */
	devm_remove_action(&dev, action, (void *)3);
	devm_release_action(&dev, action, (void *)4);
	CHECK(norder == 1 && order[0] == 4);
	devm_kfree(&dev, s);

	/* Driver detach releases everything, newest first.  */
	devres_release_all(&dev);
	CHECK(norder == 3 && order[1] == 2 && order[2] == 1);
	CHECK(list_empty(&dev.devres_head));

	/* So does releasing the device.  */
	CHECK(devm_add_action(&dev, action, (void *)5) == 0);
	device_unregister(&dev);
	CHECK(norder == 4 && order[3] == 5);
	CHECK(released == 1 && released_dev == &dev);
	return NULL;
}

/*
 * The sysfs helpers that do work.  Show buffers are one page, page
 * aligned; where the page size is chosen at boot (aarch64), size and
 * align the buffer for the largest page.
 */
#ifdef MAX_PAGE_SIZE
#define	SHOWBUF_SIZE	MAX_PAGE_SIZE
#else
#define	SHOWBUF_SIZE	PAGE_SIZE
#endif
static char showbuf[SHOWBUF_SIZE] __aligned(SHOWBUF_SIZE);

const char *
drm_linux_test_device_sysfs(void)
{
	char *buf = showbuf;
	int n;

	CHECK(sysfs_streq("on", "on"));
	CHECK(sysfs_streq("on\n", "on"));
	CHECK(sysfs_streq("on", "on\n"));
	CHECK(!sysfs_streq("on", "off"));
	CHECK(!sysfs_streq("on\n\n", "on"));

	n = sysfs_emit(buf, "%d\n", 42);
	CHECK(n == 3 && strcmp(buf, "42\n") == 0);
	n += sysfs_emit_at(buf, n, "%s\n", "more");
	CHECK(n == 8 && strcmp(buf, "42\nmore\n") == 0);
	CHECK(sysfs_emit_at(buf, PAGE_SIZE, "x") == 0);
	/* Not a show buffer: nothing written.  */
	CHECK(sysfs_emit(buf + 1, "x") == 0);
	return NULL;
}
