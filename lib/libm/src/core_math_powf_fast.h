/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * powf, for almost all arguments: x^y = 2^(y * log2(x)) in plain double
 * arithmetic, which knows the result to more than 2^-42 of itself.  Unless
 * that leaves open how it rounds to float, in any rounding mode, the
 * conversion does the rest.  Otherwise (about one time in 16000), and for
 * everything special, CORE-MATH's powf answers, whose source follows this
 * file (-include in the Makefile), renamed.  So the results are its own,
 * correctly rounded.
 *
 * This needs no fused multiply-add: the products that have to be exact
 * are, a float times a number of 10 bits.
 */

#include <stdint.h>

/* 1/c, to 9 bits, and log2(c), for 128 intervals around c. */
static const struct { double inv, log2; } cm_powf_log[128] = {
	{ 0x1.6cp+0, -0x1.03fda8b97997fp-1 },
	{ 0x1.6ap+0, -0x1.ffd799a83ff9bp-2 },
	{ 0x1.68p+0, -0x1.f7a8568cb06cfp-2 },
	{ 0x1.66p+0, -0x1.ef6d67328e22p-2 },
	{ 0x1.64p+0, -0x1.e726aa1e754d2p-2 },
	{ 0x1.62p+0, -0x1.ded3fd442364cp-2 },
	{ 0x1.608p+0, -0x1.d88e11777b149p-2 },
	{ 0x1.5e8p+0, -0x1.d0262d554051cp-2 },
	{ 0x1.5c8p+0, -0x1.c7b1f8c4f51a4p-2 },
	{ 0x1.5bp+0, -0x1.c152a6c24cae6p-2 },
	{ 0x1.59p+0, -0x1.b8c88dbf8867ap-2 },
	{ 0x1.57p+0, -0x1.b031befe06434p-2 },
	{ 0x1.558p+0, -0x1.a9b835c98c70ap-2 },
	{ 0x1.538p+0, -0x1.a10acd0095ab4p-2 },
	{ 0x1.52p+0, -0x1.9a802391e232fp-2 },
	{ 0x1.5p+0, -0x1.91bba891f1709p-2 },
	{ 0x1.4e8p+0, -0x1.8b1f835e0b642p-2 },
	{ 0x1.4c8p+0, -0x1.82437a2ee70f7p-2 },
	{ 0x1.4bp+0, -0x1.7b957ac51aac4p-2 },
	{ 0x1.498p+0, -0x1.74dfb70a66388p-2 },
	{ 0x1.478p+0, -0x1.6be12866f820dp-2 },
	{ 0x1.46p+0, -0x1.6518fe4677ba7p-2 },
	{ 0x1.448p+0, -0x1.5e48d25f62ab9p-2 },
	{ 0x1.43p+0, -0x1.577091b3378cbp-2 },
	{ 0x1.418p+0, -0x1.509028ff8e0a2p-2 },
	{ 0x1.3f8p+0, -0x1.475820e3a4251p-2 },
	{ 0x1.3ep+0, -0x1.406463b1b0449p-2 },
	{ 0x1.3c8p+0, -0x1.39683c4a9ce9ap-2 },
	{ 0x1.3bp+0, -0x1.32639636b2836p-2 },
	{ 0x1.398p+0, -0x1.2b565cb3313b6p-2 },
	{ 0x1.38p+0, -0x1.24407ab0e073ap-2 },
	{ 0x1.368p+0, -0x1.1d21dad295632p-2 },
	{ 0x1.35p+0, -0x1.15fa676bb08ffp-2 },
	{ 0x1.338p+0, -0x1.0eca0a7e91e0bp-2 },
	{ 0x1.32p+0, -0x1.0790adbb03009p-2 },
	{ 0x1.31p+0, -0x1.02baba24d0664p-2 },
	{ 0x1.2f8p+0, -0x1.f6e456567fe55p-3 },
	{ 0x1.2ep+0, -0x1.e840be74e6a4dp-3 },
	{ 0x1.2c8p+0, -0x1.d98a7d8a605a7p-3 },
	{ 0x1.2b8p+0, -0x1.cfb1321b8c4p-3 },
	{ 0x1.2ap+0, -0x1.c0db6cdd94deep-3 },
	{ 0x1.288p+0, -0x1.b1f27d7bd7a8p-3 },
	{ 0x1.27p+0, -0x1.a2f632320b86bp-3 },
	{ 0x1.26p+0, -0x1.98edd077e70dfp-3 },
	{ 0x1.248p+0, -0x1.89d0d0ab430cdp-3 },
	{ 0x1.238p+0, -0x1.7fb27199df16dp-3 },
	{ 0x1.22p+0, -0x1.70742d4ef027fp-3 },
	{ 0x1.208p+0, -0x1.6121ac74813cfp-3 },
	{ 0x1.1f8p+0, -0x1.56df5328d58c5p-3 },
	{ 0x1.1ep+0, -0x1.476a9f983f74dp-3 },
	{ 0x1.1dp+0, -0x1.3d1146d9a8a64p-3 },
	{ 0x1.1b8p+0, -0x1.2d79c6937efddp-3 },
	{ 0x1.1a8p+0, -0x1.2309065d29791p-3 },
	{ 0x1.198p+0, -0x1.188ecbd1d16bep-3 },
	{ 0x1.18p+0, -0x1.08c588cda79e4p-3 },
	{ 0x1.17p+0, -0x1.fc66a0f0b00a5p-4 },
	{ 0x1.158p+0, -0x1.dc8b7c49a1ddbp-4 },
	{ 0x1.148p+0, -0x1.c73632513bd4fp-4 },
	{ 0x1.138p+0, -0x1.b1cd1ecae66e7p-4 },
	{ 0x1.12p+0, -0x1.918a16e46335bp-4 },
	{ 0x1.11p+0, -0x1.7beee96b8a281p-4 },
	{ 0x1.1p+0, -0x1.663f6fac91316p-4 },
	{ 0x1.0fp+0, -0x1.507b836033bb7p-4 },
	{ 0x1.0d8p+0, -0x1.2faef55ccb372p-4 },
	{ 0x1.0c8p+0, -0x1.19b74069f5f0ap-4 },
	{ 0x1.0b8p+0, -0x1.03aa8f8dc854cp-4 },
	{ 0x1.0a8p+0, -0x1.db1175160f3bp-5 },
	{ 0x1.098p+0, -0x1.aea3316095f72p-5 },
	{ 0x1.088p+0, -0x1.820a01ac754cbp-5 },
	{ 0x1.07p+0, -0x1.3ed3094685a26p-5 },
	{ 0x1.06p+0, -0x1.11cd1d5133413p-5 },
	{ 0x1.05p+0, -0x1.c9363ba850f86p-6 },
	{ 0x1.04p+0, -0x1.6e79685c2d22ap-6 },
	{ 0x1.03p+0, -0x1.1363117a97b0cp-6 },
	{ 0x1.02p+0, -0x1.6fe50b6ef0851p-7 },
	{ 0x1.01p+0, -0x1.709c46d7aac77p-8 },
	{ 0x1p+0, 0x0p+0 },
	{ 0x1.fcp-1, 0x1.72c7ba20f7327p-7 },
	{ 0x1.f8p-1, 0x1.743ee861f3556p-6 },
	{ 0x1.f4p-1, 0x1.184b8e4c56af8p-5 },
	{ 0x1.fp-1, 0x1.77394c9d958d5p-5 },
	{ 0x1.edp-1, 0x1.beec9151aac2ep-5 },
	{ 0x1.e9p-1, 0x1.0f9a634663addp-4 },
	{ 0x1.e5p-1, 0x1.4023b7b26ac9ep-4 },
	{ 0x1.e2p-1, 0x1.64ce26c067157p-4 },
	{ 0x1.dep-1, 0x1.960caf9abb7cap-4 },
	{ 0x1.dbp-1, 0x1.bb4102f925394p-4 },
	{ 0x1.d7p-1, 0x1.ed3a1d4cdbebbp-4 },
	{ 0x1.d4p-1, 0x1.097e38ce60649p-3 },
	{ 0x1.d1p-1, 0x1.1c7e77dde33dcp-3 },
	{ 0x1.cep-1, 0x1.2f9e32d5bfdd1p-3 },
	{ 0x1.cap-1, 0x1.494f863b8df35p-3 },
	{ 0x1.c7p-1, 0x1.5cba53a0762edp-3 },
	{ 0x1.c4p-1, 0x1.7046031c79f85p-3 },
	{ 0x1.c1p-1, 0x1.83f304cdc5aa7p-3 },
	{ 0x1.bep-1, 0x1.97c1cb13c7ec1p-3 },
	{ 0x1.bbp-1, 0x1.abb2ca9ec7472p-3 },
	{ 0x1.b8p-1, 0x1.bfc67a7fff4ccp-3 },
	{ 0x1.b5p-1, 0x1.d3fd543a4ad5cp-3 },
	{ 0x1.b2p-1, 0x1.e857d3d361368p-3 },
	{ 0x1.afp-1, 0x1.fcd677e5ac81dp-3 },
	{ 0x1.acp-1, 0x1.08bce0d95fa38p-2 },
	{ 0x1.aap-1, 0x1.0fa848044b351p-2 },
	{ 0x1.a7p-1, 0x1.1a190a5d674ap-2 },
	{ 0x1.a4p-1, 0x1.249cd2b13cd6cp-2 },
	{ 0x1.a1p-1, 0x1.2f33e6d2120f2p-2 },
	{ 0x1.9fp-1, 0x1.364e2511cc821p-2 },
	{ 0x1.9cp-1, 0x1.4106017c3eca3p-2 },
	{ 0x1.9ap-1, 0x1.48365e695d797p-2 },
	{ 0x1.97p-1, 0x1.530fd08f29fa7p-2 },
	{ 0x1.95p-1, 0x1.5a56d7a370dedp-2 },
	{ 0x1.92p-1, 0x1.6552b49986277p-2 },
	{ 0x1.9p-1, 0x1.6cb0f6865c8eap-2 },
	{ 0x1.8dp-1, 0x1.77d01b66fbd37p-2 },
	{ 0x1.8bp-1, 0x1.7f462e58e1688p-2 },
	{ 0x1.88p-1, 0x1.8a8980abfbd32p-2 },
	{ 0x1.86p-1, 0x1.921800924dd3bp-2 },
	{ 0x1.84p-1, 0x1.99b072a96c6b2p-2 },
	{ 0x1.82p-1, 0x1.a152f142981b4p-2 },
	{ 0x1.7fp-1, 0x1.acd9c130dd53fp-2 },
	{ 0x1.7dp-1, 0x1.b495d4e9185f7p-2 },
	{ 0x1.7bp-1, 0x1.bc5c5489254ccp-2 },
	{ 0x1.79p-1, 0x1.c42d5c4c688b4p-2 },
	{ 0x1.76p-1, 0x1.cffae611ad12bp-2 },
	{ 0x1.74p-1, 0x1.d7e6c0abc3579p-2 },
	{ 0x1.72p-1, 0x1.dfdd89d586e2bp-2 },
	{ 0x1.7p-1, 0x1.e7df5fe538ab3p-2 },
	{ 0x1.6ep-1, 0x1.efec61b011f85p-2 },
};

