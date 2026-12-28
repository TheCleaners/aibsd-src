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
 * i915 on NetBSD: the autoconf attachment and the module.
 *
 * i915 is Linux's driver, unchanged: its module_init (i915_init)
 * registers the PCI driver "i915", whose probe sets up the GPU and
 * registers the DRM device.  This file only connects it to autoconf
 * through the compat layer's PCI driver bridge (<linux/pci.h>): match
 * walks i915's PCI id table, attach builds the Linux pci_dev and
 * calls probe once the root file system is mounted (firmware), detach
 * calls remove, and pmf(9) calls the driver's dev_pm_ops.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/module.h>

#include <dev/pci/pcivar.h>

#include <linux/aperture.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/pci.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_netbsd.h>
#include <drm/drm_sysctl.h>

#include "i915_netbsd.h"



#define	I915_DRIVER	"i915"	/* i915_pci_driver.name */

static int	i915_netbsd_match(device_t, cfdata_t, void *);
static void	i915_netbsd_attach(device_t, device_t, void *);
static int	i915_netbsd_detach(device_t, int);

CFATTACH_DECL3_NEW(i915drmkms, sizeof(struct linux_pci_softc),
    i915_netbsd_match, i915_netbsd_attach, i915_netbsd_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

static int
i915_netbsd_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct pci_attach_args *pa = aux;

#ifndef _MODULE
	/* Built in: run every module_init, i915's included, once.  */
	if (drm_guarantee_initialized())
		return 0;
#endif
	if (!linux_pci_driver_match(I915_DRIVER, pa))
		return 0;
	return 7;		/* beat genfb(4) and vga(4) */
}

static void
i915_netbsd_attach(device_t parent, device_t self, void *aux)
{

	/* What the platform code tells i915 on Linux, before probe.  */
	intel_graphics_stolen_init(aux);
	linux_pci_driver_attach(self, I915_DRIVER, aux);
}

static int
i915_netbsd_detach(device_t self, int flags)
{

	return linux_pci_driver_detach(self, flags);
}

MODULE(MODULE_CLASS_DRIVER, i915drmkms,
    "drmkms,drmkms_display,drmkms_ttm");

#ifdef _MODULE
#include "ioconf.c"
#endif


#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.i915.*, set from properties.  */
DRM_SYSCTL_DEF(i915_sysctl);
#endif

static int
i915drmkms_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		/* i915's module_init registers its PCI driver.  */
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&i915_sysctl);
		drm_sysctl_apply(&i915_sysctl, arg, "i915");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&i915_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
		/* genfb gives the display up (see linux_aperture.c).  */
		linux_pci_evict_firmware_fb(I915_DRIVER);
		error = config_init_component(cfdriver_ioconf_i915drmkms,
		    cfattach_ioconf_i915drmkms, cfdata_ioconf_i915drmkms);
		if (error) {
			LINUX_EXITCALLS_RUN();
			drm_sysctl_fini(&i915_sysctl);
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
		error = config_fini_component(cfdriver_ioconf_i915drmkms,
		    cfattach_ioconf_i915drmkms, cfdata_ioconf_i915drmkms);
		if (error) {
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&i915_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
