/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */
/*
 * The clock ceiling of a set of CPUs from their temperature.
 *
 * Heat of a higher clock is there within some 20 ms, before anybody can look
 * and lower it again.  So the ceiling is what a forecast allows, not what
 * the last reading allows: a load that holds the CPU T degrees above its
 * coolest state at clock f holds it T * (g/f)^3 above it at clock g.  The
 * real exponent is nearer 2.5; 3 errs to the cool side and stops mattering
 * as g nears f.  "heat" is that load, as degrees above cool at 1 GHz.
 *
 * The forecast is for the hottest load of the last minutes, and never for
 * less than a share of the hottest one ever seen, because a hot load may
 * start at any moment.
 */
#ifndef _KERN_CPUFREQ_HEAT_H_
#define _KERN_CPUFREQ_HEAT_H_
#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif
#define	THERM_LOOKS	3		/* that agree make a load known */
struct therm {
	/* what the machine is; mK and kHz */
	uint32_t	t_target;	/* to stay below */
	uint32_t	t_hard;		/* at once back to t_safe */
	uint32_t	t_safe;		/* the firmware's ceiling, or lowest */
	uint32_t	t_top;		/* highest clock */
	uint32_t	t_step;		/* of the ceiling */
	/* learned */
	uint32_t	t_cool;		/* coolest reading */
	uint32_t	t_heat;		/* hottest load lately, mK at 1 GHz */
	uint32_t	t_worst;	/* hottest load ever */
	/* state */
	uint32_t	t_ceil;		/* now */
	uint32_t	t_age;		/* ms since the last change */
	uint32_t	t_prev;		/* last reading */
	uint32_t	t_last[THERM_LOOKS]; /* heat at the last looks */
};
#define	THERM_UP_MS	200		/* between two steps up */
#define	THERM_FADE_MS	120000		/* t_heat halves in this time */
#define	THERM_FLOOR	60		/* % of t_worst that t_heat keeps */
#ifdef THERM_TUNE
#undef THERM_UP_MS
#undef THERM_FADE_MS
#undef THERM_FLOOR
extern uint32_t THERM_UP_MS, THERM_FADE_MS, THERM_FLOOR;
#endif
/* (f / 1 GHz)^3 in 1/1024 */
static inline uint64_t
therm_cube(uint32_t khz)
{
	const uint64_t m = khz / 1000;
	return m * m * m / 976563;
}
/* What this load brings at that clock, mK. */
static inline uint64_t
therm_forecast(const struct therm *t, uint32_t heat, uint32_t khz)
{
	return t->t_cool + (uint64_t)heat * therm_cube(khz) / 1024;
}
static inline void
therm_start(struct therm *t, uint32_t now)
{
	t->t_cool = t->t_prev = now;
	t->t_heat = t->t_worst = 0;
	for (unsigned i = 0; i < THERM_LOOKS; i++)
		t->t_last[i] = 0;
	t->t_ceil = t->t_safe;
	t->t_age = 0;
}
/*
 * One look: temperature (mK), mean clock since the last look (kHz), and the
 * time since then.  Gives the new ceiling.
 */
static inline uint32_t
therm_step(struct therm *t, uint32_t temp, uint32_t khz, uint32_t ms)
{
	uint32_t heat = 0, known, best, f;
	uint64_t c;
	unsigned i;

	if (temp < t->t_cool)
		t->t_cool = temp;
	c = therm_cube(khz);
	/*
	 * A CPU that cools down after a load says nothing about its present
	 * one, and at low clocks small errors weigh much.  When a load starts
	 * or ends, temperature and clock are not of the same moment: what the
	 * last looks agree on is the load.
	 *
	 * And well below the lowest ceiling the warmth is mostly of the past
	 * or of the neighbours: a nearly idle CPU next to a load that has just
	 * ended would count as the hottest one ever.
	 */
	if (c >= 1024 && temp + 1500 >= t->t_prev &&
	    khz >= t->t_safe / 4 * 3)
		heat = (uint64_t)(temp - t->t_cool) * 1024 / c;
	t->t_prev = temp;
	known = heat;
	for (i = THERM_LOOKS - 1; i > 0; i--) {
		t->t_last[i] = t->t_last[i - 1];
		if (t->t_last[i] < known)
			known = t->t_last[i];
	}
	t->t_last[0] = heat;

	t->t_heat -= (uint64_t)t->t_heat * ms * 7 / (THERM_FADE_MS * 10);
	if (known > t->t_worst)
		t->t_worst = known;
	if (known > t->t_heat)
		t->t_heat = known;
	/* Too warm already: no time to be sure. */
	if (temp >= t->t_target && heat > t->t_heat)
		t->t_heat = heat;
	if (t->t_heat < (uint64_t)t->t_worst * THERM_FLOOR / 100)
		t->t_heat = (uint64_t)t->t_worst * THERM_FLOOR / 100;

	t->t_age += ms;
	if (temp >= t->t_hard) {
		t->t_age = 0;
		return t->t_ceil = t->t_safe;
	}
	for (best = t->t_safe, f = t->t_safe; f <= t->t_top; f += t->t_step)
		if (therm_forecast(t, t->t_heat, f) <= t->t_target)
			best = f;
	if (best < t->t_ceil) {
		t->t_ceil = best;
		t->t_age = 0;
	} else if (best > t->t_ceil && t->t_age >= THERM_UP_MS &&
	    temp < t->t_target) {
		t->t_ceil += t->t_step;
		t->t_age = 0;
	}
	return t->t_ceil;
}
#endif
