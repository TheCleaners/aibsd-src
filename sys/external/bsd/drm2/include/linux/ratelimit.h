/*	$NetBSD: ratelimit.h,v 1.6 2022/04/09 23:44:25 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_RATELIMIT_H_
#define _LINUX_RATELIMIT_H_

#include <sys/atomic.h>
#include <sys/stdbool.h>
#include <sys/time.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/systm.h>

#define	ratelimit_state	linux_ratelimit_state

/*
 * Rate limits: at most burst events per interval ticks; the rest are
 * counted as missed.  An interval of 0 means no limit.
 */
struct ratelimit_state {
	volatile unsigned	rl_lock;
	int			interval;	/* ticks */
	int			burst;
	int			printed;	/* in this interval */
	volatile int		missed;
	unsigned		begin;		/* ticks */
	bool			started;	/* begin is set */
	unsigned long		flags;
};

enum {
	RATELIMIT_MSG_ON_RELEASE = 1,
};

#define	DEFAULT_RATELIMIT_INTERVAL	(5*hz)
#define	DEFAULT_RATELIMIT_BURST		10

/*
 * Statically defined rate limits.  Their interval is in ticks, written
 * with HZ (5*HZ), which is the kernel's hz here and so not a constant a
 * static initializer can use: they get the default interval, 5 seconds,
 * computed when first used.  (Linux's static limits nearly all pass the
 * default anyway.)
 */
#define	RATELIMIT_INTERVAL_DEFAULT	(-1)
#define	DEFINE_RATELIMIT_STATE(n, i, b)					      \
	struct ratelimit_state n = {					      \
		.interval = RATELIMIT_INTERVAL_DEFAULT,			      \
		.burst = (b),						      \
	}

static inline void
ratelimit_state_init(struct ratelimit_state *r, int interval, int burst)
{

	memset(r, 0, sizeof(*r));
	r->interval = interval;
	r->burst = burst;
}

static inline void
ratelimit_set_flags(struct ratelimit_state *r, unsigned long flags)
{

	r->flags = flags;
}

static inline void
ratelimit_state_reset_interval(struct ratelimit_state *r, int interval)
{

	while (atomic_swap_uint(&r->rl_lock, 1))
		SPINLOCK_BACKOFF_HOOK;
	membar_acquire();
	r->interval = interval;
	r->started = false;
	r->printed = 0;
	atomic_store_release(&r->rl_lock, 0);
}

/* True if the event may go ahead.  Contention counts as a miss.  */
static inline bool
__ratelimit(struct ratelimit_state *r)
{
	unsigned now;
	bool ok;

	if (r->interval == 0)
		return true;
	if (r->interval == RATELIMIT_INTERVAL_DEFAULT)
		r->interval = DEFAULT_RATELIMIT_INTERVAL;
	if (atomic_swap_uint(&r->rl_lock, 1)) {
		ok = false;
		goto out;
	}
	membar_acquire();
	now = (unsigned)getticks();	/* wraps: compare differences */
	if (!r->started || now - r->begin >= (unsigned)r->interval) {
		r->begin = now;
		r->started = true;
		r->printed = 0;
	}
	ok = r->printed < r->burst;
	if (ok)
		r->printed++;
	atomic_store_release(&r->rl_lock, 0);

out:	if (!ok)
		atomic_inc_uint((volatile unsigned *)&r->missed);
	return ok;
}

/* Events refused so far; _reset_ also starts the count again.  */
static inline int
ratelimit_state_get_miss(struct ratelimit_state *r)
{
	return atomic_load_relaxed(&r->missed);
}

static inline int
ratelimit_state_reset_miss(struct ratelimit_state *r)
{
	return atomic_swap_uint((volatile unsigned *)&r->missed, 0);
}

/* WARN at a limited rate; the value is the condition's.  */
#define	WARN_RATELIMIT(cond, fmt, ...)	({				      \
	static DEFINE_RATELIMIT_STATE(__wrl_rs, DEFAULT_RATELIMIT_INTERVAL,  \
	    DEFAULT_RATELIMIT_BURST);					      \
	const bool __wrl_cond = !!(cond);				      \
	if (__predict_false(__wrl_cond) && __ratelimit(&__wrl_rs))	      \
		WARN(1, fmt, ##__VA_ARGS__);				      \
	__wrl_cond;							      \
})

#endif  /* _LINUX_RATELIMIT_H_ */
