/*	$NetBSD: kernel.h,v 1.46 2022/10/25 23:37:36 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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

#ifndef _LINUX_KERNEL_H_
#define _LINUX_KERNEL_H_

#include <sys/cdefs.h>
#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/reboot.h>

#include <lib/libkern/libkern.h>

#include <asm/byteorder.h>
#include <asm/div64.h>

#include <linux/math64.h>
#include <linux/build_bug.h>
#include <linux/wordpart.h>
#include <linux/bitops.h>
#include <linux/compiler.h>
#include <linux/log2.h>
#include <linux/printk.h>
#include <linux/slab.h>

#define U8_MAX UINT8_MAX
#define S8_MIN INT8_MIN
#define S8_MAX INT8_MAX
#define U16_MAX UINT16_MAX
#define U32_MAX UINT32_MAX
#define U64_MAX UINT64_MAX

#define	S16_MAX	INT16_MAX
#define	S16_MIN	INT16_MIN
#define	S32_MAX	INT32_MAX
#define	S32_MIN	INT32_MIN
#define	S64_MAX	INT64_MAX
#define	S64_MIN	INT64_MIN

#define	oops_in_progress	(panicstr != NULL)

#include <linux/kconfig.h>	/* IS_ENABLED */

#define	might_sleep	ASSERT_SLEEPABLE
#define	might_sleep_if(C) do						      \
{									      \
	if (C)								      \
		might_sleep();						      \
} while (0)

#define	DEFINE_STATIC_KEY_FALSE(N)	bool N __unused = false

/*
 * XXX Linux kludge to work around GCC uninitialized variable warning.
 * Linux does `x = x', which is bollocks.
 */
#define	uninitialized_var(x)	x = 0

#define	typecheck(T, X)	({(1 + 0*sizeof((T *)0 - &(X)));})

/* XXX These will multiply evaluate their arguments.  */
#define	min(X, Y)	MIN(X, Y)
#define	max(X, Y)	MAX(X, Y)

#define	max_t(T, X, Y)	MAX((T)(X), (T)(Y))
#define	min_t(T, X, Y)	MIN((T)(X), (T)(Y))

#define	clamp_t(T, X, MIN, MAX)	min_t(T, max_t(T, X, MIN), MAX)
#define	clamp(X, MN, MX)	MIN(MAX(X, MN), MX)
#define	clamp_val(X, MIN, MAX)	clamp_t(typeof(X), X, MIN, MAX)

#define	min3(X, Y, Z)	MIN(X, MIN(Y, Z))
#define	max3(X, Y, Z)	MAX(X, MAX(Y, Z))

/*
 * Rounding to nearest, half away from zero.  Away means down only if
 * exactly one of the two is negative; zero is not, or 0U would wrap.
 * ("< 0" of an unsigned type is a warning.)
 */
#define	DIV_ROUND_CLOSEST(N, D)	({					\
	__typeof__(N) __drc_n = (N);					\
	__typeof__(D) __drc_d = (D);					\
	(__drc_n < 1 && __drc_n != 0) == (__drc_d < 1 && __drc_d != 0)	\
	    ? (__drc_n + __drc_d / 2) / __drc_d				\
	    : (__drc_n - __drc_d / 2) / __drc_d;			\
})

#define	DIV_ROUND_CLOSEST_ULL(N, D)	(((N) + (D)/2)/(D))

/*
 * Rounding to what may or may not be powers of two.
 */
#define	DIV_ROUND_UP(X, N)	(((X) + (N) - 1) / (N))
#define	DIV_ROUND_UP_ULL(X, N)	DIV_ROUND_UP((unsigned long long)(X), (N))

#define	DIV_ROUND_DOWN_ULL(X,N)	((unsigned long long)(X) / (N))

/*
 * Rounding to powers of two -- carefully avoiding multiple evaluation
 * of arguments and pitfalls with C integer arithmetic rules.
 */
#define	round_up(X, N)		((((X) - 1) | ((N) - 1)) + 1)
#define	round_down(X, N)	((X) & ~(uintmax_t)((N) - 1))

#define	IS_ALIGNED(X, N)	(((X) & ((N) - 1)) == 0)

#define	ALIGN_DOWN(X, N)	round_down(X, N)

#define	ARRAY_SIZE(ARRAY)	__arraycount(ARRAY)

/*
 * True if x is an integer constant expression, itself an integer
 * constant expression: a null pointer constant times anything is one,
 * and then the conditional has the other operand's type (int *).
 */
#define	__is_constexpr(x)						      \
	(sizeof(int) == sizeof(*(8 ? ((void *)((long)(x) * 0l)) : (int *)8)))

/* p if x is true (at compile time), or NULL.  */
#define	PTR_IF(x, p)		((x) ? (p) : NULL)

