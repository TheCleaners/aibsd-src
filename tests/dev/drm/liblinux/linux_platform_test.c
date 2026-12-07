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
#include <linux/pm.h>
#include <linux/pm_runtime.h>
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

/*
 * A probe that registers a device of its own, whose driver binds it
 * before the outer probe returns; and a probe that defers until that
 * has happened, retried once something has bound.
 */
static int nested_probes, child_probes, defer_probes;
static struct platform_device *child;

static int
child_probe(struct platform_device *pdev)
{
	child_probes++;
	return 0;
}

static struct platform_driver child_driver = {
	.probe = child_probe,
	.driver = { .name = "test-child" },
};

static int
nested_probe(struct platform_device *pdev)
{
	nested_probes++;
	child = platform_device_register_data(&pdev->dev, "test-child",
	    PLATFORM_DEVID_NONE, NULL, 0);
	if (IS_ERR(child))
		return PTR_ERR(child);
	return child_probes == 1 ? 0 : -EIO;	/* bound in here */
}

static struct platform_driver nested_driver = {
	.probe = nested_probe,
	.driver = { .name = "test-nested" },
};

static int
defer_probe(struct platform_device *pdev)
{
	defer_probes++;
	return child_probes == 0 ? -EPROBE_DEFER : 0;
}

static struct platform_driver defer_driver = {
	.probe = defer_probe,
	.driver = { .name = "test-defer" },
};

const char *
drm_linux_test_platform_defer_nested(void)
{
	struct platform_device *nested, *deferred;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();
	nested_probes = child_probes = defer_probes = 0;
	child = NULL;

	/* Deferred: tried, left unbound, not retried while nothing binds. */
	CHECK(platform_driver_register(&defer_driver) == 0);
	deferred = platform_device_register_data(NULL, "test-defer",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(deferred));
	CHECK(defer_probes == 1 && deferred->dev.driver == NULL);
	CHECK(platform_driver_register(&child_driver) == 0);
	CHECK(defer_probes == 1 && deferred->dev.driver == NULL);

	/* Nested: the child binds inside the parent's probe.  */
	CHECK(platform_driver_register(&nested_driver) == 0);
	nested = platform_device_register_data(NULL, "test-nested",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(nested));
	CHECK(nested_probes == 1 && child_probes == 1);
	CHECK(nested->dev.driver != NULL && child->dev.driver != NULL);

	/* The binds above let the deferred device go.  */
	CHECK(defer_probes == 2 && deferred->dev.driver != NULL);

	platform_device_unregister(child);
	platform_device_unregister(nested);
	platform_device_unregister(deferred);
	platform_driver_unregister(&nested_driver);
	platform_driver_unregister(&child_driver);
	platform_driver_unregister(&defer_driver);
	return NULL;
}

/*
 * Two drivers for one device: the first one's failing probe hands the
 * device to the second; and with the first working, unregistering it
 * hands the device over too.
 */
static int first_probes, second_probes, first_result;

static int
first_probe(struct platform_device *pdev)
{
	first_probes++;
	return first_result;
}

static int
second_probe(struct platform_device *pdev)
{
	second_probes++;
	return 0;
}

static const struct platform_device_id handover_ids[] = {
	{ .name = "test-handover" },
	{ .name = "" }
};

static struct platform_driver first_driver = {
	.probe = first_probe,
	.driver = { .name = "test-first" },
	.id_table = handover_ids,
};

static struct platform_driver second_driver = {
	.probe = second_probe,
	.driver = { .name = "test-second" },
	.id_table = handover_ids,
};

const char *
drm_linux_test_platform_handover(void)
{
	struct platform_device *pdev;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();
	first_probes = second_probes = 0;

	/* A failing probe: the next driver gets the device.  */
	first_result = -EIO;
	CHECK(platform_driver_register(&first_driver) == 0);
	CHECK(platform_driver_register(&second_driver) == 0);
	pdev = platform_device_register_data(NULL, "test-handover",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(pdev));
	CHECK(first_probes == 1 && second_probes == 1);
	CHECK(pdev->dev.driver == &second_driver.driver);
	platform_device_unregister(pdev);

	/* Unregistering the bound driver: the other one takes over.  */
	first_result = 0;
	pdev = platform_device_register_data(NULL, "test-handover",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(pdev));
	CHECK(first_probes == 2 && pdev->dev.driver == &first_driver.driver);
	platform_driver_unregister(&first_driver);
	CHECK(second_probes == 2 && pdev->dev.driver == &second_driver.driver);

	platform_device_unregister(pdev);
	platform_driver_unregister(&second_driver);
	return NULL;
}

/*
 * Runtime PM of a platform device: the first user resumes it, the last
 * suspends it (at once, or later from the work item); a PCI-style
 * device without it is always active.  And what a deferred probe
 * managed is released before the next try.
 */
static int rpm_resumes, rpm_suspends, rpm_probes, rpm_released;

static int
rpm_resume_cb(struct device *dev)
{
	rpm_resumes++;
	return 0;
}

static int
rpm_suspend_cb(struct device *dev)
{
	rpm_suspends++;
	return 0;
}

static const struct dev_pm_ops rpm_ops = {
	.runtime_resume = rpm_resume_cb,
	.runtime_suspend = rpm_suspend_cb,
};

static void
rpm_release_action(void *cookie)
{
	rpm_released++;
}

static int
rpm_probe(struct platform_device *pdev)
{
	int error;

	rpm_probes++;
	error = devm_add_action(&pdev->dev, rpm_release_action, NULL);
	if (error)
		return error;
	if (rpm_probes == 1)
		return -EPROBE_DEFER;	/* first try: not yet */
	return devm_pm_runtime_enable(&pdev->dev);
}

