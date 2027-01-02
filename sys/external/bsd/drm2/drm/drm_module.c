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
#include <sys/atomic.h>
#include <sys/conf.h>
#include <sys/device.h>
#include <sys/module.h>
#include <sys/once.h>
#include <sys/reboot.h>
#include <sys/systm.h>

#include <linux/device.h>
#include <linux/init.h>
#include <linux/moduleparam.h>
#include <linux/static_init_netbsd.h>

#include <video/cmdline.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_netbsd.h>
#include <drm/drmfb.h>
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

/*
 * Linux's video= options (see <video/cmdline.h>): words separated by
 * blanks, each "<connector>:<mode>" or, for every connector, "<mode>".
 * DRM reads them when a connector is set up (the console's mode and
 * forced connector states, drm_connector_get_cmdline_mode).  A later
 * write to hw.drm2.video reaches the wscons console client, which
 * takes the new modes at once (drm_console_video_changed); forced
 * connector states and fbdev's console keep what they read at setup.
 */
static char drm_video[256];
module_param_string(video, drm_video, sizeof(drm_video), 0644);
MODULE_PARM_DESC(video,
    "Video options as Linux's video=, blank-separated: "
    "[<connector>:]<xres>x<yres>[@<refresh>][e|d|D], ...");

const char *
video_get_options(const char *name)
{
	/*
	 * The answer is a copy (drm_video may change by sysctl), which
	 * the caller parses at once.  Devices may set up connectors
	 * concurrently, so copies come from a small ring, not one
	 * buffer.
	 */
	static char ring[4][sizeof(drm_video)];
	static unsigned slot;
	const char *p = drm_video, *w, *colon, *global = NULL;
	size_t wlen, nlen, glen = 0;
	char *out;

	nlen = name != NULL ? strlen(name) : 0;
	for (;;) {
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '\0')
			break;
		for (w = p; *p != '\0' && *p != ' ' && *p != '\t'; p++)
			continue;
		wlen = p - w;
		colon = memchr(w, ':', wlen);
		if (colon == NULL) {
			global = w;		/* the last one counts */
			glen = wlen;
		} else if (nlen != 0 && (size_t)(colon - w) == nlen &&
		    memcmp(w, name, nlen) == 0) {
			global = colon + 1;	/* this connector's */
			glen = wlen - nlen - 1;
			break;
		}
	}
	if (global == NULL || glen == 0)
		return NULL;
	out = ring[atomic_inc_uint_nv(&slot) % __arraycount(ring)];
	memcpy(out, global, glen);
	out[glen] = '\0';
	return out;
}

/* A parameter was written (drm_sysctl.c).  */
void
drm_sysctl_changed(const void *ptr)
{

	if (ptr == drm_video)
		drm_console_video_changed();
}

/*
 * The module's properties, from boot.cfg ("load drmkms console=wscons
 * video=1920x1080") or modload -s, set its parameters (hw.drm2.*).
 * NetBSD's names first:
 *
 *	console=fbdev	DRM's fbdev emulation under drmfb (the default)
 *	console=wscons	the wscons console client, drm_console.c
 *	console=none	no console on DRM displays
 *
 * which select DRM's client (its parameter `active').
 */
static void
drm_apply_properties(prop_dictionary_t props)
{
	static const struct {
		const char *name, *client;
	} consoles[] = {
		{ "fbdev", "fbdev" },
		{ "wscons", "log" },	/* drm_log_register is ours */
		{ "none", "" },
	};
	prop_dictionary_t copy;
	const char *console;
	size_t i;

	if (props == NULL)
		return;
	copy = prop_dictionary_copy_mutable(props);
	if (copy == NULL)
		return;
	if (prop_dictionary_get_string(copy, "console", &console)) {
		for (i = 0; i < __arraycount(consoles); i++) {
			if (strcmp(console, consoles[i].name) == 0)
				break;
		}
		if (i == __arraycount(consoles)) {
			printf("drmkms: unknown console `%s' ignored\n",
			    console);
		} else {
			prop_dictionary_set_string(copy, "active",
			    consoles[i].client);
		}
		prop_dictionary_remove(copy, "console");
	}
	drm_sysctl_apply(&drm_def, copy, "drmkms");
	prop_object_release(copy);
}

/*
 * The DSI bus is registered by an init call and has no exit call: in
 * Linux it is only ever part of the kernel.  Here it must go with the
 * module, or drmkms_linux cannot be unloaded after it.
 */
static void
drm_mipi_dsi_bus_fini(void)
{

	/* A load that failed may not have got as far as registering.  */
	(void)bus_register(&mipi_dsi_bus_type);
	bus_unregister(&mipi_dsi_bus_type);
}

static int
drm_init(void)
{
	extern int linux_guarantee_initialized(void);
	int error;

	error = linux_guarantee_initialized();
	if (error)
		return error;

	if (ISSET(boothowto, AB_DEBUG))
		__drm_debug = BIT(DRM_UT_DRIVER);

	LINUX_STATIC_INIT_RUN();
	error = LINUX_INITCALLS_RUN();
	if (error) {
		drm_mipi_dsi_bus_fini();
		LINUX_STATIC_FINI_RUN();
		return error;
	}
	drm_sysctl_init(&drm_def);
	aprint_debug("drmkms: initialized\n");

	return 0;
}

/*
 * Built in, DRM is initialized at first use: from drmkms's module
 * command, which configure() runs before autoconf matches devices
 * (module_init_class(MODULE_CLASS_DRIVER) before cpu_configure), or
 * earlier from a driver's match or the device node's open, whichever
 * comes first.  Upstream's drivers call this from their match because
 * on some ports autoconf starts before driver modules are initialized.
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
	drm_mipi_dsi_bus_fini();
	LINUX_STATIC_FINI_RUN();
}

static int
drmkms_modcmd(modcmd_t cmd, void *arg)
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
		drm_apply_properties(arg);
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
