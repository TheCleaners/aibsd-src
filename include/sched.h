/*	$NetBSD: sched.h,v 1.15 2022/08/01 15:16:05 wiz Exp $	*/

/*-
 * Copyright (c) 2001 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Nathan J. Williams.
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

#ifndef _SCHED_H_
#define _SCHED_H_

#include <sys/cdefs.h>
#include <sys/featuretest.h>
#include <sys/sched.h>

/* Required by POSIX 1003.1, section 13.1, lines 12-13. */
#include <time.h>

__BEGIN_DECLS
int	sched_setparam(pid_t, const struct sched_param *);
int	sched_getparam(pid_t, struct sched_param *);
int	sched_setscheduler(pid_t, int, const struct sched_param *);
int	sched_getscheduler(pid_t);
int	sched_get_priority_max(int);
int	sched_get_priority_min(int);
#ifndef __LIBC12_SOURCE__
int	sched_rr_get_interval(pid_t, struct timespec *)
    __RENAME(__sched_rr_get_interval50);
#endif

int	sched_yield(void);
int	__libc_thr_yield(void);
__END_DECLS

#ifndef __LIBPTHREAD_SOURCE__
#define sched_yield		__libc_thr_yield
#endif /* __LIBPTHREAD_SOURCE__ */

__BEGIN_DECLS

#if defined(_NETBSD_SOURCE)

/* Process affinity functions (not portable) */
int	sched_getaffinity_np(pid_t, size_t, cpuset_t *);
int	sched_setaffinity_np(pid_t, size_t, const cpuset_t *);

/*
 * The same for a thread, and with sets of a fixed size.  As in many other
 * systems; see CPU_SET(3).
 */
typedef struct _cpuset cpu_set_t;

int	sched_getaffinity(pid_t, size_t, cpu_set_t *);
int	sched_setaffinity(pid_t, size_t, const cpu_set_t *);
int	sched_getcpu(void);

int	__cpu_set_count(size_t, const cpu_set_t *);
cpu_set_t *__cpu_set_alloc(size_t);
void	__cpu_set_free(cpu_set_t *);

static __inline int
__cpu_set_isset(size_t __cpu, size_t __size, const cpu_set_t *__set)
{
	const __uint32_t *__bits = (const __uint32_t *)(const void *)__set;

	return __cpu / 8 < __size && (__bits[__cpu / 32] >> (__cpu % 32) & 1);
}

static __inline void
__cpu_set_put(size_t __cpu, size_t __size, cpu_set_t *__set, int __on)
{
	__uint32_t *__bits = (__uint32_t *)(void *)__set;

	if (__cpu / 8 >= __size)
		return;
	if (__on)
		__bits[__cpu / 32] |= (__uint32_t)1 << (__cpu % 32);
	else
		__bits[__cpu / 32] &= ~((__uint32_t)1 << (__cpu % 32));
}

/* Which bits: those in both 8, only the first 4, only the second 2. */
static __inline int
__cpu_set_op(size_t __size, cpu_set_t *__to, const cpu_set_t *__a,
    const cpu_set_t *__b, int __which)
{
	__uint32_t *__t = (__uint32_t *)(void *)__to;
	const __uint32_t *__x = (const __uint32_t *)(const void *)__a;
	const __uint32_t *__y = (const __uint32_t *)(const void *)__b;
	__uint32_t __w, __any = 0;
	size_t __i;

	for (__i = 0; __i < __size / sizeof(*__x); __i++) {
		__w = (__which & 8 ? __x[__i] & __y[__i] : 0) |
		    (__which & 4 ? __x[__i] & ~__y[__i] : 0) |
		    (__which & 2 ? ~__x[__i] & __y[__i] : 0);
		__any |= __w;
		if (__t)
			__t[__i] = __w;
	}
	return __any != 0;
}

#define	CPU_ALLOC_SIZE(n)	((((size_t)(n) + 63) / 64) * 8)
#define	CPU_ALLOC(n)		__cpu_set_alloc(CPU_ALLOC_SIZE(n))
#define	CPU_FREE(s)		__cpu_set_free(s)

#define	CPU_ZERO_S(z, s)	((void)__cpu_set_op((z), (s), (s), (s), 0))
#define	CPU_SET_S(c, z, s)	__cpu_set_put((size_t)(c), (z), (s), 1)
#define	CPU_CLR_S(c, z, s)	__cpu_set_put((size_t)(c), (z), (s), 0)
#define	CPU_ISSET_S(c, z, s)	__cpu_set_isset((size_t)(c), (z), (s))
#define	CPU_COUNT_S(z, s)	__cpu_set_count((z), (s))
#define	CPU_AND_S(z, d, a, b)	((void)__cpu_set_op((z), (d), (a), (b), 8))
#define	CPU_OR_S(z, d, a, b)	((void)__cpu_set_op((z), (d), (a), (b), 14))
#define	CPU_XOR_S(z, d, a, b)	((void)__cpu_set_op((z), (d), (a), (b), 6))
#define	CPU_EQUAL_S(z, a, b)	(!__cpu_set_op((z), 0, (a), (b), 6))

#define	CPU_ZERO(s)		CPU_ZERO_S(sizeof(cpu_set_t), s)
#define	CPU_SET(c, s)		CPU_SET_S(c, sizeof(cpu_set_t), s)
#define	CPU_CLR(c, s)		CPU_CLR_S(c, sizeof(cpu_set_t), s)
#define	CPU_ISSET(c, s)		CPU_ISSET_S(c, sizeof(cpu_set_t), s)
#define	CPU_COUNT(s)		CPU_COUNT_S(sizeof(cpu_set_t), s)
#define	CPU_AND(d, a, b)	CPU_AND_S(sizeof(cpu_set_t), d, a, b)
#define	CPU_OR(d, a, b)		CPU_OR_S(sizeof(cpu_set_t), d, a, b)
#define	CPU_XOR(d, a, b)	CPU_XOR_S(sizeof(cpu_set_t), d, a, b)
#define	CPU_EQUAL(a, b)		CPU_EQUAL_S(sizeof(cpu_set_t), a, b)

#endif /* _NETBSD_SOURCE */

#if defined(_GNU_SOURCE)

/*
 * Historical functions, not defined in standard
 * Linux man page documents clone() as only available when
 * _GNU_SOURCE is defined
 */
pid_t	 clone(int (*)(void *), void *, int, void *);
#endif /* _GNU_SOURCE */

#if defined(_NETBSD_SOURCE)

pid_t	__clone(int (*)(void *), void *, int, void *);

#endif /* _NETBSD_SOURCE */

__END_DECLS

#endif /* _SCHED_H_ */
