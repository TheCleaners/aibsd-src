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
 * The Raspberry Pi firmware's device-tree node and the controllers
 * under it, over the mailbox property interface (vcprop_subr.c):
 *
 *	rpifw	"raspberrypi,bcm2835-firmware": attaches its children.
 *	rpifwclk "raspberrypi,firmware-clocks": clocks the firmware owns
 *		(one cell: the firmware's clock id), their rates set and
 *		read through it.
 *	rpifwpd	"raspberrypi,bcm2835-power": power domains the firmware
 *		switches (one cell: the device tree's domain number, the
 *		firmware's minus one).
 *	rpidvp	"brcm,brcm2711-dvp": the HDMI cores' clock gates and resets
 *		on BCM2711 (see below).
 *	rpiddc	"brcm,bcm2711-hdmi-i2c": the HDMI ports' DDC buses on
 *		BCM2711, as i2c controllers serving EDID reads from the
 *		firmware (see below).
 *
 * On BCM2711 the firmware also stands in for the PM block's V3D power
 * domain and reset ("brcm,bcm2711-pm", whose node bcmpmwdog drives
 * as the watchdog): it powers the 3D core up and down itself.  The
 * core's bus bridge it leaves closed; that is opened and closed here.
 *
 * The display driver (vc4) takes its pixel and HDMI clocks from here.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/device.h>
#include <sys/gpio.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/systm.h>

#include <dev/clk/clk_backend.h>
#include <dev/i2c/i2cvar.h>
#include <dev/fdt/fdtvar.h>
#include <dev/fdt/fdt_powerdomain.h>
#include <dev/fdt/fdt_reset.h>

#include <evbarm/rpi/vcprop.h>

static int	rpifw_match(device_t, cfdata_t, void *);
static void	rpifw_attach(device_t, device_t, void *);
static int	rpifwclk_match(device_t, cfdata_t, void *);
static void	rpifwclk_attach(device_t, device_t, void *);
static int	rpifwpd_match(device_t, cfdata_t, void *);
static void	rpifwpd_attach(device_t, device_t, void *);
static int	rpifwgpio_match(device_t, cfdata_t, void *);
static void	rpifwgpio_attach(device_t, device_t, void *);

/* The firmware node: a bus for the controllers under it.  */

static const struct device_compatible_entry rpifw_compat[] = {
	{ .compat = "raspberrypi,bcm2835-firmware" },
	DEVICE_COMPAT_EOL
};

CFATTACH_DECL_NEW(rpifw, 0, rpifw_match, rpifw_attach, NULL, NULL);

static int
rpifw_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct fdt_attach_args *faa = aux;

	/* Over syscon, which takes simple-mfd nodes too.  */
	return of_compatible_match(faa->faa_phandle, rpifw_compat) ? 10 : 0;
}

/*
 * The PM block's V3D domain and reset (BCM2711), through the firmware:
 * domain cell 1 (GRAFX_V3D) and reset cell 0 (V3D) of the
 * "brcm,bcm2711-pm" node.  A reset is a power cycle of the core.
 */
#define	BCM2711_PM_DOMAIN_GRAFX_V3D	1
#define	BCM2711_PM_RESET_V3D		0

/*
 * The 3D core sits behind an asynchronous bus bridge with a control
 * register for each of its two sides, in the block the PM node names
 * "rpivid_asb".  While a side's clear request is set the bridge passes
 * nothing, and the core's registers read 0xdeadbeef; the bridge
 * acknowledges both setting and clearing the request.  The firmware
 * powers the core and releases its reset, and leaves the bridge
 * closed.
 *
 * Asked to power the core down again, the firmware has been seen not
 * to answer, nor any request after that one; why is not known.  Until
 * it is, the core stays powered once it has been powered: off means
 * its bridge closed and the core held in reset, by the PM block's own
 * reset line for it (written with the block's password).
 *
 * Register layouts as in Broadcom's BSD-licensed register description
 * of the BCM2835 (apb_async_bridge_ctrl.h, cpr_powman.h).
 */
#define	ASB_V3D_S_CTRL		0x08	/* the core's side */
#define	ASB_V3D_M_CTRL		0x0c	/* the bus's side */
#define	 ASB_CTRL_CLR_REQ	__BIT(0)
#define	 ASB_CTRL_CLR_ACK	__BIT(1)

#define	PM_GRAFX		0x10c
#define	 PM_GRAFX_V3DRSTN	__BIT(6)	/* 0: held in reset */
#define	PM_PASSWORD		0x5a000000
#define	PM_PASSWORD_MASK	0xff000000

static bus_space_tag_t		rpifw_asb_bst;
static bus_space_handle_t	rpifw_asb_bsh;	/* the bridge block */
static bus_space_handle_t	rpifw_pm_bsh;	/* the PM block */
static bool			rpifw_asb_mapped;
static bool			rpifw_v3d_powered;

/* Have one side of the bridge pass (open) or hold back and drain.  */
static int
rpifw_asb_side(device_t dev, bus_size_t reg, bool open)
{
	const uint32_t want = open ? 0 : ASB_CTRL_CLR_ACK;
	uint32_t v;
	int n;

	v = bus_space_read_4(rpifw_asb_bst, rpifw_asb_bsh, reg);
	if (open)
		v &= ~ASB_CTRL_CLR_REQ;
	else
		v |= ASB_CTRL_CLR_REQ;
	bus_space_write_4(rpifw_asb_bst, rpifw_asb_bsh, reg, v);
	/* Acknowledged at once when idle; a drain takes what it takes. */
	for (n = 0; n < 10000; n++) {
		v = bus_space_read_4(rpifw_asb_bst, rpifw_asb_bsh, reg);
		if ((v & ASB_CTRL_CLR_ACK) == want)
			return 0;
		delay(10);
	}
	aprint_error_dev(dev, "V3D bus bridge (%#x) did not %s: %#x\n",
	    (unsigned)reg, open ? "open" : "close", v);
	return ETIMEDOUT;
}

/*
 * Open: the core's side first, so that it is ready when the bus
 * reaches it; close in the reverse order, so that nothing more
 * arrives while the core's side drains.
 */
static int
rpifw_asb_v3d(device_t dev, bool open)
{
	int error;

	error = rpifw_asb_side(dev, open ? ASB_V3D_S_CTRL : ASB_V3D_M_CTRL,
	    open);
	if (error == 0)
		error = rpifw_asb_side(dev,
		    open ? ASB_V3D_M_CTRL : ASB_V3D_S_CTRL, open);
	return error;
}

/* The core's reset line: only with its bridge closed.  */
static void
rpifw_v3d_reset(bool assert)
{
	uint32_t v;

	v = bus_space_read_4(rpifw_asb_bst, rpifw_pm_bsh, PM_GRAFX);
	v &= ~PM_PASSWORD_MASK;
	if (assert)
		v &= ~PM_GRAFX_V3DRSTN;
	else
		v |= PM_GRAFX_V3DRSTN;
	bus_space_write_4(rpifw_asb_bst, rpifw_pm_bsh, PM_GRAFX,
	    PM_PASSWORD | v);
	delay(100);
}

/* The core out of reset and reachable, or unreachable and in reset.  */
static int
rpifw_v3d_power(device_t dev, bool on)
{
	int error;

	if (!rpifw_asb_mapped)
		return ENXIO;
	if (!on) {
		error = rpifw_asb_v3d(dev, false);
		rpifw_v3d_reset(true);
		return error;
	}
	if (!rpifw_v3d_powered) {
		error = rpi_set_domain(VCPROP_DOMAIN_V3D, 1);
		if (error)
			return error;
		rpifw_v3d_powered = true;
	}
	rpifw_v3d_reset(false);
	error = rpifw_asb_v3d(dev, true);
	return error;
}

static void
rpifw_pm_enable(device_t dev, const uint32_t *cells, bool on)
{
	int error;

	/* cells[0] is the phandle, cells[1] the domain.  */
	if (be32toh(cells[1]) != BCM2711_PM_DOMAIN_GRAFX_V3D) {
		aprint_error_dev(dev, "PM domain %u not provided\n",
		    be32toh(cells[1]));
		return;
	}
	if ((error = rpifw_v3d_power(dev, on)) != 0)
		aprint_error_dev(dev, "V3D power %s: error %d\n",
		    on ? "on" : "off", error);
}

static const struct fdtbus_powerdomain_controller_func rpifw_pm_pd_funcs = {
	.pdc_enable = rpifw_pm_enable,
};

static void *
rpifw_pm_reset_acquire(device_t dev, const void *data, size_t len)
{
	if (len != 4 || be32dec(data) != BCM2711_PM_RESET_V3D)
		return NULL;
	return __UNCONST(&rpifw_pm_pd_funcs);	/* any non-NULL cookie */
}

static void
rpifw_pm_reset_release(device_t dev, void *priv)
{
}

static int
rpifw_pm_reset_assert(device_t dev, void *priv)
{
	return rpifw_v3d_power(dev, false);
}

static int
rpifw_pm_reset_deassert(device_t dev, void *priv)
{
	return rpifw_v3d_power(dev, true);
}

static const struct fdtbus_reset_controller_func rpifw_pm_reset_funcs = {
	.acquire = rpifw_pm_reset_acquire,
	.release = rpifw_pm_reset_release,
	.reset_assert = rpifw_pm_reset_assert,
	.reset_deassert = rpifw_pm_reset_deassert,
};

static const struct device_compatible_entry rpifw_pm_compat[] = {
	{ .compat = "brcm,bcm2711-pm" },
	DEVICE_COMPAT_EOL
};

static void
rpifw_attach(device_t parent, device_t self, void *aux)
{
	struct fdt_attach_args * const faa = aux;
	int pm;

	aprint_naive("\n");
	aprint_normal(": Raspberry Pi firmware\n");

	pm = of_find_bycompat(OF_finddevice("/"), "brcm,bcm2711-pm");
	if (pm > 0 && of_compatible_match(pm, rpifw_pm_compat)) {
		bus_addr_t addr;
		bus_size_t size;

		bus_addr_t pmaddr;
		bus_size_t pmsize;

		if (fdtbus_get_reg_byname(pm, "rpivid_asb", &addr,
		    &size) != 0 || size < ASB_V3D_M_CTRL + 4 ||
		    fdtbus_get_reg_byname(pm, "pm", &pmaddr,
		    &pmsize) != 0 || pmsize < PM_GRAFX + 4 ||
		    bus_space_map(faa->faa_bst, addr, size, 0,
		    &rpifw_asb_bsh) != 0) {
			aprint_error_dev(self,
			    "no V3D bus bridge: the 3D core stays shut\n");
		} else if (bus_space_map(faa->faa_bst, pmaddr, pmsize, 0,
		    &rpifw_pm_bsh) != 0) {
			bus_space_unmap(faa->faa_bst, rpifw_asb_bsh, size);
			aprint_error_dev(self,
			    "no V3D bus bridge: the 3D core stays shut\n");
		} else {
			rpifw_asb_bst = faa->faa_bst;
			rpifw_asb_mapped = true;
		}
		fdtbus_register_powerdomain_controller(self, pm,
		    &rpifw_pm_pd_funcs);
		fdtbus_register_reset_controller(self, pm,
		    &rpifw_pm_reset_funcs);
		aprint_verbose_dev(self, "V3D power and reset\n");
	}

	fdt_add_bus(self, faa->faa_phandle, faa);
}

/* Clocks.  */

#define	RPIFWCLK_MAXID	32

struct rpifwclk_clk {
	struct clk	base;
	uint32_t	id;		/* the firmware's */
	uint32_t	min, max;	/* rates, Hz; 0 if unknown */
};

struct rpifwclk_softc {
	device_t		sc_dev;
	struct clk_domain	sc_clkdom;
	kmutex_t		sc_lock;
	struct rpifwclk_clk	*sc_clks[RPIFWCLK_MAXID];
};

static const struct device_compatible_entry rpifwclk_compat[] = {
	{ .compat = "raspberrypi,firmware-clocks" },
	DEVICE_COMPAT_EOL
};

CFATTACH_DECL_NEW(rpifwclk, sizeof(struct rpifwclk_softc),
    rpifwclk_match, rpifwclk_attach, NULL, NULL);

/* rate of clock id by tag (GET/SET rate, min, max); 0 if it fails.  */
static uint32_t
rpifwclk_rate_op(uint32_t tag, uint32_t id, uint32_t rate)
{
	uint32_t buf[3] = { htole32(id), htole32(rate), 0 /* turbo */ };

	if (rpi_property(tag, buf, sizeof(buf)) != 0)
		return 0;
	return le32toh(buf[1]);
}

static struct clk *
rpifwclk_clk(struct rpifwclk_softc *sc, uint32_t id)
{
	struct rpifwclk_clk *c, *new;

	if (id >= RPIFWCLK_MAXID)
		return NULL;
	mutex_enter(&sc->sc_lock);
	c = sc->sc_clks[id];
	mutex_exit(&sc->sc_lock);
	if (c != NULL)
		return &c->base;

	new = kmem_zalloc(sizeof(*new), KM_SLEEP);
	new->id = id;
	new->min = rpifwclk_rate_op(VCPROPTAG_GET_MIN_CLOCKRATE, id, 0);
	/*
	 * The firmware gives M2MC, the clock of both HDMI controllers'
	 * state machines, no minimum, and leaves it stopped when no
	 * display was connected at boot.  It must run for the
	 * controllers' registers to answer; 120 MHz is the floor Linux
	 * uses.  The display driver raises it for each mode.
	 */
	if (id == VCPROP_CLK_M2MC && new->min < 120000000)
		new->min = 120000000;
	new->max = rpifwclk_rate_op(VCPROPTAG_GET_MAX_CLOCKRATE, id, 0);
	new->base.domain = &sc->sc_clkdom;
	new->base.name = kmem_asprintf("fwclk%u", id);

	mutex_enter(&sc->sc_lock);
	if ((c = sc->sc_clks[id]) == NULL) {
		sc->sc_clks[id] = c = new;
		new = NULL;
	}
	mutex_exit(&sc->sc_lock);
	if (new != NULL) {
		kmem_strfree(__UNCONST(new->base.name));
		kmem_free(new, sizeof(*new));
	} else {
		clk_attach(&c->base);
	}
	return &c->base;
}

static struct clk *
rpifwclk_decode(device_t dev, int cc_phandle, const void *data, size_t len)
{
	struct rpifwclk_softc * const sc = device_private(dev);

	if (len != 4)
		return NULL;
	return rpifwclk_clk(sc, be32dec(data));
}

static const struct fdtbus_clock_controller_func rpifwclk_fdt_funcs = {
	.decode = rpifwclk_decode,
};

static struct clk *
rpifwclk_get(void *priv, const char *name)
{
	struct rpifwclk_softc * const sc = priv;
	struct clk *clk = NULL;
	u_int id;

	mutex_enter(&sc->sc_lock);
	for (id = 0; id < RPIFWCLK_MAXID; id++) {
		struct rpifwclk_clk *c = sc->sc_clks[id];

		if (c != NULL && strcmp(c->base.name, name) == 0) {
			clk = &c->base;
			break;
		}
	}
	mutex_exit(&sc->sc_lock);
	return clk;
}

static void
rpifwclk_put(void *priv, struct clk *clk)
{
}

static u_int
rpifwclk_get_rate(void *priv, struct clk *clk)
{
	struct rpifwclk_clk * const c = (struct rpifwclk_clk *)clk;

	return rpifwclk_rate_op(VCPROPTAG_GET_CLOCKRATE, c->id, 0);
}

static u_int
rpifwclk_round_rate(void *priv, struct clk *clk, u_int rate)
{
	struct rpifwclk_clk * const c = (struct rpifwclk_clk *)clk;

	if (c->max != 0 && rate > c->max)
		rate = c->max;
	if (rate < c->min)
		rate = c->min;
	return rate;
}

static int
rpifwclk_set_rate(void *priv, struct clk *clk, u_int rate)
{
	struct rpifwclk_clk * const c = (struct rpifwclk_clk *)clk;

	rate = rpifwclk_round_rate(priv, clk, rate);
	return rpifwclk_rate_op(VCPROPTAG_SET_CLOCKRATE, c->id, rate) != 0 ?
	    0 : EIO;
}

/*
 * The firmware runs its clocks itself (gating them would starve the
 * VideoCore's own users), so disabling is a no-op and enabling only
 * starts a clock the firmware left stopped: with no display connected
 * at boot it does not start the HDMI state machine clock, whose rate
 * then reads 0, and the HDMI controller's registers hang the CPU when
 * accessed.  Such a clock starts at its minimum rate.
 */
static int
rpifwclk_enable(void *priv, struct clk *clk)
{
	struct rpifwclk_clk * const c = (struct rpifwclk_clk *)clk;

	if (c->min == 0 ||
	    rpifwclk_rate_op(VCPROPTAG_GET_CLOCKRATE, c->id, 0) != 0)
		return 0;
	return rpifwclk_rate_op(VCPROPTAG_SET_CLOCKRATE, c->id, c->min) != 0 ?
	    0 : EIO;
}

static int
rpifwclk_disable(void *priv, struct clk *clk)
{
	return 0;
}

static const struct clk_funcs rpifwclk_clk_funcs = {
	.get = rpifwclk_get,
	.put = rpifwclk_put,
	.get_rate = rpifwclk_get_rate,
	.set_rate = rpifwclk_set_rate,
	.round_rate = rpifwclk_round_rate,
	.enable = rpifwclk_enable,
	.disable = rpifwclk_disable,
};

static int
rpifwclk_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct fdt_attach_args *faa = aux;

	return of_compatible_match(faa->faa_phandle, rpifwclk_compat);
}

