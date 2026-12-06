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
 * Userland's 64-bit compare-and-swap, on which libc builds every other
 * 64-bit atomic operation.
 *
 * _atomic_cas_64 is an indirect function: the dynamic linker (or, in a
 * static program, the startup code) calls its resolver once, when it
 * relocates the library, and binds the symbol to what that returns:
 *   - _atomic_cas_cx8 (atomic.S), lock cmpxchg8b, on every processor
 *     since the Pentium;
 *   - _atomic_cas_64_up below on a 486, which lacks that instruction.
 * Calls then go straight to the chosen function, with no test.
 *
 * The 486 version is a restartable atomic sequence (rasctl(2)): a 486
 * is a uniprocessor, and the kernel restarts the sequence from its
 * start when it preempts the thread inside it, so it runs as one
 * step.  A restart must find memory as the sequence found it, so the
 * sequence may store only in its last instruction: fistpll, the x87
 * unit's 64-bit integer store, writes all eight bytes at once (every
 * processor NetBSD/i386 runs on has the x87 unit).  The new value is
 * loaded onto the x87 stack before the sequence, so that a restart
 * does not load it again.  fildll and fistpll convert exactly: the
 * x87 significand has 64 bits, and the precision control does not
 * apply to loads and stores.
 */

#include <machine/asm.h>
#include <sys/ras.h>

	.text

/*
 * uint64_t _atomic_cas_64_up(volatile uint64_t *ptr, uint64_t old,
 *     uint64_t new)
 */
	.hidden	_C_LABEL(_atomic_cas_64_up)
ENTRY(_atomic_cas_64_up)
	movl	4(%esp), %ecx
	fildll	16(%esp)
RAS_START_ASM_HIDDEN(_atomic_cas_64_up)
	movl	0(%ecx), %eax
	movl	4(%ecx), %edx
	cmpl	8(%esp), %eax
	jne	1f
	cmpl	12(%esp), %edx
	jne	1f
	fistpll	0(%ecx)
RAS_END_ASM_HIDDEN(_atomic_cas_64_up)
	ret
1:
	fstp	%st(0)
	ret
END(_atomic_cas_64_up)

/*
 * The indirect function: its resolver, _atomic_cas_64_select
 * (atomic_64.c), returns the function the symbol binds to.
 */
	.globl	_C_LABEL(_atomic_cas_64)
	.type	_C_LABEL(_atomic_cas_64), @gnu_indirect_function
	_ALIGN_TEXT
_C_LABEL(_atomic_cas_64):
	jmp	_C_LABEL(_atomic_cas_64_select)
	.size	_C_LABEL(_atomic_cas_64), . - _C_LABEL(_atomic_cas_64)

	.weak	_C_LABEL(atomic_cas_64)
	.type	_C_LABEL(atomic_cas_64), @gnu_indirect_function
	.set	_C_LABEL(atomic_cas_64), _C_LABEL(_atomic_cas_64)
	.weak	_C_LABEL(atomic_cas_64_ni)
	.type	_C_LABEL(atomic_cas_64_ni), @gnu_indirect_function
	.set	_C_LABEL(atomic_cas_64_ni), _C_LABEL(_atomic_cas_64)
	.weak	_C_LABEL(__sync_val_compare_and_swap_8)
	.type	_C_LABEL(__sync_val_compare_and_swap_8), @gnu_indirect_function
	.set	_C_LABEL(__sync_val_compare_and_swap_8), _C_LABEL(_atomic_cas_64)
