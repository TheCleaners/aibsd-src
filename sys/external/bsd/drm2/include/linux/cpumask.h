/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LINUX_CPUMASK_H_
#define _LINUX_CPUMASK_H_

#include <sys/param.h>
#include <sys/cpu.h>

#include <linux/numa.h>

/*
 * Sets of CPUs, as far as drivers look at them: the CPUs that are there,
 * which are those of the one node (<linux/numa.h>), and the empty set.
 */
struct cpumask {
	bool	cm_all;
};

static const struct cpumask linux_cpu_masks[2] __unused = {
	{ .cm_all = false }, { .cm_all = true }
};
#define	cpu_none_mask		(&linux_cpu_masks[0])
#define	cpu_online_mask		(&linux_cpu_masks[1])
#define	cpumask_of_node(node)	((void)(node), cpu_online_mask)

#define	nr_cpu_ids		((unsigned)ncpu)

static inline unsigned
cpumask_weight(const struct cpumask *mask)
{

	return mask->cm_all ? ncpu : 0;
}

/* At least nr_cpu_ids if the set is empty.  */
static inline unsigned
cpumask_first(const struct cpumask *mask)
{

	return mask->cm_all ? 0 : nr_cpu_ids;
}

#endif	/* _LINUX_CPUMASK_H_ */
