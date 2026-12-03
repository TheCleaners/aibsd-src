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
 * Decode the parts of an EDID base block (VESA E-EDID 1.3/1.4) that
 * identify a monitor and its limits.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "drmctl.h"

static void
edid_string(const uint8_t *p, char *buf)
{
	int i;

	/* Up to 13 characters, ended by a newline, padded with spaces.  */
	for (i = 0; i < 13 && p[i] != '\n'; i++)
		buf[i] = isprint(p[i]) ? (char)p[i] : '?';
	while (i > 0 && buf[i - 1] == ' ')
		i--;
	buf[i] = '\0';
}

static void
hexdump(const uint8_t *p, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++)
		printf("%02x%s", p[i], (i % 16) == 15 || i + 1 == len ?
		    "\n" : " ");
}

void
edid_print(const uint8_t *e, size_t len, bool raw)
{
	static const uint8_t header[8] =
	    { 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00 };
	uint8_t sum = 0;
	uint16_t mfg, product;
	uint32_t serial;
	char name[14], text[14];
	size_t i;
	int d;

	if (raw) {
		hexdump(e, len);
		return;
	}
	if (len < 128 || memcmp(e, header, sizeof(header)) != 0) {
		printf("not an EDID (%zu bytes)\n", len);
		return;
	}
	for (i = 0; i < 128; i++)
		sum += e[i];

	/* Three letters, five bits each, big-endian.  */
	mfg = (uint16_t)(e[8] << 8 | e[9]);
	product = (uint16_t)(e[10] | e[11] << 8);
	serial = (uint32_t)e[12] | (uint32_t)e[13] << 8 |
	    (uint32_t)e[14] << 16 | (uint32_t)e[15] << 24;
	printf("manufacturer: %c%c%c, product %04x", 
	    '@' + ((mfg >> 10) & 0x1f), '@' + ((mfg >> 5) & 0x1f),
	    '@' + (mfg & 0x1f), product);
	if (serial != 0)
		printf(", serial %u", serial);
	printf("\n");
	if (e[17] != 0) {
		if (e[16] == 0xff)
			printf("model year: %u\n", 1990 + e[17]);
		else if (e[16] != 0)
			printf("made: week %u of %u\n", e[16], 1990 + e[17]);
		else
			printf("made: %u\n", 1990 + e[17]);
	}
	printf("EDID version: %u.%u%s\n", e[18], e[19],
	    sum != 0 ? " (bad checksum)" : "");
	printf("input: %s", (e[20] & 0x80) ? "digital" : "analog");
	if ((e[20] & 0x80) && e[18] == 1 && e[19] >= 4) {
		static const char *const depth[8] = { "undefined", "6", "8",
		    "10", "12", "14", "16", "reserved" };
		static const char *const iface[] = { "undefined", "DVI",
		    "HDMI-a", "HDMI-b", "MDDI", "DisplayPort" };
		unsigned dp = (e[20] >> 4) & 7, ifc = e[20] & 0xf;

		printf(", %s bits per colour", depth[dp]);
		if (ifc < __arraycount(iface))
			printf(", %s", iface[ifc]);
	}
	printf("\n");
	if (e[21] != 0 && e[22] != 0)
		printf("size: %u x %u cm\n", e[21], e[22]);

	/* Four 18-byte descriptors.  */
	for (d = 0; d < 4; d++) {
		const uint8_t *p = e + 54 + 18 * d;

		if (p[0] != 0 || p[1] != 0) {
			/* A detailed timing.  */
			unsigned clk = p[0] | p[1] << 8;
			unsigned h = p[2] | (p[4] & 0xf0) << 4;
			unsigned v = p[5] | (p[7] & 0xf0) << 4;
			unsigned hb = p[3] | (p[4] & 0x0f) << 8;
			unsigned vb = p[6] | (p[7] & 0x0f) << 8;

			if (clk != 0 && (h + hb) != 0 && (v + vb) != 0)
				printf("timing: %ux%u@%.2f, %.2f MHz%s\n", h,
				    v, clk * 10000.0 / ((h + hb) * (v + vb)),
				    clk / 100.0,
				    d == 0 ? " (preferred)" : "");
			continue;
		}
		switch (p[3]) {
		case 0xfc:
			edid_string(p + 5, name);
			printf("name: %s\n", name);
			break;
		case 0xff:
			edid_string(p + 5, text);
			printf("serial: %s\n", text);
			break;
		case 0xfe:
			edid_string(p + 5, text);
			if (text[0] != '\0')
				printf("text: %s\n", text);
			break;
		case 0xfd: {
			/* Range limits; 1.4 adds offsets of 255.  */
			unsigned vmin = p[5], vmax = p[6], hmin = p[7],
			    hmax = p[8];

			if (p[4] & 0x01) vmin += 255;
			if (p[4] & 0x02) vmax += 255;
			if (p[4] & 0x04) hmin += 255;
			if (p[4] & 0x08) hmax += 255;
			printf("range: %u-%u Hz vertical, %u-%u kHz "
			    "horizontal, up to %u MHz\n", vmin, vmax, hmin,
			    hmax, p[9] * 10);
			break;
		}
		}
	}
	if (e[126] != 0)
		printf("extensions: %u%s\n", e[126],
		    len < 128u * (e[126] + 1u) ? " (not all read)" : "");
	for (i = 1; i <= e[126] && 128 * (i + 1) <= len; i++) {
		const uint8_t *x = e + 128 * i;

		switch (x[0]) {
		case 0x02:
			printf("extension %zu: CTA-861 (audio, video "
			    "formats, HDR)\n", i);
			break;
		case 0x70:
			printf("extension %zu: DisplayID\n", i);
			break;
		default:
			printf("extension %zu: tag %02x\n", i, x[0]);
		}
	}
}

/* The monitor's name from its EDID, if it gives one.  */
bool
edid_name(const uint8_t *e, size_t len, char *buf, size_t size)
{
	char name[14];
	int d;

	if (len < 128)
		return false;
	for (d = 0; d < 4; d++) {
		const uint8_t *p = e + 54 + 18 * d;

		if (p[0] == 0 && p[1] == 0 && p[3] == 0xfc) {
			edid_string(p + 5, name);
			strlcpy(buf, name, size);
			return buf[0] != '\0';
		}
	}
	return false;
}
