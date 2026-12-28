/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The part of C11 <stdatomic.h> that nvport uses.  The compiler's own is
 * in no directory a kernel is compiled with.
 */
#ifndef NVIDIA_CORE_STDATOMIC_H
#define	NVIDIA_CORE_STDATOMIC_H

typedef enum {
	memory_order_relaxed = __ATOMIC_RELAXED,
	memory_order_consume = __ATOMIC_CONSUME,
	memory_order_acquire = __ATOMIC_ACQUIRE,
	memory_order_release = __ATOMIC_RELEASE,
	memory_order_acq_rel = __ATOMIC_ACQ_REL,
	memory_order_seq_cst = __ATOMIC_SEQ_CST
} memory_order;

#ifdef __clang__
/* clang's __atomic_* do not take _Atomic objects. */
#define	atomic_thread_fence(o)		__c11_atomic_thread_fence(o)
#define	atomic_load_explicit(p, o)	__c11_atomic_load((p), (o))
#define	atomic_store_explicit(p, v, o)	__c11_atomic_store((p), (v), (o))
#define	atomic_fetch_add_explicit(p, v, o) __c11_atomic_fetch_add((p), (v), (o))
#define	atomic_fetch_sub_explicit(p, v, o) __c11_atomic_fetch_sub((p), (v), (o))
#define	atomic_fetch_and_explicit(p, v, o) __c11_atomic_fetch_and((p), (v), (o))
#define	atomic_fetch_or_explicit(p, v, o) __c11_atomic_fetch_or((p), (v), (o))
#define	atomic_fetch_xor_explicit(p, v, o) __c11_atomic_fetch_xor((p), (v), (o))
#define	atomic_compare_exchange_strong_explicit(p, e, v, s, f)		      \
	__c11_atomic_compare_exchange_strong((p), (e), (v), (s), (f))
#else
#define	atomic_thread_fence(o)		__atomic_thread_fence(o)
#define	atomic_load_explicit(p, o)	__atomic_load_n((p), (o))
#define	atomic_store_explicit(p, v, o)	__atomic_store_n((p), (v), (o))
#define	atomic_fetch_add_explicit(p, v, o) __atomic_fetch_add((p), (v), (o))
#define	atomic_fetch_sub_explicit(p, v, o) __atomic_fetch_sub((p), (v), (o))
#define	atomic_fetch_and_explicit(p, v, o) __atomic_fetch_and((p), (v), (o))
#define	atomic_fetch_or_explicit(p, v, o) __atomic_fetch_or((p), (v), (o))
#define	atomic_fetch_xor_explicit(p, v, o) __atomic_fetch_xor((p), (v), (o))
#define	atomic_compare_exchange_strong_explicit(p, e, v, s, f)		      \
	__atomic_compare_exchange_n((p), (e), (v), 0, (s), (f))
#endif

#endif
