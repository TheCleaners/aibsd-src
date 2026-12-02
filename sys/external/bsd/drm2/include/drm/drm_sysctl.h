/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Christos Zoulas.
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
#include <prop/proplib.h>

#include <linux/static_init_netbsd.h>

struct sysctllog;

struct drm_sysctl_def {
	struct sysctllog *log;
	const void *bp, *ep, *bd, *ed;
};

void drm_sysctl_init(struct drm_sysctl_def *);
void drm_sysctl_fini(struct drm_sysctl_def *);
void drm_sysctl_changed(const void *);	/* drm_module.c */
void drm_sysctl_apply(struct drm_sysctl_def *, prop_dictionary_t,
    const char *);

/*
 * A module's parameters.  DRM_SYSCTL_DEF also anchors the two link
 * sets, so that a module with no parameters (vgem) still has them; see
 * __LINUX_LINK_SET_ANCHOR in <linux/static_init_netbsd.h>.  One per
 * file.
 */
#define	DRM_SYSCTL_DEF(NAME)						\
	__LINUX_LINK_SET_ANCHOR(linux_module_param_info);		\
	__LINUX_LINK_SET_ANCHOR(linux_module_param_desc);		\
	static struct drm_sysctl_def NAME = DRM_SYSCTL_INIT()

#define DRM_SYSCTL_INIT() {				\
	NULL,						\
	__link_set_start(linux_module_param_info),	\
	__link_set_end(linux_module_param_info),	\
	__link_set_start(linux_module_param_desc),	\
	__link_set_end(linux_module_param_desc),	\
};

__link_set_decl(linux_module_param_info, struct linux_module_param_info);
__link_set_decl(linux_module_param_desc, struct linux_module_param_desc);
