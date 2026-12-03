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
 * The panel's brightness as wscons sees it: Linux backlight devices
 * on a 0-255 scale (linux_backlight_get/set/step).
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/errno.h>
#include <sys/systm.h>

#include <linux/backlight.h>
#include <linux/err.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static int last_level, updates;

static int
test_update_status(struct backlight_device *bd)
{

	last_level = bd->props.brightness;
	updates++;
	return 0;
}

static const struct backlight_ops test_ops = {
	.update_status = test_update_status,
};

static struct backlight_device *
test_register(const char *name, int max, int level)
{
	struct backlight_properties props = {
		.max_brightness = max,
		.brightness = level,
		.type = BACKLIGHT_RAW,
	};

	return backlight_device_register(name, NULL, NULL, &test_ops, &props);
}

const char *
drm_linux_test_backlight_brightness(void)
{
	struct backlight_device *panel, *other;
	int val;

	linux_backlight_init();

	/* None: no parameter.  */
	CHECK(!linux_backlight_present());
	CHECK(linux_backlight_get(&val) == ENODEV);
	CHECK(linux_backlight_set(100) == ENODEV);
	CHECK(linux_backlight_step(16) == ENODEV);

	/* The first registered is the panel's, whatever comes later.  */
	panel = test_register("panel", 1000, 500);
	CHECK(!IS_ERR(panel));
	other = test_register("other", 10, 10);
	CHECK(!IS_ERR(other));
	CHECK(linux_backlight_present());

	/* Scaled to 0-255, rounding up so that on is never 0.  */
	CHECK(linux_backlight_get(&val) == 0 && val == 128);
	CHECK(linux_backlight_set(255) == 0 && last_level == 1000);
	CHECK(linux_backlight_set(0) == 0 && last_level == 0);
	CHECK(linux_backlight_set(1) == 0 && last_level == 4);
	CHECK(linux_backlight_get(&val) == 0 && val == 2);

	/* Out of range is clamped, not refused.  */
	CHECK(linux_backlight_set(1000) == 0 && last_level == 1000);
	CHECK(linux_backlight_set(-5) == 0 && last_level == 0);

	/* Keys: proportional steps, clamped at both ends.  */
	CHECK(linux_backlight_set(128) == 0);
	CHECK(linux_backlight_step(16) == 0 && last_level == 502 + 62);
	CHECK(linux_backlight_step(-255) == 0 && last_level == 0);
	CHECK(linux_backlight_step(-16) == 0 && last_level == 0);
	CHECK(linux_backlight_step(255) == 0 && last_level == 1000);
	CHECK(linux_backlight_step(16) == 0 && last_level == 1000);

	/* Once the panel's is gone, the next one serves.  */
	backlight_device_unregister(panel);
	CHECK(linux_backlight_get(&val) == 0 && val == 255);

	/* A coarse backlight still moves a level per key press.  */
	CHECK(linux_backlight_set(0) == 0 && last_level == 0);
	CHECK(linux_backlight_step(16) == 0 && last_level == 1);
	CHECK(linux_backlight_step(-16) == 0 && last_level == 0);

	backlight_device_unregister(other);
	CHECK(!linux_backlight_present());
	CHECK(linux_backlight_get(&val) == ENODEV);

	linux_backlight_fini();
	return NULL;
}
