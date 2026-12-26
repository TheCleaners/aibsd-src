/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * fmod(x, y) by integer division, for machines with 64-bit registers.
 *
 * With |x| = mx * 2^ex and |y| = my * 2^ey the result is
 * ((mx * 2^(ex - ey)) mod my) * 2^ey, which is exact.  A division takes as
 * many bits of ex - ey as are free above my; y's trailing zeros make more.
 *
 * Define FMOD, FTYPE, UTYPE, FRACBITS, EXPBITS, TOBITS and FROMBITS.
 */

FTYPE
FMOD(FTYPE x, FTYPE y)
{
	const uint64_t hidden = (uint64_t)1 << FRACBITS;
	const uint64_t inf = (uint64_t)((1 << EXPBITS) - 1) << FRACBITS;
	const uint64_t sign = (uint64_t)1 << (FRACBITS + EXPBITS);
	uint64_t mx, my, sx;
	UTYPE ux, uy;
	int d, ex, ey, n;

	TOBITS(ux, x);
	TOBITS(uy, y);
	sx = ux & sign;
	mx = ux & ~sign;
	my = uy & ~sign;

	if (__predict_false(my == 0 || mx >= inf || my > inf))
		return (x * y) / (x * y);
	if (mx < my)
		return x;

	ex = (int)(mx >> FRACBITS);
	ey = (int)(my >> FRACBITS);
	if (__predict_true(ey != 0)) {
		mx = (mx & (hidden - 1)) | hidden;
		my = (my & (hidden - 1)) | hidden;
	} else {
		/* A subnormal number has the exponent 1, and no hidden bit. */
		if (ex != 0)
			mx = (mx & (hidden - 1)) | hidden;
		else
			ex = 1;
		ey = 1;
	}

	d = ex - ey;
	if (__predict_true(d <= 63 - FRACBITS)) {
		mx = (mx << d) % my;
	} else {
		n = __builtin_ctzll(my);
		if (n > d)
			n = d;
		my >>= n;
		ey += n;
		d -= n;
		mx %= my;
		n = __builtin_clzll(my);
		for (; d > n; d -= n)
			mx = (mx << n) % my;
		mx = (mx << d) % my;
	}

	if (mx != 0) {
		n = __builtin_clzll(mx) - (63 - FRACBITS);
		if (__predict_true(n < ey))
			mx = (mx << n) + ((uint64_t)(ey - n - 1) << FRACBITS);
		else
			mx <<= ey - 1;
	}
	FROMBITS(x, (UTYPE)(mx | sx));
	return x;
}
