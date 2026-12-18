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
 * The wait status macros that <stdlib.h> must also define, for
 * <sys/wait.h> and <stdlib.h> alike.  Only the names both pages list
 * are defined here; helpers use reserved names.
 */

#ifndef _SYS__WAIT_H_
#define _SYS__WAIT_H_

#include <sys/featuretest.h>

#if !( defined(_XOPEN_SOURCE) || defined(_NETBSD_SOURCE) ) || defined(_KERNEL)
#define	_W_INT(i)	(i)
#else
#define	_W_INT(w)	(*(int *)(void *)&(w))	/* convert union wait to int */
#endif

#define	_WSTATUS(x)	(_W_INT(x) & 0177)
#define	_WSTOPPED	0177		/* _WSTATUS if process is stopped */
#define	_WCONTINUED	0xffffU
#define	_WIFCONTINUED(x) (_W_INT(x) == _WCONTINUED)
#define	_WCOREFLAG	0200

#define	WIFSTOPPED(x)	(_WSTATUS(x) == _WSTOPPED && !_WIFCONTINUED(x))
#define	WSTOPSIG(x)	((int)(((unsigned int)_W_INT(x)) >> 8) & 0xff)
#define	WIFSIGNALED(x)	(!WIFSTOPPED(x) && !_WIFCONTINUED(x) && !WIFEXITED(x))
#define	WTERMSIG(x)	(_WSTATUS(x))
#define	WIFEXITED(x)	(_WSTATUS(x) == 0)
#define	WEXITSTATUS(x)	((int)(((unsigned int)_W_INT(x)) >> 8) & 0xff)
#if (_POSIX_C_SOURCE - 0) >= 202405L || defined(_XOPEN_SOURCE) || \
    defined(_NETBSD_SOURCE) || defined(_KERNEL)
#define	WCOREDUMP(x)	(_W_INT(x) & _WCOREFLAG)
#endif

#define	__WSTOPPED	0x00000002	/* include stopped/untraced children */
#define	WNOHANG		0x00000001	/* don't hang in wait */
#define	WUNTRACED	__WSTOPPED	/* the original name for WSTOPPED */

#endif /* !_SYS__WAIT_H_ */
