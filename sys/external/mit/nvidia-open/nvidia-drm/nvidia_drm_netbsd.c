/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nvidia_drm: the DRM device of NVIDIA's own driver, as a module on top
 * of nvidia_modeset.  Its module_init registers a DRM device for every
 * card nvidia has attached, and asks to be told of cards that come and
 * go later.  The DRM device's parent is nvidia's autoconf device, so
 * the console (drmfb) attaches there.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/module.h>
#include <sys/systm.h>

#include <linux/init.h>
#include <linux/module.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_sysctl.h>

MODULE(MODULE_CLASS_DRIVER, nvidia_drm,
    "drmkms_linux,drmkms,drmkms_display,drmkms_ttm,nvidia_modeset");

/* nvidia.kmod: our open files keep the card.  */
void nvidia_user_add(struct module *);
void nvidia_user_remove(struct module *);

/* hw.drm2.nvidia_drm.*, set from the module's properties.  */
DRM_SYSCTL_DEF(nvidia_drm_sysctl);

/*
 * Starting or stopping the display takes seconds and the driver does
 * its own locking: the big lock is not held meanwhile.
 */
static int
nvidia_drm_modcmd(modcmd_t cmd, void *arg)
{
	int error, n;

	switch (cmd) {
	case MODULE_CMD_INIT:
		LINUX_STATIC_INIT_RUN();
		nvidia_user_add(THIS_MODULE);
		drm_sysctl_init(&nvidia_drm_sysctl);
		drm_sysctl_apply(&nvidia_drm_sysctl, arg, "nvidia_drm");
		KERNEL_UNLOCK_ALL(NULL, &n);
		error = LINUX_INITCALLS_RUN();
		KERNEL_LOCK(n, NULL);
		if (error) {
			nvidia_user_remove(THIS_MODULE);
			drm_sysctl_fini(&nvidia_drm_sysctl);
			LINUX_STATIC_FINI_RUN();
		}
		return error;
	case MODULE_CMD_FINI:
		error = linux_module_stop(THIS_MODULE);
		if (error) {
			printf("%s: in use, %d references\n", KBUILD_MODNAME,
			    linux_module_refcount(THIS_MODULE));
			return error;
		}
		nvidia_user_remove(THIS_MODULE);
		KERNEL_UNLOCK_ALL(NULL, &n);
		LINUX_EXITCALLS_RUN();
		KERNEL_LOCK(n, NULL);
		drm_sysctl_fini(&nvidia_drm_sysctl);
		LINUX_STATIC_FINI_RUN();
		return 0;
	default:
		return ENOTTY;
	}
}
