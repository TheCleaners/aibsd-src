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
 * virtiogpu: Linux's virtio-gpu driver (dist/drm/virtio), for QEMU's
 * virtio-gpu and virtio-vga, attached under virtio(4) through the
 * compat layer's virtio bridge (linux_virtio.c).  Loading the module
 * evicts NetBSD's own driver (viogpu) and genfb from the device first,
 * console included; the driver's fbdev then carries the console.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/module.h>

#include <linux/init.h>
#include <linux/module.h>
#include <linux/static_init_netbsd.h>
#include <linux/virtio.h>

#include <drm/drm_netbsd.h>
#include <drm/drm_sysctl.h>

#define	VIRTIO_GPU_DRIVER	"virtiogpu"	/* KBUILD_MODNAME: the module */

static int	virtiogpu_match(device_t, cfdata_t, void *);
static void	virtiogpu_attach(device_t, device_t, void *);
static int	virtiogpu_detach(device_t, int);

CFATTACH_DECL3_NEW(virtiogpu, sizeof(struct linux_virtio_softc),
    virtiogpu_match, virtiogpu_attach, virtiogpu_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

static int
virtiogpu_match(device_t parent, cfdata_t cf, void *aux)
{
#ifndef _MODULE
	/* Built in: run every module_init, virtio-gpu's included, once.  */
	if (drm_guarantee_initialized())
		return 0;
#endif
	if (!linux_virtio_driver_match(VIRTIO_GPU_DRIVER, aux))
		return 0;
	return 2;		/* beat viogpu(4) */
}

static void
virtiogpu_attach(device_t parent, device_t self, void *aux)
{

	linux_virtio_driver_attach(self, parent, VIRTIO_GPU_DRIVER);
}

static int
virtiogpu_detach(device_t self, int flags)
{

	return linux_virtio_driver_detach(self, flags);
}

MODULE(MODULE_CLASS_DRIVER, virtiogpu, "drmkms");

#ifdef _MODULE
#include "ioconf.c"
#endif


#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.virtiogpu.*, set from properties.  */
DRM_SYSCTL_DEF(virtiogpu_sysctl);
#endif

static int
virtiogpu_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		/* virtio-gpu's module_init registers its virtio driver.  */
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&virtiogpu_sysctl);
		drm_sysctl_apply(&virtiogpu_sysctl, arg, "virtiogpu");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&virtiogpu_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
		/* viogpu and genfb give the device up.  */
		linux_virtio_evict(VIRTIO_GPU_DRIVER);
		error = config_init_component(cfdriver_ioconf_virtiogpu,
		    cfattach_ioconf_virtiogpu, cfdata_ioconf_virtiogpu);
		if (error) {
			linux_virtio_unevict(VIRTIO_GPU_DRIVER);
			LINUX_EXITCALLS_RUN();
			drm_sysctl_fini(&virtiogpu_sysctl);
			LINUX_STATIC_FINI_RUN();
			return error;
		}
#else
		/*
		 * Built in: configure() initializes driver modules before
		 * autoconf matches devices, so genfb is kept off the device
		 * from the start, as when the boot loader loads the module.
		 * drm_guarantee_initialized registers virtio-gpu's driver.
		 */
		if (drm_guarantee_initialized() == 0)
			linux_virtio_evict(VIRTIO_GPU_DRIVER);
#endif
		return 0;
	case MODULE_CMD_FINI:
#ifdef _MODULE
		error = linux_module_stop(THIS_MODULE);
		if (error)
			return error;
		error = config_fini_component(cfdriver_ioconf_virtiogpu,
		    cfattach_ioconf_virtiogpu, cfdata_ioconf_virtiogpu);
		if (error) {
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		linux_virtio_unevict(VIRTIO_GPU_DRIVER);
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&virtiogpu_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
