/*	$NetBSD$	*/

/*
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
 * THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 */

/*
 * A chip behind a com(4) port that a device tree describes: its power
 * follows the tty (fdt_serdev.c).  com(4)'s attachments embed the
 * com_softc first in their own softc, as com.c relies on.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/termios.h>
#include <sys/tty.h>

#include <dev/ic/comreg.h>
#include <dev/ic/comvar.h>

#include <dev/fdt/fdtvar.h>

static void
com_serdev_rts(device_t self, bool on)
{

	com_chip_rts(device_private(self), on);
}

static int
com_serdev_cts(device_t self)
{

	return com_chip_cts(device_private(self));
}

static const struct fdt_serdev_uart com_serdev_ops = {
	.su_rts = com_serdev_rts,
	.su_cts = com_serdev_cts,
};

static int
com_serdev_power(struct com_softc *sc, bool on)
{

	return fdt_serdev_power(sc->sc_power_arg, on);
}

void
com_fdt_serdev_init(struct com_softc *sc, int phandle)
{

	if (sc->sc_power != NULL)
		return;
	if ((sc->sc_power_arg = fdt_serdev_init(sc->sc_dev, phandle,
	    &com_serdev_ops)) != NULL)
		sc->sc_power = com_serdev_power;
}
