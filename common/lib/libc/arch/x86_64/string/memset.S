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

#include <machine/asm.h>

#include "copy.h"

/*
 * void *memset(void *dst, int c, size_t len)
 */
ENTRY(memset)
	movzbl	%sil,%eax
	movabsq	$0x0101010101010101,%rcx
	movq	%rdi,%r8
	imulq	%rcx,%rax

	cmpq	$32,%rdx
	ja	3f
	cmpl	$16,%edx
	jae	2f
	cmpl	$8,%edx
	jae	1f
	cmpl	$4,%edx
	jae	4f
	testl	%edx,%edx
	jz	5f
	movb	%al,(%rdi)
	movb	%al,-1(%rdi,%rdx)
	shrl	%edx
	movb	%al,(%rdi,%rdx)
5:	movq	%r8,%rax
	ret

4:	movl	%eax,(%rdi)
	movl	%eax,-4(%rdi,%rdx)
	movq	%r8,%rax
	ret

	.p2align 4
1:	movq	%rax,(%rdi)
	movq	%rax,-8(%rdi,%rdx)
	movq	%r8,%rax
	ret

	.p2align 4
2:	movq	%rax,(%rdi)
	movq	%rax,8(%rdi)
	movq	%rax,-16(%rdi,%rdx)
	movq	%rax,-8(%rdi,%rdx)
	movq	%r8,%rax
	ret

	.p2align 4
3:	cmpq	$COPY_REP_MIN,%rdx
	jae	7f
	leaq	-32(%rdi,%rdx),%r9	/* the last 32 bytes */
	.p2align 4
6:	movq	%rax,(%rdi)
	movq	%rax,8(%rdi)
	movq	%rax,16(%rdi)
	movq	%rax,24(%rdi)
	addq	$32,%rdi
	cmpq	%r9,%rdi
	jb	6b
	movq	%rax,(%r9)
	movq	%rax,8(%r9)
	movq	%rax,16(%r9)
	movq	%rax,24(%r9)
	movq	%r8,%rax
	ret

	/* The first and the last word, and the aligned ones between. */
7:	movq	%rax,(%rdi)
	movq	%rax,-8(%rdi,%rdx)
	leaq	(%rdi,%rdx),%rcx
	addq	$7,%rdi
	andq	$-8,%rdi
	subq	%rdi,%rcx
	shrq	$3,%rcx
	rep
	stosq
	movq	%r8,%rax
	ret
END(memset)
