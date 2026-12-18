/*	$NetBSD$	*/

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

/*
 * libc's copy of SoftFloat (external/bsd/softfloat3) under reserved
 * names, so that it cannot collide with a program's own SoftFloat or
 * functions named like its parts, in the static libc as well (the
 * shared one also builds it hidden).  Included before every SoftFloat
 * source libc compiles, and before tf.c's.  The list is every external
 * name those sources define.
 *
 * Three names are SoftFloat's hooks for a platform's own macro: defining
 * them would drop both their declaration and their definition.  They are
 * renamed with asm labels on a first declaration instead, which the
 * later declaration and the definition inherit.
 */

#ifndef _LIBC_SOFTFLOAT3_SF_NAMES_H_
#define _LIBC_SOFTFLOAT3_SF_NAMES_H_

#include <stdint.h>
#include "platform.h"
#include "primitiveTypes.h"

uint32_t softfloat_approxRecip32_1(uint32_t)
    __asm__("__libc_sf_softfloat_approxRecip32_1");
struct uint128 softfloat_shiftRightJam128(uint64_t, uint64_t,
    uint_fast32_t) __asm__("__libc_sf_softfloat_shiftRightJam128");
struct uint128_extra softfloat_shiftRightJam128Extra(uint64_t, uint64_t,
    uint64_t, uint_fast32_t)
    __asm__("__libc_sf_softfloat_shiftRightJam128Extra");

#define	extF80_roundingPrecision	__libc_sf_extF80_roundingPrecision
#define	extF80_to_f128	__libc_sf_extF80_to_f128
#define	f128_add	__libc_sf_f128_add
#define	f128_div	__libc_sf_f128_div
#define	f128_eq	__libc_sf_f128_eq
#define	f128_isSignalingNaN	__libc_sf_f128_isSignalingNaN
#define	f128_le_quiet	__libc_sf_f128_le_quiet
#define	f128_lt	__libc_sf_f128_lt
#define	f128_lt_quiet	__libc_sf_f128_lt_quiet
#define	f128_mul	__libc_sf_f128_mul
#define	f128_roundToInt	__libc_sf_f128_roundToInt
#define	f128_sub	__libc_sf_f128_sub
#define	f128_to_extF80	__libc_sf_f128_to_extF80
#define	f128_to_f16	__libc_sf_f128_to_f16
#define	f128_to_f32	__libc_sf_f128_to_f32
#define	f128_to_f64	__libc_sf_f128_to_f64
#define	f128_to_i32_r_minMag	__libc_sf_f128_to_i32_r_minMag
#define	f128_to_i64_r_minMag	__libc_sf_f128_to_i64_r_minMag
#define	f128_to_ui32_r_minMag	__libc_sf_f128_to_ui32_r_minMag
#define	f128_to_ui64_r_minMag	__libc_sf_f128_to_ui64_r_minMag
#define	f16_to_f128	__libc_sf_f16_to_f128
#define	f32_to_bf16	__libc_sf_f32_to_bf16
#define	f32_to_f128	__libc_sf_f32_to_f128
#define	f64_to_f128	__libc_sf_f64_to_f128
#define	i32_to_f128	__libc_sf_i32_to_f128
#define	i64_to_f128	__libc_sf_i64_to_f128
#define	softfloat_addMagsF128	__libc_sf_softfloat_addMagsF128
#define	softfloat_approxRecip_1k0s	__libc_sf_softfloat_approxRecip_1k0s
#define	softfloat_approxRecip_1k1s	__libc_sf_softfloat_approxRecip_1k1s
#define	softfloat_commonNaNToBF16UI	__libc_sf_softfloat_commonNaNToBF16UI
#define	softfloat_commonNaNToExtF80UI	__libc_sf_softfloat_commonNaNToExtF80UI
#define	softfloat_commonNaNToF128UI	__libc_sf_softfloat_commonNaNToF128UI
#define	softfloat_commonNaNToF16UI	__libc_sf_softfloat_commonNaNToF16UI
#define	softfloat_commonNaNToF32UI	__libc_sf_softfloat_commonNaNToF32UI
#define	softfloat_commonNaNToF64UI	__libc_sf_softfloat_commonNaNToF64UI
#define	softfloat_detectTininess	__libc_sf_softfloat_detectTininess
#define	softfloat_exceptionFlags	__libc_sf_softfloat_exceptionFlags
#define	softfloat_extF80UIToCommonNaN	__libc_sf_softfloat_extF80UIToCommonNaN
#define	softfloat_f128UIToCommonNaN	__libc_sf_softfloat_f128UIToCommonNaN
#define	softfloat_f16UIToCommonNaN	__libc_sf_softfloat_f16UIToCommonNaN
#define	softfloat_f32UIToCommonNaN	__libc_sf_softfloat_f32UIToCommonNaN
#define	softfloat_f64UIToCommonNaN	__libc_sf_softfloat_f64UIToCommonNaN
#define	softfloat_normRoundPackToF128	__libc_sf_softfloat_normRoundPackToF128
#define	softfloat_normSubnormalF128Sig	__libc_sf_softfloat_normSubnormalF128Sig
#define	softfloat_normSubnormalF16Sig	__libc_sf_softfloat_normSubnormalF16Sig
#define	softfloat_normSubnormalF32Sig	__libc_sf_softfloat_normSubnormalF32Sig
#define	softfloat_normSubnormalF64Sig	__libc_sf_softfloat_normSubnormalF64Sig
#define	softfloat_propagateNaNF128UI	__libc_sf_softfloat_propagateNaNF128UI
#define	softfloat_raiseFlags	__libc_sf_softfloat_raiseFlags
#define	softfloat_roundPackToBF16	__libc_sf_softfloat_roundPackToBF16
#define	softfloat_roundPackToExtF80	__libc_sf_softfloat_roundPackToExtF80
#define	softfloat_roundPackToF128	__libc_sf_softfloat_roundPackToF128
#define	softfloat_roundPackToF16	__libc_sf_softfloat_roundPackToF16
#define	softfloat_roundPackToF32	__libc_sf_softfloat_roundPackToF32
#define	softfloat_roundPackToF64	__libc_sf_softfloat_roundPackToF64
#define	softfloat_roundingMode	__libc_sf_softfloat_roundingMode
#define	softfloat_subMagsF128	__libc_sf_softfloat_subMagsF128
#define	ui32_to_f128	__libc_sf_ui32_to_f128
#define	ui64_to_f128	__libc_sf_ui64_to_f128

#endif /* !_LIBC_SOFTFLOAT3_SF_NAMES_H_ */
