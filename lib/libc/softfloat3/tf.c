/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The binary128 operations compilers call (libgcc's names and calling
 * conventions: __addtf3 and the rest), on Berkeley SoftFloat 3
 * (external/bsd/softfloat3).  Each follows the caller's rounding mode
 * and raises the IEEE exceptions in the floating-point unit, as
 * hardware arithmetic would: the mode comes from the FPU (see enter()), the
 * flags SoftFloat collects are raised by real floating-point operations
 * afterwards, so that enabled traps fire too.  Tininess is detected as
 * the architecture does (SoftFloat's specialization: before rounding
 * on AArch64, after on x86).
 *
 * For binary128 long double (aarch64) and __float128 (x86_64, which
 * also converts to and from the x87 80-bit format, binary16 and
 * bfloat16).  compiler-rt's versions round to nearest only in
 * multiplication, division and narrowing and raise no exceptions but
 * inexact.
 *
 * Each helper is compiled on its own (TF_<name>, from the generated
 * tf_<name>.c), one object per helper, so that a static link mixes
 * libgcc's and libc's helpers without a duplicate definition.
 */

#include <sys/cdefs.h>

#include <float.h>
#include <stdint.h>
#include <string.h>

#include "fp_mode.h"

#pragma GCC visibility push(hidden)
#include "platform.h"
#include "internals.h"
#include "specialize.h"
#include "softfloat.h"
#pragma GCC visibility pop

#if __LDBL_MANT_DIG__ == 113
typedef long double tf_t;
#elif defined(__SIZEOF_FLOAT128__)
typedef __float128 tf_t;
#define	HAVE_X87_HALF_BF16
#else
#error "no binary128 type"
#endif

typedef __int128 ti_t;
typedef unsigned __int128 tu_t;

/* The binary128 functions, as the compiler declares them. */
tf_t	__addtf3(tf_t, tf_t);
tf_t	__subtf3(tf_t, tf_t);
tf_t	__multf3(tf_t, tf_t);
tf_t	__divtf3(tf_t, tf_t);
int	__eqtf2(tf_t, tf_t);
int	__netf2(tf_t, tf_t);
int	__lttf2(tf_t, tf_t);
int	__letf2(tf_t, tf_t);
int	__cmptf2(tf_t, tf_t);
int	__gttf2(tf_t, tf_t);
int	__getf2(tf_t, tf_t);
int	__unordtf2(tf_t, tf_t);
tf_t	__extendsftf2(float);
tf_t	__extenddftf2(double);
float	__trunctfsf2(tf_t);
double	__trunctfdf2(tf_t);
int	__fixtfsi(tf_t);
long long __fixtfdi(tf_t);
unsigned __fixunstfsi(tf_t);
unsigned long long __fixunstfdi(tf_t);
tf_t	__floatsitf(int);
tf_t	__floatditf(long long);
tf_t	__floatunsitf(unsigned);
tf_t	__floatunditf(unsigned long long);
#ifdef HAVE_X87_HALF_BF16
tf_t	__extendxftf2(long double);
long double __trunctfxf2(tf_t);
tf_t	__extendhftf2(_Float16);
_Float16 __trunctfhf2(tf_t);
__bf16	__trunctfbf2(tf_t);
#endif
ti_t	__fixtfti(tf_t);
tu_t	__fixunstfti(tf_t);
tf_t	__floattitf(ti_t);
tf_t	__floatuntitf(tu_t);

static inline float128_t
F(tf_t x)
{
	float128_t f;

	memcpy(&f, &x, sizeof(f));
	return f;
}

static inline tf_t
T(float128_t f)
{
	tf_t x;

	memcpy(&x, &f, sizeof(x));
	return x;
}

/*
 * The caller's rounding mode.  On x86_64 it is MXCSR's, the SSE unit's
 * that __float128 values and the other scalar arithmetic use (compiler-
 * rt's __fe_getround reads the x87 control word, which agrees only as
 * long as the two are set together).
 */
static inline void
enter(void)
{
#ifdef __x86_64__
	static const uint_fast8_t rc[4] = { softfloat_round_near_even,
	    softfloat_round_min, softfloat_round_max, softfloat_round_minMag };

	softfloat_roundingMode = rc[(__builtin_ia32_stmxcsr() >> 13) & 3];
#else
	switch (__fe_getround()) {
	case CRT_FE_DOWNWARD:
		softfloat_roundingMode = softfloat_round_min;
		break;
	case CRT_FE_UPWARD:
		softfloat_roundingMode = softfloat_round_max;
		break;
	case CRT_FE_TOWARDZERO:
		softfloat_roundingMode = softfloat_round_minMag;
		break;
	default:
		softfloat_roundingMode = softfloat_round_near_even;
		break;
	}
#endif
	softfloat_exceptionFlags = 0;
}

