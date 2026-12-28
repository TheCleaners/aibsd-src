/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nvidia_modeset: NVIDIA's display engine code (NVKMS), as a module on
 * top of nvidia.  It has no device of its own: nvidia_drm calls it
 * through a table of functions (nvKmsKapiGetFunctionsTable), and user
 * space through /dev/nvidia-modeset, minor 254 of nvidia's major.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/module.h>
#include <sys/systm.h>

#include <linux/init.h>
#include <linux/module.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_sysctl.h>

MODULE(MODULE_CLASS_DRIVER, nvidia_modeset, "drmkms_linux,drmkms,nvidia");

/* The driver's name for itself, which upstream's build writes with a date. */
extern const char *const pNV_KMS_ID;
const char *const pNV_KMS_ID =
    "NVIDIA UNIX Open Kernel Mode Setting Driver for " MACHINE_ARCH "  "
    NV_VERSION_STRING;

/* nvidia.kmod: our open files keep the card.  */
void nvidia_user_add(struct module *);
void nvidia_user_remove(struct module *);

/* hw.drm2.nvidia_modeset.*, set from the module's properties.  */
DRM_SYSCTL_DEF(nvidia_modeset_sysctl);

static int
nvidia_modeset_modcmd(modcmd_t cmd, void *arg)
{
	int error, n;

	switch (cmd) {
	case MODULE_CMD_INIT:
		LINUX_STATIC_INIT_RUN();
		nvidia_user_add(THIS_MODULE);
		drm_sysctl_init(&nvidia_modeset_sysctl);
		drm_sysctl_apply(&nvidia_modeset_sysctl, arg,
		    "nvidia_modeset");
		KERNEL_UNLOCK_ALL(NULL, &n);
		error = LINUX_INITCALLS_RUN();
		KERNEL_LOCK(n, NULL);
		if (error) {
			nvidia_user_remove(THIS_MODULE);
			drm_sysctl_fini(&nvidia_modeset_sysctl);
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
		drm_sysctl_fini(&nvidia_modeset_sysctl);
		LINUX_STATIC_FINI_RUN();
		return 0;
	default:
		return ENOTTY;
	}
}
