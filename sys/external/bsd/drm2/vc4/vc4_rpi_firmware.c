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
 * The Raspberry Pi firmware as Linux's drivers call it
 * (<soc/bcm2835/raspberrypi-firmware.h>): single-tag requests by the
 * mailbox, through evbarm/rpi's rpi_property.  There is one firmware;
 * a handle stands for it once the mailbox answers.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/errno.h>

#include <dev/ofw/openfirm.h>

#include <linux/of.h>

#include <soc/bcm2835/raspberrypi-firmware.h>

/*
 * evbarm/rpi/vcprop_subr.c; its header (vcprop.h) wants the kernel
 * configuration's options, which a module has not got.
 */
int	rpi_property(uint32_t, void *, size_t);

struct rpi_firmware {
	char	rf_dummy;
};

static struct rpi_firmware rpi_firmware_the;

struct device_node *
rpi_firmware_find_node(void)
{
	const int phandle = of_find_bycompat(OF_finddevice("/"),
	    "raspberrypi,bcm2835-firmware");

	return phandle > 0 ? linux_of_node(phandle) : NULL;
}

/* The firmware, or NULL while its mailbox does not answer (yet).  */
struct rpi_firmware *
rpi_firmware_get(struct device_node *np)
{
	uint32_t rev = 0;

	if (np == NULL ||
	    rpi_property(RPI_FIRMWARE_GET_FIRMWARE_REVISION, &rev, sizeof(rev)) != 0)
		return NULL;
	return &rpi_firmware_the;
}

void
rpi_firmware_put(struct rpi_firmware *fw __unused)
{
}

/* One request: data, len bytes, is replaced by the answer.  */
int
rpi_firmware_property(struct rpi_firmware *fw, uint32_t tag, void *data,
    size_t len)
{

	if (fw == NULL)
		return -ENODEV;
	return -rpi_property(tag, data, len);
}

/* The highest rate the firmware runs clock id at, in Hz; 0 if unknown. */
unsigned int
rpi_firmware_clk_get_max_rate(struct rpi_firmware *fw, unsigned int id)
{
	struct {
		uint32_t	id;
		uint32_t	rate;
	} req = { .id = id };

	if (rpi_firmware_property(fw, RPI_FIRMWARE_GET_MAX_CLOCK_RATE, &req,
		sizeof(req)) != 0)
		return 0;
	return req.rate;
}
