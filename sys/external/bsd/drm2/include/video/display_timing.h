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

#ifndef	_VIDEO_DISPLAY_TIMING_H_
#define	_VIDEO_DISPLAY_TIMING_H_

#include <sys/types.h>

/* Signal polarities and options of a display mode.  */
enum display_flags {
	DISPLAY_FLAGS_HSYNC_LOW		= 1u << 0,
	DISPLAY_FLAGS_HSYNC_HIGH	= 1u << 1,
	DISPLAY_FLAGS_VSYNC_LOW		= 1u << 2,
	DISPLAY_FLAGS_VSYNC_HIGH	= 1u << 3,
	DISPLAY_FLAGS_DE_LOW		= 1u << 4,
	DISPLAY_FLAGS_DE_HIGH		= 1u << 5,
	DISPLAY_FLAGS_PIXDATA_POSEDGE	= 1u << 6,
	DISPLAY_FLAGS_PIXDATA_NEGEDGE	= 1u << 7,
	DISPLAY_FLAGS_INTERLACED	= 1u << 8,
	DISPLAY_FLAGS_DOUBLESCAN	= 1u << 9,
	DISPLAY_FLAGS_DOUBLECLK		= 1u << 10,
	DISPLAY_FLAGS_SYNC_POSEDGE	= 1u << 11,
	DISPLAY_FLAGS_SYNC_NEGEDGE	= 1u << 12,
};

/* A parameter given as a range, with its typical value.  */
struct timing_entry {
	uint32_t	min;
	uint32_t	typ;
	uint32_t	max;
};

/* Display timings as ranges, e.g. from a panel's description.  */
struct display_timing {
	struct timing_entry	pixelclock;
	struct timing_entry	hactive;
	struct timing_entry	hfront_porch;
	struct timing_entry	hback_porch;
	struct timing_entry	hsync_len;
	struct timing_entry	vactive;
	struct timing_entry	vfront_porch;
	struct timing_entry	vback_porch;
	struct timing_entry	vsync_len;
	enum display_flags	flags;
};

#endif	/* _VIDEO_DISPLAY_TIMING_H_ */