static struct platform_driver rpm_driver = {
	.probe = rpm_probe,
	.driver = { .name = "test-rpm", .pm = &rpm_ops },
};

static struct platform_driver rpm_kick_driver = {
	.probe = second_probe,
	.driver = { .name = "test-rpm-kick" },
};

const char *
drm_linux_test_platform_runtime_pm(void)
{
	struct platform_device *pdev, *kick;
	struct device plain;
	int i;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();
	rpm_resumes = rpm_suspends = rpm_probes = rpm_released = 0;

	/* Deferred once: what it managed is released at once.  */
	CHECK(platform_driver_register(&rpm_driver) == 0);
	pdev = platform_device_register_data(NULL, "test-rpm",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(pdev));
	CHECK(rpm_probes == 1 && rpm_released == 1);
	CHECK(pdev->dev.driver == NULL);

	/* A bind elsewhere lets it go again; now it binds.  */
	CHECK(platform_driver_register(&rpm_kick_driver) == 0);
	kick = platform_device_register_data(NULL, "test-rpm-kick",
	    PLATFORM_DEVID_NONE, NULL, 0);
	CHECK(!IS_ERR(kick));
	CHECK(rpm_probes == 2 && pdev->dev.driver != NULL);
	CHECK(rpm_released == 1);

	/* Suspended until used; resumed once for two users.  */
	CHECK(pm_runtime_status_suspended(&pdev->dev));
	CHECK(pm_runtime_get_if_active(&pdev->dev) == 0);
	CHECK(pm_runtime_resume_and_get(&pdev->dev) == 0);
	CHECK(pm_runtime_get_sync(&pdev->dev) == 0);
	CHECK(rpm_resumes == 1 && pm_runtime_active(&pdev->dev));
	CHECK(pm_runtime_get_if_active(&pdev->dev) == 1);
	pm_runtime_put_noidle(&pdev->dev);

	/* The last put_sync suspends at once.  */
	CHECK(pm_runtime_put_sync(&pdev->dev) == 0);
	CHECK(rpm_suspends == 0);
	CHECK(pm_runtime_put_sync(&pdev->dev) == 0);
	CHECK(rpm_suspends == 1 && pm_runtime_status_suspended(&pdev->dev));

	/* An asynchronous put suspends from the work item.  */
	CHECK(pm_runtime_resume_and_get(&pdev->dev) == 0);
	CHECK(rpm_resumes == 2);
	pm_runtime_mark_last_busy(&pdev->dev);
	CHECK(pm_runtime_put_autosuspend(&pdev->dev) == 0);
	for (i = 0; i < 100 && rpm_suspends < 2; i++)
		kpause("rpmtest", false, 1, NULL);
	CHECK(rpm_suspends == 2);

	/* forbid: resumed and kept so; allow lets it go.  */
	pm_runtime_forbid(&pdev->dev);
	CHECK(rpm_resumes == 3);
	CHECK(pm_runtime_suspend(&pdev->dev) == -EAGAIN);
	pm_runtime_allow(&pdev->dev);
	for (i = 0; i < 100 && rpm_suspends < 3; i++)
		kpause("rpmtest", false, 1, NULL);
	CHECK(rpm_suspends == 3);

	/* Unbinding disables runtime PM (devm) and releases the rest.  */
	platform_driver_unregister(&rpm_driver);
	CHECK(rpm_released == 2);
	CHECK(pdev->dev.power.disable_depth > 0);
	CHECK(pm_runtime_resume_and_get(&pdev->dev) == -EACCES);

	/*
	 * Set up before enabling, as many drivers do: one user counted,
	 * already powered, never suspended (negative delay) until the
	 * delay is set to zero.
	 */
	{
		struct platform_device *early;
		int r0 = rpm_resumes, s0 = rpm_suspends;

		early = platform_device_register_data(NULL, "test-rpm-early",
		    PLATFORM_DEVID_NONE, NULL, 0);
		CHECK(!IS_ERR(early));
		early->dev.driver = &rpm_driver.driver;	/* for its pm ops */
		pm_runtime_get_noresume(&early->dev);
		CHECK(pm_runtime_set_active(&early->dev) == 0);
		pm_runtime_set_autosuspend_delay(&early->dev, -1);
		pm_runtime_use_autosuspend(&early->dev);
		pm_runtime_enable(&early->dev);
		CHECK(pm_runtime_active(&early->dev));
		CHECK(pm_runtime_get_sync(&early->dev) == 0);
		CHECK(rpm_resumes == r0);	/* was active already */
		CHECK(pm_runtime_put_sync(&early->dev) == 0);
		CHECK(pm_runtime_put_sync(&early->dev) == 0);
		CHECK(rpm_suspends == s0 && pm_runtime_active(&early->dev));
		pm_runtime_set_autosuspend_delay(&early->dev, 0);
		CHECK(pm_runtime_suspend(&early->dev) == 0);
		CHECK(rpm_suspends == s0 + 1);
		pm_runtime_disable(&early->dev);
		early->dev.driver = NULL;
		platform_device_unregister(early);
	}

	/* A device without runtime PM: always active.  */
	memset(&plain, 0, sizeof(plain));
	CHECK(pm_runtime_resume_and_get(&plain) == 0);
	CHECK(pm_runtime_get_if_active(&plain) == 1);
	CHECK(pm_runtime_suspend(&plain) == -EAGAIN);
	CHECK(!pm_runtime_status_suspended(&plain));
	CHECK(pm_runtime_put_sync(&plain) == 0);

	platform_device_unregister(kick);
	platform_device_unregister(pdev);
	platform_driver_unregister(&rpm_kick_driver);
	return NULL;
}
