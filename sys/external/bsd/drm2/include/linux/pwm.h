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

#ifndef _INCLUDE_LINUX_PWM_H_
#define _INCLUDE_LINUX_PWM_H_

#include <sys/types.h>
#include <sys/errno.h>

#include <linux/err.h>
#include <linux/math64.h>

/*
 * The consumer side of Linux's PWM (pulse-width modulation) framework.
 * There are no PWM providers here, so pwm_get finds none (as on a Linux
 * system without the controller's driver), and what a consumer does
 * with a device is not reached.  The state arithmetic is real.
 */

struct device;

enum pwm_polarity {
	PWM_POLARITY_NORMAL,
	PWM_POLARITY_INVERSED,
};

struct pwm_state {
	uint64_t		period;		/* ns */
	uint64_t		duty_cycle;	/* ns */
	enum pwm_polarity	polarity;
	bool			enabled;
	bool			usage_power;
};

struct pwm_device {
	struct pwm_state	state;
};

static inline struct pwm_device *
pwm_get(struct device *dev, const char *con_id)
{
	return ERR_PTR(-ENODEV);
}

static inline void
pwm_put(struct pwm_device *pwm)
{
}

static inline void
pwm_get_state(const struct pwm_device *pwm, struct pwm_state *state)
{
	*state = pwm->state;
}

static inline bool
pwm_is_enabled(const struct pwm_device *pwm)
{
	return pwm->state.enabled;
}

/* No provider to apply it to.  */
static inline int
pwm_apply_might_sleep(struct pwm_device *pwm, const struct pwm_state *state)
{
	return -ENODEV;
}

/* The duty cycle as a part of scale, rounded to the nearest.  */
static inline unsigned int
pwm_get_relative_duty_cycle(const struct pwm_state *state, unsigned int scale)
{
	if (state->period == 0)
		return 0;
	return (state->duty_cycle * scale + state->period / 2) /
	    state->period;
}

static inline int
pwm_set_relative_duty_cycle(struct pwm_state *state, unsigned int duty_cycle,
    unsigned int scale)
{
	if (scale == 0 || duty_cycle > scale)
		return -EINVAL;
	state->duty_cycle = ((uint64_t)duty_cycle * state->period +
	    scale / 2) / scale;
	return 0;
}

#endif	/* _INCLUDE_LINUX_PWM_H_ */