/*
 * Raise the collected exceptions with operations that raise them in
 * hardware.  Overflow and underflow come with inexact, as SoftFloat
 * reports them.
 */
static __noinline void
raise_flags(uint_fast8_t f)
{
	volatile float zero = 0, one = 1, three = 3;
	volatile float big = FLT_MAX, small = FLT_MIN;
	volatile float r;

	if (f & softfloat_flag_invalid)
		r = zero / zero;
	if (f & softfloat_flag_infinite)
		r = one / zero;
	if (f & softfloat_flag_overflow)
		r = big * big;
	if (f & softfloat_flag_underflow)
		r = small * small;
	if (f & softfloat_flag_inexact)
		r = one / three;
	(void)r;
}

static inline void
leave(void)
{

	if (__predict_false(softfloat_exceptionFlags != 0))
		raise_flags(softfloat_exceptionFlags);
}

#define	OP2(name, fn)							\
tf_t									\
name(tf_t a, tf_t b)							\
{									\
	float128_t r;							\
									\
	enter();							\
	r = fn(F(a), F(b));						\
	leave();							\
	return T(r);							\
}

#ifdef TF___addtf3
OP2(__addtf3, f128_add)
#endif
#ifdef TF___subtf3
OP2(__subtf3, f128_sub)
#endif
#ifdef TF___multf3
OP2(__multf3, f128_mul)
#endif
#ifdef TF___divtf3
OP2(__divtf3, f128_div)
#endif

/*
 * Comparisons, libgcc's convention: __eqtf2 and __netf2 are 0 when
 * equal, __lttf2, __letf2 (and compiler-rt's __cmptf2) and __gttf2,
 * __getf2 negative, 0 or positive as a < b, a == b, a > b.  An
 * unordered pair gives the value that makes the compiler's test false:
 * nonzero for equality, 1 for less, -1 for greater.  Equality and
 * __unordtf2 are quiet (invalid for a signalling NaN only), the order
 * relations signalling (invalid for any NaN).
 */
static __unused int
cmp(tf_t a, tf_t b, int unordered)
{
	float128_t x = F(a), y = F(b);
	int r;

	enter();
	if (f128_lt(x, y))		/* invalid for any NaN */
		r = -1;
	else if (f128_lt_quiet(y, x))
		r = 1;
	else if (f128_eq(x, y))
		r = 0;
	else
		r = unordered;
	leave();
	return r;
}

static __unused int
eq(tf_t a, tf_t b)
{
	int r;

	enter();
	r = !f128_eq(F(a), F(b));
	leave();
	return r;
}

#ifdef TF___eqtf2
int	__eqtf2(tf_t a, tf_t b) { return eq(a, b); }
#endif
#ifdef TF___netf2
int	__netf2(tf_t a, tf_t b) { return eq(a, b); }
#endif
#ifdef TF___lttf2
int	__lttf2(tf_t a, tf_t b) { return cmp(a, b, 1); }
#endif
#ifdef TF___letf2
int	__letf2(tf_t a, tf_t b) { return cmp(a, b, 1); }
#endif
#ifdef TF___cmptf2
int	__cmptf2(tf_t a, tf_t b) { return cmp(a, b, 1); }
#endif
#ifdef TF___gttf2
int	__gttf2(tf_t a, tf_t b) { return cmp(a, b, -1); }
#endif
#ifdef TF___getf2
int	__getf2(tf_t a, tf_t b) { return cmp(a, b, -1); }
#endif

#ifdef TF___unordtf2
int
__unordtf2(tf_t a, tf_t b)
{
	float128_t x = F(a), y = F(b);
	int r;

	enter();
	r = !f128_eq(x, x) || !f128_eq(y, y);	/* invalid for sNaN */
	leave();
	return r;
}
#endif

#define	CONV(rtype, name, atype, fn, in, out)				\
rtype									\
name(atype a)								\
{									\
	rtype r;							\
									\
	enter();							\
	r = out(fn(in(a)));						\
	leave();							\
	return r;							\
}
#define	ID(x)	(x)

static inline float32_t
F32(float x)
{
	float32_t f;

	memcpy(&f, &x, sizeof(f));
	return f;
}

static inline float
T32(float32_t f)
{
	float x;

	memcpy(&x, &f, sizeof(x));
	return x;
}

static inline float64_t
F64(double x)
{
	float64_t f;

	memcpy(&f, &x, sizeof(f));
	return f;
}

