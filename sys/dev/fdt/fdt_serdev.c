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
 * Chips behind a serial port.
 *
 * The device tree puts a chip wired to a UART, a Bluetooth controller
 * most often, in a child node of the UART, with the lines, clocks and
 * supplies that power it.  Nothing attaches to such a node: the program
 * that speaks the chip's protocol opens the tty (btattach(8) for
 * Bluetooth).  So the UART's driver powers the chip for as long as the
 * tty is open: the first open powers it up from off, the last close
 * powers it down.  A chip that has hung comes back as new when its
 * program closes the tty and opens it again, without a reboot.
 *
 * The bindings name the same lines differently; the table below lists
 * the names each family uses.  Lines and supplies are looked up when
 * the chip is first powered, not when the UART attaches: their
 * providers (a GPIO expander behind firmware, say) may attach later.
 *
 * Broadcom controllers sample their CTS input, our RTS, as they power
 * up: asserted, they start in autobaud mode and answer nothing but
 * reset and firmware download.  So RTS stays deasserted while the
 * power comes up.  Then RTS is asserted, and a controller that drives
 * its RTS, our CTS, asserts it once it is ready for commands; we wait
 * for that, as long as it takes, up to a limit, instead of a fixed
 * time.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/gpio.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <dev/fdt/fdtvar.h>

#define SERDEV_MAXCLK		4
/*
 * Broadcom chips need about 100 ms after their regulator enable goes low
 * for the internal regulators to drain, else the chip keeps its state
 * through a short pulse; and as long after it goes high to come out of
 * reset and sample its straps.
 */
#define SERDEV_OFF_MS		100	/* off long enough to reset */
#define SERDEV_SAMPLE_MS	100	/* power-up and strap sampling */
#define SERDEV_READY_MS		1000	/* longest wait for CTS */
#define SERDEV_POLL_MS		2

/*
 * Line and supply names by binding.  Unknown chips get the union, in
 * this order.
 */
static const char * const serdev_power_lines[] = {
	"shutdown-gpios",	/* brcm,bcm43xx-bt */
	"enable-gpios",		/* realtek, qcom, marvell, ti */
	NULL
};
static const char * const serdev_wake_lines[] = {
	"device-wakeup-gpios",	/* brcm */
	"device-wake-gpios",	/* realtek, nxp */
	NULL
};
static const char * const serdev_supplies[] = {
	"vbat-supply", "vddio-supply", "vcc-supply", "vddxo-supply",
	NULL
};
#define SERDEV_MAXSUPPLY	4

struct fdt_serdev {
	device_t		 sd_uart;
	int			 sd_phandle;	/* the chip's node */
	const char		*sd_compat;
	const struct fdt_serdev_uart *sd_ops;

	kmutex_t		 sd_lock;	/* serializes power changes */
	bool			 sd_acquired;
	bool			 sd_on;

	struct fdtbus_gpio_pin	*sd_power;	/* active: powered */
	struct fdtbus_gpio_pin	*sd_reset;	/* active: in reset */
	struct fdtbus_gpio_pin	*sd_wake;	/* active: awake */
	struct clk		*sd_clk[SERDEV_MAXCLK];
	u_int			 sd_nclk;
	struct fdtbus_regulator	*sd_supply[SERDEV_MAXSUPPLY];
	u_int			 sd_nsupply;
	u_int			 sd_nclk_on;	/* enabled so far */
	u_int			 sd_nsupply_on;
};

static void
serdev_sleep(int ms)
{

	/* At least ms: the tick in progress may be nearly over.  */
	kpause("serdev", false, mstohz(ms) + 1, NULL);
}

/*
 * The first of the named lines the chip's node has.  Fails if the node
 * names one that has no provider yet.
 */
static int
serdev_pin(struct fdt_serdev *sd, const char * const *names,
    struct fdtbus_gpio_pin **pinp)
{

	*pinp = NULL;
	for (; *names != NULL; names++) {
		if (!of_hasprop(sd->sd_phandle, *names))
			continue;
		*pinp = fdtbus_gpio_acquire(sd->sd_phandle, *names,
		    GPIO_PIN_OUTPUT);
		if (*pinp == NULL) {
			aprint_error_dev(sd->sd_uart, "%s: no %s yet\n",
			    sd->sd_compat, *names);
			return ENXIO;
		}
		return 0;
	}
	return 0;
}

/*
 * Look up what powers the chip.  Fails if a line the device tree names
 * has no provider yet; the next open tries again.
 */
static int
serdev_acquire(struct fdt_serdev *sd)
{
	static const char * const reset[] = { "reset-gpios", NULL };
	const char * const *name;
	struct fdtbus_regulator *reg;
	struct clk *clk;

	if (sd->sd_acquired)
		return 0;

	if (serdev_pin(sd, serdev_power_lines, &sd->sd_power) != 0 ||
	    serdev_pin(sd, reset, &sd->sd_reset) != 0 ||
	    serdev_pin(sd, serdev_wake_lines, &sd->sd_wake) != 0)
		goto fail;
	for (sd->sd_nclk = 0; sd->sd_nclk < SERDEV_MAXCLK &&
	    (clk = fdtbus_clock_get_index(sd->sd_phandle, sd->sd_nclk))
	    != NULL; sd->sd_nclk++)
		sd->sd_clk[sd->sd_nclk] = clk;
	sd->sd_nsupply = 0;
	for (name = serdev_supplies; *name != NULL; name++) {
		if (!of_hasprop(sd->sd_phandle, *name))
			continue;
		if ((reg = fdtbus_regulator_acquire(sd->sd_phandle, *name))
		    == NULL) {
			aprint_error_dev(sd->sd_uart, "%s: no %s yet\n",
			    sd->sd_compat, *name);
			goto fail;
		}
		sd->sd_supply[sd->sd_nsupply++] = reg;
	}

	sd->sd_acquired = true;
	return 0;

fail:
	while (sd->sd_nsupply > 0)
		fdtbus_regulator_release(sd->sd_supply[--sd->sd_nsupply]);
	if (sd->sd_power != NULL)
		fdtbus_gpio_release(sd->sd_power);
	if (sd->sd_reset != NULL)
		fdtbus_gpio_release(sd->sd_reset);
	if (sd->sd_wake != NULL)
		fdtbus_gpio_release(sd->sd_wake);
	sd->sd_power = sd->sd_reset = sd->sd_wake = NULL;
	return ENXIO;
}