static void
rpifwclk_attach(device_t parent, device_t self, void *aux)
{
	struct rpifwclk_softc * const sc = device_private(self);
	const struct fdt_attach_args *faa = aux;

	sc->sc_dev = self;
	mutex_init(&sc->sc_lock, MUTEX_DEFAULT, IPL_NONE);
	sc->sc_clkdom.name = device_xname(self);
	sc->sc_clkdom.funcs = &rpifwclk_clk_funcs;
	sc->sc_clkdom.priv = sc;

	aprint_naive("\n");
	aprint_normal(": firmware clocks\n");
	fdtbus_register_clock_controller(self, faa->faa_phandle,
	    &rpifwclk_fdt_funcs);
}

/* Power domains.  */

static const struct device_compatible_entry rpifwpd_compat[] = {
	{ .compat = "raspberrypi,bcm2835-power" },
	DEVICE_COMPAT_EOL
};

CFATTACH_DECL_NEW(rpifwpd, 0, rpifwpd_match, rpifwpd_attach, NULL, NULL);

static void
rpifwpd_enable(device_t dev, const uint32_t *cells, bool on)
{
	/* cells[0] is the phandle, cells[1] the domain.  */
	const uint32_t domain = be32toh(cells[1]) + 1;
	int error;

	if ((error = rpi_set_domain(domain, on ? 1 : 0)) != 0)
		aprint_error_dev(dev, "domain %u %s: error %d\n", domain,
		    on ? "on" : "off", error);
}

