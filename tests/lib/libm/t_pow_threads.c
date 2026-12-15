/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pow, powf and powl must be usable from several threads at once: each
 * thread's results must equal the ones computed alone.  (The binary80
 * powl kept its working values in static variables shared by all
 * threads.)
 */

#include <atf-c.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>

#define	NTHREADS	8
#define	NVALUES		256
#define	ROUNDS		400

static long double xs[NVALUES], ys[NVALUES], want_l[NVALUES];
static double want_d[NVALUES];
static float want_f[NVALUES];
static pthread_barrier_t barrier;

static void
setup(void)
{
	uint64_t s = 0x9e3779b97f4a7c15ULL;

	for (int i = 0; i < NVALUES; i++) {
		s = s * 6364136223846793005ULL + 1442695040888963407ULL;
		xs[i] = 0.25L + (long double)(s >> 11) / 0x1p53L * 8;
		s = s * 6364136223846793005ULL + 1442695040888963407ULL;
		ys[i] = -40 + (long double)(s >> 11) / 0x1p53L * 80;
		want_l[i] = powl(xs[i], ys[i]);
		want_d[i] = pow((double)xs[i], (double)ys[i]);
		want_f[i] = powf((float)xs[i], (float)ys[i]);
	}
}

static void *
worker(void *arg)
{
	uintptr_t bad = 0;
	int off = (int)(uintptr_t)arg * 37;

	pthread_barrier_wait(&barrier);
	for (int r = 0; r < ROUNDS; r++) {
		for (int j = 0; j < NVALUES; j++) {
			int i = (j + off) % NVALUES;
			volatile long double l = powl(xs[i], ys[i]);
			volatile double d = pow((double)xs[i], (double)ys[i]);
			volatile float f = powf((float)xs[i], (float)ys[i]);
			if (l != want_l[i])	/* x > 0: never NaN */
				bad++;
			if (d != want_d[i] || f != want_f[i])
				bad++;
		}
	}
	return (void *)bad;
}

ATF_TC_WITHOUT_HEAD(concurrent);
ATF_TC_BODY(concurrent, tc)
{
	pthread_t t[NTHREADS];
	uintptr_t bad = 0;

	setup();
	ATF_REQUIRE(pthread_barrier_init(&barrier, NULL, NTHREADS) == 0);
	for (uintptr_t i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_create(&t[i], NULL, worker,
		    (void *)i) == 0);
	for (int i = 0; i < NTHREADS; i++) {
		void *r;

		ATF_REQUIRE(pthread_join(t[i], &r) == 0);
		bad += (uintptr_t)r;
	}
	ATF_CHECK_MSG(bad == 0, "%ju of %d results differ from the "
	    "single-threaded ones", (uintmax_t)bad,
	    NTHREADS * ROUNDS * NVALUES * 3);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, concurrent);
	return atf_no_error();
}
