/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _TESTS_MODULES_KMEM_LOAD_H_
#define	_TESTS_MODULES_KMEM_LOAD_H_

#include <sys/types.h>

/*
 * sysctl kern.kmem_load.run: a struct kmem_load_req is written, and the
 * struct kmem_load_res read when the threads are done.
 */
#define	KL_SAME		0	/* each CPU for itself, a few at a time */
#define	KL_CROSS	1	/* pairs: one allocates, the other frees */
#define	KL_BURST	2	/* many are allocated, then all freed */
#define	KL_MIXED	3	/* all sizes, freed in another order */
#define	KL_NPATTERN	4

#define	KL_MAXTHREAD	256

struct kmem_load_req {
	uint32_t	kq_pattern;
	uint32_t	kq_nthread;
	uint32_t	kq_ms;		/* for how long */
	uint32_t	kq_size;	/* bytes; the largest for KL_MIXED */
	uint32_t	kq_burst;	/* objects for KL_BURST */
	uint32_t	kq_spare;
	uint16_t	kq_cpu[KL_MAXTHREAD];	/* the CPU of each thread; the
						   pairs are neighbours */
};

struct kmem_load_res {
	uint64_t	kr_ops;		/* objects allocated and freed */
	uint64_t	kr_cpu_ns;	/* time of all threads */
	uint64_t	kr_wall_ns;	/* longest time of a thread */
	uint64_t	kr_min_ops;	/* of the slowest thread */
	uint64_t	kr_max_ops;	/* of the fastest */
};

#endif /* _TESTS_MODULES_KMEM_LOAD_H_ */
