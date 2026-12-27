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

#ifndef _ASM_INTEL_FAMILY_H_
#define _ASM_INTEL_FAMILY_H_

#include <asm/processor.h>

/*
 * A CPU's vendor, family and model packed in one number (x86_vfm), and
 * Intel's model names, for quirk tables and switches.
 */
#define	VFM_MAKE(vendor, family, model)					      \
	((((vendor) & 0xff) << 16) | (((family) & 0xff) << 8) | ((model) & 0xff))
#define	VFM_MODEL(vfm)		((vfm) & 0xff)
#define	VFM_FAMILY(vfm)		(((vfm) >> 8) & 0xff)
#define	VFM_VENDOR(vfm)		(((vfm) >> 16) & 0xff)

#define	IFM(family, model)	VFM_MAKE(X86_VENDOR_INTEL, family, model)

#define	INTEL_KABYLAKE_L	IFM(6, 0x8e)
#define	INTEL_KABYLAKE		IFM(6, 0x9e)
#define	INTEL_COMETLAKE		IFM(6, 0xa5)
#define	INTEL_COMETLAKE_L	IFM(6, 0xa6)
#define	INTEL_ROCKETLAKE	IFM(6, 0xa7)
#define	INTEL_TIGERLAKE_L	IFM(6, 0x8c)
#define	INTEL_TIGERLAKE		IFM(6, 0x8d)
#define	INTEL_ALDERLAKE		IFM(6, 0x97)
#define	INTEL_ALDERLAKE_L	IFM(6, 0x9a)
#define	INTEL_RAPTORLAKE	IFM(6, 0xb7)
#define	INTEL_RAPTORLAKE_P	IFM(6, 0xba)
#define	INTEL_RAPTORLAKE_S	IFM(6, 0xbf)

#endif	/* _ASM_INTEL_FAMILY_H_ */
