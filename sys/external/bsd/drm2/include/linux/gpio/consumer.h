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

#ifndef _LINUX_GPIO_CONSUMER_H_
#define _LINUX_GPIO_CONSUMER_H_

/*
 * GPIO descriptors: a driver's GPIOs, named in the device tree by
 * "<con_id>-gpios" properties, on NetBSD's fdtbus GPIO pins
 * (linux_gpio.c).  Values are logical: an active-low pin reads 1 when
 * low.
 */

#include <linux/kconfig_netbsd.h>
#include <linux/device_netbsd.h>
#include <linux/err.h>

struct device;
struct gpio_desc;

/* As Linux encodes them: bit 0 direction set, 1 output, 2 value.  */
enum gpiod_flags {
	GPIOD_ASIS	= 0,
	GPIOD_IN	= 0x1,
	GPIOD_OUT_LOW	= 0x3,
	GPIOD_OUT_HIGH	= 0x7,
};

#ifdef CONFIG_OF

#define	devm_gpiod_get		linux_devm_gpiod_get
#define	devm_gpiod_get_optional	linux_devm_gpiod_get_optional
#define	gpiod_get_value		linux_gpiod_get_value
#define	gpiod_set_value		linux_gpiod_set_value

struct gpio_desc *
	devm_gpiod_get(struct device *, const char *, enum gpiod_flags);
struct gpio_desc *
	devm_gpiod_get_optional(struct device *, const char *,
	    enum gpiod_flags);
int	gpiod_get_value(const struct gpio_desc *);
void	gpiod_set_value(struct gpio_desc *, int);

/* Pins here may always sleep and never do in interrupt context.  */
#define	gpiod_get_value_cansleep(desc)		gpiod_get_value(desc)
#define	gpiod_set_value_cansleep(desc, v)	gpiod_set_value((desc), (v))

#else	/* !CONFIG_OF */

/*
 * Without device-tree GPIOs (x86): the GPIO lookup tables that name
 * such pins there are taken and not consulted (<linux/gpio/machine.h>),
 * so no GPIO is found; drivers check the error and go without.
 */
static inline struct gpio_desc *
devm_gpiod_get(struct device *dev, const char *con_id, enum gpiod_flags f)
{
	(void)dev; (void)con_id; (void)f;
	return ERR_PTR(-ENOENT);
}

static inline struct gpio_desc *
devm_gpiod_get_optional(struct device *dev, const char *con_id,
    enum gpiod_flags f)
{
	(void)dev; (void)con_id; (void)f;
	return NULL;
}

/* Never called with a descriptor: there are none.  */
static inline int
gpiod_get_value(const struct gpio_desc *desc)
{
	(void)desc;
	return 0;
}

static inline void
gpiod_set_value(struct gpio_desc *desc, int value)
{
	(void)desc; (void)value;
}

#define	gpiod_get_value_cansleep(desc)		gpiod_get_value(desc)
#define	gpiod_set_value_cansleep(desc, v)	gpiod_set_value((desc), (v))

#endif	/* CONFIG_OF */

/* The idx-th GPIO of the name: only the first is looked up.  */
static inline struct gpio_desc *
devm_gpiod_get_index(struct device *dev, const char *con_id,
    unsigned int idx, enum gpiod_flags f)
{
	if (idx != 0)
		return ERR_PTR(-ENOENT);
	return devm_gpiod_get(dev, con_id, f);
}

#endif	/* _LINUX_GPIO_CONSUMER_H_ */
