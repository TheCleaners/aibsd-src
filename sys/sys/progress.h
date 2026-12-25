/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _SYS_PROGRESS_H_
#define _SYS_PROGRESS_H_

#include <sys/types.h>

/*
 * How far a program got, as the CPU counted it.  Only from the clock ticks
 * between which a CPU ran nothing else: the three belong together, but say
 * nothing about the whole time the program ran.
 */
struct progress {
	uint64_t	pg_ins;		/* instructions it completed */
	uint64_t	pg_act;		/* clock cycles that took */
	uint64_t	pg_ref;		/* the same time at a constant rate */
};

#ifdef _KERNEL
struct cpu_info;
struct lwp;
struct proc;

/* What the CPUs provide.  Both run on the CPU in question. */
struct progress_ops {
	void	(*po_enable)(void);
	void	(*po_read)(struct progress *);
};

extern u_int progress_on;

void	progress_attach(const struct progress_ops *);
void	progress_switch(struct cpu_info *, const struct lwp *);
void	progress_tick(struct cpu_info *);
void	progress_lwp_exit(struct proc *, struct lwp *);
#endif

#endif /* _SYS_PROGRESS_H_ */
