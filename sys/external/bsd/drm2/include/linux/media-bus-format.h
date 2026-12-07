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

#ifndef	_LINUX_MEDIA_BUS_FORMAT_H_
#define	_LINUX_MEDIA_BUS_FORMAT_H_

/*
 * Bus formats between display components (bridges, encoders, panels).
 * DRM only compares these among its own components; NetBSD has no V4L2
 * sharing them with user space, so the values here are aiBSD's own
 * (unique, FIXED = 1 as in FreeBSD's LinuxKPI), not Linux's.  Add names
 * as code needs them.
 */

#define	MEDIA_BUS_FMT_FIXED                   0x0001
#define	MEDIA_BUS_FMT_RGB565_1X16             0x1001
#define	MEDIA_BUS_FMT_RGB666_1X18             0x1002
#define	MEDIA_BUS_FMT_RGB666_1X24_CPADHI      0x1003
#define	MEDIA_BUS_FMT_RGB666_1X7X3_SPWG       0x1004
#define	MEDIA_BUS_FMT_RGB888_1X24             0x1005
#define	MEDIA_BUS_FMT_RGB888_1X7X4_JEIDA      0x1006
#define	MEDIA_BUS_FMT_RGB888_1X7X4_SPWG       0x1007
#define	MEDIA_BUS_FMT_RGB101010_1X30          0x1008
#define	MEDIA_BUS_FMT_RGB101010_1X7X5_JEIDA   0x1009
#define	MEDIA_BUS_FMT_RGB101010_1X7X5_SPWG    0x100a
#define	MEDIA_BUS_FMT_RGB121212_1X36          0x100b
#define	MEDIA_BUS_FMT_RGB161616_1X48          0x100c
#define	MEDIA_BUS_FMT_UYVY8_1X16              0x100d
#define	MEDIA_BUS_FMT_VYUY8_1X16              0x100e
#define	MEDIA_BUS_FMT_YUYV8_1X16              0x100f
#define	MEDIA_BUS_FMT_YVYU8_1X16              0x1010
#define	MEDIA_BUS_FMT_UYVY10_1X20             0x1011
#define	MEDIA_BUS_FMT_VYUY10_1X20             0x1012
#define	MEDIA_BUS_FMT_YUYV10_1X20             0x1013
#define	MEDIA_BUS_FMT_YVYU10_1X20             0x1014
#define	MEDIA_BUS_FMT_UYVY12_1X24             0x1015
#define	MEDIA_BUS_FMT_VYUY12_1X24             0x1016
#define	MEDIA_BUS_FMT_YUYV12_1X24             0x1017
#define	MEDIA_BUS_FMT_YVYU12_1X24             0x1018
#define	MEDIA_BUS_FMT_YUV8_1X24               0x1019
#define	MEDIA_BUS_FMT_YUV10_1X30              0x101a
#define	MEDIA_BUS_FMT_YUV12_1X36              0x101b
#define	MEDIA_BUS_FMT_YUV16_1X48              0x101c
#define	MEDIA_BUS_FMT_UYYVYY8_0_5X24          0x101d
#define	MEDIA_BUS_FMT_UYYVYY10_0_5X30         0x101e
#define	MEDIA_BUS_FMT_UYYVYY12_0_5X36         0x101f
#define	MEDIA_BUS_FMT_UYYVYY16_0_5X48         0x1020
#define	MEDIA_BUS_FMT_BGR888_1X24             0x1021
#define	MEDIA_BUS_FMT_BGR666_1X18             0x1022
#define	MEDIA_BUS_FMT_BGR666_1X24_CPADHI      0x1023
#define	MEDIA_BUS_FMT_RGB565_1X24_CPADHI      0x1024

#endif	/* _LINUX_MEDIA_BUS_FORMAT_H_ */
