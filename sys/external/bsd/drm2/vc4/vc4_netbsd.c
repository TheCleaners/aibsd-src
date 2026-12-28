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
 * vc4drm: autoconf attachment of Linux's vc4 driver (dist/drm/vc4).
 *
 * The device tree describes the display pipeline as separate nodes:
 * the HVS compositor, the pixel valves (CRTCs), the HDMI encoders,
 * composite (VEC), DPI, DSI and the writeback (TXP), and a "gpu" node
 * ("brcm,bcm2711-vc5", "brcm,bcm2835-vc4") standing for the whole.
 * vc4drm attaches to the gpu node and makes a Linux platform device for
 * each enabled part and then for itself; vc4's drivers bind to them,
 * the parts as components that the gpu device's driver binds into one
 * DRM device once all are there.  So the parts' devices come first.
 *
 * DSI is left out: it needs Linux's MIPI-DSI bus (drm_mipi_dsi.c), and
 * vc4_dsi_driver here matches no node.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/kmem.h>
#include <sys/module.h>

#include <dev/fdt/fdtvar.h>

#include <linux/device.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_netbsd.h>
#include <drm/drm_sysctl.h>

/* vc4's part drivers (vc4_drv.h).  */
extern struct platform_driver vc4_crtc_driver, vc4_dpi_driver,
    vc4_hdmi_driver, vc4_hvs_driver, vc4_txp_driver, vc4_v3d_driver,
    vc4_vec_driver;

/* Never binds: no DSI here (see above).  */
struct platform_driver vc4_dsi_driver = {
	.driver = {
		.name = "vc4_dsi",
	},
};

static const struct platform_driver *const vc4drm_parts[] = {
	&vc4_hdmi_driver,
	&vc4_vec_driver,
	&vc4_dpi_driver,
	&vc4_hvs_driver,
	&vc4_txp_driver,
	&vc4_crtc_driver,
	&vc4_v3d_driver,
};

struct vc4drm_softc {
	device_t		sc_dev;
	int			sc_phandle;
	bus_dma_tag_t		sc_dmat;
	struct device		*sc_ldev;	/* the Linux devices' parent */
	struct platform_device	**sc_pdevs;	/* parts, then the gpu */
	unsigned		sc_npdevs;
	unsigned		sc_maxpdevs;
};

static int	vc4drm_match(device_t, cfdata_t, void *);
static void	vc4drm_attach(device_t, device_t, void *);
static int	vc4drm_detach(device_t, int);

CFATTACH_DECL3_NEW(vc4drm, sizeof(struct vc4drm_softc),
    vc4drm_match, vc4drm_attach, vc4drm_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

static const struct device_compatible_entry vc4drm_compat[] = {
	{ .compat = "brcm,bcm2711-vc5" },
	{ .compat = "brcm,bcm2835-vc4" },
	DEVICE_COMPAT_EOL
};

/* The scaler, whose view of memory the display's DMA follows.  */
static const struct device_compatible_entry vc4drm_hvs_compat[] = {
	{ .compat = "brcm,bcm2711-hvs" },
	{ .compat = "brcm,bcm2835-hvs" },
	DEVICE_COMPAT_EOL
};

static int
vc4drm_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

#ifndef _MODULE
	/* Built in: run every module_init, vc4's included, once.  */
	if (drm_guarantee_initialized())
		return 0;
#endif
	return of_compatible_match(faa->faa_phandle, vc4drm_compat);
}

/*
 * The parent's Linux device outlives the softc while its children are
 * referenced (an open DRM device holds the gpu device): its own memory.
 */
static void
vc4drm_ldev_release(struct device *dev)
{

	kfree(dev);
}

static int
vc4drm_add(struct vc4drm_softc *sc, int phandle)
{
	struct platform_device *pdev;

	pdev = linux_of_platform_device_create(phandle, sc->sc_ldev,
	    sc->sc_dmat);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	if (sc->sc_npdevs == sc->sc_maxpdevs) {
		const unsigned n = MAX(8, 2 * sc->sc_maxpdevs);
		struct platform_device **v = kmem_zalloc(n * sizeof(*v),
		    KM_SLEEP);

		if (sc->sc_npdevs)
			memcpy(v, sc->sc_pdevs, sc->sc_npdevs * sizeof(*v));
		if (sc->sc_pdevs)
			kmem_free(sc->sc_pdevs,
			    sc->sc_maxpdevs * sizeof(*v));
		sc->sc_pdevs = v;
		sc->sc_maxpdevs = n;
	}
	sc->sc_pdevs[sc->sc_npdevs++] = pdev;
	return 0;
}

