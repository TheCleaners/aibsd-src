/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * GPL-free fallback for display/intel_acpi.c (GPL only), built without
 * GPL code (MKDRM_GPL=no, options DRM_NO_GPL).  i915 then works as
 * Linux does without its ACPI glue -- the behaviour intel_acpi.h gives
 * kernels without CONFIG_ACPI -- while the OpRegion code stays:
 *
 * - no _DSM handshake (GET_BIOS_DATA_FUNCS_SUPPORTED) with the
 *   firmware, and no report of the _DSM's mux information;
 * - no ACPI display IDs for the connectors, so the OpRegion's list of
 *   displays (DIDL/CADL) stays as the firmware left it: firmware
 *   display-switch and brightness requests may name no connector;
 * - no firmware nodes for connectors (there are none here anyway) and
 *   no ACPI video backlight registration (not done here either).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include "display/intel_acpi.h"

void
intel_register_dsm_handler(void)
{
}

void
intel_unregister_dsm_handler(void)
{
}

void
intel_dsm_get_bios_data_funcs_supported(struct intel_display *display)
{
	(void)display;
}

void
intel_acpi_device_id_update(struct intel_display *display)
{
	(void)display;
}

void
intel_acpi_assign_connector_fwnodes(struct intel_display *display)
{
	(void)display;
}

void
intel_acpi_video_register(struct intel_display *display)
{
	(void)display;
}
