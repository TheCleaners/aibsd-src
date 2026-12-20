/* $NetBSD: t_random.c,v 1.3 2012/03/29 08:56:06 jruoho Exp $ */

/*-
 * Copyright (c) 2012 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jukka Ruohonen.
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
__RCSID("$NetBSD: t_random.c,v 1.3 2012/03/29 08:56:06 jruoho Exp $");

#include <atf-c.h>
#include <stdio.h>
#include <stdlib.h>

/*
 * TODO: Add some general RNG tests (cf. the famous "diehard" tests?).
 */

ATF_TC(random_same);
ATF_TC_HEAD(random_same, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Test that random(3) does not always return the same "
	    "value when the seed is initialized to zero");
}

#define MAX_ITER 10

ATF_TC_BODY(random_same, tc)
{
	long buf[MAX_ITER];
	size_t i, j;

	/*
	 * See CVE-2012-1577.
	 */
	srandom(0);

	for (i = 0; i < __arraycount(buf); i++) {

		buf[i] = random();

		for (j = 0; j < i; j++) {

			(void)fprintf(stderr, "i = %zu, j = %zu: "
			    "%ld vs. %ld\n", i, j, buf[i], buf[j]);

			ATF_CHECK(buf[i] != buf[j]);
		}
	}
}

/*
 * rand(3): XSI asks for a period of at least 2^32.  A generator whose
 * result is the low bits of a power-of-two linear congruential state
 * repeats bit k of its results every 2^(k+1) calls (bit 0 alternates),
 * and the whole result every 2^31 calls.  No bit of the first eight
 * may repeat with that short a period.
 */
ATF_TC(rand_low_bits);
ATF_TC_HEAD(rand_low_bits, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "rand(3)'s low bits do not repeat with a short period");
}

#define	RAND_N	4096

ATF_TC_BODY(rand_low_bits, tc)
{
	static int v[RAND_N];
	size_t i, k, p;

	srand(1);
	for (i = 0; i < RAND_N; i++) {
		v[i] = rand();
		ATF_REQUIRE(v[i] >= 0 && v[i] <= RAND_MAX);
	}
	for (k = 0; k < 8; k++) {
		p = (size_t)2 << k;
		for (i = p; i < RAND_N; i++)
			if (((v[i] >> k) & 1) != ((v[i - p] >> k) & 1))
				break;
		ATF_CHECK_MSG(i < RAND_N,
		    "bit %zu of rand() repeats every %zu calls", k, p);
	}
}

ATF_TC(rand_seed);
ATF_TC_HEAD(rand_seed, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "srand(3) with the same seed gives the same sequence, "
	    "and no seed is the default but 1");
}

ATF_TC_BODY(rand_seed, tc)
{
	int a[16], b[16];
	size_t i;

	for (i = 0; i < __arraycount(a); i++)
		a[i] = rand();		/* no srand yet: seed 1 */
	srand(1);
	for (i = 0; i < __arraycount(b); i++)
		b[i] = rand();
	for (i = 0; i < __arraycount(a); i++)
		ATF_CHECK_EQ(a[i], b[i]);
	srand(2);
	for (i = 0; i < __arraycount(b); i++)
		if (rand() != a[i])
			break;
	ATF_CHECK(i < __arraycount(b));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, random_same);
	ATF_TP_ADD_TC(tp, rand_low_bits);
	ATF_TP_ADD_TC(tp, rand_seed);

	return atf_no_error();
}
