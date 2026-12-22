/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 */

#include <arm/asm.h>

/*
 * fma(3) and fmaf(3) on a processor with VFPv4, whose vfma rounds once.
 * (The older vmla rounds the product and then the sum.)  libm_dispatch.c
 * picks them.
 */
	.fpu	vfpv4

	.hidden	__fma_vfpv4
ENTRY(__fma_vfpv4)
	vfma.f64	d2, d0, d1
	vmov.f64	d0, d2
	RET
END(__fma_vfpv4)

	.hidden	__fmaf_vfpv4
ENTRY(__fmaf_vfpv4)
	vfma.f32	s2, s0, s1
	vmov.f32	s0, s2
	RET
END(__fmaf_vfpv4)
