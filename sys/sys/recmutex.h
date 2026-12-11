/*	$NetBSD$	*/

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

#ifndef _SYS_RECMUTEX_H_
#define	_SYS_RECMUTEX_H_

/*
 * Recursive mutexes, for imported code that takes a lock it already
 * holds.  See recmutex(9); new code uses mutex(9).
 */

#include <sys/types.h>
#include <sys/mutex.h>
#include <sys/wchan.h>

struct lwp;
struct kcondvar;

/*
 * (m)	rm_mutex
 * (o)	written by the owner only; others may compare it with curlwp
 */
typedef struct recmutex {
	kmutex_t	rm_mutex;
	struct lwp	*rm_owner;	/* (o) holder, or NULL */
	u_int		rm_depth;	/* (m) times the holder entered */
} recmutex_t;

#ifdef _KERNEL
void	recmutex_init(recmutex_t *, int);
void	recmutex_destroy(recmutex_t *);
void	recmutex_enter(recmutex_t *);
bool	recmutex_tryenter(recmutex_t *);
void	recmutex_exit(recmutex_t *);
bool	recmutex_owned(recmutex_t *);
bool	recmutex_recursed(recmutex_t *);

void	recmutex_cv_wait(struct kcondvar *, recmutex_t *);
int	recmutex_cv_wait_sig(struct kcondvar *, recmutex_t *);
int	recmutex_cv_timedwait(struct kcondvar *, recmutex_t *, int);
int	recmutex_cv_timedwait_sig(struct kcondvar *, recmutex_t *, int);
int	recmutex_sleep(recmutex_t *, wchan_t, bool, const char *, int);
#endif	/* _KERNEL */

#endif	/* !_SYS_RECMUTEX_H_ */
