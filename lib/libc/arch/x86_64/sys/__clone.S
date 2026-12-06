/*	$NetBSD: __clone.S,v 1.7 2025/11/06 15:25:18 christos Exp $	*/

/*
 * Copyright (c) 2002 Wasabi Systems, Inc.
 * All rights reserved.
 *
 * Written by Frank van der Linden for Wasabi Systems, Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *      This product includes software developed for the NetBSD Project by
 *      Wasabi Systems, Inc.
 * 4. The name of Wasabi Systems, Inc. may not be used to endorse
 *    or promote products derived from this software without specific prior
 *    written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY WASABI SYSTEMS, INC. ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL WASABI SYSTEMS, INC
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <machine/asm.h>
#include <sys/errno.h>
#include "SYS.h"

#ifdef WEAK_ALIAS
WEAK_ALIAS(clone, __clone)
#endif
	.text

/*
 * int clone(int (*fn)(void *), void *stack, int flags, void *arg);
 */
ENTRY(__clone)
	.cfi_startproc
	pushq	%r12
	.cfi_adjust_cfa_offset 8
	.cfi_rel_offset r12, 0
	pushq	%r13
	.cfi_adjust_cfa_offset 8
	.cfi_rel_offset r13, 0
	/*
	 * Sanity checks: func and stack may not be NULL.
	 */
	testq	%rdi,%rdi
	je	3f
	testq	%rsi,%rsi
	je	3f


	movq	%rdi,%r12
	movq	%rcx,%r13

	movq	%rdx,%rdi

	pushq	$0		/* dummy return address */
	.cfi_adjust_cfa_offset 8

	SYSTRAP(__clone)
	/*
	 * From here the child runs on its new stack, where it is the
	 * outermost frame, so unwinding stops here.  The parent shares the
	 * next three instructions and stops here as well, until it leaves
	 * at 2 or 4.
	 */
	.cfi_remember_state
	.cfi_undefined rip
	jc	4f
	cmpl	$0,%eax
	jne	2f		/* we're the parent */
	movq	%r13,%rdi	/* restore argument */
	call	*%r12		/* this is the clone, call the function */

	movq	%rax,%rdi
	call	PIC_PLT(_C_LABEL(_exit))

2:
	.cfi_restore_state
	addq	$8,%rsp
	.cfi_adjust_cfa_offset -8
	popq	%r13
	.cfi_adjust_cfa_offset -8
	.cfi_restore r13
	popq	%r12
	.cfi_adjust_cfa_offset -8
	.cfi_restore r12
	ret
3:
	/* From the sanity checks: %r12 and %r13 pushed. */
	.cfi_def_cfa_offset 24
	.cfi_offset r12, -16
	.cfi_offset r13, -24
	movl	$EINVAL,%eax
	jmp	5f
4:
	/* From the system call: the dummy return address pushed too. */
	.cfi_def_cfa_offset 32
	addq	$8,%rsp
	.cfi_def_cfa_offset 24
5:
	popq	%r13
	.cfi_adjust_cfa_offset -8
	.cfi_restore r13
	popq	%r12
	.cfi_adjust_cfa_offset -8
	.cfi_restore r12
	_SYSCALL_ERR
	.cfi_endproc
END(__clone)
