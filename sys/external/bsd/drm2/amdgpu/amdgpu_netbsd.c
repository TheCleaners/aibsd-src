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
 * amdgpu on NetBSD: the autoconf attachment and the module.
 *
 * amdgpu is Linux's driver, unchanged: its module_init (amdgpu_init)
 * registers the PCI driver "amdgpu", whose probe sets up the GPU and
 * registers the DRM device.  This file only connects it to autoconf
 * through the compat layer's PCI driver bridge (<linux/pci.h>): match
 * walks amdgpu's PCI id table, attach builds the Linux pci_dev and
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
#include <linux/pci.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_netbsd.h>
#include <drm/drm_sysctl.h>

/* For mgpu_info: amdgpu.h with what amdgpu_drv.c includes before it.  */
#include <drm/amdgpu_drm.h>
#include <drm/drm_drv.h>
#include <drm/drm_gem.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <linux/suspend.h>

#include "amdgpu.h"
#include "amdgpu_netbsd.h"

#define	AMDGPU_DRIVER	"amdgpu"	/* amdgpu_kms_pci_driver.name */

/*
 * amdgpu_drv.c initializes mgpu_info.mutex statically
 * (__MUTEX_INITIALIZER), which a NetBSD mutex cannot be: initialize it
 * with the module's other static objects.
 */
static void
amdgpu_mgpu_mutex_init(void *p __unused)
{

	mutex_init(&mgpu_info.mutex);
}

static void
amdgpu_mgpu_mutex_fini(void *p __unused)
{

	mutex_destroy(&mgpu_info.mutex);
}

static bool amdgpu_mgpu_mutex_done;
static const struct linux_static_init amdgpu_mgpu_mutex_lsi = {
	.lsi_init = amdgpu_mgpu_mutex_init,
	.lsi_fini = amdgpu_mgpu_mutex_fini,
	.lsi_obj = &mgpu_info.mutex,
	.lsi_done = &amdgpu_mgpu_mutex_done,
	.lsi_name = "mgpu_info.mutex",
};
__link_set_add_rodata(linux_static_init, amdgpu_mgpu_mutex_lsi);

/*
 * Around the driver's probe and remove: the GPU's node in the topology
 * that management programs look for (amdgpu_topology.c).
 */
static int	(*amdgpu_probe)(struct pci_dev *, const struct pci_device_id *);
static void	(*amdgpu_remove)(struct pci_dev *);

static int
amdgpu_netbsd_probe(struct pci_dev *pdev, const struct pci_device_id *id)
{
	int error;

	error = (*amdgpu_probe)(pdev, id);
	if (error)
		return error;
	/* The GPU works without.  */
	error = amdgpu_topology_add(drm_to_adev(pci_get_drvdata(pdev)));
	if (error)
		dev_err(&pdev->dev, "not shown in the topology: error %d\n",
		    -error);
	return 0;
}

static void
amdgpu_netbsd_remove(struct pci_dev *pdev)
{

	amdgpu_topology_remove(drm_to_adev(pci_get_drvdata(pdev)));
	(*amdgpu_remove)(pdev);
}

static int	amdgpu_netbsd_match(device_t, cfdata_t, void *);
static void	amdgpu_netbsd_attach(device_t, device_t, void *);
static int	amdgpu_netbsd_detach(device_t, int);

CFATTACH_DECL3_NEW(amdgpu, sizeof(struct linux_pci_softc),
    amdgpu_netbsd_match, amdgpu_netbsd_attach, amdgpu_netbsd_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

static int
amdgpu_netbsd_match(device_t parent, cfdata_t cf, void *aux)
{
	const struct pci_attach_args *pa = aux;

#ifndef _MODULE
	/* Built in: run every module_init, amdgpu's included, once.  */
	if (drm_guarantee_initialized())
		return 0;
#endif
	if (!linux_pci_driver_match(AMDGPU_DRIVER, pa))
		return 0;
	return 7;		/* beat genfb(4) and vga(4) */
}

static void
amdgpu_netbsd_attach(device_t parent, device_t self, void *aux)
{
	struct pci_driver *const drv = linux_pci_driver_find(AMDGPU_DRIVER);

	if (drv->probe != amdgpu_netbsd_probe) {
		amdgpu_probe = drv->probe;
		amdgpu_remove = drv->remove;
		drv->probe = amdgpu_netbsd_probe;
		drv->remove = amdgpu_netbsd_remove;
	}

	linux_pci_driver_attach(self, AMDGPU_DRIVER, aux);
}

static int
amdgpu_netbsd_detach(device_t self, int flags)
{

	return linux_pci_driver_detach(self, flags);
}

MODULE(MODULE_CLASS_DRIVER, amdgpu,
    "drmkms,drmkms_display,drmkms_sched,drmkms_ttm");

#ifdef _MODULE
#include "ioconf.c"
#endif


#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.amdgpu.*, set from properties.  */
DRM_SYSCTL_DEF(amdgpu_sysctl);
#endif

static int
amdgpu_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		/* amdgpu's module_init registers its PCI driver.  */
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&amdgpu_sysctl);
		drm_sysctl_apply(&amdgpu_sysctl, arg, "amdgpu");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&amdgpu_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
		/* genfb gives the display up (see linux_aperture.c).  */
		linux_pci_evict_firmware_fb(AMDGPU_DRIVER);
		error = config_init_component(cfdriver_ioconf_amdgpu,
		    cfattach_ioconf_amdgpu, cfdata_ioconf_amdgpu);
		if (error) {
			LINUX_EXITCALLS_RUN();
			drm_sysctl_fini(&amdgpu_sysctl);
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
		error = config_fini_component(cfdriver_ioconf_amdgpu,
		    cfattach_ioconf_amdgpu, cfdata_ioconf_amdgpu);
		if (error) {
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&amdgpu_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