static inline double
T64(float64_t f)
{
	double x;

	memcpy(&x, &f, sizeof(x));
	return x;
}

#ifdef TF___extendsftf2
CONV(tf_t, __extendsftf2, float, f32_to_f128, F32, T)
#endif
#ifdef TF___extenddftf2
CONV(tf_t, __extenddftf2, double, f64_to_f128, F64, T)
#endif
#ifdef TF___trunctfsf2
CONV(float, __trunctfsf2, tf_t, f128_to_f32, F, T32)
#endif
#ifdef TF___trunctfdf2
CONV(double, __trunctfdf2, tf_t, f128_to_f64, F, T64)
#endif
#ifdef TF___floatsitf
CONV(tf_t, __floatsitf, int, i32_to_f128, ID, T)
#endif
#ifdef TF___floatditf
CONV(tf_t, __floatditf, long long, i64_to_f128, ID, T)
#endif
#ifdef TF___floatunsitf
CONV(tf_t, __floatunsitf, unsigned, ui32_to_f128, ID, T)
#endif
#ifdef TF___floatunditf
CONV(tf_t, __floatunditf, unsigned long long, ui64_to_f128, ID, T)
#endif

/*
 * Conversion to an integer truncates; out of range or NaN it raises
 * invalid and gives what the architecture's own conversion gives
 * (SoftFloat's specialization); a fraction raises inexact, as the
 * hardware conversions do.
 */
#define	FIX(rtype, name, fn)						\
rtype									\
name(tf_t a)								\
{									\
	rtype r;							\
									\
	enter();							\
	r = fn(F(a), true);						\
	leave();							\
	return r;							\
}

#ifdef TF___fixtfsi
FIX(int, __fixtfsi, f128_to_i32_r_minMag)
#endif
#ifdef TF___fixtfdi
FIX(long long, __fixtfdi, f128_to_i64_r_minMag)
#endif
#ifdef TF___fixunstfsi
FIX(unsigned, __fixunstfsi, f128_to_ui32_r_minMag)
#endif
#ifdef TF___fixunstfdi
FIX(unsigned long long, __fixunstfdi, f128_to_ui64_r_minMag)
#endif

#ifdef HAVE_X87_HALF_BF16
static inline extFloat80_t
FX(long double x)
{
	extFloat80_t f;

	memset(&f, 0, sizeof(f));
	memcpy(&f, &x, 10);
	return f;
}

static inline long double
TX(extFloat80_t f)
{
	long double x = 0;

	memcpy(&x, &f, 10);
	return x;
}

static inline float16_t
F16(_Float16 x)
{
	float16_t f;

	memcpy(&f, &x, sizeof(f));
	return f;
}

static inline _Float16
T16(float16_t f)
{
	_Float16 x;

	memcpy(&x, &f, sizeof(x));
	return x;
}

static inline __bf16
TB16(bfloat16_t f)
{
	__bf16 x;

	memcpy(&x, &f, sizeof(x));
	return x;
}

#ifdef TF___extendxftf2
CONV(tf_t, __extendxftf2, long double, extF80_to_f128, FX, T)
#endif
#ifdef TF___trunctfxf2
CONV(long double, __trunctfxf2, tf_t, f128_to_extF80, F, TX)
#endif
#ifdef TF___extendhftf2
CONV(tf_t, __extendhftf2, _Float16, f16_to_f128, F16, T)
#endif
#ifdef TF___trunctfhf2
CONV(_Float16, __trunctfhf2, tf_t, f128_to_f16, F, T16)
#endif

/*
 * binary128 to bfloat16 in two steps without double rounding: to
 * binary32 rounding to odd (16 bits more than bfloat16 keeps, and a
 * sticky last bit), then to bfloat16 in the caller's mode.  The two
 * formats share the exponent range.  The first step's underflow flag
 * is dropped: near 2^-126 its result is a binary32 subnormal while the
 * final one may round up to the smallest normal, which is not tiny when
 * tininess is detected after rounding; the second step sees the same
 * tininess as the exact value and raises underflow itself.  (Round to
 * odd keeps at least 22 bits there, more than the 10 needed for that.)
 * (compiler-rt's returns the bits in
 * an integer register; the compilers expect a __bf16 one.)
 */
#ifdef TF___trunctfbf2
__bf16
__trunctfbf2(tf_t a)
{
	uint_fast8_t mode;
	float32_t s;
	bfloat16_t r;

	enter();
	mode = softfloat_roundingMode;
	softfloat_roundingMode = softfloat_round_odd;
	s = f128_to_f32(F(a));
	softfloat_exceptionFlags &= ~softfloat_flag_underflow;
	softfloat_roundingMode = mode;
	r = f32_to_bf16(s);
	leave();
	return TB16(r);
}
#endif

