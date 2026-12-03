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

#ifndef _XZ_EMBEDDED_XZ_CONFIG_H_
#define _XZ_EMBEDDED_XZ_CONFIG_H_

/*
 * XZ Embedded in the NetBSD kernel.  The decoder is built for its
 * portable (not __KERNEL__) configuration, which leaves the environment
 * to this file.
 *
 * Single-call mode only: the caller knows the uncompressed size and
 * decodes into one buffer, which also serves as the LZMA2 dictionary,
 * so decoding allocates nothing large.  CRC32 and CRC64 checks (xz's
 * default is CRC64); no BCJ filters (no executable code is decoded).
 */
#define	XZ_DEC_SINGLE		1
#define	XZ_USE_CRC64		1

#include <sys/types.h>
#include <sys/systm.h>
#include <sys/malloc.h>

#include "xz.h"

#define	kmalloc_obj(type)	malloc(sizeof(type), M_TEMP, M_WAITOK)
#define	kfree(ptr)		free((ptr), M_TEMP)
#define	vmalloc(size)		malloc((size), M_TEMP, M_WAITOK)
#define	vfree(ptr)		free((ptr), M_TEMP)

#define	memeq(a, b, size)	(memcmp((a), (b), (size)) == 0)
#define	memzero(buf, size)	memset((buf), 0, (size))

#ifndef min
#define	min(x, y)		((x) < (y) ? (x) : (y))
#endif
#define	fallthrough		__attribute__((__fallthrough__))
/* As in Linux: inline as well (NetBSD's <sys/cdefs.h> has only the attribute).  */
#undef	__always_inline
#define	__always_inline		inline __attribute__((__always_inline__))

#define	get_unaligned_le32(p)	le32dec(p)
#define	get_unaligned_be32(p)	be32dec(p)
#define	put_unaligned_le32(v, p) le32enc((p), (v))
#define	put_unaligned_be32(v, p) be32enc((p), (v))
#define	get_le32(p)		le32dec(p)
#define	get_be32(p)		be32dec(p)

#endif	/* _XZ_EMBEDDED_XZ_CONFIG_H_ */