static const struct fdtbus_powerdomain_controller_func rpifwpd_funcs = {
	.pdc_enable = rpifwpd_enable,
};

static int
rpifwpd_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct fdt_attach_args *faa = aux;

	return of_compatible_match(faa->faa_phandle, rpifwpd_compat);
}

static void
rpifwpd_attach(device_t parent, device_t self, void *aux)
{
	const struct fdt_attach_args *faa = aux;

	aprint_naive("\n");
	aprint_normal(": firmware power domains\n");
	fdtbus_register_powerdomain_controller(self, faa->faa_phandle,
	    &rpifwpd_funcs);
}

/*
 * BCM2711's DVP block ("brcm,brcm2711-dvp"): two clock gates (cell 0
 * and 1: HDMI0's and HDMI1's 108 MHz) and the HDMI cores' resets,
 * fed by the node's clock.  The firmware leaves the gates open and the
 * cores out of reset when it hands over, and their register bits are
 * not documented: the clocks report their parent's rate and enabling
 * keeps them running; a reset leaves the core as the firmware set it
 * up.
 */

#define	RPIDVP_NCLKS	2

struct rpidvp_softc {
	device_t		sc_dev;
	struct clk		*sc_parent;
	struct clk_domain	sc_clkdom;
	struct clk		sc_clk[RPIDVP_NCLKS];
};

