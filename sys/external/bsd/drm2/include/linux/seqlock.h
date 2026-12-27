/*	$NetBSD: seqlock.h,v 1.5 2021/12/19 01:50:10 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef	_LINUX_SEQLOCK_H_
#define	_LINUX_SEQLOCK_H_

#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/lock.h>

#include <lib/libkern/libkern.h>

struct seqcount {
	unsigned	sqc_gen;
};

typedef struct seqcount seqcount_t;

/*
 * A sequence counter whose writers are serialized by a mutex.  Linux
 * records the lock for lockdep and for preemptible writers; here it is
 * kept for assertions.
 */
struct mutex;
typedef struct seqcount_mutex {
	struct seqcount	seqcount;
	struct mutex	*lock;
} seqcount_mutex_t;

/* The counter proper of either kind, as Linux's operations take both.  */
#define	__seqcount_ptr(S)						      \
	_Generic(*(S),							      \
	    struct seqcount:						      \
		(struct seqcount *)(uintptr_t)(const void *)(S),	      \
	    struct seqcount_mutex:					      \
		&((struct seqcount_mutex *)(uintptr_t)(const void *)(S))->seqcount)

#define	write_seqcount_begin(S)	linux_sqc_write_seqcount_begin(__seqcount_ptr(S))
#define	write_seqcount_end(S)	linux_sqc_write_seqcount_end(__seqcount_ptr(S))
#define	__read_seqcount_begin(S)					      \
	linux_sqc_read_seqcount_begin1(__seqcount_ptr(S))
#define	__read_seqcount_retry(S, G)					      \
	linux_sqc_read_seqcount_retry1(__seqcount_ptr(S), G)
#define	read_seqcount_begin(S)	linux_sqc_read_seqcount_begin(__seqcount_ptr(S))
#define	read_seqcount_retry(S, G)					      \
	linux_sqc_read_seqcount_retry(__seqcount_ptr(S), G)
#define	raw_read_seqcount(S)	linux_sqc_raw_read_seqcount(__seqcount_ptr(S))
#define	write_seqcount_invalidate(S)					      \
	linux_sqc_write_seqcount_invalidate(__seqcount_ptr(S))
#define	seqcount_mutex_init(S, L)	do				      \
{									      \
	seqcount_init(&(S)->seqcount);					      \
	(S)->lock = (L);						      \
} while (0)

static inline void
seqcount_init(struct seqcount *seqcount)
{

	seqcount->sqc_gen = 0;
}

static inline void
seqcount_destroy(struct seqcount *seqcount)
{

	KASSERT((seqcount->sqc_gen & 1) == 0);
	seqcount->sqc_gen = -1;
}

static inline void
linux_sqc_write_seqcount_begin(struct seqcount *seqcount)
{

	KASSERT((seqcount->sqc_gen & 1) == 0);
	seqcount->sqc_gen |= 1;
	membar_producer();
}

static inline void
linux_sqc_write_seqcount_end(struct seqcount *seqcount)
{

	KASSERT((seqcount->sqc_gen & 1) == 1);
	membar_producer();
	seqcount->sqc_gen |= 1;	/* paranoia */
	seqcount->sqc_gen++;
}

/*
 * Make readers in progress retry without a writer's critical section:
 * the counter moves on by two.
 */
static inline void
linux_sqc_write_seqcount_invalidate(struct seqcount *seqcount)
{

	KASSERT((seqcount->sqc_gen & 1) == 0);
	membar_producer();
	seqcount->sqc_gen += 2;
	membar_producer();
}

static inline unsigned
linux_sqc_read_seqcount_begin1(const struct seqcount *seqcount)
{
	unsigned gen;

	while (__predict_false((gen = seqcount->sqc_gen) & 1))
		SPINLOCK_BACKOFF_HOOK;
	__insn_barrier();

	return gen;
}

static inline bool
linux_sqc_read_seqcount_retry1(const struct seqcount *seqcount, unsigned gen)
{

	__insn_barrier();
	return __predict_false(seqcount->sqc_gen != gen);
}

static inline unsigned
linux_sqc_read_seqcount_begin(const struct seqcount *seqcount)
{
	unsigned gen;

	gen = __read_seqcount_begin(seqcount);
	membar_consumer();

	return gen;
}

static inline bool
linux_sqc_read_seqcount_retry(const struct seqcount *seqcount, unsigned gen)
{

	membar_consumer();
	return __read_seqcount_retry(seqcount, gen);
}

/* Without lockdep the raw forms are the plain ones.  */
#define	raw_write_seqcount_begin	write_seqcount_begin
#define	raw_write_seqcount_end		write_seqcount_end
#define	raw_read_seqcount_begin		read_seqcount_begin

static inline unsigned
linux_sqc_raw_read_seqcount(const struct seqcount *seqcount)
{
	unsigned gen;

	gen = seqcount->sqc_gen;
	membar_consumer();

	return gen;
}

struct seqlock {
	kmutex_t		sql_lock;
	struct seqcount		sql_count;
};

typedef struct seqlock seqlock_t;

static inline void
seqlock_init(struct seqlock *seqlock)
{

	mutex_init(&seqlock->sql_lock, MUTEX_DEFAULT, IPL_VM);
	seqcount_init(&seqlock->sql_count);
}

static inline void
seqlock_destroy(struct seqlock *seqlock)
{

	seqcount_destroy(&seqlock->sql_count);
	mutex_destroy(&seqlock->sql_lock);
}

static inline void
write_seqlock(struct seqlock *seqlock)
{

	mutex_spin_enter(&seqlock->sql_lock);
	write_seqcount_begin(&seqlock->sql_count);
}

static inline void
write_sequnlock(struct seqlock *seqlock)
{

	write_seqcount_end(&seqlock->sql_count);
	mutex_spin_exit(&seqlock->sql_lock);
}

#define	write_seqlock_irqsave(SEQLOCK, FLAGS)	do {			      \
	(FLAGS) = (unsigned long)splvm();				      \
	write_seqlock(SEQLOCK);						      \
} while (0)

#define	write_sequnlock_irqrestore(SEQLOCK, FLAGS)	do {		      \
	write_sequnlock(SEQLOCK);					      \
	splx((int)(FLAGS));						      \
} while (0)

static inline unsigned
read_seqbegin(const struct seqlock *seqlock)
{

	return read_seqcount_begin(&seqlock->sql_count);
}

static inline bool
read_seqretry(const struct seqlock *seqlock, unsigned gen)
{

	return read_seqcount_retry(&seqlock->sql_count, gen);
}

#endif	/* _LINUX_SEQLOCK_H_ */