/* 2^(i/32) */
static const double cm_powf_exp2[32] = {
	0x1p+0, 0x1.059b0d3158574p+0,
	0x1.0b5586cf9890fp+0, 0x1.11301d0125b51p+0,
	0x1.172b83c7d517bp+0, 0x1.1d4873168b9aap+0,
	0x1.2387a6e756238p+0, 0x1.29e9df51fdee1p+0,
	0x1.306fe0a31b715p+0, 0x1.371a7373aa9cbp+0,
	0x1.3dea64c123422p+0, 0x1.44e086061892dp+0,
	0x1.4bfdad5362a27p+0, 0x1.5342b569d4f82p+0,
	0x1.5ab07dd485429p+0, 0x1.6247eb03a5585p+0,
	0x1.6a09e667f3bcdp+0, 0x1.71f75e8ec5f74p+0,
	0x1.7a11473eb0187p+0, 0x1.82589994cce13p+0,
	0x1.8ace5422aa0dbp+0, 0x1.93737b0cdc5e5p+0,
	0x1.9c49182a3f09p+0, 0x1.a5503b23e255dp+0,
	0x1.ae89f995ad3adp+0, 0x1.b7f76f2fb5e47p+0,
	0x1.c199bdd85529cp+0, 0x1.cb720dcef9069p+0,
	0x1.d5818dcfba487p+0, 0x1.dfc97337b9b5fp+0,
	0x1.ea4afa2a490dap+0, 0x1.f50765b6e454p+0,
};