static int	rpidvp_match(device_t, cfdata_t, void *);
static void	rpidvp_attach(device_t, device_t, void *);

CFATTACH_DECL_NEW(rpidvp, sizeof(struct rpidvp_softc),
    rpidvp_match, rpidvp_attach, NULL, NULL);

static const struct device_compatible_entry rpidvp_compat[] = {
	{ .compat = "brcm,brcm2711-dvp" },
	DEVICE_COMPAT_EOL
};

static struct clk *
rpidvp_decode(device_t dev, int cc_phandle, const void *data, size_t len)
{
	struct rpidvp_softc * const sc = device_private(dev);
	uint32_t i;

	if (len != 4 || (i = be32dec(data)) >= RPIDVP_NCLKS)
		return NULL;
	return &sc->sc_clk[i];
}

static const struct fdtbus_clock_controller_func rpidvp_fdt_funcs = {
	.decode = rpidvp_decode,
};

static struct clk *
rpidvp_get(void *priv, const char *name)
{
	struct rpidvp_softc * const sc = priv;
	u_int i;

	for (i = 0; i < RPIDVP_NCLKS; i++) {
		if (strcmp(sc->sc_clk[i].name, name) == 0)
			return &sc->sc_clk[i];
	}
	return NULL;
}

static void
rpidvp_put(void *priv, struct clk *clk)
{
}

