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
 * v3ddrm: autoconf attachment of Linux's v3d driver (dist/drm/v3d), the
 * 3D core of the BCM2711 and BCM2712 (Raspberry Pi 4, 400 and 5) and of
 * Broadcom set-top chips.  It renders only; the display is vc4's.
 *
 * v3ddrm attaches to the core's device-tree node and makes a Linux
 * platform device of it, which v3d's driver (registered by its
 * module_init) binds to.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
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

struct v3ddrm_softc {
	device_t		sc_dev;
	struct device		*sc_ldev;	/* the Linux device's parent */
	struct platform_device	*sc_pdev;
};

static int	v3ddrm_match(device_t, cfdata_t, void *);
static void	v3ddrm_attach(device_t, device_t, void *);
static int	v3ddrm_detach(device_t, int);

CFATTACH_DECL3_NEW(v3ddrm, sizeof(struct v3ddrm_softc),
    v3ddrm_match, v3ddrm_attach, v3ddrm_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

static const struct device_compatible_entry v3ddrm_compat[] = {
	{ .compat = "brcm,2711-v3d" },
	{ .compat = "brcm,2712-v3d" },
	{ .compat = "brcm,7268-v3d" },
	{ .compat = "brcm,7278-v3d" },
	DEVICE_COMPAT_EOL
};

static int
v3ddrm_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

#ifndef _MODULE
	/* Built in: run every module_init, v3d's included, once.  */
	if (drm_guarantee_initialized())
		return 0;
#endif
	return of_compatible_match(faa->faa_phandle, v3ddrm_compat);
}

/*
 * The parent outlives the softc while the platform device is
 * referenced (an open DRM device holds it): its own memory.
 */
static void
v3ddrm_ldev_release(struct device *dev)
{

	kfree(dev);
}

static void
v3ddrm_attach(device_t parent, device_t self, void *aux)
{
	struct v3ddrm_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	struct platform_device *pdev;

	sc->sc_dev = self;

	aprint_naive("\n");
	aprint_normal(": VideoCore 3D\n");

	if ((sc->sc_ldev = kzalloc(sizeof(*sc->sc_ldev), GFP_KERNEL)) ==
	    NULL) {
		aprint_error_dev(self, "no memory\n");
		return;
	}
	sc->sc_ldev->bsddev = self;
	device_initialize(sc->sc_ldev);
	sc->sc_ldev->release = v3ddrm_ldev_release;
	(void)dev_set_name(sc->sc_ldev, "%s", device_xname(self));

	pdev = linux_of_platform_device_create(faa->faa_phandle, sc->sc_ldev,
	    faa->faa_dmat);
	if (IS_ERR(pdev)) {
		aprint_error_dev(self, "device: error %ld\n", PTR_ERR(pdev));
		return;
	}
	sc->sc_pdev = pdev;
	if (pdev->dev.driver == NULL)
		aprint_error_dev(self, "the 3D driver did not bind\n");
}

static int
v3ddrm_detach(device_t self, int flags)
{
	struct v3ddrm_softc * const sc = device_private(self);

	if (sc->sc_pdev != NULL) {
		linux_of_platform_device_destroy(sc->sc_pdev);
		sc->sc_pdev = NULL;
	}
	if (sc->sc_ldev != NULL) {
		sc->sc_ldev->bsddev = NULL;
		put_device(sc->sc_ldev);
		sc->sc_ldev = NULL;
	}
	return 0;
}

MODULE(MODULE_CLASS_DRIVER, v3ddrm, "drmkms,drmkms_sched");

#ifdef _MODULE
#include "ioconf.c"
#endif

#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.v3ddrm.*, set from properties. */
DRM_SYSCTL_DEF(v3ddrm_sysctl);
#endif

static int
v3ddrm_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		/* v3d's module_init registers its platform driver.  */
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&v3ddrm_sysctl);
		drm_sysctl_apply(&v3ddrm_sysctl, arg, "v3ddrm");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&v3ddrm_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
		error = config_init_component(cfdriver_ioconf_v3ddrm,
		    cfattach_ioconf_v3ddrm, cfdata_ioconf_v3ddrm);
		if (error) {
			LINUX_EXITCALLS_RUN();
			drm_sysctl_fini(&v3ddrm_sysctl);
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
		error = config_fini_component(cfdriver_ioconf_v3ddrm,
		    cfattach_ioconf_v3ddrm, cfdata_ioconf_v3ddrm);
		if (error) {
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&v3ddrm_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
