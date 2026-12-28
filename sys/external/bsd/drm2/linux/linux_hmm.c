/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Interval notifiers and hmm_range_fault; see <linux/mmu_notifier.h> and
 * <linux/hmm.h>.
 *
 * They are mirrors (uvm_mirror(9)), nearly one to one.  One thing differs:
 * when Linux's driver removes the notifier of an object the device may still
 * be using the memory, and only unmaps it for DMA when it has finished (TTM's
 * delayed delete).  The mirror has to be held until then, or the pages would
 * go to somebody else.  The driver does not say so, but to use pages it has to
 * map them (dma_map_sgtable): there the mirrors that have the first page of
 * the table are looked up and held.  To hold one that the table is not of does
 * no harm.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/queue.h>

#include <uvm/uvm.h>
#include <uvm/uvm_mirror.h>
#include <uvm/uvm_pin.h>

#include <linux/dma-mapping.h>
#include <linux/hmm.h>
#include <linux/mm.h>
#include <linux/mmu_notifier.h>
#include <linux/scatterlist.h>

#define	MNI_NHASH	256
static kmutex_t mni_lock;
static LIST_HEAD(, mmu_interval_notifier) mni_hash[MNI_NHASH]; /* mni_lock */
volatile unsigned linux_interval_notifiers;

struct linux_sgt_hold {
	size_t			sh_max;
	size_t			sh_n;
	struct uvm_mirror	*sh_mirror[];
};

void
linux_hmm_init(void)
{

	mutex_init(&mni_lock, MUTEX_DEFAULT, IPL_NONE);
	for (size_t i = 0; i < MNI_NHASH; i++)
		LIST_INIT(&mni_hash[i]);
}

void
linux_hmm_fini(void)
{

	KASSERT(linux_interval_notifiers == 0);
	mutex_destroy(&mni_lock);
}

static void
mmu_interval_invalidate(void *arg, vaddr_t start, vaddr_t end,
    enum uvm_mirror_why why, u_long seq)
{
	static const enum mmu_notifier_event events[] = {
		[UVM_MIRROR_UNMAP] = MMU_NOTIFY_UNMAP,
		[UVM_MIRROR_PROTECT] = MMU_NOTIFY_PROTECTION_VMA,
		[UVM_MIRROR_CLEAR] = MMU_NOTIFY_CLEAR,
		[UVM_MIRROR_FORK] = MMU_NOTIFY_PROTECTION_PAGE,
		[UVM_MIRROR_EXIT] = MMU_NOTIFY_RELEASE,
		[UVM_MIRROR_RECLAIM] = MMU_NOTIFY_CLEAR,
	};
	struct mmu_interval_notifier *mni = arg;
	const struct mmu_notifier_range range = {
		.mm = mni->mm,
		.start = start,
		.end = end,
		.flags = MMU_NOTIFIER_RANGE_BLOCKABLE,
		.event = events[why],
	};
	bool ok __diagused;

	/*
	 * It may leave invalidate_seq alone, if its device does not use the
	 * range yet (amdkfd restoring a process): then hmm_range_fault
	 * finds out from the mirror.
	 */
	ok = (*mni->ops->invalidate)(mni, &range, seq);
	KASSERT(ok);
}

static const struct uvm_mirror_ops mmu_interval_mirror_ops = {
	.umo_invalidate = mmu_interval_invalidate,
};

/*
 * mmu_interval_notifier_insert(mni, mm, start, length, ops)
 *
 *	Have ops->invalidate called when mappings in [start, start + length)
 *	change.  The caller has a reference to mm (mmget).
 */
int
mmu_interval_notifier_insert(struct mmu_interval_notifier *mni,
    struct vmspace *mm, unsigned long start, unsigned long length,
    const struct mmu_interval_notifier_ops *ops)
{
	int error;

	mni->ops = ops;
	mni->mm = mm;
	mni->mni_start = start;
	mni->mni_hashed = false;
	error = uvm_mirror_create(mm, start, length, &mmu_interval_mirror_ops,
	    mni, &mni->mni_mirror, &mni->invalidate_seq);
	if (error != 0)
		return -error;
	atomic_inc_uint(&linux_interval_notifiers);
	return 0;
}

/*
 * mmu_interval_notifier_remove(mni)
 *
 *	No calls any more.  Waits for those that are being made.
 */
void
mmu_interval_notifier_remove(struct mmu_interval_notifier *mni)
{

	mutex_enter(&mni_lock);
	if (mni->mni_hashed)
		LIST_REMOVE(mni, mni_hash);
	mni->mni_hashed = false;
	mutex_exit(&mni_lock);
	uvm_mirror_remove(mni->mni_mirror);
	mni->mni_mirror = NULL;
	atomic_dec_uint(&linux_interval_notifiers);
}

