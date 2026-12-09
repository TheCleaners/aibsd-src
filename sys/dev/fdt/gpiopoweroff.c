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
 * Power off through a GPIO line ("gpio-poweroff" binding): driving
 * the line active cuts the board's power.  Registered as a power
 * controller; the last one registered is asked first, so this line
 * goes ahead of a watchdog's or firmware's halt.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/gpio.h>
#include <sys/systm.h>

#include <dev/fdt/fdtvar.h>

struct gpiopoweroff_softc {
	device_t		sc_dev;
	struct fdtbus_gpio_pin	*sc_pin;
	u_int			sc_active_ms;	/* hold active, then drop */
	u_int			sc_inactive_ms;	/* drop, then active again */
	u_int			sc_timeout_ms;	/* wait for the power to go */
};

static const struct device_compatible_entry compat_data[] = {
	{ .compat = "gpio-poweroff" },
	DEVICE_COMPAT_EOL
};

static int	gpiopoweroff_match(device_t, cfdata_t, void *);
static void	gpiopoweroff_attach(device_t, device_t, void *);

CFATTACH_DECL_NEW(gpiopoweroff, sizeof(struct gpiopoweroff_softc),
    gpiopoweroff_match, gpiopoweroff_attach, NULL, NULL);

static void
gpiopoweroff_poweroff(device_t dev)
{
	struct gpiopoweroff_softc * const sc = device_private(dev);

	/*
	 * Some power controllers act on an edge: active, inactive,
	 * then active until the power goes, as the binding describes.
	 */
	fdtbus_gpio_write(sc->sc_pin, 1);
	delay(sc->sc_active_ms * 1000);
	fdtbus_gpio_write(sc->sc_pin, 0);
	delay(sc->sc_inactive_ms * 1000);
	fdtbus_gpio_write(sc->sc_pin, 1);
	delay(sc->sc_timeout_ms * 1000);
	device_printf(dev, "power still on\n");
}

static const struct fdtbus_power_controller_func gpiopoweroff_funcs = {
	.poweroff = gpiopoweroff_poweroff,
};

static int
gpiopoweroff_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

	return of_compatible_match(faa->faa_phandle, compat_data);
}

static void
gpiopoweroff_attach(device_t parent, device_t self, void *aux)
{
	struct gpiopoweroff_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	const int phandle = faa->faa_phandle;

	sc->sc_dev = self;
	aprint_naive("\n");

	/* "input": leave the line floating until power-off time.  */
	sc->sc_pin = fdtbus_gpio_acquire(phandle, "gpios",
	    of_hasprop(phandle, "input") ? GPIO_PIN_INPUT : GPIO_PIN_OUTPUT);
	if (sc->sc_pin == NULL) {
		aprint_error(": couldn't acquire the line\n");
		return;
	}
	if (of_getprop_uint32(phandle, "active-delay-ms",
	    &sc->sc_active_ms) != 0)
		sc->sc_active_ms = 100;
	if (of_getprop_uint32(phandle, "inactive-delay-ms",
	    &sc->sc_inactive_ms) != 0)
		sc->sc_inactive_ms = 100;
	if (of_getprop_uint32(phandle, "timeout-ms", &sc->sc_timeout_ms) != 0)
		sc->sc_timeout_ms = 3000;

	aprint_normal(": GPIO power off\n");
	fdtbus_register_power_controller(self, phandle, &gpiopoweroff_funcs);
}
