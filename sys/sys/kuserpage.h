/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A page that the kernel shares with every process, which can only read
 * it: what would otherwise take a system call that merely fetches a few
 * words.  Its address is in the auxiliary vector (AT_KUSERPAGE).  Only
 * libc and ld.elf_so are to use it: the layout may change with
 * KUP_VERSION, and then libc makes the system calls.
 *
 * The layout is the same for 32-bit and 64-bit programs.
 */

#ifndef _SYS_KUSERPAGE_H_
#define	_SYS_KUSERPAGE_H_

#include <sys/types.h>

#define	KUP_VERSION		1

/*
 * What clock_gettime(2) computes the time from: at the count kc_count of
 * a counter that programs can read, kc_uptime had passed since boot; each
 * count since is kc_scale * 2^-64 seconds.
 *
 * kc_gen is odd while the kernel changes the rest, and different after.
 */
struct kup_clock {
	uint32_t	kc_gen;
	uint32_t	kc_counter;	/* KUP_COUNTER_* */
	uint64_t	kc_mask;	/* of the counter */
	uint64_t	kc_count;
	uint64_t	kc_scale;
	uint64_t	kc_large_delta;	/* more counts take 128 bits */
	int64_t		kc_uptime_sec;
	uint64_t	kc_uptime_frac;	/* 2^-64 s */
	int64_t		kc_boottime_sec; /* added for CLOCK_REALTIME */
	uint64_t	kc_boottime_frac;
};

/* How to read the counter.  The numbers are the same on all machines. */
#define	KUP_COUNTER_NONE	0	/* not at all: ask the kernel */
#define	KUP_COUNTER_TSC_LFENCE	1	/* x86: lfence; rdtsc */
#define	KUP_COUNTER_TSC_MFENCE	2	/* x86: mfence; rdtsc */
#define	KUP_COUNTER_TSC_RDTSCP	3	/* x86: rdtscp */
#define	KUP_COUNTER_CNTVCT	4	/* arm: isb; the virtual counter */
#define	KUP_COUNTER_RDTIME	5	/* riscv: fence; rdtime */
#define	KUP_COUNTER_CNTPCT	6	/* arm: isb; the physical counter */

struct kuserpage {
	uint32_t	kup_version;
	uint32_t	kup_entropy_epoch; /* kern.entropy.epoch */
	uint32_t	kup_spare[14];
	struct kup_clock kup_clock;	/* in cache lines of its own */
};

#ifdef _KERNEL
struct emul;
struct proc;

extern struct kuserpage *kuserpage;	/* NULL until there is one */

void	kuserpage_init(void);
int	kuserpage_map(struct proc *, const struct emul *, vaddr_t *);
#endif

#endif	/* !_SYS_KUSERPAGE_H_ */
