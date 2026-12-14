/*
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * int_fast8_t and int_fast16_t, and their unsigned forms, are int and
 * unsigned int on NetBSD: GCC's NetBSD targets define them so, and the
 * system's libraries are built with it.  Clang's NetBSD targets
 * predefine the smallest type that fits instead (signed char, short),
 * so taking the types from the compiler, as the common headers do,
 * would make the ABI depend on the compiler: a structure or a C++
 * symbol using these types would differ between objects built with
 * either.  Under clang the compiler's description of the two types is
 * replaced by NetBSD's, before the common headers use it.
 *
 * Only for the ports where GCC's choice was confirmed; elsewhere the
 * compiler's macros stay as they are.
 *
 * Only for hosted code, which is all code that links against the
 * system's libraries.  In freestanding code clang's own <stdint.h>
 * does not defer to ours: it defines the fast types as its least
 * types, and a file may include both headers, in either order, so ours
 * must then agree with it.
 */

#ifndef _SYS_COMMON_INT_FAST_H_
#define _SYS_COMMON_INT_FAST_H_

#if defined(__clang__) && __STDC_HOSTED__ - 0 && \
    (defined(__x86_64__) || defined(__i386__) || defined(__aarch64__) || \
    defined(__arm__) || defined(__riscv))

#undef	__INT_FAST8_TYPE__
#undef	__INT_FAST16_TYPE__
#undef	__UINT_FAST8_TYPE__
#undef	__UINT_FAST16_TYPE__
#define	__INT_FAST8_TYPE__	int
#define	__INT_FAST16_TYPE__	int
#define	__UINT_FAST8_TYPE__	unsigned int
#define	__UINT_FAST16_TYPE__	unsigned int

#undef	__INT_FAST8_MAX__
#undef	__INT_FAST16_MAX__
#undef	__UINT_FAST8_MAX__
#undef	__UINT_FAST16_MAX__
#define	__INT_FAST8_MAX__	__INT_MAX__
#define	__INT_FAST16_MAX__	__INT_MAX__
#define	__UINT_FAST8_MAX__	(__INT_MAX__ * 2U + 1U)
#define	__UINT_FAST16_MAX__	(__INT_MAX__ * 2U + 1U)

#undef	__INT_FAST8_WIDTH__
#undef	__INT_FAST16_WIDTH__
#define	__INT_FAST8_WIDTH__	__INT_WIDTH__
#define	__INT_FAST16_WIDTH__	__INT_WIDTH__

#undef	__INT_FAST8_FMTd__
#undef	__INT_FAST8_FMTi__
#undef	__INT_FAST16_FMTd__
#undef	__INT_FAST16_FMTi__
#undef	__UINT_FAST8_FMTo__
#undef	__UINT_FAST8_FMTu__
#undef	__UINT_FAST8_FMTx__
#undef	__UINT_FAST8_FMTX__
#undef	__UINT_FAST16_FMTo__
#undef	__UINT_FAST16_FMTu__
#undef	__UINT_FAST16_FMTx__
#undef	__UINT_FAST16_FMTX__
#define	__INT_FAST8_FMTd__	"d"
#define	__INT_FAST8_FMTi__	"i"
#define	__INT_FAST16_FMTd__	"d"
#define	__INT_FAST16_FMTi__	"i"
#define	__UINT_FAST8_FMTo__	"o"
#define	__UINT_FAST8_FMTu__	"u"
#define	__UINT_FAST8_FMTx__	"x"
#define	__UINT_FAST8_FMTX__	"X"
#define	__UINT_FAST16_FMTo__	"o"
#define	__UINT_FAST16_FMTu__	"u"
#define	__UINT_FAST16_FMTx__	"x"
#define	__UINT_FAST16_FMTX__	"X"

#endif /* __clang__ && confirmed ports */

#endif /* !_SYS_COMMON_INT_FAST_H_ */
