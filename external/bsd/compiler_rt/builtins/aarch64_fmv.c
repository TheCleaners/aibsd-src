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

/*
 * The part of compiler-rt's aarch64 CPU model (cpu_model/aarch64.c) that
 * function multiversioning (target_version, target_clones),
 * __builtin_cpu_supports and the SME support routines read:
 * __aarch64_cpu_features and its initialisers.  Upstream has code for
 * the systems with elf_aux_info(3), but selects it for FreeBSD and
 * OpenBSD by name, and on others leaves every feature unset.
 *
 * It differs from theirs in __init_cpu_features_resolver, which there is
 * called by ifunc resolvers with the arguments the dynamic linker gives
 * them, the AT_HWCAP words.  clang passes none on: it relies on finding
 * the resolver's still in their registers.  On NetBSD it makes no ifunc
 * but a function that picks the version at each call, so what is in
 * those registers are the program's own arguments.  They are not looked
 * at here; the words come from the auxiliary vector.
 *
 * __aarch64_have_lse_atomics, for the outline atomics, is a file of its
 * own (aarch64_cpu_model.c, libc's): a static program takes that one
 * from libc.a, and a second definition beside this would clash with it.
 */

#include <sys/auxv.h>

#include <stddef.h>

#include "cpu_model/aarch64.h"

/* What the feature detection reads, FreeBSD's <sys/ifunc.h>. */
typedef struct __ifunc_arg_t {
	unsigned long _size;
	unsigned long _hwcap;
	unsigned long _hwcap2;
} __ifunc_arg_t;

/* Named by the code clang generates. */
struct {
	unsigned long long features;
} __aarch64_cpu_features __attribute__((visibility("hidden"), nocommon));

#include "cpu_model/aarch64/hwcap.inc"
#include "cpu_model/aarch64/fmv/hwcap.inc"

void __init_cpu_features_resolver(void);

void CONSTRUCTOR_ATTRIBUTE
__init_cpu_features(void)
{
	__ifunc_arg_t arg = { ._size = sizeof(arg) };

	if (__atomic_load_n(&__aarch64_cpu_features.features,
	    __ATOMIC_RELAXED) != 0)
		return;

	/* An entry the kernel does not pass leaves its word 0. */
	(void)elf_aux_info(AT_HWCAP, &arg._hwcap, (int)sizeof(arg._hwcap));
	(void)elf_aux_info(AT_HWCAP2, &arg._hwcap2, (int)sizeof(arg._hwcap2));
	__init_cpu_features_constructor(arg._hwcap | _IFUNC_ARG_HWCAP, &arg);
}

void
__init_cpu_features_resolver(void)
{

	__init_cpu_features();
}
