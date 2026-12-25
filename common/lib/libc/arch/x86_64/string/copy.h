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
 * Copying and filling memory with the integer registers only: for the
 * kernel, and for the dynamic linker.
 *
 * The string instructions take some 30 cycles to start.  They pay from
 * COPY_REP_MIN bytes on.
 */
#define	COPY_REP_MIN	512

/*
 * COPY overlap, done
 *
 *	Copy %rdx bytes from %rsi to %rdi, then do what "done" says, which
 *	must not go on here: "ret" or a jump.  overlap=1: the areas may
 *	overlap.  Changes %rdx, %rsi, %rdi, %rcx and %r8 to %r11.
 *
 * Objects of 2, 4 or 8 bytes that are aligned are read and written at
 * once.  Bytes may be written twice, with the same value.
 *
 * To find out whether a load depends on an earlier store, processors
 * compare the low 12 bits of the addresses first.  If the target is a
 * little ahead of the source in these bits, every load seems to wait for
 * a store just before it, and copying forwards takes up to ten times as
 * long, the string instructions included.  So copy backwards then.  At a
 * distance of whole cache lines the string instructions don't suffer.
 */
	.macro	COPY overlap:req, done:vararg
	cmpq	$16,%rdx
	ja	.Lcopy_17\@
	cmpl	$8,%edx
	jb	.Lcopy_0_7\@
	movq	(%rsi),%r8
	movq	-8(%rsi,%rdx),%r9
	movq	%r8,(%rdi)
	movq	%r9,-8(%rdi,%rdx)
	\done

	.p2align 4
.Lcopy_0_7\@:
	cmpl	$4,%edx
	jb	.Lcopy_0_3\@
	movl	(%rsi),%r8d
	movl	-4(%rsi,%rdx),%r9d
	movl	%r8d,(%rdi)
	movl	%r9d,-4(%rdi,%rdx)
	\done

.Lcopy_0_3\@:
	cmpl	$1,%edx
	jbe	.Lcopy_0_1\@
	movzwl	(%rsi),%r8d
	movzwl	-2(%rsi,%rdx),%r9d
	movw	%r8w,(%rdi)
	movw	%r9w,-2(%rdi,%rdx)
	\done

.Lcopy_0_1\@:
	jb	.Lcopy_0\@
	movzbl	(%rsi),%r8d
	movb	%r8b,(%rdi)
.Lcopy_0\@:
	\done

	.p2align 4
.Lcopy_17\@:
	cmpq	$32,%rdx
	ja	.Lcopy_33\@
	movq	(%rsi),%r8
	movq	8(%rsi),%r9
	movq	-16(%rsi,%rdx),%r10
	movq	-8(%rsi,%rdx),%r11
	movq	%r8,(%rdi)
	movq	%r9,8(%rdi)
	movq	%r10,-16(%rdi,%rdx)
	movq	%r11,-8(%rdi,%rdx)
	\done

	.p2align 4
.Lcopy_33\@:
	movq	%rdi,%r10
	subq	%rsi,%r10		/* how far the target is ahead */
	.if \overlap
	cmpq	%rdx,%r10
	jb	.Lcopy_backwards\@	/* it starts within the source */
	.endif
	cmpq	$128,%rdx
	ja	.Lcopy_129\@

	/*
	 * Forwards.  The last 32 bytes are read first: where the areas
	 * overlap, the loop may write there.
	 */
.Lcopy_forwards\@:
	movq	-32(%rsi,%rdx),%r8
	movq	-24(%rsi,%rdx),%r9
	movq	-16(%rsi,%rdx),%r10
	movq	-8(%rsi,%rdx),%r11
	subq	$32,%rdx
	.p2align 4
1:	movq	(%rsi),%rcx
	movq	%rcx,(%rdi)
	movq	8(%rsi),%rcx
	movq	%rcx,8(%rdi)
	movq	16(%rsi),%rcx
	movq	%rcx,16(%rdi)
	movq	24(%rsi),%rcx
	movq	%rcx,24(%rdi)
	addq	$32,%rsi
	addq	$32,%rdi
	subq	$32,%rdx
	ja	1b
	movq	%r8,(%rdi,%rdx)
	movq	%r9,8(%rdi,%rdx)
	movq	%r10,16(%rdi,%rdx)
	movq	%r11,24(%rdi,%rdx)
	\done

.Lcopy_129\@:
	leal	-1(%r10),%ecx
	andl	$4095,%ecx
	cmpl	$255,%ecx
	jb	.Lcopy_ahead\@		/* by 1 to 255 bytes */
.Lcopy_apart\@:
	cmpq	$COPY_REP_MIN,%rdx
	jb	.Lcopy_forwards\@

.Lcopy_rep\@:
	.if \overlap
	/* Aligning the target writes up to 64 bytes ahead. */
	movq	%r10,%rcx
	negq	%rcx
	cmpq	$64,%rcx
	jb	.Lcopy_forwards\@
	.endif
	movq	-8(%rsi,%rdx),%r9
	leaq	-8(%rdi,%rdx),%r11
	movl	%edi,%r8d
	negl	%r8d
	andl	$63,%r8d
	jz	2f
	movq	(%rsi),%rcx
	movq	%rcx,(%rdi)
	movq	8(%rsi),%rcx
	movq	%rcx,8(%rdi)
	movq	16(%rsi),%rcx
	movq	%rcx,16(%rdi)
	movq	24(%rsi),%rcx
	movq	%rcx,24(%rdi)
	movq	32(%rsi),%rcx
	movq	%rcx,32(%rdi)
	movq	40(%rsi),%rcx
	movq	%rcx,40(%rdi)
	movq	48(%rsi),%rcx
	movq	%rcx,48(%rdi)
	movq	56(%rsi),%rcx
	movq	%rcx,56(%rdi)
	addq	%r8,%rsi
	addq	%r8,%rdi
	subq	%r8,%rdx
2:	movq	%rdx,%rcx
	shrq	$3,%rcx
	rep
	movsq
	movq	%r9,(%r11)
	\done

.Lcopy_ahead\@:
	testl	$63,%r10d
	jnz	3f
	cmpq	$COPY_REP_MIN,%rdx
	jae	.Lcopy_rep\@
3:
	.if \overlap
	movq	%r10,%rcx
	negq	%rcx
	cmpq	%rdx,%rcx
	jb	.Lcopy_forwards\@	/* the source starts within it */
	.endif

	/* Backwards, with the first 32 bytes read first. */
.Lcopy_backwards\@:
	movq	(%rsi),%r8
	movq	8(%rsi),%r9
	movq	16(%rsi),%r10
	movq	24(%rsi),%r11
	.p2align 4
4:	movq	-8(%rsi,%rdx),%rcx
	movq	%rcx,-8(%rdi,%rdx)
	movq	-16(%rsi,%rdx),%rcx
	movq	%rcx,-16(%rdi,%rdx)
	movq	-24(%rsi,%rdx),%rcx
	movq	%rcx,-24(%rdi,%rdx)
	movq	-32(%rsi,%rdx),%rcx
	movq	%rcx,-32(%rdi,%rdx)
	subq	$32,%rdx
	cmpq	$32,%rdx
	ja	4b
	movq	%r8,(%rdi)
	movq	%r9,8(%rdi)
	movq	%r10,16(%rdi)
	movq	%r11,24(%rdi)
	\done
	.endm
