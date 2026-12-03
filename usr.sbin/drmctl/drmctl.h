/*	$NetBSD$	*/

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

#ifndef _DRMCTL_H_
#define _DRMCTL_H_

#include <signal.h>
#include <stdbool.h>
#include <stdint.h>

#include "drm.h"

struct drmconn {
	uint32_t	id;
	uint32_t	type, type_id;
	uint32_t	status;		/* 1 connected, 2 disconnected */
	uint32_t	encoder;	/* current, 0 if none */
	uint32_t	mm_width, mm_height;
	uint32_t	nmodes;
	struct drm_mode_modeinfo *modes;
	uint32_t	nencoders;
	uint32_t	*encoders;
	char		name[32];	/* "DP-1", as Linux names it */
};

struct drmdev {
	int		fd;
	const char	*path;
	char		driver[64];
	struct drm_mode_card_res res;
	uint32_t	*crtcs, *conns, *encs;
	uint32_t	nplanes;
	uint32_t	*planes;
	struct drmconn	*conn;		/* res.count_connectors of them */
};

/* An object a property can be read from or written to.  */
struct drmobj {
	uint32_t	id;
	uint32_t	type;		/* DRM_MODE_OBJECT_* */
	char		name[32];
};

/*
 * Showing things: a dumb buffer per image, drawn in ordinary memory
 * (shadow) and copied out, and the CRTC's previous state put back on
 * the way out.
 */
struct fb {
	uint32_t	handle, id, pitch, width, height;
	uint64_t	size;
	uint32_t	*map;		/* the buffer: write, never read */
	uint32_t	*shadow;	/* the image, in ordinary memory */
};

struct display {
	struct drmconn		*conn;
	uint32_t		crtc;
	struct drm_mode_crtc	saved;
	uint32_t		saved_conns[32];
	uint32_t		nsaved;
};

/* drmctl.c */
extern struct drmdev dev;
extern const char *opt_conn, *opt_mode;
extern int opt_time;
extern bool opt_info;
extern volatile sig_atomic_t interrupted;

double	now(void);
struct drmconn *target_conn(const char *);
const struct drm_mode_modeinfo *target_mode(const struct drmconn *);
void	fb_create(struct fb *, uint32_t, uint32_t);
void	fb_create_format(struct fb *, uint32_t, uint32_t, uint32_t);
void	fb_destroy(struct fb *);
void	fb_draw(struct fb *, const char *, const struct drmconn *, int);
void	fb_flush(struct fb *);
void	fb_info(struct fb *, const struct display *,
	    const struct drm_mode_modeinfo *, const char *);
const char *monitor_name(const struct drmconn *);
void	check_pattern(const char *);
void	display_open(struct display *, struct drmconn *);
int	display_set(struct display *, const struct drm_mode_modeinfo *,
	    uint32_t);
void	display_close(struct display *);
void	hold(int);
int	wait_vblank(const struct display *);

/* color.c */
int	cmd_color(int, char **);

/* planes.c */
int	cmd_overlay(int, char **);
int	cmd_cursor(int, char **);

/* drmobj.c */
void	drm_open(struct drmdev *, const char *);
void	drm_ioctl(struct drmdev *, unsigned long, void *, const char *);
int	drm_ioctl_try(struct drmdev *, unsigned long, void *);
struct drmconn *drm_conn_lookup(struct drmdev *, const char *);
struct drmconn *drm_conn_default(struct drmdev *);
int	drm_obj_lookup(struct drmdev *, const char *, struct drmobj *);
uint32_t drm_conn_crtc(struct drmdev *, const struct drmconn *);
int	drm_crtc_index(struct drmdev *, uint32_t);
const struct drm_mode_modeinfo *drm_mode_lookup(const struct drmconn *,
	    const char *);
double	drm_mode_refresh(const struct drm_mode_modeinfo *);
void	drm_print_props(struct drmdev *, const struct drmobj *, const char *,
	    const char *);
int	drm_set_prop(struct drmdev *, const struct drmobj *, const char *,
	    const char *);
void	*drm_get_blob(struct drmdev *, uint32_t, uint32_t *);
int	drm_find_prop(struct drmdev *, const struct drmobj *, const char *,
	    uint32_t *, uint64_t *);
int	drm_set_prop_id(struct drmdev *, const struct drmobj *, uint32_t,
	    uint64_t);
uint32_t drm_create_blob(struct drmdev *, const void *, size_t);
void	drm_destroy_blob(struct drmdev *, uint32_t);
uint32_t drm_find_prop_blob(struct drmdev *, const struct drmobj *,
	    const char *);
void	drm_master(struct drmdev *, bool);

/* edid.c */
void	edid_print(const uint8_t *, size_t, bool);

/* pattern.c */
struct pattern_target {
	uint32_t	*map;
	uint32_t	width, height, pitch;	/* pitch in bytes */
	uint32_t	mm_width, mm_height;	/* 0 if unknown */
	int		frame;
	const uint32_t	*under;		/* text_box: the clean image */
	uint32_t	under_pitch;
};
int	pattern_draw(const char *, const struct pattern_target *);
bool	pattern_valid(const char *);

/* text.c */
void	text_box(const struct pattern_target *, const char *const *, size_t);

/* edid.c, again */
bool	edid_name(const uint8_t *, size_t, char *, size_t);
const char *pattern_names(void);

#endif	/* _DRMCTL_H_ */