#endif /* HAVE_X87_HALF_BF16 */

/*
 * The 128-bit integer conversions, which SoftFloat lacks.  Out of
 * range and NaN follow the 64-bit conversions' results, widened.
 */
static __unused ti_t
widen_i(int_fast64_t v)
{

	if (v == INT64_MAX)
		return (ti_t)(~(tu_t)0 >> 1);
	if (v == INT64_MIN)
		return (ti_t)((tu_t)1 << 127);
	return v;
}

static __unused tu_t
widen_u(uint_fast64_t v)
{

	if (v == UINT64_MAX)
		return ~(tu_t)0;
	if (v == (uint64_t)INT64_MIN)
		return (tu_t)1 << 127;
	return v;
}

/* |x| truncated, for an exponent 0 <= e < 128 (unbiased). */
static __unused tu_t
trunc_mag(tu_t bits, int e)
{
	tu_t sig = (bits & (((tu_t)1 << 112) - 1)) | ((tu_t)1 << 112);

	if (e >= 112)
		return sig << (e - 112);
	if (sig & (((tu_t)1 << (112 - e)) - 1))
		softfloat_raiseFlags(softfloat_flag_inexact);
	return sig >> (112 - e);
}

#ifdef TF___fixtfti
ti_t
__fixtfti(tf_t a)
{
	tu_t bits, mag;
	int e, neg;
	ti_t r;

	memcpy(&bits, &a, sizeof(bits));
	neg = (int)(bits >> 127);
	e = (int)((bits >> 112) & 0x7fff) - 0x3fff;
	enter();
	if (((bits << 1) >> 1) > ((tu_t)0x7fff << 112)) {
		softfloat_raiseFlags(softfloat_flag_invalid);
		r = widen_i(i64_fromNaN);
	} else if (e < 0) {
		if ((bits << 1) != 0)
			softfloat_raiseFlags(softfloat_flag_inexact);
		r = 0;
	} else if (e >= 127) {
		if (neg && e == 127 && ((bits << 16) == 0))
			r = (ti_t)((tu_t)1 << 127);	/* exactly -2^127 */
		else {
			softfloat_raiseFlags(softfloat_flag_invalid);
			r = widen_i(neg ? i64_fromNegOverflow :
			    i64_fromPosOverflow);
		}
	} else {
		mag = trunc_mag(bits, e);
		r = neg ? (ti_t)(0 - mag) : (ti_t)mag;
	}
	leave();
	return r;
}
#endif

#ifdef TF___fixunstfti
tu_t
__fixunstfti(tf_t a)
{
	tu_t bits, r;
	int e, neg;

	memcpy(&bits, &a, sizeof(bits));
	neg = (int)(bits >> 127);
	e = (int)((bits >> 112) & 0x7fff) - 0x3fff;
	enter();
	if (((bits << 1) >> 1) > ((tu_t)0x7fff << 112)) {
		softfloat_raiseFlags(softfloat_flag_invalid);
		r = widen_u(ui64_fromNaN);
	} else if (e < 0) {
		if ((bits << 1) != 0)
			softfloat_raiseFlags(softfloat_flag_inexact);
		r = 0;
	} else if (neg) {
		softfloat_raiseFlags(softfloat_flag_invalid);
		r = widen_u(ui64_fromNegOverflow);
	} else if (e >= 128) {
		softfloat_raiseFlags(softfloat_flag_invalid);
		r = widen_u(ui64_fromPosOverflow);
	} else
		r = trunc_mag(bits, e);
	leave();
	return r;
}
#endif

/*
 * From a 128-bit integer: hi 2^64 + lo with both parts exact in
 * binary128 and hi 2^64 an exact product, so the one addition is the
 * only rounding.
 */
static __unused float128_t
two64(void)
{
	tu_t bits = (tu_t)(0x3fff + 64) << 112;
	tf_t x;

	memcpy(&x, &bits, sizeof(x));
	return F(x);
}

#ifdef TF___floattitf
tf_t
__floattitf(ti_t a)
{
	float128_t r;

	enter();
	r = f128_add(f128_mul(i64_to_f128((int64_t)(a >> 64)), two64()),
	    ui64_to_f128((uint64_t)a));
	leave();
	return T(r);
}
#endif

#ifdef TF___floatuntitf
tf_t
__floatuntitf(tu_t a)
{
	float128_t r;

	enter();
	r = f128_add(f128_mul(ui64_to_f128((uint64_t)(a >> 64)), two64()),
	    ui64_to_f128((uint64_t)a));
	leave();
	return T(r);
}
#endif
