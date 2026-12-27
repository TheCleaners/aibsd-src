/*	$NetBSD: timer.h,v 1.17 2021/12/19 12:33:48 riastradh Exp $	*/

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

#ifndef _LINUX_TIMER_H_
#define _LINUX_TIMER_H_

#include <sys/atomic.h>
#include <sys/callout.h>

#include <linux/jiffies.h>
#include <linux/ktime.h>

struct timer_list {
	struct callout tl_callout;
	void		(*function)(struct timer_list *);
	bool		tl_shutdown;	/* timer_shutdown_sync: no re-arming */
	bool		tl_armed;	/* armed since the callback began */
	unsigned long	expires;	/* Linux: when it was last set for */
};

#define	from_timer(V, T, F)	container_of(T, __typeof__(*(V)), F)
#define	timer_container_of(V, T, F)	from_timer(V, T, F)

#define	TIMER_IRQSAFE		__BIT(0)

static inline void
linux_timer_fire(void *cookie)
{
	struct timer_list *const timer = cookie;

	atomic_store_relaxed(&timer->tl_armed, false);
	(*timer->function)(timer);
	/* The callback may have freed the timer.  */
}

static inline void
timer_setup(struct timer_list *timer, void (*fn)(struct timer_list *),
    int flags)
{

	callout_init(&timer->tl_callout, 0);
	timer->function = fn;
	timer->tl_shutdown = false;
	timer->tl_armed = false;
	timer->expires = 0;

	callout_setfunc(&timer->tl_callout, linux_timer_fire, timer);
}

static inline int
mod_timer(struct timer_list *timer, unsigned long then)
{
	const unsigned long now = jiffies;
	int pending;

	if (atomic_load_relaxed(&timer->tl_shutdown))
		return 0;
	pending = callout_pending(&timer->tl_callout);
	timer->expires = then;
	atomic_store_relaxed(&timer->tl_armed, true);
	callout_schedule(&timer->tl_callout, (now < then? (then - now) : 0));
	return pending;
}

static inline void
mod_timer_pinned(struct timer_list *timer, unsigned long then)
{

	/* XXX Stay on the same CPU it was originally on...  */
	mod_timer(timer, then);
}

static inline int
del_timer(struct timer_list *timer)
{

	/*
	 * Linux: `del_timer of an inactive timer returns 0, del_timer
	 * of an active timer returns 1.'
	 *
	 * NetBSD: `callout_stop will return a non-zero value if the
	 * callout was EXPIRED.', meaning it is no longer pending.
	 */
	if (!callout_pending(&timer->tl_callout))
		return 0;	/* not active */
	if (callout_stop(&timer->tl_callout))
		return 0;	/* too late, already expired */
	return 1;		/* we stopped it while active */
}

static inline int
del_timer_sync(struct timer_list *timer)
{

	/*
	 * Linux: `The function returns whether it has deactivated a
	 * pending timer or not.'
	 *
	 * And it waits for a callback that is running, although the
	 * timer is not pending then; the callback may arm it again.
	 * callout_halt does both, but does not say what it stopped.
	 */
	int stopped = del_timer(timer);

	(void)callout_halt(&timer->tl_callout, NULL);
	if (atomic_load_relaxed(&timer->tl_armed))
		stopped = 1;	/* armed, and will not fire */
	atomic_store_relaxed(&timer->tl_armed, false);
	return stopped;
}

static inline bool
timer_pending(const struct timer_list *timer)
{

	return callout_pending(__UNCONST(&timer->tl_callout));
}

/*
 * XXX This is bogus -- the Linux version does various machinations to
 * give some jitter so that stuff doesn't wake up all at once.
 */

static inline unsigned long
round_jiffies_up(unsigned long j)
{
	return roundup(j, hz);
}

static inline unsigned long
round_jiffies_up_relative(unsigned long j)
{
	return roundup(j, hz);
}

/*
 * Stop the timer for good: from here on mod_timer leaves it stopped, so
 * a callback that re-arms itself cannot outlive this (a mod_timer
 * racing from elsewhere can, as in Linux without the base lock).
 */
static inline int
timer_shutdown_sync(struct timer_list *timer)
{

	atomic_store_relaxed(&timer->tl_shutdown, true);
	return del_timer_sync(timer);
}

#define	timer_delete_sync(T)	del_timer_sync(T)
#define	timer_delete(T)		del_timer(T)

#endif  /* _LINUX_TIMER_H_ */
