/*	$NetBSD: uuid.h,v 1.4 2021/12/19 11:38:04 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_UUID_H_
#define _LINUX_UUID_H_

#include <sys/types.h>
#include <sys/cprng.h>
#include <sys/stdbool.h>
#include <sys/systm.h>

typedef struct {
	unsigned char guid_bytes[16];
} guid_t;

#define	GUID_INIT(x, y, z, v0, v1, v2, v3, v4, v5, v6, v7) ((guid_t)	      \
{									      \
	.guid_bytes = {							      \
		[0] = (x) & 0xff,					      \
		[1] = ((x) >> 8) & 0xff,				      \
		[2] = ((x) >> 16) & 0xff,				      \
		[3] = ((x) >> 24) & 0xff,				      \
		[4] = (y) & 0xff,					      \
		[5] = ((y) >> 8) & 0xff,				      \
		[6] = (z) & 0xff,					      \
		[7] = ((z) >> 8) & 0xff,				      \
		[8] = (v0),						      \
		[9] = (v1),						      \
		[10] = (v2),						      \
		[11] = (v3),						      \
		[12] = (v4),						      \
		[13] = (v5),						      \
		[14] = (v6),						      \
		[15] = (v7),						      \
	}								      \
})

#define	UUID_STRING_LEN		36

static inline int
uuid_is_valid(const char uuid[static 36])
{
	unsigned i;

	for (i = 0; i < 36; i++) {
		switch (i) {
		case 8:		/* xxxxxxxx[-]xxxx-xxxx-xxxx-xxxxxxxxxxxx */
		case 12 + 1:	/* xxxxxxxx-xxxx[-]xxxx-xxxx-xxxxxxxxxxxx */
		case 16 + 2:	/* xxxxxxxx-xxxx-xxxx[-]xxxx-xxxxxxxxxxxx */
		case 20 + 3:	/* xxxxxxxx-xxxx-xxxx-xxxx[-]xxxxxxxxxxxx */
			if (uuid[i] == '-')
				continue;
			return 0;
		default:
			if ('0' <= uuid[i] && uuid[i] <= '9')
				continue;
			if ('a' <= uuid[i] && uuid[i] <= 'f')
				continue;
			if ('A' <= uuid[i] && uuid[i] <= 'F')
				continue;
			return 0;
		}
	}

	return 1;
}

#define	UUID_SIZE	16

static inline void
guid_copy(guid_t *dst, const guid_t *src)
{
	memcpy(dst, src, sizeof(*dst));
}

static inline bool
guid_equal(const guid_t *a, const guid_t *b)
{
	return memcmp(a, b, sizeof(*a)) == 0;
}

static inline bool
guid_is_null(const guid_t *g)
{
	static const guid_t null_guid;

	return guid_equal(g, &null_guid);
}

/* To and from 16 bytes in memory.  */
static inline void
import_guid(guid_t *dst, const uint8_t *src)
{
	memcpy(dst, src, sizeof(*dst));
}

static inline void
export_guid(uint8_t *dst, const guid_t *src)
{
	memcpy(dst, src, sizeof(*src));
}

/* UUIDs: as GUIDs, but big-endian fields (only bytes are handled here).  */
typedef struct {
	uint8_t	b[UUID_SIZE];
} uuid_t;

static inline void
import_uuid(uuid_t *dst, const uint8_t *src)
{
	memcpy(dst, src, sizeof(*dst));
}

static inline void
export_uuid(uint8_t *dst, const uuid_t *src)
{
	memcpy(dst, src, sizeof(*src));
}

static inline void
uuid_copy(uuid_t *dst, const uuid_t *src)
{
	memcpy(dst, src, sizeof(*dst));
}

static inline bool
uuid_equal(const uuid_t *a, const uuid_t *b)
{
	return memcmp(a, b, sizeof(*a)) == 0;
}

static inline bool
uuid_is_null(const uuid_t *u)
{
	static const uuid_t null_uuid;

	return uuid_equal(u, &null_uuid);
}

/* A random GUID (version 4, RFC 4122 variant).  */
static inline void
guid_gen(guid_t *g)
{
	cprng_strong(kern_cprng, g->guid_bytes, sizeof(g->guid_bytes), 0);
	g->guid_bytes[7] = (g->guid_bytes[7] & 0x0f) | 0x40;
	g->guid_bytes[8] = (g->guid_bytes[8] & 0x3f) | 0x80;
}

#endif  /* _LINUX_UUID_H_ */