static u_int
rpidvp_get_rate(void *priv, struct clk *clk)
{
	struct rpidvp_softc * const sc = priv;

	return sc->sc_parent != NULL ? clk_get_rate(sc->sc_parent) : 0;
}

static int
rpidvp_enable(void *priv, struct clk *clk)
{
	return 0;
}

static int
rpidvp_disable(void *priv, struct clk *clk)
{
	return 0;
}

static struct clk *
rpidvp_get_parent(void *priv, struct clk *clk)
{
	struct rpidvp_softc * const sc = priv;

	return sc->sc_parent;
}

static const struct clk_funcs rpidvp_clk_funcs = {
	.get = rpidvp_get,
	.put = rpidvp_put,
	.get_rate = rpidvp_get_rate,
	.enable = rpidvp_enable,
	.disable = rpidvp_disable,
	.get_parent = rpidvp_get_parent,
};

static void *
rpidvp_reset_acquire(device_t dev, const void *data, size_t len)
{
	if (len != 4)
		return NULL;
	return device_private(dev);
}

static void
rpidvp_reset_release(device_t dev, void *priv)
{
}

static int
rpidvp_reset_op(device_t dev, void *priv)
{
	return 0;
}

static const struct fdtbus_reset_controller_func rpidvp_reset_funcs = {
	.acquire = rpidvp_reset_acquire,
	.release = rpidvp_reset_release,
	.reset_assert = rpidvp_reset_op,
	.reset_deassert = rpidvp_reset_op,
};

static int
rpidvp_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct fdt_attach_args *faa = aux;

	return of_compatible_match(faa->faa_phandle, rpidvp_compat);
}

