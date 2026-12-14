/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _SYS_DTRACE_AARCH64_H_
#define _SYS_DTRACE_AARCH64_H_

/*
 * aarch64 instruction fields used by fbt to find a function's first
 * frame-setting instruction, and by dtrace_invop_start to emulate it,
 * beyond those in <sys/dtrace.h>.
 */

/* Rn of a load/store pair: 31 is sp.  */
#define	LDP_STP_RN_SHIFT	5
#define	LDP_STP_RN_MASK		0x1f

/* SUB (immediate), 64-bit, unshifted imm12: sub Xd|sp, Xn|sp, #imm.  */
#define	SUB_MASK		0xffc00000
#define	SUB_INSTR		0xd1000000
#define	SUB_RD_SHIFT		0
#define	SUB_RN_SHIFT		5
#define	SUB_R_MASK		0x1f
#define	SUB_IMM_SHIFT		10
#define	SUB_IMM_MASK		0xfff

/* STP (64-bit, signed offset, no writeback): stp Xt, Xt2, [Xn|sp, #imm].  */
#define	STP_64_OFF		0xa9000000
#define	LDP_STP_RT_SHIFT	0
#define	LDP_STP_RT2_SHIFT	10
#define	LDP_STP_R_MASK		0x1f

/* ADD (immediate), 64-bit, unshifted imm12: add Xd|sp, Xn|sp, #imm.  */
#define	ADD_INSTR		0x91000000

#define	AARCH64_REG_FP		29
#define	AARCH64_REG_LR		30
#define	AARCH64_REG_SP		31

#endif	/* _SYS_DTRACE_AARCH64_H_ */
