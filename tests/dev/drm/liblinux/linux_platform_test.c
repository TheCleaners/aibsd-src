/*	$NetBSD$	*/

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
 * The platform bus (linux_platform.c): devices and drivers matched by
 * name or id_table whichever registers first, probe and remove,
 * platform data copied, automatic ids, a failing probe leaving the
 * device unbound, release when the last reference goes.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/platform_device.h>
#include <linux/static_init_netbsd.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

struct pdata {
	int	value;
};

static int probes, removes, failprobes;
static struct platform_device *probed;

static int
codec_probe(struct platform_device *pdev)
{
	const struct pdata *pd = dev_get_platdata(&pdev->dev);

	probes++;
	probed = pdev;
	platform_set_drvdata(pdev, &probes);
	return pd != NULL && pd->value == 42 ? 0 : -EINVAL;
}

static void
codec_remove(struct platform_device *pdev)
{
	removes++;
	platform_set_drvdata(pdev, NULL);
}

static const struct platform_device_id codec_ids[] = {
	{ .name = "test-codec", .driver_data = 7 },
	{ .name = "" }
};

static struct platform_driver codec_driver = {
	.probe = codec_probe,
	.remove = codec_remove,
	.driver = { .name = "test-codec-driver" },
	.id_table = codec_ids,
};

static int
fail_probe(struct platform_device *pdev)
{
	failprobes++;
	return -EIO;
}

static struct platform_driver fail_driver = {
	.probe = fail_probe,
	.driver = { .name = "test-fail" },	/* matched by name */
};

const char *
drm_linux_test_platform_bus(void)
{
	struct pdata pd = { .value = 42 };
	struct platform_device *a, *b, *c;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();	/* after misc_static's FINI, if any */
	probes = removes = failprobes = 0;

	/* Device first: probed when its driver arrives.  */
	a = platform_device_register_data(NULL, "test-codec",
	    PLATFORM_DEVID_AUTO, &pd, sizeof(pd));
	CHECK(!IS_ERR(a));
	pd.value = 0;			/* the device has its own copy */
	CHECK(probes == 0);
	CHECK(platform_driver_register(&codec_driver) == 0);
	CHECK(probes == 1 && probed == a);
	CHECK(platform_get_drvdata(a) == &probes);
	CHECK(platform_get_device_id(a) != NULL &&
	    platform_get_device_id(a)->driver_data == 7);
	CHECK(to_platform_device(&a->dev) == a);
	CHECK(a->dev.bus == &platform_bus_type);

	/* Driver first: probed at registration; ids are distinct.  */
	pd.value = 42;
	b = platform_device_register_data(NULL, "test-codec",
	    PLATFORM_DEVID_AUTO, &pd, sizeof(pd));
	CHECK(!IS_ERR(b));
	CHECK(probes == 2 && probed == b);
	CHECK(a->id != b->id);
	CHECK(strcmp(dev_name(&a->dev), dev_name(&b->dev)) != 0);

	/* A failing probe leaves the device unbound.  */
	CHECK(platform_driver_register(&fail_driver) == 0);
	c = platform_device_register_data(NULL, "test-fail",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(c));
	CHECK(failprobes == 1);
	CHECK(c->dev.driver == NULL);
	CHECK(strcmp(dev_name(&c->dev), "test-fail") == 0);
	platform_device_unregister(c);
	platform_driver_unregister(&fail_driver);

	/* Removing the device calls remove; removing the driver too.  */
	platform_device_unregister(a);
	CHECK(removes == 1);
	platform_driver_unregister(&codec_driver);
	CHECK(removes == 2);
	CHECK(b->dev.driver == NULL);
	platform_device_unregister(b);
	CHECK(removes == 2);		/* already unbound */
	return NULL;
}