static void
serdev_off(struct fdt_serdev *sd)
{

	if (sd->sd_wake != NULL)
		fdtbus_gpio_write(sd->sd_wake, 0);
	if (sd->sd_reset != NULL)
		fdtbus_gpio_write(sd->sd_reset, 1);
	if (sd->sd_power != NULL)
		fdtbus_gpio_write(sd->sd_power, 0);
	while (sd->sd_nclk_on > 0)
		clk_disable(sd->sd_clk[--sd->sd_nclk_on]);
	while (sd->sd_nsupply_on > 0)
		fdtbus_regulator_disable(sd->sd_supply[--sd->sd_nsupply_on]);
}

static int
serdev_on(struct fdt_serdev *sd)
{
	const struct fdt_serdev_uart *ops = sd->sd_ops;
	int start, ms, cts = -1;

	/* From off, whatever the firmware or a hang left behind.  */
	(*ops->su_rts)(sd->sd_uart, false);
	serdev_off(sd);
	serdev_sleep(SERDEV_OFF_MS);

	while (sd->sd_nsupply_on < sd->sd_nsupply) {
		if (fdtbus_regulator_enable(sd->sd_supply[sd->sd_nsupply_on])
		    != 0)
			goto fail;
		sd->sd_nsupply_on++;
	}
	while (sd->sd_nclk_on < sd->sd_nclk) {
		if (clk_enable(sd->sd_clk[sd->sd_nclk_on]) != 0)
			goto fail;
		sd->sd_nclk_on++;
	}
	if (sd->sd_power != NULL) {
		fdtbus_gpio_write(sd->sd_power, 1);
		if (fdtbus_gpio_read(sd->sd_power) != 1) {
			aprint_error_dev(sd->sd_uart,
			    "%s: power line stays off\n", sd->sd_compat);
			goto fail;
		}
	}
	if (sd->sd_wake != NULL)
		fdtbus_gpio_write(sd->sd_wake, 1);
	if (sd->sd_reset != NULL) {
		serdev_sleep(SERDEV_OFF_MS);
		fdtbus_gpio_write(sd->sd_reset, 0);
	}
	serdev_sleep(SERDEV_SAMPLE_MS);

	/* Ready when it asserts CTS, if it drives the line at all.  */
	(*ops->su_rts)(sd->sd_uart, true);
	start = getticks();
	for (;;) {
		cts = ops->su_cts != NULL ? (*ops->su_cts)(sd->sd_uart) : -1;
		ms = (getticks() - start) * 1000 / hz;
		if (cts != 0 || ms >= SERDEV_READY_MS)
			break;
		serdev_sleep(SERDEV_POLL_MS);
	}
	if (cts == 0)
		aprint_error_dev(sd->sd_uart, "%s: not ready after %d ms\n",
		    sd->sd_compat, ms);
	else
		aprint_normal_dev(sd->sd_uart, "%s: powered, ready in %d ms\n",
		    sd->sd_compat, cts == 1 ? ms : -1);
	return 0;

fail:
	serdev_off(sd);
	return EIO;
}

/*
 * The chip behind the UART at phandle, if the device tree names one
 * with something that powers it.  Called when the UART attaches.
 */
struct fdt_serdev *
fdt_serdev_init(device_t uart, int phandle, const struct fdt_serdev_uart *ops)
{
	struct fdt_serdev *sd;
	const char *compat;
	int child;

	for (child = OF_child(phandle); child; child = OF_peer(child)) {
		compat = fdtbus_get_string(child, "compatible");
		if (compat == NULL || !fdtbus_status_okay(child))
			continue;
		sd = kmem_zalloc(sizeof(*sd), KM_SLEEP);
		sd->sd_uart = uart;
		sd->sd_phandle = child;
		sd->sd_compat = compat;
		sd->sd_ops = ops;
		mutex_init(&sd->sd_lock, MUTEX_DEFAULT, IPL_NONE);
		aprint_normal_dev(uart, "%s, powered while open\n", compat);
		return sd;
	}
	return NULL;
}

/*
 * Power the chip up from off, or down.  Sleeps; the UART calls it on
 * the first open and the last close of its tty, with no locks held.
 */
int
fdt_serdev_power(struct fdt_serdev *sd, bool on)
{
	int error = 0;

	mutex_enter(&sd->sd_lock);
	if (on && sd->sd_on) {
		/* Two first opens raced; the chip is up already.  */
	} else if (on) {
		if (serdev_acquire(sd) != 0) {
			/*
			 * Not yet controllable: the port still works, with
			 * the chip as the firmware left it.
			 */
			aprint_error_dev(sd->sd_uart,
			    "%s: opening without power control\n",
			    sd->sd_compat);
		} else if ((error = serdev_on(sd)) == 0)
			sd->sd_on = true;
	} else if (sd->sd_on) {
		serdev_off(sd);
		sd->sd_on = false;
	}
	mutex_exit(&sd->sd_lock);
	return error;
}
