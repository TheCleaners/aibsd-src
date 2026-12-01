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

#ifndef _ASM_CPU_DEVICE_ID_H_
#define _ASM_CPU_DEVICE_ID_H_

#include <sys/types.h>

#include <asm/intel-family.h>
#include <asm/processor.h>

/*
 * Tables of CPUs, matched against the running one with x86_match_cpu:
 * entries name a vendor and optionally family and model; an entry
 * without X86_CPU_ID_FLAG_ENTRY_VALID ends the table.
 */
struct x86_cpu_id {
	uint16_t	vendor;
	uint16_t	family;
	uint16_t	model;
	uint16_t	steppings;
	uint16_t	feature;
	uint16_t	flags;
	uint32_t	type;
	unsigned long	driver_data;
};

#define	X86_VENDOR_ANY		0xffff
#define	X86_FAMILY_ANY		0
#define	X86_MODEL_ANY		0
#define	X86_STEPPING_ANY	0
#define	X86_FEATURE_ANY		0
#define	X86_CPU_ID_FLAG_ENTRY_VALID	(1U << 0)

#define	X86_MATCH_VENDOR_FAM_MODEL(v, f, m, data)			      \
	{								      \
		.vendor = X86_VENDOR_##v,				      \
		.family = (f),						      \
		.model = (m),						      \
		.flags = X86_CPU_ID_FLAG_ENTRY_VALID,			      \
		.driver_data = (unsigned long)(data),			      \
	}
#define	X86_MATCH_VENDOR_FAM(v, f, data)				      \
	X86_MATCH_VENDOR_FAM_MODEL(v, f, X86_MODEL_ANY, data)
#define	X86_MATCH_VFM(vfm, data)					      \
	{								      \
		.vendor = VFM_VENDOR(vfm),				      \
		.family = VFM_FAMILY(vfm),				      \
		.model = VFM_MODEL(vfm),				      \
		.flags = X86_CPU_ID_FLAG_ENTRY_VALID,			      \
		.driver_data = (unsigned long)(data),			      \
	}

#define	x86_match_cpu	linux_x86_match_cpu

const struct x86_cpu_id *
	x86_match_cpu(const struct x86_cpu_id *);

#endif	/* _ASM_CPU_DEVICE_ID_H_ */
