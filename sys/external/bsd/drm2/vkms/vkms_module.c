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
 * vkms: Linux's virtual KMS driver.  No hardware, so nothing for
 * autoconf to attach: vkms's module_init creates a faux device and a
 * DRM device with its virtual outputs.  Loaded, this module runs vkms's
 * init calls; built in (pseudo-device vkms), drmkms runs every built-in
 * init call once.  Its options are hw.drm2.* parameters (enable_cursor,
 * enable_writeback, enable_overlay, ...), also settable as module
 * properties (modload -s, boot.cfg).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/module.h>

#include <linux/init.h>
#include <linux/module.h>
#include <linux/static_init_netbsd.h>

#include <drm/drm_sysctl.h>

void	vkmsattach(int);

/* pseudo-device vkms: the work is in vkms's module_init.  */
void
vkmsattach(int n __unused)
{
}

MODULE(MODULE_CLASS_DRIVER, vkms, "drmkms");


#ifdef _MODULE
/* The driver's Linux parameters: hw.drm2.vkms.*, set from properties.  */
DRM_SYSCTL_DEF(vkms_sysctl);
#endif

static int
vkms_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		LINUX_STATIC_INIT_RUN();
		/* Before init: the parameters must be set when it runs. */
		drm_sysctl_init(&vkms_sysctl);
		drm_sysctl_apply(&vkms_sysctl, arg, "vkms");
		error = LINUX_INITCALLS_RUN();
		if (error) {
			drm_sysctl_fini(&vkms_sysctl);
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
		LINUX_EXITCALLS_RUN();
		drm_sysctl_fini(&vkms_sysctl);
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
