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
 * There are two kinds.  A struct mmu_notifier learns of
 * the end of an address space (uvmspace_hook(9)); its other operations, for
 * changes of any mapping, do not exist: a driver that asks for them does not
 * compile.  A struct mmu_interval_notifier learns of the changes in one range
 * (uvm_mirror(9)), and hmm_range_fault (<linux/hmm.h>) gets it the pages.
 */
struct mmu_notifier;
struct mmu_interval_notifier;
struct uvm_mirror;
struct sg_table;

enum mmu_notifier_event {
	MMU_NOTIFY_UNMAP = 0,
	MMU_NOTIFY_CLEAR,
	MMU_NOTIFY_PROTECTION_VMA,
	MMU_NOTIFY_PROTECTION_PAGE,
	MMU_NOTIFY_SOFT_DIRTY,
	MMU_NOTIFY_RELEASE,
	MMU_NOTIFY_MIGRATE,
	MMU_NOTIFY_EXCLUSIVE,
};

#define	MMU_NOTIFIER_RANGE_BLOCKABLE	0x1

struct mmu_notifier_range {
	struct mm_struct	*mm;
	unsigned long		start;
	unsigned long		end;
	unsigned		flags;
	enum mmu_notifier_event	event;
	void			*owner;
};

/* Always: the page daemon calls nobody.  */
static inline bool
mmu_notifier_range_blockable(const struct mmu_notifier_range *range)
{
	return (range->flags & MMU_NOTIFIER_RANGE_BLOCKABLE) != 0;
}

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

struct mmu_interval_notifier_ops {
	/*
	 * Stop the device using the range, and wait until it has.  Calls
	 * mmu_interval_set_seq under the lock that the driver has when it
	 * calls mmu_interval_read_retry.  The map may be locked.
	 */
	bool	(*invalidate)(struct mmu_interval_notifier *,
		    const struct mmu_notifier_range *, unsigned long);
};

struct mmu_interval_notifier {
	const struct mmu_interval_notifier_ops	*ops;
	struct mm_struct		*mm;
	unsigned long			invalidate_seq;

	/* linux_hmm.c */
	struct uvm_mirror		*mni_mirror;
	unsigned long			mni_start;
	unsigned long			mni_pfn;	/* of mni_start */
	bool				mni_hashed;
	LIST_ENTRY(mmu_interval_notifier) mni_hash;
};

static inline void
mmu_interval_set_seq(struct mmu_interval_notifier *mni, unsigned long seq)
{
	WRITE_ONCE(mni->invalidate_seq, seq);
}

/* Whether the range has changed since mmu_interval_read_begin.  */
static inline bool
mmu_interval_read_retry(struct mmu_interval_notifier *mni, unsigned long seq)
{
	return READ_ONCE(mni->invalidate_seq) != seq;
}

/* The same without the driver's lock: a hint.  */
static inline bool
mmu_interval_check_retry(struct mmu_interval_notifier *mni, unsigned long seq)
{
	return READ_ONCE(mni->invalidate_seq) != seq;
}

#define	mmu_interval_notifier_insert	linux_mmu_interval_notifier_insert
#define	mmu_interval_notifier_remove	linux_mmu_interval_notifier_remove
#define	mmu_interval_read_begin		linux_mmu_interval_read_begin

int	mmu_interval_notifier_insert(struct mmu_interval_notifier *,
	    struct mm_struct *, unsigned long, unsigned long,
	    const struct mmu_interval_notifier_ops *);
void	mmu_interval_notifier_remove(struct mmu_interval_notifier *);
unsigned long
	mmu_interval_read_begin(struct mmu_interval_notifier *);

#define	mmu_notifier_get		linux_mmu_notifier_get
#define	mmu_notifier_put		linux_mmu_notifier_put
#define	mmu_notifier_synchronize	linux_mmu_notifier_synchronize

struct mmu_notifier *
	mmu_notifier_get(const struct mmu_notifier_ops *, struct mm_struct *);
void	mmu_notifier_put(struct mmu_notifier *);
void	mmu_notifier_synchronize(void);

void	linux_hmm_init(void);
void	linux_hmm_fini(void);
void	linux_mmu_notifier_init(void);
void	linux_mmu_notifier_fini(void);

#endif	/* _LINUX_MMU_NOTIFIER_H_ */
