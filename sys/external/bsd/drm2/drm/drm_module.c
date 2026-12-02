/*	$NetBSD: drm_module.c,v 1.32 2023/09/05 20:15:10 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: drm_module.c,v 1.32 2023/09/05 20:15:10 riastradh Exp $");

#include <sys/types.h>
#include <sys/conf.h>
#include <sys/device.h>
#include <sys/module.h>
#include <sys/once.h>
#include <sys/reboot.h>
#include <sys/systm.h>

#include <linux/init.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_netbsd.h>
#include <drm/drm_print.h>
#include <drm/drm_sysctl.h>

/*
 * The drmkms module: Linux's drm (and its helper modules, merged here)
 * on NetBSD.  Loading runs, in order, the module's static initializers
 * (DEFINE_MUTEX and friends) and its Linux init calls -- drm_core_init
 * among them -- then attaches the character devices; see
 * <linux/init.h>.
 */

MODULE(MODULE_CLASS_DRIVER, drmkms, "drmkms_linux,sysmon_power");

#ifdef _MODULE
#include "ioconf.c"		/* drmfb, the console bridge */
#endif

struct drm_sysctl_def drm_def = DRM_SYSCTL_INIT();

static int
drm_init(void)
{
	extern int linux_guarantee_initialized(void);
	int error;

	error = linux_guarantee_initialized();
	if (error)
		return error;

	if (ISSET(boothowto, AB_DEBUG))
		__drm_debug = DRM_UT_DRIVER;

	LINUX_STATIC_INIT_RUN();
	error = LINUX_INITCALLS_RUN();
	if (error) {
		LINUX_STATIC_FINI_RUN();
		return error;
	}
	drm_sysctl_init(&drm_def);

	return 0;
}

/*
 * Built-in modules are initialized after autoconf matches devices, too
 * late for drivers attaching through it: they call this first.
 */
int
drm_guarantee_initialized(void)
{
#ifdef _MODULE
	return 0;
#else
	static ONCE_DECL(drm_init_once);

	return RUN_ONCE(&drm_init_once, &drm_init);
#endif
}

static void
drm_fini(void)
{

	drm_sysctl_fini(&drm_def);
	LINUX_EXITCALLS_RUN();
	LINUX_STATIC_FINI_RUN();
}

static int
drmkms_modcmd(modcmd_t cmd, void *arg __unused)
{
#ifdef _MODULE
	devmajor_t bmajor = NODEVMAJOR, cmajor = NODEVMAJOR;
#endif
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		error = drm_init();
#else
		error = drm_guarantee_initialized();
#endif
		if (error)
			return error;
#ifdef _MODULE
		error = devsw_attach("drm", NULL, &bmajor,
		    &drm_cdevsw, &cmajor);
		if (error) {
			aprint_error("drmkms: unable to attach devsw: %d\n",
			    error);
			drm_fini();
			return error;
		}
		error = config_init_component(cfdriver_ioconf_drmkms,
		    cfattach_ioconf_drmkms, cfdata_ioconf_drmkms);
		if (error) {
			aprint_error("drmkms: unable to init component: %d\n",
			    error);
			devsw_detach(NULL, &drm_cdevsw);
			drm_fini();
			return error;
		}
#endif
		return 0;

	case MODULE_CMD_FINI:
#ifdef _MODULE
		error = config_fini_component(cfdriver_ioconf_drmkms,
		    cfattach_ioconf_drmkms, cfdata_ioconf_drmkms);
		if (error)
			return error;
		devsw_detach(NULL, &drm_cdevsw);
#endif
		drm_fini();
		return 0;

	default:
		return ENOTTY;
	}
}
