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

/*
 * color: the CRTC's colour pipeline in hardware -- the gamma lookup
 * table (GAMMA_LUT, or the legacy gamma ramp) and the colour matrix
 * (CTM) -- applied over a pattern, then put back.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <err.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drmctl.h"

enum lutkind { LUT_NONE, LUT_IDENTITY, LUT_INVERT, LUT_GAMMA, LUT_RED,
	LUT_GREEN, LUT_BLUE, LUT_POSTERIZE };

struct preset {
	enum lutkind	lut;
	double		arg;		/* gamma, or posterize levels */
	const double	*ctm;		/* 3x3, row-major, or NULL */
};

static const double ctm_gray[9] = {	/* BT.709 luminance */
	0.2126, 0.7152, 0.0722,
	0.2126, 0.7152, 0.0722,
	0.2126, 0.7152, 0.0722,
};
static const double ctm_swap[9] = {	/* red and blue exchanged */
	0, 0, 1,
	0, 1, 0,
	1, 0, 0,
};
static const double ctm_sepia[9] = {
	0.393, 0.769, 0.189,
	0.349, 0.686, 0.168,
	0.272, 0.534, 0.131,
};

static const char presets_help[] =
    "identity, invert, gamma=G, red, green, blue, posterize=N, "
    "gray, swap, sepia";

static int
parse_preset(const char *s, struct preset *p)
{
	char *end;

	memset(p, 0, sizeof(*p));
	if (strcmp(s, "identity") == 0)
		p->lut = LUT_IDENTITY;
	else if (strcmp(s, "invert") == 0)
		p->lut = LUT_INVERT;
	else if (strcmp(s, "red") == 0)
		p->lut = LUT_RED;
	else if (strcmp(s, "green") == 0)
		p->lut = LUT_GREEN;
	else if (strcmp(s, "blue") == 0)
		p->lut = LUT_BLUE;
	else if (strncmp(s, "gamma=", 6) == 0) {
		p->lut = LUT_GAMMA;
		p->arg = strtod(s + 6, &end);
		if (*end != '\0' || !(p->arg > 0.05 && p->arg < 20))
			return -1;
	} else if (strncmp(s, "posterize=", 10) == 0) {
		p->lut = LUT_POSTERIZE;
		p->arg = strtod(s + 10, &end);
		if (*end != '\0' || p->arg < 2 || p->arg > 256)
			return -1;
	} else if (strcmp(s, "gray") == 0 || strcmp(s, "grey") == 0)
		p->ctm = ctm_gray;
	else if (strcmp(s, "swap") == 0)
		p->ctm = ctm_swap;
	else if (strcmp(s, "sepia") == 0)
		p->ctm = ctm_sepia;
	else
		return -1;
	return 0;
}

/* Entry i of n, 0..1 in, 0..1 out per channel.  */
static void
lut_entry(const struct preset *p, uint32_t i, uint32_t n, double rgb[3])
{
	double x = n > 1 ? (double)i / (n - 1) : 0, v = x;
	int c;

	switch (p->lut) {
	case LUT_INVERT:
		v = 1 - x;
		break;
	case LUT_GAMMA:
		v = pow(x, 1 / p->arg);
		break;
	case LUT_POSTERIZE:
		v = floor(x * p->arg) / (p->arg - 1);
		if (v > 1)
			v = 1;
		break;
	default:
		break;
	}
	for (c = 0; c < 3; c++)
		rgb[c] = v;
	if (p->lut == LUT_RED)
		rgb[1] = rgb[2] = 0;
	else if (p->lut == LUT_GREEN)
		rgb[0] = rgb[2] = 0;
	else if (p->lut == LUT_BLUE)
		rgb[0] = rgb[1] = 0;
}

static uint16_t
u16(double v)
{

	return (uint16_t)lround(v * 0xffff);
}

/* S31.32 sign-magnitude, as drm_color_ctm wants.  */
static uint64_t
s31_32(double v)
{
	uint64_t m = (uint64_t)llround(fabs(v) * 4294967296.0);

	return v < 0 ? (m | (1ULL << 63)) : m;
}

