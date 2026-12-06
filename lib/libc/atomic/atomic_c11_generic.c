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
 * The compilers' generic atomic helpers: __atomic_load, __atomic_store,
 * __atomic_exchange and __atomic_compare_exchange, with the object's
 * size an argument.  GCC and clang call them for an atomic object whose
 * size is not 1, 2, 4, 8 or 16 bytes, or whose type is aligned to less
 * than its size: a uint64_t on i386, aligned to 4.  (GCC's libatomic
 * has them elsewhere; NetBSD has no libatomic.)
 *
 * An object of 1, 2, 4 or 8 bytes that is aligned to its size at run
 * time is handled by the sized operations, inline or libc's
 * __atomic_*_<n>, as the compiler handles one it knows is aligned: so
 * code that reaches the object both ways agrees.  Any other object is
 * accessed under a lock, one of a table, chosen by its address: every
 * access to it is through these functions and takes the same one.
 * Not async-signal-safe for those objects: a signal handler that reaches
 * one the interrupted thread holds the lock of waits forever.
 */

#include <sys/cdefs.h>

#include <sys/types.h>
#include <sys/atomic.h>

#include <sched.h>
#include <stdbool.h>
#include <string.h>

/*
 * The compilers know these names as built-in functions; define them
 * under others, with the assembler names the compilers call.
 */
void	__atomic_load_c(size_t, const volatile void *, void *, int)
	    __RENAME(__atomic_load);
void	__atomic_store_c(size_t, volatile void *, void *, int)
	    __RENAME(__atomic_store);
void	__atomic_exchange_c(size_t, volatile void *, void *, void *, int)
	    __RENAME(__atomic_exchange);
bool	__atomic_compare_exchange_c(size_t, volatile void *, void *,
	    void *, int, int) __RENAME(__atomic_compare_exchange);

/*
 * An 8-byte object on a port whose sized operations are calls (i386):
 * what this file is for.
 */
#ifdef __clang__
#pragma clang diagnostic ignored "-Watomic-alignment"
#endif

/*
 * The sized operations on an object of N bytes, type T aligned to its
 * size.  The caller's buffers are copied: they are aligned only as the
 * object's type is.
 */
#define	SIZED_OPS(n, T)							\
static void								\
load_##n(const volatile void *p, void *v, int mo)			\
{									\
	T x = __atomic_load_n((const volatile T *)p, mo);		\
	memcpy(v, &x, sizeof(x));					\
}									\
static void								\
store_##n(volatile void *p, const void *v, int mo)			\
{									\
	T x;								\
	memcpy(&x, v, sizeof(x));					\
	__atomic_store_n((volatile T *)p, x, mo);			\
}									\
static void								\
exchange_##n(volatile void *p, const void *v, void *old, int mo)	\
{									\
	T x;								\
	memcpy(&x, v, sizeof(x));					\
	x = __atomic_exchange_n((volatile T *)p, x, mo);		\
	memcpy(old, &x, sizeof(x));					\
}									\
static bool								\
cmpxchg_##n(volatile void *p, void *expected, const void *desired,	\
    int mo, int fail_mo)						\
{									\
	T e, d;								\
	bool ok;							\
	memcpy(&e, expected, sizeof(e));				\
	memcpy(&d, desired, sizeof(d));					\
	ok = __atomic_compare_exchange_n((volatile T *)p, &e, d, false,	\
	    mo, fail_mo);						\
	if (!ok)							\
		memcpy(expected, &e, sizeof(e));			\
	return ok;							\
}

typedef uint16_t	a16_t __aligned(2);
typedef uint32_t	a32_t __aligned(4);
SIZED_OPS(1, uint8_t)
SIZED_OPS(2, a16_t)
SIZED_OPS(4, a32_t)
#ifdef __HAVE_ATOMIC64_OPS
typedef uint64_t	a64_t __aligned(8);
SIZED_OPS(8, a64_t)
#endif

/*
 * Whether the sized operations take an object of SIZE bytes at P: it is
 * aligned to its size (one byte always is).
 */
