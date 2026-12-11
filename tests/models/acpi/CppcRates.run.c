/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The rates of a processor whose performance level the kernel sets
 * through ACPI CPPC (cppc_level_to_khz, cppc_khz_to_level and
 * cppc_rates in sys/dev/acpi/acpi_cppc.c, copied here).
 *
 * Checked by running, not by a model checker: CBMC does not decide
 * the 64-bit divisions by a symbolic divisor in reasonable time, at
 * any width tried (bit-blasting, z3).  So: every set of levels with a
 * highest level up to 64, for a range of nominal frequencies chosen
 * to hit the rounding cases, and then random levels and frequencies
 * at full width.
 *
 * For each, what the driver accepts (cppc_start):
 * - at least one rate and no more than the list holds;
 * - ascending, none twice;
 * - the first is the lowest level's rate, the last the highest's,
 *   and the nominal level's is among them;
 * - for each rate, the level asked for (cppc_set_cpu: the level of
 *   the rate, rounding up, kept between lowest and highest) is a
 *   level the processor has and runs at exactly that rate.
 *
 * run-models compiles and runs it: "ok"; with -DNO_BARRIER the list
 * repeats a rate where two levels come to the same kHz, and it fails.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef unsigned int u_int;
typedef _Bool bool;
#define	MIN(a, b)	((a) < (b) ? (a) : (b))
#define	MAX(a, b)	((a) > (b) ? (a) : (b))
#define	howmany(x, y)	(((x) + ((y) - 1)) / (y))

#define	CPPC_STEPS	16
#define	CPPC_NRATES	(CPPC_STEPS + 3)

static u_int
cppc_level_to_khz(u_int nominal_khz, uint32_t nominal, uint32_t level)
{

	return (u_int)((uint64_t)level * nominal_khz / nominal);
}

static uint32_t
cppc_khz_to_level(u_int nominal_khz, uint32_t nominal, u_int khz, bool up)
{
	const uint64_t n = (uint64_t)khz * nominal;

	return (uint32_t)(up ? howmany(n, nominal_khz) : n / nominal_khz);
}

static u_int
cppc_rates(u_int nominal_khz, uint32_t nominal, uint32_t lowest,
    uint32_t nonlinear, uint32_t highest, u_int *rates)
{
	const uint32_t span = highest - nonlinear;
	const u_int steps = MIN(span, CPPC_STEPS);
	uint32_t levels[CPPC_NRATES];
	u_int i, j, khz, nl = 0, n = 0;

	levels[nl++] = lowest;
	for (i = 0; i <= steps; i++)
		levels[nl++] = nonlinear + (steps == 0 ? 0 :
		    (uint32_t)((uint64_t)span * i / steps));
	/* The nominal level in its place among them.  */
	for (j = nl; j > 0 && levels[j - 1] > nominal; j--)
		levels[j] = levels[j - 1];
	levels[j] = nominal;
	nl++;

	for (i = 0; i < nl; i++) {
		khz = cppc_level_to_khz(nominal_khz, nominal, levels[i]);
#ifndef NO_BARRIER
		if (n == 0 || khz > rates[n - 1])
#endif
			rates[n++] = khz;
	}
	return n;
}

static unsigned long ncases;

static void
fail(const char *what, u_int nk, uint32_t lo, uint32_t nl, uint32_t nom,
    uint32_t hi)
{

	printf("FAILED: %s (nominal_khz %u, levels %u %u %u %u)\n", what, nk,
	    lo, nl, nom, hi);
	exit(1);
}

static void
check(u_int nk, uint32_t lo, uint32_t nl, uint32_t nom, uint32_t hi)
{
	u_int rates[CPPC_NRATES + 1], n, i, knom;
	uint32_t level;
	bool has_nominal = 0;

	/* What cppc_start lets through.  */
	if (lo == 0 || lo > nom || nom > hi || hi > UINT32_MAX / 2 ||
	    nl < lo || nl > hi || nk == 0 || nk == UINT32_MAX ||
	    (uint64_t)hi * nk / nom > UINT32_MAX)
		return;
	ncases++;
	n = cppc_rates(nk, nom, lo, nl, hi, rates);
	if (n < 1 || n > CPPC_NRATES)
		fail("as many as the list holds", nk, lo, nl, nom, hi);
	if (rates[0] != cppc_level_to_khz(nk, nom, lo))
		fail("the first is the lowest level's", nk, lo, nl, nom, hi);
	if (rates[n - 1] != cppc_level_to_khz(nk, nom, hi))
		fail("the last is the highest level's", nk, lo, nl, nom, hi);
	knom = cppc_level_to_khz(nk, nom, nom);
	for (i = 0; i < n; i++) {
		if (i > 0 && rates[i - 1] >= rates[i])
			fail("ascending, none twice", nk, lo, nl, nom, hi);
		if (rates[i] == knom)
			has_nominal = 1;
		/* cppc_set_cpu */
		level = cppc_khz_to_level(nk, nom, rates[i], 1);
		level = MAX(lo, MIN(hi, level));
		if (cppc_level_to_khz(nk, nom, level) != rates[i])
			fail("the level asked for runs at the rate", nk, lo,
			    nl, nom, hi);
	}
	if (!has_nominal)
		fail("the nominal level's rate is there", nk, lo, nl, nom, hi);
}

int
main(void)
{
	static const u_int nks[] = { 1, 2, 3, 7, 10, 63, 64, 65, 99, 100,
	    101, 999, 1000, 1001, 4095, 4096, 4097, 99999, 100000, 1000000,
	    2800000, 4401000, 5000000, 16777215, 16777216, 1073741824,
	    2147483647, 2147483648U, 4294967294U };
	uint32_t lo, nl, nom, hi;
	u_int k, i;

	for (k = 0; k < sizeof(nks) / sizeof(nks[0]); k++)
		for (hi = 1; hi <= 64; hi++)
			for (nom = 1; nom <= hi; nom++)
				for (lo = 1; lo <= nom; lo++)
					for (nl = lo; nl <= hi; nl++)
						check(nks[k], lo, nl, nom, hi);

	srandom(1);
	for (i = 0; i < 20000000; i++) {
		const unsigned bits = 1 + random() % 31;
		const uint32_t mask = bits >= 31 ? UINT32_MAX / 2 :
		    (1U << bits) - 1;
		uint32_t v[4];
		u_int j;

		for (j = 0; j < 4; j++)
			v[j] = 1 + ((uint32_t)random() & mask);
		/* sorted: lowest, then the other three in order */
		for (j = 1; j < 4; j++) {
			uint32_t t = v[j];
			u_int m = j;

			while (m > 0 && v[m - 1] > t) {
				v[m] = v[m - 1];
				m--;
			}
			v[m] = t;
		}
		k = random() % 3;
		check(1 + ((u_int)random() | ((u_int)random() << 16)) %
		    (k == 0 ? 10000 : k == 1 ? 10000000 : UINT32_MAX - 1),
		    v[0], random() % 2 ? v[1] : v[2], random() % 2 ? v[1] : v[2],
		    v[3]);
	}
	printf("ok, %lu cases\n", ncases);
	return 0;
}
