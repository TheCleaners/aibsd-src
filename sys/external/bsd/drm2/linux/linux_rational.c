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

/*
 * rational_best_approximation(n, d, max_n, max_d, &bn, &bd): the
 * fraction bn/bd closest to n/d with bn <= max_n and bd <= max_d,
 * found by the continued-fraction expansion of n/d.  The expansion's
 * convergents are the best approximations; when the next one is past
 * a limit, the semiconvergent nearest that limit is taken if it is
 * closer than the last convergent (when its multiplier t is more than
 * half the partial quotient a; at exactly half it is not taken).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>

#include <linux/rational.h>

void
linux_rational_best_approximation(unsigned long n, unsigned long d,
    unsigned long max_n, unsigned long max_d,
    unsigned long *best_n, unsigned long *best_d)
{
	/* Convergents p0/q0 (the one before) and p1/q1 (the last).  */
	unsigned long p0 = 0, q0 = 1, p1 = 1, q1 = 0;

	while (d != 0) {
		const unsigned long a = n / d, r = n % d;
		unsigned long t = ULONG_MAX;

		/* The largest multiplier the limits allow.  */
		if (p1 != 0)
			t = MIN(t, (max_n - p0) / p1);
		if (q1 != 0)
			t = MIN(t, (max_d - q0) / q1);
		if (a > t) {
			if (t > a / 2 ||
			    (q1 == 0 && t > 0)) {	/* no convergent yet */
				p1 = p0 + t * p1;
				q1 = q0 + t * q1;
			}
			break;
		}

		const unsigned long p2 = p0 + a * p1, q2 = q0 + a * q1;
		p0 = p1; q0 = q1;
		p1 = p2; q1 = q2;
		n = d; d = r;
	}

	if (q1 == 0) {		/* n/d beyond max_n, or d was 0 */
		p1 = max_n;
		q1 = 1;
	}
	*best_n = p1;
	*best_d = q1;
}
