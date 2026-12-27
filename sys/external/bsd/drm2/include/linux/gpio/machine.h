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

#ifndef _INCLUDE_LINUX_GPIO_MACHINE_H_
#define _INCLUDE_LINUX_GPIO_MACHINE_H_

/*
 * GPIO lookup tables: how board code tells which pins of which GPIO
 * controller a device's GPIOs are, where no firmware table does (i915
 * for the panel and backlight pins of Bay Trail and Cherry Trail DSI
 * panels).  Only device-tree GPIOs are served (<linux/gpio/consumer.h>):
 * the controllers such tables name (the SoC's and the PMIC's on x86)
 * have no drivers that could be asked, so a table is taken and never
 * consulted, and the GPIOs it describes are not found.
 */

#include <linux/types.h>

enum gpio_lookup_flags {
	GPIO_ACTIVE_HIGH	= 0,
	GPIO_ACTIVE_LOW		= 1,
};

struct gpiod_lookup {
	const char	*key;		/* the controller's name */
	u16		chip_hwnum;	/* the pin there */
	const char	*con_id;	/* the consumer's name for it */
	unsigned int	idx;
	unsigned long	flags;		/* GPIO_ACTIVE_* */
};

struct gpiod_lookup_table {
	const char		*dev_id;
	struct gpiod_lookup	table[];
};

#define	GPIO_LOOKUP_IDX(_key, _chip_hwnum, _con_id, _idx, _flags)	      \
	(struct gpiod_lookup) {						      \
		.key = (_key),						      \
		.chip_hwnum = (_chip_hwnum),				      \
		.con_id = (_con_id),					      \
		.idx = (_idx),						      \
		.flags = (_flags),					      \
	}
#define	GPIO_LOOKUP(_key, _chip_hwnum, _con_id, _flags)			      \
	GPIO_LOOKUP_IDX(_key, _chip_hwnum, _con_id, 0, _flags)

static inline void
gpiod_add_lookup_table(struct gpiod_lookup_table *table)
{
	(void)table;
}

static inline void
gpiod_remove_lookup_table(struct gpiod_lookup_table *table)
{
	(void)table;
}

#endif	/* _INCLUDE_LINUX_GPIO_MACHINE_H_ */
