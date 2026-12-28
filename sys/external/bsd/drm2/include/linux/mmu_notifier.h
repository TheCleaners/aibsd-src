/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LINUX_MMU_NOTIFIER_H_
#define _LINUX_MMU_NOTIFIER_H_

#include <sys/types.h>
#include <sys/queue.h>

#include <uvm/uvm_extern.h>

#include <linux/mm_types.h>
#include <linux/srcu.h>

/*
 * MMU notifiers: telling a driver when a process's mappings change.
 *
 * Of that there is one part: the end of an address space
 * (linux_mmu_notifier.c, on uvmspace_hook(9)), which amdkfd stops a
 * process's queues at.  Changes of single mappings, which buffers on
 * process memory (userptr) need, are not reported by UVM yet (plan, core
 * change 3): an operation that asks for them does not compile, and the
 * types of interval notifiers are only there for drivers to embed.
 */
struct mmu_notifier;
struct mmu_interval_notifier_ops;
struct mmu_notifier_range;

struct mmu_notifier_ops {
	/*
	 * The address space ends: the last process with it exits or runs
	 * another program.  Its memory is still mapped, but no program
	 * runs in it any more.  May sleep.
	 */
	void	(*release)(struct mmu_notifier *, struct mm_struct *);

	/* For mmu_notifier_get and mmu_notifier_put.  */
	struct mmu_notifier *
		(*alloc_notifier)(struct mm_struct *);
	void	(*free_notifier)(struct mmu_notifier *);
};

struct mmu_notifier {
	const struct mmu_notifier_ops	*ops;
	struct mm_struct		*mm;

	/* linux_mmu_notifier.c */
	struct uvmspace_hook		mn_hook;
	LIST_ENTRY(mmu_notifier)	mn_list;
	unsigned			mn_users;
	bool				mn_ended;	/* release is done */
};

struct mmu_interval_notifier {
	const struct mmu_interval_notifier_ops	*ops;
	struct mm_struct		*mm;
	unsigned long			invalidate_seq;
};

/* For a callback that is never made.  */
static inline void
mmu_interval_set_seq(struct mmu_interval_notifier *mni, unsigned long seq)
{
	WRITE_ONCE(mni->invalidate_seq, seq);
}

#define	mmu_notifier_get		linux_mmu_notifier_get
#define	mmu_notifier_put		linux_mmu_notifier_put
#define	mmu_notifier_synchronize	linux_mmu_notifier_synchronize

struct mmu_notifier *
	mmu_notifier_get(const struct mmu_notifier_ops *, struct mm_struct *);
void	mmu_notifier_put(struct mmu_notifier *);
void	mmu_notifier_synchronize(void);

void	linux_mmu_notifier_init(void);
void	linux_mmu_notifier_fini(void);

#endif	/* _LINUX_MMU_NOTIFIER_H_ */