#define	swap(X, Y)	do						\
{									\
	/* XXX Kludge for type-safety.  */				\
	if (&(X) != &(Y)) {						\
		CTASSERT(sizeof(X) == sizeof(Y));			\
		/* XXX Can't do this much better without typeof.  */	\
		char __swap_tmp[sizeof(X)];				\
		(void)memcpy(__swap_tmp, &(X), sizeof(X));		\
		(void)memcpy(&(X), &(Y), sizeof(X));			\
		(void)memcpy(&(Y), __swap_tmp, sizeof(X));		\
	}								\
} while (0)

static __inline int64_t
abs64(int64_t x)
{
	return (x < 0? (-x) : x);
}

static __inline uintmax_t
mult_frac(uintmax_t x, uintmax_t multiplier, uintmax_t divisor)
{
	uintmax_t q = (x / divisor);
	uintmax_t r = (x % divisor);

	return ((q * multiplier) + ((r * multiplier) / divisor));
}

static int panic_timeout __unused = 0;

static __inline int __printflike(3, 0)
vscnprintf(char *buf, size_t size, const char *fmt, va_list va)
{
	int ret;

	ret = vsnprintf(buf, size, fmt, va);
	if (__predict_false(ret < 0))
		return ret;
	if (__predict_false(size == 0))
		return 0;
	if (__predict_false(size <= (size_t)ret))
		return (size - 1);

	return ret;
}

static __inline int __printflike(3, 4)
scnprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list va;
	int ret;

	va_start(va, fmt);
	ret = vscnprintf(buf, size, fmt, va);
	va_end(va);

	return ret;
}

/*
 * kstrto*: a whole string as a number -- base 0 detects 0x and 0
 * prefixes -- with at most one trailing newline.  -EINVAL if it is not
 * one, -ERANGE if it does not fit.
 */
static inline int
__linux_kstrtoull(const char *s, unsigned base, unsigned long long *vp)
{
	unsigned long long v = 0;
	unsigned d;
	bool any = false;

	if (*s == '+')
		s++;
	if (base == 0 || base == 16) {
		if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') &&
		    ((s[2] >= '0' && s[2] <= '9') ||
		     ((s[2] | 0x20) >= 'a' && (s[2] | 0x20) <= 'f'))) {
			s += 2;
			base = 16;
		} else if (base == 0)
			base = s[0] == '0' ? 8 : 10;
	}
	for (;; s++) {
		if (*s >= '0' && *s <= '9')
			d = *s - '0';
		else if ((*s | 0x20) >= 'a' && (*s | 0x20) <= 'z')
			d = (*s | 0x20) - 'a' + 10;
		else
			break;
		if (d >= base)
			break;
		if (__builtin_mul_overflow(v, base, &v) ||
		    __builtin_add_overflow(v, d, &v))
			return -ERANGE;
		any = true;
	}
	if (*s == '\n')
		s++;
	if (!any || *s != '\0')
		return -EINVAL;
	*vp = v;
	return 0;
}

static inline int
__linux_kstrtoll(const char *s, unsigned base, long long *vp)
{
	unsigned long long v;
	int error;

	if (*s == '-') {
		error = __linux_kstrtoull(s + 1, base, &v);
		if (error)
			return error;
		if (v > (unsigned long long)LLONG_MAX + 1)
			return -ERANGE;
		*vp = -(long long)v;
		return 0;
	}
	error = __linux_kstrtoull(s, base, &v);
	if (error)
		return error;
	if (v > LLONG_MAX)
		return -ERANGE;
	*vp = v;
	return 0;
}

#define	__LINUX_KSTRTO_U(name, type, max)				      \
static inline int							      \
name(const char *s, unsigned base, type *vp)				      \
{									      \
	unsigned long long v;						      \
	int error = __linux_kstrtoull(s, base, &v);			      \
									      \
	if (error)							      \
		return error;						      \
	if (v > (max))							      \
		return -ERANGE;						      \
	*vp = (type)v;							      \
	return 0;							      \
}
#define	__LINUX_KSTRTO_S(name, type, min, max)				      \
static inline int							      \
name(const char *s, unsigned base, type *vp)				      \
{									      \
	long long v;							      \
	int error = __linux_kstrtoll(s, base, &v);			      \
									      \
	if (error)							      \
		return error;						      \
	if (v < (min) || v > (max))					      \
		return -ERANGE;						      \
	*vp = (type)v;							      \
	return 0;							      \
}

static inline int
kstrtoull(const char *s, unsigned base, unsigned long long *vp)
{
	return __linux_kstrtoull(s, base, vp);
}

static inline int
kstrtoll(const char *s, unsigned base, long long *vp)
{
	return __linux_kstrtoll(s, base, vp);
}