unsigned long
mmu_interval_read_begin(struct mmu_interval_notifier *mni)
{

	return uvm_mirror_read_begin(mni->mni_mirror);
}

/*
 * hmm_range_fault(range)
 *
 *	The pages of range, for its notifier.  mm is locked for reading; the
 *	lock is released meanwhile, which Linux does as well where it has to
 *	wait.  -EBUSY if the range has changed since range->notifier_seq was
 *	read; -EFAULT also for memory that a device cannot have.
 */
int
hmm_range_fault(struct hmm_range *range)
{
	struct mmu_interval_notifier *mni = range->notifier;
	struct vmspace *mm = mni->mm;
	const size_t npages = (range->end - range->start) >> PAGE_SHIFT;
	unsigned long req = range->default_flags;
	unsigned long *pfns = range->hmm_pfns;
	uintptr_t slot;
	size_t i;
	int error;

	CTASSERT(sizeof(uintptr_t) == sizeof(pfns[0]));
	KASSERT(rw_lock_held(&mm->vm_map.lock));

	if (range->pfn_flags_mask != 0) {
		for (i = 0; i < npages; i++)
			req |= pfns[i] & range->pfn_flags_mask;
	}
	if ((req & HMM_PFN_REQ_FAULT) == 0)
		return -EINVAL;

	mmap_read_unlock(mm);
	error = uvm_mirror_getpages(mni->mni_mirror, range->start, npages,
	    UVM_PIN_READ | ((req & HMM_PFN_REQ_WRITE) != 0 ? UVM_PIN_WRITE :
	    0), range->notifier_seq, (uintptr_t *)pfns);
	mmap_read_lock(mm);
	if (error == EOPNOTSUPP)
		error = EFAULT;		/* what drivers know */
	if (error != 0)
		return -error;

	for (i = 0; i < npages; i++) {
		slot = pfns[i];
		pfns[i] = atop(VM_PAGE_TO_PHYS(UVM_MIRROR_PAGE(slot))) |
		    HMM_PFN_VALID |
		    ((slot & UVM_MIRROR_WRITE) != 0 ? HMM_PFN_WRITE : 0);
	}

	/* For dma_map_sgtable.  */
	if (range->start == mni->mni_start) {
		mutex_enter(&mni_lock);
		if (mni->mni_hashed)
			LIST_REMOVE(mni, mni_hash);
		mni->mni_pfn = pfns[0] & ~HMM_PFN_FLAGS;
		mni->mni_hashed = true;
		LIST_INSERT_HEAD(&mni_hash[mni->mni_pfn % MNI_NHASH], mni,
		    mni_hash);
		mutex_exit(&mni_lock);
	}
	return 0;
}

/*
 * linux_sgt_hold(sgt)
 *
 *	A device is going to use the pages of sgt: hold the mirrors they may
 *	be of, for linux_sgt_rele.  NULL if there are none.
 */
struct linux_sgt_hold *
linux_sgt_hold(struct sg_table *sgt)
{
	struct mmu_interval_notifier *mni;
	struct linux_sgt_hold *sh = NULL;
	unsigned long pfn;
	size_t n, max = 0;

	if (sgt->sgl == NULL || sg_page(sgt->sgl) == NULL)
		return NULL;
	pfn = page_to_pfn(sg_page(sgt->sgl)) + (sgt->sgl->offset >> PAGE_SHIFT);

	for (;;) {
		mutex_enter(&mni_lock);
		n = 0;
		LIST_FOREACH(mni, &mni_hash[pfn % MNI_NHASH], mni_hash) {
			if (mni->mni_pfn != pfn)
				continue;
			if (n < max)
				sh->sh_mirror[n] = mni->mni_mirror;
			n++;
		}
		if (n <= max)
			break;
		mutex_exit(&mni_lock);
		if (sh != NULL)
			kmem_free(sh, offsetof(struct linux_sgt_hold,
			    sh_mirror[max]));
		max = n;
		sh = kmem_alloc(offsetof(struct linux_sgt_hold,
		    sh_mirror[max]), KM_SLEEP);
		sh->sh_max = max;
	}
	for (size_t i = 0; i < n; i++)
		uvm_mirror_hold(sh->sh_mirror[i]);
	mutex_exit(&mni_lock);
	if (sh != NULL)
		sh->sh_n = n;
	return sh;
}

void
linux_sgt_rele(struct linux_sgt_hold *sh)
{

	for (size_t i = 0; i < sh->sh_n; i++)
		uvm_mirror_rele(sh->sh_mirror[i]);
	kmem_free(sh, offsetof(struct linux_sgt_hold, sh_mirror[sh->sh_max]));
}
