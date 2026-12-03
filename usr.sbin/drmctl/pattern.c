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
 * Test patterns, drawn to fit any resolution and orientation.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drmctl.h"

#define	RGB(r, g, b)	((uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (b))
#define	WHITE		RGB(255, 255, 255)
#define	BLACK		RGB(0, 0, 0)

static inline uint32_t *
row(const struct pattern_target *t, uint32_t y)
{

	return t->map + y * (t->pitch / 4);
}

static void
fill(const struct pattern_target *t, uint32_t c)
{
	uint32_t x, y;

	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++)
			row(t, y)[x] = c;
}

/* A white frame, so cropping, overscan and offsets show.  */
static void
border(const struct pattern_target *t, uint32_t px)
{
	uint32_t x, y;

	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++)
			if (x < px || y < px || x >= t->width - px ||
			    y >= t->height - px)
				row(t, y)[x] = WHITE;
}

/* Eight full-intensity bars; the frame number rotates them.  */
static void
bars(const struct pattern_target *t)
{
	static const uint32_t c[8] = {
		WHITE, RGB(255, 255, 0), RGB(0, 255, 255), RGB(0, 255, 0),
		RGB(255, 0, 255), RGB(255, 0, 0), RGB(0, 0, 255), BLACK,
	};
	uint32_t x, y;

	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++)
			row(t, y)[x] = c[(x * 8 / t->width + t->frame) % 8];
	border(t, 4);
}

/*
 * Red, green, blue and grey ramps from 0 to 255, then a 16-step grey
 * scale: banding shows the depth the output really carries.
 */
static void
ramp(const struct pattern_target *t)
{
	uint32_t x, y, band, v;

	for (y = 0; y < t->height; y++) {
		band = y * 5 / t->height;
		for (x = 0; x < t->width; x++) {
			v = t->width > 1 ? x * 255 / (t->width - 1) : 0;
			switch (band) {
			case 0: row(t, y)[x] = RGB(v, 0, 0); break;
			case 1: row(t, y)[x] = RGB(0, v, 0); break;
			case 2: row(t, y)[x] = RGB(0, 0, v); break;
			case 3: row(t, y)[x] = RGB(v, v, v); break;
			default:
				v = (x * 16 / t->width) * 255 / 15;
				row(t, y)[x] = RGB(v, v, v);
			}
		}
	}
}

/*
 * Geometry: a grid, a centred cross and a circle that is round on the
 * glass (using the monitor's pixel shape when its size is known), and
 * one-pixel checkerboards in the corners that blur if the output is
 * scaled.
 */
static void
grid(const struct pattern_target *t)
{
	uint32_t x, y, step, cx, cy, ck;
	double aspect = 1.0, r, dx, dy, d;

	fill(t, BLACK);
	if (t->mm_width != 0 && t->mm_height != 0)
		aspect = ((double)t->mm_width / t->width) /
		    ((double)t->mm_height / t->height);
	step = (t->width < t->height ? t->width : t->height) / 16;
	if (step < 8)
		step = 8;
	cx = t->width / 2;
	cy = t->height / 2;
	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++) {
			uint32_t *p = &row(t, y)[x];

			if ((x + step - cx % step) % step == 0 ||
			    (y + step - cy % step) % step == 0)
				*p = RGB(96, 96, 96);
			if (x == cx || y == cy)
				*p = RGB(255, 255, 0);
		}
	/* Radius in vertical pixels; x distances scaled by pixel shape.  */
	r = 0.45 * (t->height < t->width * aspect ? t->height :
	    t->width * aspect);
	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++) {
			dx = ((double)x - cx) * aspect;
			dy = (double)y - cy;
			d = sqrt(dx * dx + dy * dy);
			if (fabs(d - r) < 1.5)
				row(t, y)[x] = RGB(0, 255, 255);
		}
	ck = step * 2;
	if (ck > t->width / 4)
		ck = t->width / 4;
	if (ck > t->height / 4)
		ck = t->height / 4;
	for (y = 0; y < ck; y++)
		for (x = 0; x < ck; x++) {
			uint32_t v = ((x ^ y) & 1) ? WHITE : BLACK;

			row(t, y)[x] = v;
			row(t, y)[t->width - 1 - x] = v;
			row(t, t->height - 1 - y)[x] = v;
			row(t, t->height - 1 - y)[t->width - 1 - x] = v;
		}
	border(t, 1);
}

/* Even-odd test against a polygon.  */
static int
inside(double px, double py, const double *vx, const double *vy, int n)
{
	int i, j, in = 0;

	for (i = 0, j = n - 1; i < n; j = i++)
		if (((vy[i] > py) != (vy[j] > py)) &&
		    px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) +
		    vx[i])
			in = !in;
	return in;
}