__LINUX_KSTRTO_U(kstrtoul, unsigned long, ULONG_MAX)
__LINUX_KSTRTO_U(kstrtouint, unsigned int, UINT_MAX)
__LINUX_KSTRTO_U(kstrtou64, uint64_t, UINT64_MAX)
__LINUX_KSTRTO_U(kstrtou32, uint32_t, UINT32_MAX)
__LINUX_KSTRTO_U(kstrtou16, uint16_t, UINT16_MAX)
__LINUX_KSTRTO_U(kstrtou8, uint8_t, UINT8_MAX)
__LINUX_KSTRTO_S(kstrtol, long, LONG_MIN, LONG_MAX)
__LINUX_KSTRTO_S(kstrtoint, int, INT_MIN, INT_MAX)
__LINUX_KSTRTO_S(kstrtos64, int64_t, INT64_MIN, INT64_MAX)
__LINUX_KSTRTO_S(kstrtos32, int32_t, INT32_MIN, INT32_MAX)

static inline long
simple_strtol(const char *s, char **endp, unsigned base)
{
	long v;

	*endp = NULL;		/* paranoia */
	v = strtoll(s, endp, base);
	if (v < LONG_MIN || LONG_MAX < v)
		return 0;
	return v;
}

static __inline char * __printflike(2, 0)
kvasprintf(gfp_t gfp, const char *fmt, va_list va)
{
	va_list tva;
	char *str;
	int len, len1 __diagused;

	va_copy(tva, va);
	len = vsnprintf(NULL, 0, fmt, tva);
	va_end(tva);
	str = kmalloc(len + 1, gfp);
	if (str == NULL)
		return NULL;
	len1 = vsnprintf(str, len + 1, fmt, va);
	KASSERT(len1 == len);

	return str;
}

static __inline char * __printflike(2, 3)
kasprintf(gfp_t gfp, const char *fmt, ...)
{
	va_list va;
	char *str;

	va_start(va, fmt);
	str = kvasprintf(gfp, fmt, va);
	va_end(va);

	return str;
}

static inline void __user *
u64_to_user_ptr(uint64_t addr)
{

	return (void __user *)(uintptr_t)addr;
}

#define	TAINT_MACHINE_CHECK	0
#define	TAINT_WARN		1

#define	LOCKDEP_STILL_OK	0

static inline void
add_taint(unsigned taint, int lockdep)
{
}

#define	DFEINE_STATIC_KEY_FALSE(FLAG)					      \
	bool FLAG = false

static inline bool
static_branch_likely(const bool *flagp)
{
	return __predict_true(*flagp);
}

#define	static_branch_unlikely(flagp)	__predict_false(*(flagp))
#define	static_branch_enable(flagp)	((void)(*(flagp) = true))
#define	static_branch_disable(flagp)	((void)(*(flagp) = false))

/* Address of the current instruction, for lock/debug bookkeeping.  */
#define	_THIS_IP_	({ __label__ __here; __here: (unsigned long)&&__here; })

#include <linux/err.h>

/*
 * Linux's ALIGN(x, a): round x up to a multiple of the power of two a.
 * Replaces NetBSD's one-argument ALIGN(p) from <sys/param.h>, which
 * Linux code never means.
 */
#undef	ALIGN
#define	ALIGN(x, a)							      \
	(((x) + ((__typeof__(x))(a) - 1)) & ~((__typeof__(x))(a) - 1))

/* Like max_t/min_t, but usable in constant expressions.  */
#define	MAX_T(t, a, b)	((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define	MIN_T(t, a, b)	((t)(a) < (t)(b) ? (t)(a) : (t)(b))

/*
 * The NetBSD kernel has no sprintf.  Linux code sizes its buffers for
 * the output, so give it Linux's unbounded semantics.
 */
static inline int __printflike(2, 3)
sprintf(char *buf, const char *fmt, ...)
{
	va_list va;
	int ret;

	va_start(va, fmt);
	ret = vsnprintf(buf, INT_MAX, fmt, va);
	va_end(va);
	return ret;
}

/* May page in user memory, so may sleep.  */
#define	might_fault()		might_sleep()

/* uid reported where a real one cannot be represented.  */
#define	overflowuid		((uid_t)65534)

/* Unsigned minimum and maximum, for mixed-signedness arguments.  */
#define	umin(x, y)	((unsigned long long)(x) < (unsigned long long)(y) ? (x) : (y))
#define	umax(x, y)	((unsigned long long)(x) > (unsigned long long)(y) ? (x) : (y))

/* The smaller of x and y, ignoring a zero.  */
#define	min_not_zero(x, y)	({					      \
	__typeof__(x) __mnz_x = (x);					      \
	__typeof__(y) __mnz_y = (y);					      \
	__mnz_x == 0 ? __mnz_y : (__mnz_y == 0 ? __mnz_x : min(__mnz_x, __mnz_y)); \
})

