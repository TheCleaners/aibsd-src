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

#ifndef	_LINUX_IOSYS_MAP_H_
#define	_LINUX_IOSYS_MAP_H_

#include <sys/stdbool.h>
#include <sys/systm.h>

#include <asm/io.h>
#include <linux/io.h>

#ifndef	__iomem
#ifndef	__iomem
#define	__iomem
#endif
#endif

/*
 * struct iosys_map
 *
 *	A pointer to buffer memory that is either ordinary system memory
 *	(is_iomem false, use vaddr) or device I/O memory (is_iomem true,
 *	use vaddr_iomem, accessed only via the *_io/memcpy_*io helpers).
 *	A map whose pointer is NULL is `null'; one that is not is `set'.
 */
struct iosys_map {
	union {
		void __iomem	*vaddr_iomem;
		void		*vaddr;
	};
	bool	is_iomem;
};

#define	IOSYS_MAP_INIT_VADDR(vaddr_)					      \
	{ .vaddr = (vaddr_), .is_iomem = false }
#define	IOSYS_MAP_INIT_VADDR_IOMEM(vaddr_iomem_)			      \
	{ .vaddr_iomem = (vaddr_iomem_), .is_iomem = true }

/* A copy of MAP advanced by OFFSET bytes.  */
#define	IOSYS_MAP_INIT_OFFSET(map_, offset_)				      \
	({								      \
		struct iosys_map __m = *(map_);				      \
		iosys_map_incr(&__m, (offset_));			      \
		__m;							      \
	})

static inline void
iosys_map_set_vaddr(struct iosys_map *map, void *vaddr)
{
	map->vaddr = vaddr;
	map->is_iomem = false;
}

static inline void
iosys_map_set_vaddr_iomem(struct iosys_map *map, void __iomem *vaddr_iomem)
{
	map->vaddr_iomem = vaddr_iomem;
	map->is_iomem = true;
}

static inline bool
iosys_map_is_equal(const struct iosys_map *a, const struct iosys_map *b)
{
	if (a->is_iomem != b->is_iomem)
		return false;
	if (a->is_iomem)
		return a->vaddr_iomem == b->vaddr_iomem;
	return a->vaddr == b->vaddr;
}

static inline bool
iosys_map_is_null(const struct iosys_map *map)
{
	return map->is_iomem ? map->vaddr_iomem == NULL : map->vaddr == NULL;
}

static inline bool
iosys_map_is_set(const struct iosys_map *map)
{
	return !iosys_map_is_null(map);
}

static inline void
iosys_map_clear(struct iosys_map *map)
{
	if (map->is_iomem) {
		map->vaddr_iomem = NULL;
		map->is_iomem = false;
	} else {
		map->vaddr = NULL;
	}
}

static inline void
iosys_map_incr(struct iosys_map *map, size_t incr)
{
	if (map->is_iomem)
		map->vaddr_iomem = (char __iomem *)map->vaddr_iomem + incr;
	else
		map->vaddr = (char *)map->vaddr + incr;
}

/* Copy LEN bytes from SRC to the map at byte offset DST_OFFSET.  */
static inline void
iosys_map_memcpy_to(struct iosys_map *dst, size_t dst_offset,
    const void *src, size_t len)
{
	if (dst->is_iomem)
		memcpy_toio((char __iomem *)dst->vaddr_iomem + dst_offset,
		    src, len);
	else
		memcpy((char *)dst->vaddr + dst_offset, src, len);
}

/* Copy LEN bytes from the map at byte offset SRC_OFFSET to DST.  */
static inline void
iosys_map_memcpy_from(void *dst, const struct iosys_map *src,
    size_t src_offset, size_t len)
{
	if (src->is_iomem)
		memcpy_fromio(dst,
		    (const char __iomem *)src->vaddr_iomem + src_offset, len);
	else
		memcpy(dst, (const char *)src->vaddr + src_offset, len);
}

/* Set LEN bytes of the map at byte OFFSET to VALUE.  */
static inline void
iosys_map_memset(struct iosys_map *dst, size_t offset, int value, size_t len)
{
	if (dst->is_iomem)
		memset_io((char __iomem *)dst->vaddr_iomem + offset, value,
		    len);
	else
		memset((char *)dst->vaddr + offset, value, len);
}

/* Read or write one value of TYPE at byte OFFSET in the map.  */
#define	iosys_map_rd(map_, offset_, type_)				      \
	({								      \
		type_ __v;						      \
		iosys_map_memcpy_from(&__v, (map_), (offset_), sizeof(__v)); \
		__v;							      \
	})
#define	iosys_map_wr(map_, offset_, type_, val_)			      \
	do {								      \
		type_ __v = (val_);					      \
		iosys_map_memcpy_to((map_), (offset_), &__v, sizeof(__v));   \
	} while (0)

/* Same, for FIELD of a struct STRUCT_ located at STRUCT_OFFSET_.  */
#define	iosys_map_rd_field(map_, struct_offset_, struct_type_, field_)	      \
	iosys_map_rd((map_),						      \
	    (struct_offset_) + offsetof(struct_type_, field_),		      \
	    __typeof__(((struct_type_ *)0)->field_))
#define	iosys_map_wr_field(map_, struct_offset_, struct_type_, field_, val_) \
	iosys_map_wr((map_),						      \
	    (struct_offset_) + offsetof(struct_type_, field_),		      \
	    __typeof__(((struct_type_ *)0)->field_), (val_))

#endif	/* _LINUX_IOSYS_MAP_H_ */
