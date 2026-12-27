/*	$NetBSD: linux_hrtimer.c,v 1.3 2021/12/19 11:55:47 riastradh Exp $	*/

/*-
 * Copyright (c) 2021 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_hrtimer.c,v 1.3 2021/12/19 11:55:47 riastradh Exp $");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/callout.h>
#include <sys/kernel.h>

#include <linux/hrtimer.h>
#include <linux/ktime.h>

static void hrtimer_fire(void *);

void
hrtimer_init(struct hrtimer *hrt, clockid_t clkid, enum hrtimer_mode mode)
{

	KASSERTMSG(clkid == CLOCK_MONOTONIC, "clkid %d", clkid);

	callout_init(&hrt->hrt_ch, CALLOUT_MPSAFE);
	callout_setfunc(&hrt->hrt_ch, hrtimer_fire, hrt);
	hrt->hrt_mode = mode;
	hrt->hrt_armed = false;
}

/*
 * node.expires is absolute (CLOCK_MONOTONIC), as on Linux: callers read
 * it (DRM's vblank timer timestamps vblanks with it) and hrtimer_forward
 * advances it.  Schedule the callout for the ticks left until then, at
 * least one.
 */
static void
_hrtimer_schedule(struct hrtimer *hrt)
{
	const int64_t left = ktime_to_ns(ktime_sub(hrt->node.expires,
		ktime_get()));
	const int64_t tick_ns = 1000000000 / hz;
	int ticks;

	if (left <= 0)
		ticks = 1;
	else if (left / tick_ns >= INT_MAX)
		ticks = INT_MAX;
	else
		ticks = MAX(1, (int)howmany(left, tick_ns));
	atomic_store_relaxed(&hrt->hrt_armed, true);
	callout_schedule(&hrt->hrt_ch, ticks);
}

static void
hrtimer_fire(void *cookie)
{
	struct hrtimer *hrt = cookie;

	atomic_store_relaxed(&hrt->hrt_armed, false);
	switch ((*hrt->function)(hrt)) {
	case HRTIMER_RESTART:
		_hrtimer_schedule(hrt);
		break;
	case HRTIMER_NORESTART:
		break;
	}

	callout_ack(&hrt->hrt_ch);
}

void
hrtimer_set_expires(struct hrtimer *hrt, ktime_t expires)
{

	hrt->node.expires = expires;
}

void
hrtimer_add_expires_ns(struct hrtimer *hrt, uint64_t ns)
{

	hrt->node.expires = ktime_add_ns(hrt->node.expires, ns);
}

void
hrtimer_start(struct hrtimer *hrt, ktime_t expires, enum hrtimer_mode mode)
{

	hrtimer_start_range_ns(hrt, expires, 0, mode);
}

void
hrtimer_start_range_ns(struct hrtimer *hrt, ktime_t expires, uint64_t range_ns,
    enum hrtimer_mode mode)
{

	/* Relative modes count from now; the expiry is kept absolute.  */
	if (mode == HRTIMER_MODE_ABS)
		hrt->node.expires = expires;
	else
		hrt->node.expires = ktime_add(ktime_get(), expires);
	(void)range_ns;
	hrt->hrt_mode = mode;
	_hrtimer_schedule(hrt);
}

/*
 * hrtimer_try_to_cancel(hrt)
 *
 *	Cancel hrt without waiting: 1 if it was pending and is now
 *	stopped, 0 if it was not, -1 if its callback is running.
 */
int
hrtimer_try_to_cancel(struct hrtimer *hrt)
{
	const bool pending = callout_pending(&hrt->hrt_ch);

	/*
	 * callout_stop does not tell a timer that was pending from an
	 * idle one, only one that has fired.  hrt_armed: the callback
	 * armed it again after we looked.
	 */
	if (!callout_stop(&hrt->hrt_ch) &&
	    (pending || atomic_load_relaxed(&hrt->hrt_armed))) {
		atomic_store_relaxed(&hrt->hrt_armed, false);
		return 1;
	}
	return callout_invoking(&hrt->hrt_ch) ? -1 : 0;
}

/*
 * hrtimer_cancel(hrt)
 *
 *	Cancel hrt, and wait for its callback if that is running: 1 if
 *	an expiry was pending -- also one the callback had just armed --
 *	and will not happen now, else 0.  Callers do the callback's work
 *	themselves on 1 (i915's forcewake), so a callback that has run
 *	must not count.
 */
int
hrtimer_cancel(struct hrtimer *hrt)
{
	int stopped = hrtimer_try_to_cancel(hrt) > 0;

	(void)callout_halt(&hrt->hrt_ch, NULL);
	if (atomic_load_relaxed(&hrt->hrt_armed))
		stopped = 1;
	atomic_store_relaxed(&hrt->hrt_armed, false);
	return stopped;
}

bool
hrtimer_active(struct hrtimer *hrt)
{

	/*
	 * If the callout has been scheduled, but has not yet fired,
	 * then it is pending.
	 *
	 * If the callout has fired, but has not yet reached
	 * callout_ack, then it is invoking.
	 */
	return callout_pending(&hrt->hrt_ch) || callout_invoking(&hrt->hrt_ch);
}

uint64_t
hrtimer_forward(struct hrtimer *hrt, ktime_t now, ktime_t period)
{
	const int64_t now_ns = ktime_to_ns(now);
	const int64_t period_ns = ktime_to_ns(period);
	int64_t expires_ns = ktime_to_ns(hrt->node.expires);
	uint64_t n;

	KASSERT(!callout_pending(&hrt->hrt_ch));
	KASSERT(period_ns > 0);

	/* Not expired yet: no overruns.  */
	if (now_ns < expires_ns)
		return 0;

	/*
	 * Advance past now by whole periods, as Linux does; the number
	 * of periods is the overrun count.
	 */
	n = (uint64_t)(now_ns - expires_ns) / period_ns + 1;
	expires_ns += (int64_t)n * period_ns;
	hrt->node.expires = ns_to_ktime(expires_ns);
	return n;
}

uint64_t
hrtimer_forward_now(struct hrtimer *hrt, ktime_t period)
{

	return hrtimer_forward(hrt, ktime_get(), period);
}
