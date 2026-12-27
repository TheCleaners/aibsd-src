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

#ifndef _LINUX_SEMAPHORE_H_
#define _LINUX_SEMAPHORE_H_

#include <sys/param.h>
#include <sys/condvar.h>
#include <sys/errno.h>
#include <sys/mutex.h>

/*
 * Counting semaphores: down waits until the count is positive and
 * takes one; up gives one back.  down_interruptible stops on a signal.
 * down_trylock and up may be called by interrupt handlers.
 */
struct semaphore {
	kmutex_t	sem_lock;
	kcondvar_t	sem_cv;
	unsigned	sem_count;
};

static inline void
sema_init(struct semaphore *sem, int count)
{
	mutex_init(&sem->sem_lock, MUTEX_DEFAULT, IPL_VM);
	cv_init(&sem->sem_cv, "lnxsema");
	sem->sem_count = count;
}

static inline void
down(struct semaphore *sem)
{
	mutex_enter(&sem->sem_lock);
	while (sem->sem_count == 0)
		cv_wait(&sem->sem_cv, &sem->sem_lock);
	sem->sem_count--;
	mutex_exit(&sem->sem_lock);
}

static inline int
down_interruptible(struct semaphore *sem)
{
	int error = 0;

	mutex_enter(&sem->sem_lock);
	while (sem->sem_count == 0) {
		error = cv_wait_sig(&sem->sem_cv, &sem->sem_lock);
		if (error)
			break;
	}
	if (!error)
		sem->sem_count--;
	mutex_exit(&sem->sem_lock);
	return error ? -EINTR : 0;
}

/* 0 if taken, 1 if not available (Linux's convention).  */
static inline int
down_trylock(struct semaphore *sem)
{
	int busy;

	mutex_enter(&sem->sem_lock);
	busy = sem->sem_count == 0;
	if (!busy)
		sem->sem_count--;
	mutex_exit(&sem->sem_lock);
	return busy;
}

static inline void
up(struct semaphore *sem)
{
	mutex_enter(&sem->sem_lock);
	sem->sem_count++;
	cv_signal(&sem->sem_cv);
	mutex_exit(&sem->sem_lock);
}

#endif	/* _LINUX_SEMAPHORE_H_ */