static bool
sized(size_t size, const volatile void *p)
{

	switch (size) {
	case 1:
	case 2:
	case 4:
#ifdef __HAVE_ATOMIC64_OPS
	case 8:
#endif
		return ((uintptr_t)p & (size - 1)) == 0;
	default:
		return false;
	}
}

/* The object, its qualifiers gone, for memcpy. */
#define	OBJ(p)		((void *)(uintptr_t)(p))

#define	NLOCKS	1024		/* a power of two */

static volatile unsigned int locks[NLOCKS];

static volatile unsigned int *
lock_for(const volatile void *p)
{
	uintptr_t h = (uintptr_t)p;

	/*
	 * An object's accesses all start at its address; neighbours
	 * within 16 bytes share a lock, and the higher bits spread
	 * the objects of one structure.
	 */
	h >>= 4;
	h ^= h >> 10;
	return &locks[h & (NLOCKS - 1)];
}

static void
lock(volatile unsigned int *l)
{
	unsigned int n = 0;

	while (atomic_swap_uint(l, 1) != 0) {
		while (*l != 0) {
			/* Let the holder run where it shares the CPU. */
			if (++n % 128 == 0)
				sched_yield();
		}
	}
	membar_acquire();
}

static void
unlock(volatile unsigned int *l)
{

	membar_release();
	*l = 0;
}

void
__atomic_load_c(size_t size, const volatile void *src, void *dst, int mo)
{
	volatile unsigned int *l;

	if (sized(size, src)) {
		switch (size) {
		case 1: load_1(src, dst, mo); return;
		case 2: load_2(src, dst, mo); return;
		case 4: load_4(src, dst, mo); return;
#ifdef __HAVE_ATOMIC64_OPS
		case 8: load_8(src, dst, mo); return;
#endif
		}
	}
	l = lock_for(src);
	lock(l);
	memcpy(dst, OBJ(src), size);
	unlock(l);
}

void
__atomic_store_c(size_t size, volatile void *dst, void *src, int mo)
{
	volatile unsigned int *l;

	if (sized(size, dst)) {
		switch (size) {
		case 1: store_1(dst, src, mo); return;
		case 2: store_2(dst, src, mo); return;
		case 4: store_4(dst, src, mo); return;
#ifdef __HAVE_ATOMIC64_OPS
		case 8: store_8(dst, src, mo); return;
#endif
		}
	}
	l = lock_for(dst);
	lock(l);
	memcpy(OBJ(dst), src, size);
	unlock(l);
}

void
__atomic_exchange_c(size_t size, volatile void *p, void *val, void *old,
    int mo)
{
	volatile unsigned int *l;

	if (sized(size, p)) {
		switch (size) {
		case 1: exchange_1(p, val, old, mo); return;
		case 2: exchange_2(p, val, old, mo); return;
		case 4: exchange_4(p, val, old, mo); return;
#ifdef __HAVE_ATOMIC64_OPS
		case 8: exchange_8(p, val, old, mo); return;
#endif
		}
	}
	l = lock_for(p);
	lock(l);
	memcpy(old, OBJ(p), size);
	memcpy(OBJ(p), val, size);
	unlock(l);
}

bool
__atomic_compare_exchange_c(size_t size, volatile void *p, void *expected,
    void *desired, int mo, int fail_mo)
{
	volatile unsigned int *l;
	bool ok;

	if (sized(size, p)) {
		switch (size) {
		case 1: return cmpxchg_1(p, expected, desired, mo, fail_mo);
		case 2: return cmpxchg_2(p, expected, desired, mo, fail_mo);
		case 4: return cmpxchg_4(p, expected, desired, mo, fail_mo);
#ifdef __HAVE_ATOMIC64_OPS
		case 8: return cmpxchg_8(p, expected, desired, mo, fail_mo);
#endif
		}
	}
	l = lock_for(p);
	lock(l);
	ok = memcmp(OBJ(p), expected, size) == 0;
	if (ok)
		memcpy(OBJ(p), desired, size);
	else
		memcpy(expected, OBJ(p), size);
	unlock(l);
	return ok;
}