/* Devices for the enabled nodes under phandle that a part matches.  */
static int
vc4drm_add_parts(struct vc4drm_softc *sc, int phandle)
{
	struct device_node *np;
	int child, error;

	for (child = OF_child(phandle); child > 0; child = OF_peer(child)) {
		if ((np = linux_of_node(child)) != NULL &&
		    of_device_is_available(np)) {
			for (u_int i = 0; i < __arraycount(vc4drm_parts); i++) {
				if (of_match_node(vc4drm_parts[i]->
				    driver.of_match_table, np) == NULL)
					continue;
				if ((error = vc4drm_add(sc, child)) != 0)
					return error;
				break;
			}
		}
		if ((error = vc4drm_add_parts(sc, child)) != 0)
			return error;
	}
	return 0;
}

static void
vc4drm_remove_all(struct vc4drm_softc *sc)
{

	/* The gpu first: unbinding it takes the components apart.  */
	while (sc->sc_npdevs > 0)
		linux_of_platform_device_destroy(sc->sc_pdevs[--sc->sc_npdevs]);
}

static void
vc4drm_attach(device_t parent, device_t self, void *aux)
{
	struct vc4drm_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	struct platform_device *gpu;
	const struct device_compatible_entry *hvs;
	int error;

	sc->sc_dev = self;
	sc->sc_phandle = faa->faa_phandle;
	sc->sc_dmat = faa->faa_dmat;

	aprint_naive("\n");
	aprint_normal(": VideoCore display\n");

	/*
	 * The node this attaches at stands for the whole display and
	 * sits at the root, but the memory is read by the scaler, which
	 * is on the SoC's bus and addresses memory as that bus does: on
	 * the BCM2711 through the VideoCore's uncached alias, the
	 * bus's dma-ranges.  The frame buffer addresses written into
	 * the scaler's display lists must be those, so the display's
	 * DMA is the scaler's.
	 */
	for (hvs = vc4drm_hvs_compat; hvs->compat != NULL; hvs++) {
		const int phandle = of_find_bycompat(OF_finddevice("/"),
		    hvs->compat);

		if (phandle > 0) {
			sc->sc_dmat = fdtbus_node_dma_tag(phandle);
			break;
		}
	}

	if ((sc->sc_ldev = kzalloc(sizeof(*sc->sc_ldev), GFP_KERNEL)) ==
	    NULL) {
		aprint_error_dev(self, "no memory\n");
		return;
	}
	sc->sc_ldev->bsddev = self;
	device_initialize(sc->sc_ldev);
	sc->sc_ldev->release = vc4drm_ldev_release;
	(void)dev_set_name(sc->sc_ldev, "%s", device_xname(self));

	if ((error = vc4drm_add_parts(sc, OF_finddevice("/"))) != 0 ||
	    (error = vc4drm_add(sc, sc->sc_phandle)) != 0) {
		aprint_error_dev(self, "devices for the display: error %d\n",
		    error);
		vc4drm_remove_all(sc);
		return;
	}
	gpu = sc->sc_pdevs[sc->sc_npdevs - 1];
	if (gpu->dev.driver == NULL)
		aprint_error_dev(self, "the display driver did not bind\n");
}

static int
vc4drm_detach(device_t self, int flags)
{
	struct vc4drm_softc * const sc = device_private(self);

	vc4drm_remove_all(sc);
	if (sc->sc_pdevs != NULL) {
		kmem_free(sc->sc_pdevs, sc->sc_maxpdevs * sizeof(sc->sc_pdevs[0]));
		sc->sc_pdevs = NULL;
	}
	/*
	 * An open DRM device may keep the gpu device, and so this, past
	 * detach; the DRM device was unregistered (and gave up the console,
	 * the one user of the NetBSD device) when the gpu device went.
	 */
	if (sc->sc_ldev != NULL) {
		sc->sc_ldev->bsddev = NULL;
		put_device(sc->sc_ldev);
		sc->sc_ldev = NULL;
	}
	return 0;
}

MODULE(MODULE_CLASS_DRIVER, vc4drm, "drmkms,drmkms_display");

#ifdef _MODULE
#include "ioconf.c"
#endif

#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.vc4drm.*, set from properties.  */
DRM_SYSCTL_DEF(vc4drm_sysctl);
#endif

static int
vc4drm_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		/* vc4's module_init registers its platform drivers.  */
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&vc4drm_sysctl);
		drm_sysctl_apply(&vc4drm_sysctl, arg, "vc4drm");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&vc4drm_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
		error = config_init_component(cfdriver_ioconf_vc4drm,
		    cfattach_ioconf_vc4drm, cfdata_ioconf_vc4drm);
		if (error) {
			LINUX_EXITCALLS_RUN();
			drm_sysctl_fini(&vc4drm_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
#endif
		return 0;
	case MODULE_CMD_FINI:
#ifdef _MODULE
		error = linux_module_stop(THIS_MODULE);
		if (error)
			return error;
		error = config_fini_component(cfdriver_ioconf_vc4drm,
		    cfattach_ioconf_vc4drm, cfdata_ioconf_vc4drm);
		if (error) {
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&vc4drm_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