static void
rpidvp_attach(device_t parent, device_t self, void *aux)
{
	struct rpidvp_softc * const sc = device_private(self);
	const struct fdt_attach_args *faa = aux;
	static const char *const names[RPIDVP_NCLKS] = {
		"hdmi0-108MHz", "hdmi1-108MHz",
	};
	u_int i;

	sc->sc_dev = self;
	sc->sc_parent = fdtbus_clock_get_index(faa->faa_phandle, 0);
	sc->sc_clkdom.name = device_xname(self);
	sc->sc_clkdom.funcs = &rpidvp_clk_funcs;
	sc->sc_clkdom.priv = sc;
	for (i = 0; i < RPIDVP_NCLKS; i++) {
		sc->sc_clk[i].domain = &sc->sc_clkdom;
		sc->sc_clk[i].name = names[i];
		clk_attach(&sc->sc_clk[i]);
	}

	aprint_naive("\n");
	aprint_normal(": HDMI clocks and resets (as the firmware set up)\n");
	fdtbus_register_clock_controller(self, faa->faa_phandle,
	    &rpidvp_fdt_funcs);
	fdtbus_register_reset_controller(self, faa->faa_phandle,
	    &rpidvp_reset_funcs);
}

/*
 * rpiddc: the DDC (display data channel) i2c buses of the BCM2711's
 * HDMI ports, which the HDMI nodes name as their "ddc".  Their
 * controller has a driver only under the GPL; the firmware reads the
 * EDID of what is connected (when it starts, and on hotplug), and hands
 * it out by the mailbox -- so the bus here is that: reads of the EDID
 * device (0x50), at the offset last written to it, in the E-DDC segment
 * last written to the segment pointer (0x30), come from the firmware a
 * 128-byte block at a time.  Nothing else answers.
 *
 * Which port a bus serves comes from the HDMI node that names it
 * ("brcm,bcm2711-hdmi0" or "-hdmi1"); the firmware numbers the ports'
 * displays 2 and 7.
 */

#define	DDC_ADDR_SEGMENT	0x30
#define	DDC_ADDR_EDID		0x50
#define	EDID_BLOCK_SIZE		128

#define	RPI_DISPLAY_HDMI0	2
#define	RPI_DISPLAY_HDMI1	7

struct rpiddc_softc {
	device_t		sc_dev;
	struct i2c_controller	sc_i2c;
	uint32_t		sc_display;	/* firmware display number */
	uint8_t			sc_segment;	/* E-DDC segment pointer */
	uint8_t			sc_offset;	/* offset in the segment */
};

static int	rpiddc_match(device_t, cfdata_t, void *);
static void	rpiddc_attach(device_t, device_t, void *);

CFATTACH_DECL_NEW(rpiddc, sizeof(struct rpiddc_softc),
    rpiddc_match, rpiddc_attach, NULL, NULL);

static const struct device_compatible_entry rpiddc_compat[] = {
	{ .compat = "brcm,bcm2711-hdmi-i2c" },
	DEVICE_COMPAT_EOL
};

/*
 * EDID block blockno of the display: by the request naming the display,
 * and for HDMI0 (the firmware's default display) by the older request
 * without one if that fails.
 */
static int
rpiddc_get_block(struct rpiddc_softc *sc, uint32_t blockno, uint8_t *block)
{
	struct {
		uint32_t	blockno;
		uint32_t	display;	/* in the answer: status */
		uint8_t		data[EDID_BLOCK_SIZE];
	} req;
	int error;

	memset(&req, 0, sizeof(req));
	req.blockno = blockno;
	req.display = sc->sc_display;
	error = rpi_property(VCPROPTAG_GET_EDID_BLOCK_DISP, &req, sizeof(req));
	if ((error != 0 || req.display != 0) &&
	    sc->sc_display == RPI_DISPLAY_HDMI0) {
		memset(&req, 0, sizeof(req));
		req.blockno = blockno;
		error = rpi_property(VCPROPTAG_GET_EDID_BLOCK, &req,
		    sizeof(req));
	}
	if (error)
		return error;
	if (req.display != 0)
		return EIO;	/* no such block: nothing connected */
	memcpy(block, req.data, EDID_BLOCK_SIZE);
	return 0;
}