/* What the system is doing: running, or shutting down.  */
enum system_states {
	SYSTEM_BOOTING,
	SYSTEM_SCHEDULING,
	SYSTEM_FREEING_INITMEM,
	SYSTEM_RUNNING,
	SYSTEM_HALT,
	SYSTEM_POWER_OFF,
	SYSTEM_RESTART,
	SYSTEM_SUSPEND,
};
#define	system_state	(doing_shutdown ? SYSTEM_POWER_OFF : SYSTEM_RUNNING)

/*
 * Taints: Linux marks the kernel when something happened that makes
 * later bugs suspect.  Not recorded here.
 */
#define	TAINT_CPU_OUT_OF_SPEC	2
#define	TAINT_SOFTLOCKUP	14
#define	LOCKDEP_STILL_OK	0
#define	LOCKDEP_NOW_UNRELIABLE	1
#define	add_taint(flag, lockdep)	((void)(flag), (void)(lockdep))

#define	MILLIDEGREE_PER_DEGREE	1000

#define	TAINT_USER		6

/* The address this function returns to.  */
#define	_RET_IP_	((unsigned long)__builtin_return_address(0))

/* A pointer rounded up to a multiple of the power of two a.  */
#define	PTR_ALIGN(p, a)	((typeof(p))ALIGN((unsigned long)(p), (a)))

/*
 * |a - b| for any (also unsigned) types.  Linux insists on the same
 * type for both; that cannot be asked here, where u64 and Linux's
 * 64-bit constants (unsigned long long) differ on LP64.
 */
#define	abs_diff(a, b)	({						      \
	typeof(a) __ad_a = (a);						      \
	typeof(b) __ad_b = (b);						      \
	__ad_a > __ad_b ? (__ad_a - __ad_b) : (__ad_b - __ad_a);	      \
})

/* base to the power exp.  */
static inline uint64_t
int_pow(uint64_t base, unsigned int exp)
{
	uint64_t result = 1;

	for (; exp != 0; exp >>= 1) {
		if (exp & 1)
			result *= base;
		base *= base;
	}
	return result;
}

/* The integer part of the square root.  */
static inline unsigned long
int_sqrt(unsigned long x)
{
	unsigned long b, m, y = 0;

	if (x <= 1)
		return x;
	for (m = 1UL << ((sizeof(x) * NBBY - 1 - __builtin_clzl(x)) & ~1UL);
	    m != 0; m >>= 2) {
		b = y + m;
		y >>= 1;
		if (x >= b) {
			x -= b;
			y += m;
		}
	}
	return y;
}

/*
 * A boolean as users write it: y/Y/t/T/1 and n/N/f/F/0 by the first
 * character, on/off (any case) by the second.
 */
static inline int
kstrtobool(const char *s, bool *vp)
{
	if (s == NULL)
		return -EINVAL;
	switch (s[0]) {
	case 'y': case 'Y': case 't': case 'T': case '1':
		*vp = true;
		return 0;
	case 'n': case 'N': case 'f': case 'F': case '0':
		*vp = false;
		return 0;
	case 'o': case 'O':
		switch (s[1]) {
		case 'n': case 'N':
			*vp = true;
			return 0;
		case 'f': case 'F':
			*vp = false;
			return 0;
		}
		break;
	}
	return -EINVAL;
}

/* Linux's uapi/linux/const.h.  */
#define	__KERNEL_DIV_ROUND_UP(n, d)	(((n) + (d) - 1) / (d))
#define	__KERNEL_DIV_ROUND_CLOSEST(n, d)	(((n) + ((d) / 2)) / (d))

#include <linux/stringify.h>

/*
 * Whether val is in [start, start + len); in_range picks the width
 * from its arguments.
 */
static inline bool
in_range64(uint64_t val, uint64_t start, uint64_t len)
{
	return (val - start) < len;
}

static inline bool
in_range32(uint32_t val, uint32_t start, uint32_t len)
{
	return (val - start) < len;
}

#define	in_range(val, start, len)					      \
	((sizeof(start) | sizeof(len) | sizeof(val)) <= sizeof(uint32_t) ?   \
	    in_range32(val, start, len) : in_range64(val, start, len))


/* The smallest and largest of the first len elements of array.  */
#define	__linux_minmax_array(op, array, len)	({			      \
	typeof(&(array)[0]) __mma_p = (array);				      \
	typeof(len) __mma_n = (len);					      \
	typeof(__mma_p[0] + 0) __mma_v = __mma_p[--__mma_n];		      \
	while (__mma_n--)						      \
		__mma_v = op(__mma_v, __mma_p[__mma_n]);		      \
	__mma_v;							      \
})
#define	min_array(array, len)	__linux_minmax_array(MIN, array, len)
#define	max_array(array, len)	__linux_minmax_array(MAX, array, len)


#endif  /* _LINUX_KERNEL_H_ */
