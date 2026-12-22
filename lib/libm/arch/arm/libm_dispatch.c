/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 */

/*
 * fma(3) and fmaf(3) must round once.  VFPv4 has an instruction for it;
 * processors without (Cortex-A8 and A9, VFPv2) get the software versions,
 * src/s_fma.c and src/s_fmaf.c.  The resolvers run while the library is
 * relocated: they use nothing but their argument, the AT_HWCAP word.  It
 * is 0 on a kernel that does not give one, which selects the software.
 */

#include <sys/cdefs.h>

#include <elf.h>

typedef double d3_t(double, double, double);
typedef float f3_t(float, float, float);

__dso_hidden d3_t __fma_vfpv4, __fma_sw;
__dso_hidden f3_t __fmaf_vfpv4, __fmaf_sw;

static d3_t *fma_resolve(unsigned long) __used;
static d3_t *
fma_resolve(unsigned long hwcap)
{

	return hwcap & HWCAP_VFPv4 ? __fma_vfpv4 : __fma_sw;
}

static f3_t *fmaf_resolve(unsigned long) __used;
static f3_t *
fmaf_resolve(unsigned long hwcap)
{

	return hwcap & HWCAP_VFPv4 ? __fmaf_vfpv4 : __fmaf_sw;
}

__ifunc(fma, fma_resolve);
__ifunc(_fma, fma_resolve);
__ifunc(fmal, fma_resolve);	/* long double is double */
__ifunc(_fmal, fma_resolve);
__ifunc(fmaf, fmaf_resolve);
__ifunc(_fmaf, fmaf_resolve);
