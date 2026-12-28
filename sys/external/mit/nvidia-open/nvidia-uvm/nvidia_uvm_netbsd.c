/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * nvidia_uvm: the memory manager of NVIDIA's compute libraries, on top of
 * the nvidia module.  Device "nvidia-uvm": minor 0 is /dev/nvidia-uvm,
 * minor 1 /dev/nvidia-uvm-tools.
 */
#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/conf.h>
#include <sys/module.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/static_init_netbsd.h>
#include <drm/drm_sysctl.h>
#include "nvidia_uvm_glue.h"

MODULE(MODULE_CLASS_DRIVER, nvidia_uvm, "drmkms_linux,drmkms,nvidia");

/* nvidia.kmod: our open files keep the card.  */
void nvidia_user_add(struct module *);
void nvidia_user_remove(struct module *);

/* hw.drm2.nvidia_uvm.*, set from the module's properties.  */
DRM_SYSCTL_DEF(nvidia_uvm_sysctl);

static int
nvidia_uvm_cdev_open(dev_t dev, int flags, int fmt, struct lwp *l)
{
	return nvidia_uvm_open_minor(minor(dev), flags);
}

static const struct cdevsw nvidia_uvm_cdevsw = {
	.d_open = nvidia_uvm_cdev_open, .d_close = noclose, .d_read = noread,
	.d_write = nowrite, .d_ioctl = noioctl, .d_stop = nostop,
	.d_tty = notty, .d_poll = nopoll, .d_mmap = nommap,
	.d_kqfilter = nokqfilter, .d_discard = nodiscard,
	.d_flag = D_OTHER | D_MPSAFE,
};

static int
nvidia_uvm_modcmd(modcmd_t cmd, void *arg)
{
	static int bmajor = -1, cmajor = -1;
	int error, n;

	switch (cmd) {
	case MODULE_CMD_INIT:
		nvidia_uvm_glue_init();
		LINUX_STATIC_INIT_RUN();
		nvidia_user_add(THIS_MODULE);
		drm_sysctl_init(&nvidia_uvm_sysctl);
		drm_sysctl_apply(&nvidia_uvm_sysctl, arg, "nvidia_uvm");
		KERNEL_UNLOCK_ALL(NULL, &n);
		error = LINUX_INITCALLS_RUN();
		KERNEL_LOCK(n, NULL);
		if (error)
			goto fail0;
		error = devsw_attach("nvidia-uvm", NULL, &bmajor,
		    &nvidia_uvm_cdevsw, &cmajor);
		if (error)
			goto fail1;
		printf("nvidia-uvm: character major %d\n", cmajor);
		return 0;
	case MODULE_CMD_FINI:
		error = linux_module_stop(THIS_MODULE);
		if (error) {
			printf("%s: in use, %d references\n", KBUILD_MODNAME,
			    linux_module_refcount(THIS_MODULE));
			return error;
		}
		nvidia_user_remove(THIS_MODULE);
		devsw_detach(NULL, &nvidia_uvm_cdevsw);
		KERNEL_UNLOCK_ALL(NULL, &n);
		LINUX_EXITCALLS_RUN();
		KERNEL_LOCK(n, NULL);
		drm_sysctl_fini(&nvidia_uvm_sysctl);
		LINUX_STATIC_FINI_RUN();
		return 0;
	default:
		return ENOTTY;
	}

fail1:	KERNEL_UNLOCK_ALL(NULL, &n);
	LINUX_EXITCALLS_RUN();
	KERNEL_LOCK(n, NULL);
fail0:	nvidia_user_remove(THIS_MODULE);
	drm_sysctl_fini(&nvidia_uvm_sysctl);
	LINUX_STATIC_FINI_RUN();
	return error;
}
