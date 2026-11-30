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

#define BIT_MASK(__n) __BITS(__n-1,0)

#endif /* _LINUX_BITS_H_ */
