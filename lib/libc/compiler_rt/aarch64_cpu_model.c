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
 * the outline atomics (__aarch64_cas4_acq and the rest, aarch64/lse.S)
 * read: __aarch64_have_lse_atomics, whether the CPU has the LSE atomic
 * instructions.  They use them where it does, and load-exclusive/
 * store-exclusive loops where it does not (and before the constructor
 * has run).  It is read from the kernel's AT_HWCAP, which has Linux's bit
 * layout, with elf_aux_info(3): compiler-rt's FreeBSD and OpenBSD code,
 * which upstream's aarch64.c selects by system and here is selected for
 * NetBSD.
 *
 * Not the rest of it: __aarch64_cpu_features and its initialisers, for
 * function multiversioning, are hidden upstream so that each program
 * carries its own copy, which a shared libc cannot give; clang links
 * them from its static archive of builtins, whose aarch64_fmv.c has them
 * (external/bsd/compiler_rt/builtins), as it does x86's __cpu_model.
 */

#include <sys/auxv.h>

#include "cpu_model/aarch64.h"

_Bool __aarch64_have_lse_atomics
    __attribute__((visibility("hidden"), nocommon)) = false;

#include "cpu_model/aarch64/hwcap.inc"
#include "cpu_model/aarch64/lse_atomics/elf_aux_info.inc"
