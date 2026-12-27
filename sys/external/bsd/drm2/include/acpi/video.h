/*	$NetBSD: video.h,v 1.3 2024/04/16 14:34:03 riastradh Exp $	*/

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

#ifndef _DRM2_COMPAT_ACPI_VIDEO_H_
#define _DRM2_COMPAT_ACPI_VIDEO_H_

#include <linux/acpi.h>

static inline void
acpi_video_register(void)
{
}

static inline void
acpi_video_unregister(void)
{
}

/*
 * ACPI video: laptops' backlight and LCD EDID through ACPI methods.
 * NetBSD's acpivga(4) drives those methods itself, so as in Linux
 * without the ACPI video driver, DRM drivers use their native backlight
 * and there is no ACPI EDID.
 */

/* The class of the video driver's events, and their notify values.  */
#define	ACPI_VIDEO_CLASS		"video"
#define	ACPI_VIDEO_NOTIFY_SWITCH	0x80
#define	ACPI_VIDEO_NOTIFY_PROBE		0x81
#define	ACPI_VIDEO_NOTIFY_CYCLE		0x82
#define	ACPI_VIDEO_DISPLAY_CRT		1
#define	ACPI_VIDEO_DISPLAY_TV		2
#define	ACPI_VIDEO_DISPLAY_DVI		3
#define	ACPI_VIDEO_DISPLAY_LCD		4

static inline bool
acpi_video_backlight_use_native(void)
{
	return true;
}

static inline void
acpi_video_register_backlight(void)
{
}

struct acpi_device;

static inline int
acpi_video_get_edid(struct acpi_device *device, int type, int device_id,
    void **edid)
{
	(void)device; (void)type; (void)device_id; (void)edid;
	return -ENODEV;
}

/*
 * Who controls the panel's backlight.  There is no ACPI video or
 * vendor backlight driver beside the GPU's here, so it is the GPU
 * driver (as acpi_video_backlight_use_native says).
 */
enum acpi_backlight_type {
	acpi_backlight_undef = -1,
	acpi_backlight_none = 0,
	acpi_backlight_video,
	acpi_backlight_vendor,
	acpi_backlight_native,
};

static inline enum acpi_backlight_type
acpi_video_get_backlight_type(void)
{
	return acpi_backlight_native;
}

#endif  /* _DRM2_COMPAT_ACPI_VIDEO_H_ */
