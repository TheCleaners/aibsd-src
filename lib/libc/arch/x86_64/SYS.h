/*-
 * Copyright (c) 1990 The Regents of the University of California.
 * All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * William Jolitz.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	from: @(#)SYS.h	5.5 (Berkeley) 5/7/91
 *	$NetBSD: SYS.h,v 1.12 2014/05/22 14:38:38 uebayasi Exp $
 */

#include <machine/asm.h>
#include <sys/syscall.h>

#ifdef __STDC__
#define SYSTRAP(x)	movl $(SYS_ ## x),%eax; movq %rcx, %r10; syscall
#else
#define SYSTRAP(x)	movl $(SYS_/**/x),%eax; movq %rcx, %r10; syscall
#endif

#define CERROR		_C_LABEL(__cerror)
#define CURBRK		_C_LABEL(__curbrk)

#define _SYSCALL_NOERROR(x,y)						\
	ENTRY(x);							\
	SYSTRAP(y)

#define _SYSCALL_ERR	 						\
	jmp CERROR

/*
 * _SYSCALL opens a stub whose body follows in the source file; the body
 * must not move the stack and must end with SYSCALL_END, which places
 * the error path and closes the frame description.  Like _PSEUDO_ENTRY,
 * the description starts after ENTRY's profiling prologue.
 */
#define _SYSCALL(x,y)							\
	ENTRY(x);							\
	.cfi_startproc;							\
	SYSTRAP(y);							\
	jc 2f

#define SYSCALL_END(x)							\
	2: _SYSCALL_ERR;						\
	.cfi_endproc;							\
	END(x)

#define SYSCALL_NOERROR(x)						\
	_SYSCALL_NOERROR(x,x)

#define SYSCALL(x)							\
	_SYSCALL(x,x)

/*
 * The complete stubs carry unwind information, so that a backtrace
 * taken in a signal handler gets past the system call the signal
 * interrupted.  They leave the stack as they find it, which is what the
 * initial frame description says; it starts after ENTRY's profiling
 * prologue, which also leaves the stack as it was.
 */
#define _PSEUDO_ENTRY(x,y)						\
	ENTRY(x);							\
	.cfi_startproc;							\
	SYSTRAP(y)

#define PSEUDO_NOERROR(x,y)						\
	_PSEUDO_ENTRY(x,y);						\
	ret;								\
	.cfi_endproc;							\
	END(x)

#define PSEUDO(x,y)							\
	_PSEUDO_ENTRY(x,y);						\
	jc 2f;								\
	ret;								\
	2: _SYSCALL_ERR;						\
	.cfi_endproc;							\
	END(x)

#define RSYSCALL_NOERROR(x)						\
	PSEUDO_NOERROR(x,x)

#define RSYSCALL(x)							\
	PSEUDO(x,x)

#define	WSYSCALL(weak,strong)						\
	WEAK_ALIAS(weak,strong);					\
	PSEUDO(strong,weak)

	.globl	CERROR
