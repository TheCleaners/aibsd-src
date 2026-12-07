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
 * Linux GPIO descriptors on fdtbus GPIO pins; see <linux/gpio/consumer.h>.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/gpio.h>

#include <dev/fdt/fdtvar.h>

#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/slab.h>

struct gpio_desc {
	struct fdtbus_gpio_pin	*pin;
};

static void
linux_gpiod_release(void *arg)
{
	struct gpio_desc *desc = arg;

	fdtbus_gpio_release(desc->pin);
	kfree(desc);
}

/*
 * The pin of dev's "<con_id>-gpios" (or "<con_id>-gpio", or "gpios"
 * without con_id), set up as flags say, released when dev's driver
 * detaches; NULL if dev has no such property and optional, else
 * -ENOENT.  -ENODEV if the pin's controller has no driver.
 */
static struct gpio_desc *
linux_gpiod_get(struct device *dev, const char *con_id,
    enum gpiod_flags flags, bool optional)
{
	static const char *const suffixes[] = { "gpios", "gpio" };
	struct fdtbus_gpio_pin *pin = NULL;
	struct gpio_desc *desc;
	char prop[64];
	int phandle, gflags, error;
	unsigned i;

	if (dev->of_node == NULL)
		return optional ? NULL : ERR_PTR(-ENOENT);
	phandle = dev->of_node->phandle;

	gflags = (flags & 0x2) ? GPIO_PIN_OUTPUT : GPIO_PIN_INPUT;
	for (i = 0; i < __arraycount(suffixes); i++) {
		if (con_id != NULL)
			snprintf(prop, sizeof(prop), "%s-%s", con_id,
			    suffixes[i]);
		else
			strlcpy(prop, suffixes[i], sizeof(prop));
		if (of_hasprop(phandle, prop))
			break;
	}
	if (i == __arraycount(suffixes))
		return optional ? NULL : ERR_PTR(-ENOENT);
	if ((pin = fdtbus_gpio_acquire(phandle, prop, gflags)) == NULL)
		return ERR_PTR(-ENODEV);
	if (flags & 0x2)
		fdtbus_gpio_write(pin, (flags & 0x4) != 0);

	if ((desc = kzalloc(sizeof(*desc), GFP_KERNEL)) == NULL) {
		fdtbus_gpio_release(pin);
		return ERR_PTR(-ENOMEM);
	}
	desc->pin = pin;
	error = devm_add_action_or_reset(dev, linux_gpiod_release, desc);
	if (error)
		return ERR_PTR(error);
	return desc;
}

struct gpio_desc *
devm_gpiod_get(struct device *dev, const char *con_id,
    enum gpiod_flags flags)
{
	return linux_gpiod_get(dev, con_id, flags, false);
}

struct gpio_desc *
devm_gpiod_get_optional(struct device *dev, const char *con_id,
    enum gpiod_flags flags)
{
	return linux_gpiod_get(dev, con_id, flags, true);
}

/* Optional GPIOs may be NULL: they read 0 and ignore writes.  */
int
gpiod_get_value(const struct gpio_desc *desc)
{

	if (desc == NULL)
		return 0;
	return fdtbus_gpio_read(desc->pin) != 0;
}

void
gpiod_set_value(struct gpio_desc *desc, int value)
{

	if (desc == NULL)
		return;
	fdtbus_gpio_write(desc->pin, value != 0);
}
