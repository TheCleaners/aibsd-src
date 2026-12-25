/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What the kernel lets programs read without a system call
 * (sys/kuserpage.h).  All of this may run in a signal handler, at any
 * point of itself.
 */

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD$");
#endif /* LIBC_SCCS and not lint */

#include "namespace.h"

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/auxv.h>
#include <sys/time.h>

#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

#include "kuserpage_private.h"

#ifdef _LP64
typedef Aux64Info	aux_t;
#else
typedef Aux32Info	aux_t;
#endif

const struct kuserpage *
__kuserpage(void)
{
	/* What "page" points to if the kernel has none for us. */
	static const struct kuserpage none;
	static const struct kuserpage *page;	/* NULL: not known yet */
	const struct kuserpage *p = __atomic_load_n(&page,
	    __ATOMIC_RELAXED);
	const aux_t *aux;

	if (__predict_false(p == NULL)) {
		if ((aux = _dlauxinfo()) == NULL)
			return NULL;	/* the program is about to start */
		p = &none;
		for (; aux->a_type != AT_NULL; aux++) {
			if (aux->a_type == AT_KUSERPAGE) {
				p = (const void *)(uintptr_t)aux->a_v;
				break;
			}
		}
		if (p->kup_version != KUP_VERSION)
			p = &none;
		__atomic_store_n(&page, p, __ATOMIC_RELAXED);
	}
	return p == &none ? NULL : p;
}

/*
 * Read the counter, not before what precedes in the program.
 */
static inline bool
counter_read(uint32_t how, uint64_t *countp)
{
#if defined(__x86_64__) || defined(__i386__)
	uint32_t lo, hi;

	switch (how) {
	case KUP_COUNTER_TSC_RDTSCP:
		__asm volatile("rdtscp" : "=a"(lo), "=d"(hi) : : "ecx",
		    "memory");
		break;
	case KUP_COUNTER_TSC_LFENCE:
		__asm volatile("lfence; rdtsc" : "=a"(lo), "=d"(hi) : :
		    "memory");
		break;
	case KUP_COUNTER_TSC_MFENCE:
		__asm volatile("mfence; rdtsc" : "=a"(lo), "=d"(hi) : :
		    "memory");
		break;
	default:
		return false;
	}
	*countp = (uint64_t)hi << 32 | lo;
	return true;
#elif defined(__aarch64__)
	switch (how) {
	case KUP_COUNTER_CNTVCT:
		__asm volatile("isb; mrs %0, cntvct_el0" : "=r"(*countp) : :
		    "memory");
		return true;
	case KUP_COUNTER_CNTPCT:
		__asm volatile("isb; mrs %0, cntpct_el0" : "=r"(*countp) : :
		    "memory");
		return true;
	default:
		return false;
	}
#elif defined(__arm__) && defined(_ARM_ARCH_7) && !defined(__thumb__)
	switch (how) {
	case KUP_COUNTER_CNTVCT:
		__asm volatile("isb; mrrc p15, 1, %Q0, %R0, c14" :
		    "=r"(*countp) : : "memory");
		return true;
	case KUP_COUNTER_CNTPCT:
		__asm volatile("isb; mrrc p15, 0, %Q0, %R0, c14" :
		    "=r"(*countp) : : "memory");
		return true;
	default:
		return false;
	}
#elif defined(__riscv) && __riscv_xlen == 64
	if (how != KUP_COUNTER_RDTIME)
		return false;
	__asm volatile("fence r, i; rdtime %0; fence i, r" : "=r"(*countp) : :
	    "memory");
	return true;
#else
	return false;
#endif
}

/*
 * bt += count * scale, as bintime_add_tc_delta() does it in the kernel.
 */
static inline void
bintime_add_counts(struct bintime *bt, uint64_t scale, uint64_t large,
    uint64_t count)
{
	if (__predict_false(count > large)) {
		const uint64_t a = scale >> 32, b = scale & 0xffffffff;
		const uint64_t c = count >> 32, d = count & 0xffffffff;
		const uint64_t bd = b * d, ad = a * d, bc = b * c;
		const uint64_t mid = (bd >> 32) + (ad & 0xffffffff) +
		    (bc & 0xffffffff);

		bt->sec += (time_t)(a * c + (ad >> 32) + (bc >> 32) +
		    (mid >> 32));
		bintime_addx(bt, mid << 32 | (bd & 0xffffffff));
		return;
	}
	bintime_addx(bt, scale * count);
}

bool
__kuserclock(struct bintime *bt, bool realtime)
{
	const struct kuserpage *kup = __kuserpage();
	const volatile struct kup_clock *kc;
	uint64_t mask, base, count, scale, large;
	struct bintime boottime;
	uint32_t gen;
	u_int tries;

	if (kup == NULL)
		return false;
	kc = &kup->kup_clock;

	/*
	 * The kernel changes it within a microsecond.  If that seems to
	 * take longer its CPU, a virtual one, may not be running.
	 */
	for (tries = 0; tries < 100; tries++) {
		gen = kc->kc_gen;
		membar_acquire();
		if (__predict_false((gen & 1) != 0))
			continue;
		mask = kc->kc_mask;
		base = kc->kc_count;
		scale = kc->kc_scale;
		large = kc->kc_large_delta;
		bt->sec = (time_t)kc->kc_uptime_sec;
		bt->frac = kc->kc_uptime_frac;
		boottime.sec = (time_t)kc->kc_boottime_sec;
		boottime.frac = kc->kc_boottime_frac;
		if (!counter_read(kc->kc_counter, &count))
			return false;
		membar_acquire();
		if (__predict_false(gen != kc->kc_gen))
			continue;

		/* A little back, as another CPU sees it, is no time. */
		count = (count - base) & mask;
		if (__predict_false(count > mask / 2) && mask > UINT32_MAX)
			count = 0;
		bintime_add_counts(bt, scale, large, count);
		if (realtime)
			bintime_add(bt, &boottime);
		return true;
	}
	return false;
}
