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
 * Text on a pattern: a box of lines in the console's Spleen font,
 * scaled with the display so it stays readable at any resolution.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/types.h>

#include <dev/wscons/wsconsio.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drmctl.h"

#include <dev/wsfont/spleen16x32.h>

#define	TEXT_FG		0xffffffu
#define	TEXT_EDGE	0x808080u
#define	TEXT_SHADE	60	/* per cent darkening behind the text */

static uint32_t
shade(uint32_t c)
{
	uint32_t r = (c >> 16) & 0xff, g = (c >> 8) & 0xff, b = c & 0xff;

	r = r * (100 - TEXT_SHADE) / 100;
	g = g * (100 - TEXT_SHADE) / 100;
	b = b * (100 - TEXT_SHADE) / 100;
	return r << 16 | g << 8 | b;
}

/* Pixels per font pixel: 1 up to 1080 lines, 2 for 4K, and so on.  */
static uint32_t
text_scale(const struct pattern_target *t)
{
	uint32_t s = t->height / 1080;

	return s < 1 ? 1 : s;
}

/* A glyph into the box's own buffer (bw pixels wide).  */
static void
glyph(uint32_t *box, uint32_t bw, uint32_t x0, uint32_t y0,
    unsigned char ch, uint32_t s)
{
	const struct wsdisplay_font *f = &spleen16x32;
	const u_char *g;
	uint32_t gx, gy, sx, sy;

	if (ch < f->firstchar || ch >= f->firstchar + f->numchars)
		ch = '?';
	g = (const u_char *)f->data +
	    (size_t)(ch - f->firstchar) * f->fontheight * f->stride;
	for (gy = 0; gy < (uint32_t)f->fontheight; gy++)
		for (gx = 0; gx < (uint32_t)f->fontwidth; gx++) {
			if ((g[gy * f->stride + gx / 8] & (0x80 >> (gx % 8))) ==
			    0)
				continue;
			for (sy = 0; sy < s; sy++)
				for (sx = 0; sx < s; sx++)
					box[(y0 + gy * s + sy) * bw +
					    x0 + gx * s + sx] = TEXT_FG;
		}
}

/*
 * Draw lines of text in a darkened box at the top left, inside the
 * patterns' border.  Lines longer than the screen are cut.
 */
void
text_box(const struct pattern_target *t, const char *const *lines,
    size_t n)
{
	const struct wsdisplay_font *f = &spleen16x32;
	uint32_t s = text_scale(t), cw = f->fontwidth * s,
	    chh = f->fontheight * s, pad = 4 * s, margin = 16 * s;
	uint32_t w = 0, h, x, y, i, len, maxcols, bx, by, bw, bh;
	uint32_t *box;

	if (t->width < margin * 2 + cw || t->height < margin * 2 + chh)
		return;
	maxcols = (t->width - 2 * margin - 2 * pad) / cw;
	for (i = 0; i < n; i++) {
		len = (uint32_t)strlen(lines[i]);
		if (len > maxcols)
			len = maxcols;
		if (len * cw > w)
			w = len * cw;
	}
	h = (uint32_t)n * chh;
	bx = margin - pad - s;
	by = margin - pad - s;
	bw = w + 2 * (pad + s);
	bh = h + 2 * (pad + s);
	if (bx + bw > t->width)
		bw = t->width - bx;
	if (by + bh > t->height)
		bh = t->height - by;
	/*
	 * Compose the box in ordinary memory, then copy it out a row at a
	 * time: a scan-out buffer is write-combined, fast for runs of
	 * writes along a row and slow for scattered ones (glyphs), and
	 * slow to read.  What is under the box comes from the clean copy
	 * when there is one, which never has an earlier box in it.
	 */
	if ((box = malloc((size_t)bw * bh * 4)) == NULL)
		return;
	for (y = 0; y < bh; y++)
		for (x = 0; x < bw; x++) {
			uint32_t px = bx + x, py = by + y;
			bool edge = py < margin - pad || px < margin - pad ||
			    py >= margin + h + pad || px >= margin + w + pad;
			uint32_t under = t->under != NULL ?
			    t->under[py * (t->under_pitch / 4) + px] :
			    t->map[py * (t->pitch / 4) + px];

			box[y * bw + x] = edge ? TEXT_EDGE : shade(under);
		}
	for (i = 0; i < n; i++) {
		const char *p = lines[i];
		uint32_t col;

		for (col = 0; *p != '\0' && col < maxcols; p++, col++)
			glyph(box, bw, margin - bx + col * cw,
			    margin - by + i * chh, (unsigned char)*p, s);
	}
	for (y = 0; y < bh; y++)
		memcpy(t->map + (by + y) * (t->pitch / 4) + bx, box + y * bw,
		    (size_t)bw * 4);
	free(box);
}
