// SPDX-License-Identifier: MIT
/*
 * Copyright © 2020 The NetBSD Foundation, Inc.
 */

#ifndef _LINUX_BITS_H_
#define _LINUX_BITS_H_

/* Userland-ABI spellings, used by <uapi/drm/drm_mode.h>.  */
#define	__GENMASK(h, l)							      \
	((~0UL << (l)) & (~0UL >> (8*sizeof(unsigned long) - 1 - (h))))
#define	__GENMASK_ULL(h, l)						      \
	((~0ULL << (l)) & (~0ULL >> (8*sizeof(unsigned long long) - 1 - (h))))

#include <sys/param.h>
#include <sys/cdefs.h>
#include <sys/types.h>

#include <linux/types.h>

#define BIT_MASK(__n) __BITS(__n-1,0)

/*
 * Bits and masks of a fixed width: of that width's type as far as C
 * allows (the 8- and 16-bit ones promote to int in expressions).
 */
#define	BIT_U8(b)		((uint8_t)(1U << (b)))
#define	BIT_U16(b)		((uint16_t)(1U << (b)))
#define	BIT_U32(b)		((uint32_t)1 << (b))
#define	BIT_U64(b)		((uint64_t)1 << (b))

#define	GENMASK_U8(h, l)	((uint8_t)__GENMASK_ULL(h, l))
#define	GENMASK_U16(h, l)	((uint16_t)__GENMASK_ULL(h, l))
#define	GENMASK_U32(h, l)	((uint32_t)__GENMASK_ULL(h, l))
#define	GENMASK_U64(h, l)	((uint64_t)__GENMASK_ULL(h, l))

#endif /* _LINUX_BITS_H_ */