static int
rpiddc_xfer(struct rpiddc_softc *sc, i2c_op_t op, i2c_addr_t addr,
    const void *cmdbuf, size_t cmdlen, void *buf, size_t len)
{
	uint8_t block[EDID_BLOCK_SIZE];
	const uint8_t *cmd = cmdbuf;
	uint8_t *out = buf;
	int error;

	switch (addr) {
	case DDC_ADDR_SEGMENT:
		/* A write of the segment number; reads are not answered. */
		if (I2C_OP_READ_P(op) || cmdlen + len != 1)
			return EIO;
		sc->sc_segment = cmdlen ? cmd[0] : out[0];
		return 0;
	case DDC_ADDR_EDID:
		break;
	default:
		return EIO;	/* no device answers */
	}

	/* The command is the offset (a write's data too, without one). */
	if (cmdlen > 0)
		sc->sc_offset = cmd[0];
	if (!I2C_OP_READ_P(op)) {
		if (cmdlen == 0 && len > 0)
			sc->sc_offset = out[0];
		return 0;
	}

	while (len > 0) {
		const uint32_t blockno = sc->sc_segment * 2 +
		    sc->sc_offset / EDID_BLOCK_SIZE;
		const u_int off = sc->sc_offset % EDID_BLOCK_SIZE;
		const size_t n = MIN(len, EDID_BLOCK_SIZE - off);

		if ((error = rpiddc_get_block(sc, blockno, block)) != 0)
			return error;
		memcpy(out, block + off, n);
		out += n;
		len -= n;
		/* The offset wraps in the segment, as the EEPROM's does.  */
		sc->sc_offset += n;
	}
	return 0;
}

static int
rpiddc_exec(void *priv, i2c_op_t op, i2c_addr_t addr, const void *cmdbuf,
    size_t cmdlen, void *buf, size_t len, int flags)
{
	struct rpiddc_softc * const sc = priv;
	int error;

	error = rpiddc_xfer(sc, op, addr, cmdbuf, cmdlen, buf, len);
	/*
	 * A stop resets the segment pointer (E-DDC), whatever the
	 * transfer did; a segment write is followed by a repeated start.
	 */
	if (I2C_OP_STOP_P(op))
		sc->sc_segment = 0;
	return error;
}

static int
rpiddc_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

	return of_compatible_match(faa->faa_phandle, rpiddc_compat);
}

/* The firmware display of the HDMI port whose "ddc" bus is phandle.  */
static int
rpiddc_display(int phandle)
{
	static const struct {
		const char	*compat;
		uint32_t	display;
	} ports[] = {
		{ "brcm,bcm2711-hdmi0", RPI_DISPLAY_HDMI0 },
		{ "brcm,bcm2711-hdmi1", RPI_DISPLAY_HDMI1 },
	};
	const int root = OF_finddevice("/");

	for (u_int i = 0; i < __arraycount(ports); i++) {
		const int hdmi = of_find_bycompat(root, ports[i].compat);

		if (hdmi > 0 && fdtbus_get_phandle(hdmi, "ddc") == phandle)
			return ports[i].display;
	}
	return -1;
}

static void
rpiddc_attach(device_t parent, device_t self, void *aux)
{
	struct rpiddc_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	int display;

	sc->sc_dev = self;
	if ((display = rpiddc_display(faa->faa_phandle)) < 0) {
		aprint_naive("\n");
		aprint_normal(": HDMI DDC (no HDMI port names it)\n");
		return;
	}
	sc->sc_display = display;

	aprint_naive("\n");
	aprint_normal(": HDMI%d DDC (EDID from the firmware)\n",
	    display == RPI_DISPLAY_HDMI0 ? 0 : 1);

	iic_tag_init(&sc->sc_i2c);
	sc->sc_i2c.ic_cookie = sc;
	sc->sc_i2c.ic_exec = rpiddc_exec;
	iicbus_attach(self, &sc->sc_i2c);
}

/*
 * GPIO lines behind the firmware: an expander the VideoCore drives.
 * On the Pi 400 they switch Bluetooth and the WiFi chip on, the power
 * LED off, the SD card's supply and signalling voltage, and the
 * board's power (the gpio-poweroff line).  The firmware numbers them
 * from 128; the request's first word comes back 0 on success.
 */

#define	RPIFWGPIO_BASE		128
#define	RPIFWGPIO_NPINS		8

struct rpifwgpio_softc {
	device_t		sc_dev;
	kmutex_t		sc_lock;	/* serialises read-modify-write */
};

struct rpifwgpio_pin {
	u_int			pin_no;
	bool			pin_actlo;
};

static const struct device_compatible_entry rpifwgpio_compat[] = {
	{ .compat = "raspberrypi,firmware-gpio" },
	DEVICE_COMPAT_EOL
};

CFATTACH_DECL_NEW(rpifwgpio, sizeof(struct rpifwgpio_softc),
    rpifwgpio_match, rpifwgpio_attach, NULL, NULL);

/* line config: direction (1 out), polarity, termination, pull-up */
struct rpifwgpio_config {
	uint32_t	gpio;		/* in: line; out: status */
	uint32_t	direction;
	uint32_t	polarity;
	uint32_t	term_en;
	uint32_t	term_pull_up;
	uint32_t	state;		/* set only */
};

static int
rpifwgpio_get_state(u_int pin, int *val)
{
	uint32_t buf[2] = { htole32(RPIFWGPIO_BASE + pin), 0 };
	int error;

	if ((error = rpi_property(VCPROPTAG_GET_GPIO_STATE, buf,
	    sizeof(buf))) != 0)
		return error;
	if (le32toh(buf[0]) != 0)
		return EIO;
	*val = le32toh(buf[1]) != 0;
	return 0;
}