int
cmd_color(int argc, char **argv)
{
	const char *pattern;
	const struct drm_mode_modeinfo *m;
	struct preset p;
	struct display dp;
	struct drmobj crtc;
	struct fb f;
	uint32_t lut_prop = 0, lutsize_prop, ctm_prop = 0, i, n = 0;
	uint32_t lut_blob = 0, ctm_blob = 0;
	uint64_t old_lut = 0, old_ctm = 0, lutsize = 0;
	struct drm_mode_crtc_lut legacy, saved_legacy;
	uint16_t *lr = NULL, *lg = NULL, *lb = NULL;
	uint16_t *sr = NULL, *sg = NULL, *sb = NULL;
	bool use_legacy = false;
	double rgb[3];

	if (argc < 2 || parse_preset(argv[1], &p) == -1)
		errx(EXIT_FAILURE, "color: a preset: %s", presets_help);
	pattern = argc > 2 ? argv[2] : "ramp";
	check_pattern(pattern);
	m = target_mode(target_conn(opt_conn));
	display_open(&dp, target_conn(opt_conn));

	memset(&crtc, 0, sizeof(crtc));
	crtc.id = dp.crtc;
	crtc.type = DRM_MODE_OBJECT_CRTC;
	snprintf(crtc.name, sizeof(crtc.name), "crtc%d",
	    drm_crtc_index(&dev, dp.crtc));

	if (p.lut != LUT_NONE) {
		if (drm_find_prop(&dev, &crtc, "GAMMA_LUT", &lut_prop,
		    &old_lut) == 0 &&
		    drm_find_prop(&dev, &crtc, "GAMMA_LUT_SIZE",
		    &lutsize_prop, &lutsize) == 0 && lutsize > 0) {
			struct drm_color_lut *lut;

			n = (uint32_t)lutsize;
			if ((lut = calloc(n, sizeof(*lut))) == NULL)
				err(EXIT_FAILURE, "calloc");
			for (i = 0; i < n; i++) {
				lut_entry(&p, i, n, rgb);
				lut[i].red = u16(rgb[0]);
				lut[i].green = u16(rgb[1]);
				lut[i].blue = u16(rgb[2]);
			}
			lut_blob = drm_create_blob(&dev, lut,
			    n * sizeof(*lut));
			free(lut);
			if (lut_blob == 0)
				err(EXIT_FAILURE, "%s: CREATEPROPBLOB",
				    crtc.name);
		} else {
			/* The legacy ramp: one 16-bit array per channel.  */
			n = dp.saved.gamma_size;
			if (n == 0)
				errx(EXIT_FAILURE, "%s: no gamma table",
				    crtc.name);
			use_legacy = true;
			lr = calloc(n, 2); lg = calloc(n, 2); lb = calloc(n, 2);
			sr = calloc(n, 2); sg = calloc(n, 2); sb = calloc(n, 2);
			if (!lr || !lg || !lb || !sr || !sg || !sb)
				err(EXIT_FAILURE, "calloc");
			memset(&saved_legacy, 0, sizeof(saved_legacy));
			saved_legacy.crtc_id = dp.crtc;
			saved_legacy.gamma_size = n;
			saved_legacy.red = (uintptr_t)sr;
			saved_legacy.green = (uintptr_t)sg;
			saved_legacy.blue = (uintptr_t)sb;
			drm_ioctl(&dev, DRM_IOCTL_MODE_GETGAMMA,
			    &saved_legacy, "GETGAMMA");
			for (i = 0; i < n; i++) {
				lut_entry(&p, i, n, rgb);
				lr[i] = u16(rgb[0]);
				lg[i] = u16(rgb[1]);
				lb[i] = u16(rgb[2]);
			}
		}
	}
	if (p.ctm != NULL) {
		struct drm_color_ctm ctm;

		if (drm_find_prop(&dev, &crtc, "CTM", &ctm_prop,
		    &old_ctm) == -1)
			errx(EXIT_FAILURE, "%s: no colour matrix (CTM)",
			    crtc.name);
		for (i = 0; i < 9; i++)
			ctm.matrix[i] = s31_32(p.ctm[i]);
		if ((ctm_blob = drm_create_blob(&dev, &ctm,
		    sizeof(ctm))) == 0)
			err(EXIT_FAILURE, "%s: CREATEPROPBLOB", crtc.name);
	}

	fb_create(&f, m->hdisplay, m->vdisplay);
	fb_draw(&f, pattern, dp.conn, 0);
	if (display_set(&dp, m, f.id) == -1)
		err(EXIT_FAILURE, "%s: setting mode", dp.conn->name);

	if (lut_blob != 0 &&
	    drm_set_prop_id(&dev, &crtc, lut_prop, lut_blob) == -1)
		err(EXIT_FAILURE, "%s: GAMMA_LUT", crtc.name);
	if (use_legacy) {
		memset(&legacy, 0, sizeof(legacy));
		legacy.crtc_id = dp.crtc;
		legacy.gamma_size = n;
		legacy.red = (uintptr_t)lr;
		legacy.green = (uintptr_t)lg;
		legacy.blue = (uintptr_t)lb;
		drm_ioctl(&dev, DRM_IOCTL_MODE_SETGAMMA, &legacy,
		    "SETGAMMA");
	}
	if (ctm_blob != 0 &&
	    drm_set_prop_id(&dev, &crtc, ctm_prop, ctm_blob) == -1)
		err(EXIT_FAILURE, "%s: CTM", crtc.name);

	printf("%s: %s on %s", dp.conn->name, argv[1], crtc.name);
	if (lut_blob != 0)
		printf(", GAMMA_LUT of %u entries", n);
	if (use_legacy)
		printf(", legacy gamma ramp of %u entries", n);
	if (ctm_blob != 0)
		printf(", CTM");
	printf(", over %s; %s\n", pattern,
	    opt_time < 0 ? "interrupt to end" : "timed");
	fflush(stdout);
	hold(opt_time);

	/* Put the colour pipeline back as it was.  */
	if (lut_blob != 0)
		(void)drm_set_prop_id(&dev, &crtc, lut_prop, old_lut);
	if (ctm_blob != 0)
		(void)drm_set_prop_id(&dev, &crtc, ctm_prop, old_ctm);
	if (use_legacy)
		(void)drm_ioctl_try(&dev, DRM_IOCTL_MODE_SETGAMMA,
		    &saved_legacy);
	drm_destroy_blob(&dev, lut_blob);
	drm_destroy_blob(&dev, ctm_blob);
	display_close(&dp);
	fb_destroy(&f);
	free(lr); free(lg); free(lb); free(sr); free(sg); free(sb);
	return EXIT_SUCCESS;
}
