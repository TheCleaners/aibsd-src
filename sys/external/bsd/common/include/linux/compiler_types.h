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

#ifndef	_LINUX_COMPILER_TYPES_H_
#define	_LINUX_COMPILER_TYPES_H_

/*
 * Linux's integer model.  In Linux, 64-bit integers are long long on
 * every architecture: u64, uint64_t and unsigned long long are one
 * type, and Linux code uses them interchangeably, through pointers too.
 * NetBSD's int64_t is long on 64-bit architectures -- the same size and
 * representation, but a different type, which breaks such code.  So
 * DRM sources are compiled with long long as NetBSD's 64-bit type too
 * (sys/common_int_types.h takes it from these compiler macros).  This
 * header comes first in every DRM source, before any system header.
 * The ABI does not change: long and long long are alike on LP64.
 */
#if defined(__INT64_TYPE__) && defined(__UINT64_TYPE__)
#undef	__INT64_TYPE__
#define	__INT64_TYPE__		long long int
#undef	__UINT64_TYPE__
#define	__UINT64_TYPE__		long long unsigned int
#endif

/*
 * Linux's build force-includes compiler_types.h in every file (Kbuild
 * passes -include), so Linux code uses compiler attributes such as
 * __must_check without including anything.  The DRM build does the
 * same with this header.
 */

#include <linux/compiler.h>

/*
 * The size of the object p points to, or of the member p points to: the
 * compiler's (dynamic) object size, (size_t)-1 when unknown.  Linux's
 * fortify helpers; on-stack flexible objects (DEFINE_FLEX) size well.
 */
#define	__struct_size(p)	__builtin_dynamic_object_size(p, 0)
#define	__member_size(p)	__builtin_dynamic_object_size(p, 1)

#endif	/* _LINUX_COMPILER_TYPES_H_ */
