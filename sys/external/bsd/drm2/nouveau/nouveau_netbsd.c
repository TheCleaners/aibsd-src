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
 * nouveau: Linux's driver for NVIDIA GPUs, from the NV04 (1998) to
 * current ones (with firmware: GSP on Turing and later), attached
 * through the compat layer's PCI driver bridge.  See amdgpu_netbsd.c for the pattern:
 * match walks the driver's PCI ids, attach builds the Linux pci_dev
 * and probes once the root file system is mounted (firmware).  Its
 * console is drmfb(4), on DRM's fbdev client, as for every driver.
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

#define	NOUVEAU_DRIVER	"nouveau"	/* nouveau_drm_pci_driver.name */

static int	nouveau_match(device_t, cfdata_t, void *);
static void	nouveau_attach(device_t, device_t, void *);
static int	nouveau_detach(device_t, int);

CFATTACH_DECL3_NEW(nouveau, sizeof(struct linux_pci_softc),
    nouveau_match, nouveau_attach, nouveau_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

static int
nouveau_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct pci_attach_args *pa = aux;

#ifndef _MODULE
	/* Built in: run every module_init, nouveau's included, once.  */
	if (drm_guarantee_initialized())
		return 0;
#endif
	if (!linux_pci_driver_match(NOUVEAU_DRIVER, pa))
		return 0;
	return 7;		/* beat genfb(4) and vga(4) */
}

static void
nouveau_attach(device_t parent, device_t self, void *aux)
{

	linux_pci_driver_attach(self, NOUVEAU_DRIVER, aux);
}

static int
nouveau_detach(device_t self, int flags)
{

	return linux_pci_driver_detach(self, flags);
}

MODULE(MODULE_CLASS_DRIVER, nouveau,
    "drmkms,drmkms_display,drmkms_sched,drmkms_ttm");

#ifdef _MODULE
#include "ioconf.c"
#endif


#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.nouveau.*, set from properties.  */
DRM_SYSCTL_DEF(nouveau_sysctl);
#endif

static int
nouveau_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		/* nouveau's module_init registers its PCI driver.  */
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&nouveau_sysctl);
		drm_sysctl_apply(&nouveau_sysctl, arg, "nouveau");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&nouveau_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
		/* genfb gives the display up (see linux_aperture.c).  */
		linux_pci_evict_firmware_fb(NOUVEAU_DRIVER);
		error = config_init_component(cfdriver_ioconf_nouveau,
		    cfattach_ioconf_nouveau, cfdata_ioconf_nouveau);
		if (error) {
			LINUX_EXITCALLS_RUN();
			drm_sysctl_fini(&nouveau_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
#else
		/*
		 * Built in: before autoconf matches (configure() initializes
		 * driver modules first), as when loaded from boot.cfg.
		 */
		if (drm_guarantee_initialized() == 0)
			linux_pci_evict_firmware_fb(NOUVEAU_DRIVER);
#endif
		return 0;
	case MODULE_CMD_FINI:
#ifdef _MODULE
		error = linux_module_stop(THIS_MODULE);
		if (error)
			return error;
		error = config_fini_component(cfdriver_ioconf_nouveau,
		    cfattach_ioconf_nouveau, cfdata_ioconf_nouveau);
		if (error) {
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&nouveau_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
