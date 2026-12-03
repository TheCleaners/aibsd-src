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

/* Solaris synchronization on POSIX threads. */
#ifndef _ILLUMOS_CTF_SYNCH_H
#define	_ILLUMOS_CTF_SYNCH_H

#include <pthread.h>

typedef pthread_mutex_t	mutex_t;
typedef pthread_cond_t	cond_t;

#define	USYNC_THREAD	0
#define	DEFAULTMUTEX	PTHREAD_MUTEX_INITIALIZER
/* Error checking is a debugging aid; not every host has an initializer. */
#define	ERRORCHECKMUTEX	PTHREAD_MUTEX_INITIALIZER
#define	DEFAULTCV	PTHREAD_COND_INITIALIZER

#define	mutex_init(m, t, a)	pthread_mutex_init((m), NULL)
#define	mutex_destroy(m)	pthread_mutex_destroy(m)
#define	mutex_lock(m)		pthread_mutex_lock(m)
#define	mutex_unlock(m)		pthread_mutex_unlock(m)
#define	mutex_enter(m)		pthread_mutex_lock(m)
#define	mutex_exit(m)		pthread_mutex_unlock(m)
#define	cond_init(c, t, a)	pthread_cond_init((c), NULL)
#define	cond_destroy(c)		pthread_cond_destroy(c)
#define	cond_wait(c, m)		pthread_cond_wait((c), (m))
#define	cond_signal(c)		pthread_cond_signal(c)
#define	cond_broadcast(c)	pthread_cond_broadcast(c)
/* Only asserted; POSIX cannot ask whether the caller holds a mutex. */
#define	MUTEX_HELD(m)		1

#endif /* _ILLUMOS_CTF_SYNCH_H */