static int
rpifwgpio_set_state(u_int pin, int val)
{
	uint32_t buf[2] = { htole32(RPIFWGPIO_BASE + pin), htole32(val) };
	int error;

	if ((error = rpi_property(VCPROPTAG_SET_GPIO_STATE, buf,
	    sizeof(buf))) != 0)
		return error;
	return le32toh(buf[0]) != 0 ? EIO : 0;
}

/* Make the line an output, keeping its level, or an input.  */
static int
rpifwgpio_set_direction(u_int pin, bool out)
{
	struct rpifwgpio_config c = { .gpio = htole32(RPIFWGPIO_BASE + pin) };
	int error, val = 0;

	if ((error = rpi_property(VCPROPTAG_GET_GPIO_CONFIG, &c,
	    offsetof(struct rpifwgpio_config, state))) != 0)
		return error;
	if (le32toh(c.gpio) != 0)
		return EIO;
	if (out && (error = rpifwgpio_get_state(pin, &val)) != 0)
		return error;
	c.gpio = htole32(RPIFWGPIO_BASE + pin);
	c.direction = htole32(out ? 1 : 0);
	c.state = htole32(val);
	if ((error = rpi_property(VCPROPTAG_SET_GPIO_CONFIG, &c,
	    sizeof(c))) != 0)
		return error;
	return le32toh(c.gpio) != 0 ? EIO : 0;
}

static void *
rpifwgpio_acquire(device_t dev, const void *data, size_t len, int flags)
{
	struct rpifwgpio_softc * const sc = device_private(dev);
	const u_int *cells = data;
	struct rpifwgpio_pin *pin;
	u_int no;

	/* <&controller line flags> */
	if (len != 12)
		return NULL;
	no = be32toh(cells[1]);
	if (no >= RPIFWGPIO_NPINS)
		return NULL;
	if ((flags & (GPIO_PIN_INPUT | GPIO_PIN_OUTPUT)) != 0) {
		mutex_enter(&sc->sc_lock);
		const int error = rpifwgpio_set_direction(no,
		    (flags & GPIO_PIN_OUTPUT) != 0);
		mutex_exit(&sc->sc_lock);
		if (error != 0) {
			aprint_error_dev(dev, "line %u: direction: %d\n",
			    no, error);
			return NULL;
		}
	}
	pin = kmem_zalloc(sizeof(*pin), KM_SLEEP);
	pin->pin_no = no;
	pin->pin_actlo = (be32toh(cells[2]) & 1) != 0;
	return pin;
}

static void
rpifwgpio_release(device_t dev, void *priv)
{
	kmem_free(priv, sizeof(struct rpifwgpio_pin));
}

static int
rpifwgpio_read(device_t dev, void *priv, bool raw)
{
	struct rpifwgpio_pin * const pin = priv;
	int val;

	if (rpifwgpio_get_state(pin->pin_no, &val) != 0)
		return 0;
	if (!raw && pin->pin_actlo)
		val = !val;
	return val;
}

static void
rpifwgpio_write(device_t dev, void *priv, int val, bool raw)
{
	struct rpifwgpio_softc * const sc = device_private(dev);
	struct rpifwgpio_pin * const pin = priv;
	int error;

	/*
	 * Power off writes with the IPL raised, where no lock may be
	 * waited for; nothing else uses the lines then.
	 */
	const bool locked = cold || curcpu()->ci_cpl < IPL_VM;

	if (!raw && pin->pin_actlo)
		val = !val;
	if (locked)
		mutex_enter(&sc->sc_lock);
	error = rpifwgpio_set_state(pin->pin_no, val != 0);
	if (locked)
		mutex_exit(&sc->sc_lock);
	if (error != 0)
		device_printf(dev, "line %u: set %d: %d\n", pin->pin_no,
		    val != 0, error);
}

static const struct fdtbus_gpio_controller_func rpifwgpio_funcs = {
	.acquire = rpifwgpio_acquire,
	.release = rpifwgpio_release,
	.read = rpifwgpio_read,
	.write = rpifwgpio_write,
};

static int
rpifwgpio_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

	return of_compatible_match(faa->faa_phandle, rpifwgpio_compat);
}

static void
rpifwgpio_attach(device_t parent, device_t self, void *aux)
{
	struct rpifwgpio_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;

	sc->sc_dev = self;
	mutex_init(&sc->sc_lock, MUTEX_DEFAULT, IPL_NONE);

	/* The mailbox may come later; lines are asked for from pass 4.  */
	aprint_naive("\n");
	aprint_normal(": firmware GPIO, %u lines\n", RPIFWGPIO_NPINS);
	fdtbus_register_gpio_controller(self, faa->faa_phandle,
	    &rpifwgpio_funcs);
}
