/*	$NetBSD: pthread_types.h,v 1.28 2026/05/06 09:04:33 yamt Exp $	*/

/*
 * The mutex and once-control types in reserved names only, so that
 * <stdlib.h> can define once_flag and ONCE_FLAG_INIT (C23 7.24) without
 * exposing the pthread_* names.  <pthread_types.h> includes this and
 * keeps the public typedefs; the layout is the libpthread ABI.
 */

#ifndef _LIB_PTHREAD_ONCE_H
#define _LIB_PTHREAD_ONCE_H

#include <sys/cdefs.h>
#include <machine/types.h>
#include <sys/_null.h>

#ifdef __cplusplus
typedef __cpu_simple_lock_nv_t __pthread_spin_t;
#define __pthread_volatile
#else
typedef volatile __cpu_simple_lock_nv_t __pthread_spin_t;	/* = __cpu_simple_lock_t, without <sys/types.h> */
#define __pthread_volatile volatile
#endif

struct	__pthread_st;
struct	__pthread_mutex_st;

#ifdef __CPU_SIMPLE_LOCK_PAD
/*
 * If __SIMPLE_UNLOCKED != 0 and we have to pad, we have to worry about
 * endianness.  Currently that isn't an issue but put in a check in case
 * something changes in the future.
 */
#if __SIMPLELOCK_UNLOCKED != 0
#error __CPU_SIMPLE_LOCK_PAD incompatible with __SIMPLELOCK_UNLOCKED == 0
#endif
#endif
struct	__pthread_mutex_st {
	unsigned int	ptm_magic;
	__pthread_spin_t ptm_errorcheck;
#ifdef __CPU_SIMPLE_LOCK_PAD
	__uint8_t	ptm_pad1[3];
#if (__STDC_VERSION__ - 0) >= 199901L
#define _PTHREAD_MUTEX_PAD(a)	.a = { 0, 0, 0 },
#else
#define _PTHREAD_MUTEX_PAD(a)	{ 0, 0, 0 },
#endif
#else
#define _PTHREAD_MUTEX_PAD(a)
#endif
	union {
		unsigned char ptm_ceiling;
		__pthread_spin_t ptm_unused;
	};
#ifdef __CPU_SIMPLE_LOCK_PAD
	__uint8_t	ptm_pad2[3];
#endif
	struct __pthread_st * __pthread_volatile ptm_owner;
	void * __pthread_volatile ptm_waiters;
	unsigned int	ptm_recursed;
	union {
		void	*ptm_spare2;	/* backwards compat; must be first */
		unsigned int ptm_futex;	/* shared and robust mutexes */
	};
};

#define	_PT_MUTEX_MAGIC	0x33330003
#define	_PT_MUTEX_DEAD	0xDEAD0003

#if (__STDC_VERSION__ - 0) >= 199901L
#define _PTHREAD_MUTEX_INI(a, b) .a = b
#define _PTHREAD_MUTEX_UNI(a) .a = 0
#define _PTHREAD_UNION_INI(a, b) .a = b
#else
#define _PTHREAD_MUTEX_INI(a, b) b
#define _PTHREAD_MUTEX_UNI(a) { 0 }
#define _PTHREAD_UNION_INI(a, b) { b }
#endif

#define _PTHREAD_MUTEX_INITIALIZER {					\
	_PTHREAD_MUTEX_INI(ptm_magic, _PT_MUTEX_MAGIC), 		\
	_PTHREAD_MUTEX_INI(ptm_errorcheck, __SIMPLELOCK_UNLOCKED),	\
	_PTHREAD_MUTEX_PAD(ptm_pad1)					\
	_PTHREAD_MUTEX_UNI(ptm_ceiling),				\
	_PTHREAD_MUTEX_PAD(ptm_pad2)					\
	_PTHREAD_MUTEX_INI(ptm_owner, __NULL),				\
	_PTHREAD_MUTEX_INI(ptm_waiters, __NULL),				\
	_PTHREAD_MUTEX_INI(ptm_recursed, 0),				\
	_PTHREAD_UNION_INI(ptm_spare2, __NULL),				\
}

struct	__pthread_once_st {
	struct __pthread_mutex_st pto_mutex;
	int	pto_done;
};

#define _PTHREAD_ONCE_INIT	{ _PTHREAD_MUTEX_INITIALIZER, 0 }

#endif /* _LIB_PTHREAD_ONCE_H */
