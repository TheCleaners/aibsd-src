/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * MMU notifiers for the end of an address space; see
 * <linux/mmu_notifier.h>.  Those for a range are in linux_hmm.c.
 *
 * A driver embeds the notifier in what it keeps for a process.
 * mmu_notifier_get finds the one of its kind for an address space or has
 * alloc_notifier make it, mmu_notifier_put gives it back, and the last put
 * calls free_notifier.  In between, release is called once if the address
 * space ends; it usually does the last put itself.
 *
 * The notifier holds the vmspace, not its mappings (mmgrab), so that no
 * other address space can have the same pointer while the driver knows the
 * process by it.
 *
 * The last put and the end of the address space can come at the same time,
 * from a driver that is unloaded and a process that exits.  The hook is
 * either taken back in time, or called; then what it uses stays until it
 * has returned, and it calls free_notifier itself.  mmu_notifier_synchronize
 * waits for that, so that the driver's code may go.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/condvar.h>
#include <sys/mutex.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <uvm/uvm_extern.h>

#include <linux/err.h>
#include <linux/mmu_notifier.h>
#include <linux/sched.h>
#include <linux/sched/mm.h>

static kmutex_t mn_lock;
static kcondvar_t mn_cv;	/* a hook has returned */
static LIST_HEAD(, mmu_notifier) mn_notifiers =
    LIST_HEAD_INITIALIZER(mn_notifiers);
static unsigned mn_orphans;	/* last put done, but the hook still runs */

void
linux_mmu_notifier_init(void)
{

	mutex_init(&mn_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&mn_cv, "lnxmmun");
}

void
linux_mmu_notifier_fini(void)
{

	KASSERT(LIST_EMPTY(&mn_notifiers));
	KASSERT(mn_orphans == 0);
	cv_destroy(&mn_cv);
	mutex_destroy(&mn_lock);
}

static void
mmu_notifier_free(struct mmu_notifier *mn)
{
	struct vmspace *const mm = mn->mm;

	(*mn->ops->free_notifier)(mn);
	mmdrop(mm);
}

/* The last reference to the address space has gone.  */
static void
mmu_notifier_hook(struct vmspace *mm, struct uvmspace_hook *vh)
{
	struct mmu_notifier *mn = container_of(vh, struct mmu_notifier,
	    mn_hook);
	bool last;

	/* The exiting process's tasks have no mm any more: let them know.  */
	(void)current;

	if (mn->ops->release != NULL)
		(*mn->ops->release)(mn, mm);

	mutex_enter(&mn_lock);
	mn->mn_ended = true;
	last = mn->mn_users == 0;
	mutex_exit(&mn_lock);

	if (last)
		mmu_notifier_free(mn);

	mutex_enter(&mn_lock);
	if (last) {
		KASSERT(mn_orphans > 0);
		mn_orphans--;
	}
	cv_broadcast(&mn_cv);
	mutex_exit(&mn_lock);
}

/*
 * mmu_notifier_get(ops, mm)
 *
 *	The notifier with these operations for mm, one more user of it.
 *	The caller has a reference to mm (mmget).
 */
struct mmu_notifier *
mmu_notifier_get(const struct mmu_notifier_ops *ops, struct vmspace *mm)
{
	struct mmu_notifier *mn;

	mutex_enter(&mn_lock);
	LIST_FOREACH(mn, &mn_notifiers, mn_list) {
		if (mn->ops == ops && mn->mm == mm) {
			mn->mn_users++;
			goto out;
		}
	}
	mn = (*ops->alloc_notifier)(mm);
	if (IS_ERR(mn))
		goto out;
	mn->ops = ops;
	mn->mm = mm;
	mn->mn_users = 1;
	mn->mn_ended = false;
	mn->mn_hook.vh_func = mmu_notifier_hook;
	LIST_INSERT_HEAD(&mn_notifiers, mn, mn_list);
	mmgrab(mm);
	uvmspace_hook(mm, &mn->mn_hook);
out:	mutex_exit(&mn_lock);
	return mn;
}

void
mmu_notifier_put(struct mmu_notifier *mn)
{
	bool now;

	mutex_enter(&mn_lock);
	KASSERT(mn->mn_users > 0);
	if (--mn->mn_users > 0) {
		mutex_exit(&mn_lock);
		return;
	}
	LIST_REMOVE(mn, mn_list);
	now = mn->mn_ended || uvmspace_unhook(mn->mm, &mn->mn_hook);
	if (!now)
		mn_orphans++;	/* the hook frees it */
	mutex_exit(&mn_lock);

	if (now)
		mmu_notifier_free(mn);
}

/* Whether a hook has been taken for its call and has not returned.  */
static bool
mmu_notifier_running(void)
{
	struct mmu_notifier *mn;

	KASSERT(mutex_owned(&mn_lock));
	if (mn_orphans > 0)
		return true;
	LIST_FOREACH(mn, &mn_notifiers, mn_list) {
		if (!mn->mn_ended && !uvmspace_hooked(mn->mm, &mn->mn_hook))
			return true;
	}
	return false;
}

/*
 * mmu_notifier_synchronize()
 *
 *	Wait until no release or free_notifier runs, and until those that
 *	follow from an earlier mmu_notifier_put have.
 */
void
mmu_notifier_synchronize(void)
{

	mutex_enter(&mn_lock);
	while (mmu_notifier_running())
		cv_wait(&mn_cv, &mn_lock);
	mutex_exit(&mn_lock);
}