static float cm_powf_full(float, float) __noinline;
static int is_exact(float, float);

float
cr_powf(float x, float y)
{
	const union { float f; uint32_t u; } ux = { .f = x }, uy = { .f = y };

	/* x: positive, finite and normal; y: finite. */
	if (__predict_false(ux.u - 0x00800000 >= 0x7f000000 ||
	    (uy.u << 1) >= 0xff000000))
		return cm_powf_full(x, y);

	/*
	 * Where the result may be exact, nothing here may raise "inexact"
	 * before that is known; y has to be a small number of 32nds then.
	 * From y = 2 on x can't have more than 12 bits, for y < 0 it has to
	 * be a power of two.
	 */
	if ((uy.u << 16) == 0) {
		if (y == 2 && ux.u - 0x21800000 < 0x3c000000)
			return x * x;	/* 2^-60 <= x < 2^60 */
		if (y >= 2 ? (ux.u & 0x7ff) == 0 :
		    y < 0 ? (ux.u << 9) == 0 : is_exact(x, y))
			return cm_powf_full(x, y);
	}

	/*
	 * x = 2^e t, t from 0.70 to 1.40, and the interval around 1 has
	 * c = 1: no cancellation takes the logarithm's accuracy away.
	 */
	const uint32_t d = ux.u - 0x3f338000;
	const int e = (int32_t)d >> 23;
	const unsigned i = (d >> 16) & 127;
	const union { uint32_t u; float f; } t = { .u = ux.u - (d & 0xff800000) };

	/* |z| < 2^-7.7, exact.  log2(1 + z) = z / ln(2) - ... */
	const double z = (double)t.f * cm_powf_log[i].inv - 1;
	const double z2 = z * z;
	const double p = (0x1.71547652b82fep+0 + z * -0x1.71547652b82fep-1) +
	    z2 * ((0x1.ec709dc3a03fdp-2 + z * -0x1.71547652b82fep-2) +
	    z2 * ((0x1.2776c50ef9bfep-2 + z * -0x1.ec709dc3a03fdp-3) +
	    z2 * 0x1.a61762a7aded9p-3));
	const double r = y * ((e + cm_powf_log[i].log2) + z * p);

	/* The result is a normal float, or it's not for here. */
	if (__predict_false(__builtin_fabs(r) >= 126))
		return cm_powf_full(x, y);

	/*
	 * r = k/32 + f, |f| <= 1/32, half of that when rounding to nearest;
	 * 2^f = 1 + f ln(2) + ...
	 */
	const union { double f; uint64_t u; } k = { .f = r * 32 + 0x1.8p52 };
	const int32_t n = (int32_t)(uint32_t)k.u;
	const double f = (r - (k.f - 0x1.8p52) * 0x1p-5);
	const double f2 = f * f;
	const double q = f * ((0x1.62e42fefa39efp-1 + f * 0x1.ebfbdff82c58fp-3) +
	    f2 * ((0x1.c6b08d704a0cp-5 + f * 0x1.3b2ab6fba4e77p-7) +
	    f2 * (0x1.5d87fe78a6731p-10 + f * 0x1.430912f86c787p-13)));
	const double s = cm_powf_exp2[n & 31];
	union { double f; uint64_t u; } v = { .f = s + s * q };

	/*
	 * Floats, and the points halfway between them, are the doubles that
	 * end in 28 zero bits.  Within 2^13 units of one, about 2^-40, ask.
	 */
	if (__predict_false(((v.u + 0x2000) & 0xfffffff) < 0x4000))
		return cm_powf_full(x, y);
	v.u += (uint64_t)(int64_t)(n >> 5) << 52;
	return (float)v.f;
}

#undef	cr_powf
#define	cr_powf	cm_powf_full
