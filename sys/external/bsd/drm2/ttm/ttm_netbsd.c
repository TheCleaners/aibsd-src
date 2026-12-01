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
 * The drmkms_ttm module: TTM, DRM's memory manager for drivers with
 * dedicated video memory (amdgpu, radeon, nouveau, vmwgfx), as Linux's
 * ttm.ko, with the GEM helper on top (drm_ttm_helper.ko upstream).
 *
 * A loadable module has link sets of its own: run its static
 * initializers (TTM's DEFINE_MUTEXes) and init calls at load, and undo
 * them at unload.  In a kernel with everything built in, drmkms runs the
 * kernel's single set, this module's entries included.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/errno.h>
#include <sys/module.h>

#include <linux/init.h>
#include <linux/static_init_netbsd.h>

MODULE(MODULE_CLASS_DRIVER, drmkms_ttm, "drmkms");

static int
drmkms_ttm_modcmd(modcmd_t cmd, void *arg __unused)
{
#ifdef _MODULE
	int error;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		LINUX_STATIC_INIT_RUN();
		error = LINUX_INITCALLS_RUN();
		if (error) {
			LINUX_STATIC_FINI_RUN();
			return error;
		}
#endif
		return 0;
	case MODULE_CMD_AUTOUNLOAD:
		return EBUSY;
	case MODULE_CMD_FINI:
#ifdef _MODULE
		LINUX_EXITCALLS_RUN();
		LINUX_STATIC_FINI_RUN();
#endif
		return 0;
	default:
		return ENOTTY;
	}
}