/*
 * The flag of the United States to Executive Order 10834's
 * proportions: hoist A = 1, fly B = 1.9, union C = 7/13 by D = 0.76,
 * star rows E = F = 0.054 apart, columns G = H = 0.063 apart, star
 * diameter K = 0.0616; letterboxed to fit, and round stars on
 * non-square pixels.
 */
static void
flag(const struct pattern_target *t)
{
	const uint32_t red = RGB(0xb2, 0x22, 0x34), blue = RGB(0x3c, 0x3b,
	    0x6e);
	double aspect = 1.0, A, Ax, x0, y0, R, rin;
	uint32_t x, y;
	int r, c, i;

	if (t->mm_width != 0 && t->mm_height != 0)
		aspect = ((double)t->mm_width / t->width) /
		    ((double)t->mm_height / t->height);
	/* Hoist in vertical pixels; Ax converts lengths to columns.  */
	A = t->height;
	if (1.9 * A / aspect > t->width)
		A = t->width * aspect / 1.9;
	Ax = A / aspect;
	x0 = (t->width - 1.9 * Ax) / 2;
	y0 = (t->height - A) / 2;
	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++) {
			double fx = (x + 0.5 - x0) / Ax, fy = (y + 0.5 - y0) / A;
			uint32_t v = BLACK;

			if (fx >= 0 && fx < 1.9 && fy >= 0 && fy < 1) {
				v = ((int)(fy * 13) & 1) ? WHITE : red;
				if (fx < 0.76 && fy < 7.0 / 13)
					v = blue;
			}
			row(t, y)[x] = v;
		}
	R = 0.0616 * A / 2;
	rin = R * sin(M_PI / 10) / sin(7 * M_PI / 10);
	for (r = 0; r < 9; r++)
		for (c = 0; c < 11; c++) {
			double cx, cy, vx[10], vy[10];
			long bx, by;

			if ((r + c) & 1)
				continue;	/* rows of 6 and 5 */
			cx = x0 + 0.063 * (c + 1) * Ax;
			cy = y0 + 0.054 * (r + 1) * A;
			for (i = 0; i < 10; i++) {
				double a = -M_PI / 2 + i * M_PI / 5;
				double rad = (i & 1) ? rin : R;

				vx[i] = cx + rad * cos(a) / aspect;
				vy[i] = cy + rad * sin(a);
			}
			for (by = (long)(cy - R) - 1; by <= (long)(cy + R) + 1;
			    by++)
				for (bx = (long)(cx - R / aspect) - 1;
				    bx <= (long)(cx + R / aspect) + 1; bx++) {
					if (bx < 0 || by < 0 ||
					    bx >= (long)t->width ||
					    by >= (long)t->height)
						continue;
					if (inside(bx + 0.5, by + 0.5, vx, vy,
					    10))
						row(t, (uint32_t)by)[bx] = WHITE;
				}
		}
}

static const struct {
	const char	*name;
	void		(*draw)(const struct pattern_target *);
	const char	*what;
} patterns[] = {
	{ "bars",	bars,	"colour bars in a white border" },
	{ "flag",	flag,	"the flag of the United States" },
	{ "grid",	grid,	"geometry: grid, circle, pixel checkers" },
	{ "ramp",	ramp,	"colour and grey ramps (depth, banding)" },
};

/* Whether a pattern name is known, checked before taking the display.  */
bool
pattern_valid(const char *name)
{
	uint32_t pixel;
	struct pattern_target t = { .map = &pixel, .width = 1, .height = 1,
	    .pitch = 4, .under = NULL };

	return pattern_draw(name, &t) == 0;
}

const char *
pattern_names(void)
{

	return "bars, flag, grid, ramp, black, white, or #rrggbb";
}

int
pattern_draw(const char *name, const struct pattern_target *t)
{
	unsigned long rgb;
	char *end;
	size_t i;

	for (i = 0; i < __arraycount(patterns); i++)
		if (strcmp(name, patterns[i].name) == 0) {
			patterns[i].draw(t);
			return 0;
		}
	if (strcmp(name, "black") == 0) {
		fill(t, BLACK);
		return 0;
	}
	if (strcmp(name, "white") == 0) {
		fill(t, WHITE);
		return 0;
	}
	if (name[0] == '#' && strlen(name) == 7) {
		rgb = strtoul(name + 1, &end, 16);
		if (*end == '\0') {
			fill(t, (uint32_t)rgb);
			return 0;
		}
	}
	return -1;
}
