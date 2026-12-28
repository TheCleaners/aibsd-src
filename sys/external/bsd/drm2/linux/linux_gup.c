/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Pages of the current process for a device: pin_user_pages and
 * get_user_pages, on uvm_pin(9).
 *
 * Both do the same here: every page they return is pinned for as long as
 * the driver keeps it.  Linux tells short references from pins, and pins
 * from long-term ones, because it treats each differently at fork, at
 * writeback and when it moves pages; a uvm_pin holds against all of them.
 *
 * Linux leaves it to each driver to charge what it pins to somebody.  Most
 * do not, or in their own way, so the pages are charged here, to the user
 * who pins them.  A driver gives them back one by one, in any order and in
 * any context that can take a mutex, and has only the page to show; so there
 * is a record of each page, found by its frame number.  A page that several
 * users have pinned has one for each of them.  Which of those pins a driver
 * gives back cannot be told.  References that get_page took are not charged,
 * and those are taken first: while pins are left, so is somebody's charge.
 * Among users any order will do, it adds up when all are back.
 *
 * put_page and release_pages come here as well for such a page (see
 * folio_put), since that is how what get_user_pages returned is given back.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/cpu.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/radixtree.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pin.h>

#include <linux/err.h>
#include <linux/mm.h>
#include <linux/sched.h>

struct linux_upin {
	struct linux_upin	*lu_next;	/* same page, other user */
	struct uidinfo		*lu_uip;	/* NULL: not charged */
	unsigned long		lu_count;
};

static kmutex_t			linux_gup_lock;
static struct radix_tree	linux_gup_tree;	/* by page frame number */

void
linux_gup_init(void)
{

	mutex_init(&linux_gup_lock, MUTEX_DEFAULT, IPL_NONE);
	radix_tree_init_tree(&linux_gup_tree);
}

void
linux_gup_fini(void)
{

	KASSERTMSG(radix_tree_empty_tree_p(&linux_gup_tree),
	    "user pages left pinned at unload");
	radix_tree_fini_tree(&linux_gup_tree);
	mutex_destroy(&linux_gup_lock);
}

static uint64_t
linux_gup_key(struct page *page)
{

	return atop(VM_PAGE_TO_PHYS(&page->p_vmp));
}

/* Record one pin of a page, charged to uip.  */
static void
linux_gup_record(struct page *page, struct uidinfo *uip)
{
	const uint64_t key = linux_gup_key(page);
	struct linux_upin *head, *lu, *new = NULL;

	for (;;) {
		mutex_enter(&linux_gup_lock);
		head = radix_tree_lookup_node(&linux_gup_tree, key);
		for (lu = head; lu != NULL; lu = lu->lu_next) {
			if (lu->lu_uip == uip)
				break;
		}
		if (lu != NULL) {
			lu->lu_count++;
			break;
		}
		if (new == NULL) {
			mutex_exit(&linux_gup_lock);
			new = kmem_alloc(sizeof(*new), KM_SLEEP);
			new->lu_uip = uip;
			new->lu_count = 1;
			continue;
		}
		if (head != NULL) {
			new->lu_next = head->lu_next;
			head->lu_next = new;
			new = NULL;
			break;
		}
		new->lu_next = NULL;
		if (radix_tree_insert_node(&linux_gup_tree, key, new) == 0) {
			new = NULL;
			break;
		}
		mutex_exit(&linux_gup_lock);
		radix_tree_await_memory();
	}
	mutex_exit(&linux_gup_lock);
	if (new != NULL)
		kmem_free(new, sizeof(*new));
}

/* Take one pin of a page off the record: who was charged for it.  */
static struct uidinfo *
linux_gup_unrecord(struct page *page)
{
	const uint64_t key = linux_gup_key(page);
	struct linux_upin *head, *lu, *prev = NULL;
	struct uidinfo *uip;

	mutex_enter(&linux_gup_lock);
	head = radix_tree_lookup_node(&linux_gup_tree, key);
	KASSERTMSG(head != NULL, "page %p was not pinned with pin_user_pages "
	    "or get_user_pages", page);
	for (lu = head; lu != NULL && lu->lu_uip != NULL; lu = lu->lu_next)
		prev = lu;
	if (lu == NULL) {
		lu = head;
		prev = NULL;
	}
	uip = lu->lu_uip;
	if (--lu->lu_count > 0) {
		lu = NULL;
	} else if (prev != NULL) {
		prev->lu_next = lu->lu_next;
	} else if (lu->lu_next != NULL) {
		(void)radix_tree_replace_node(&linux_gup_tree, key,
		    lu->lu_next);
	} else {
		(void)radix_tree_remove_node(&linux_gup_tree, key);
	}
	mutex_exit(&linux_gup_lock);
	if (lu != NULL)
		kmem_free(lu, sizeof(*lu));
	return uip;
}

/*
 * Pin nr pages of the current process from start on.  Returns how many were
 * pinned, if any, or else why not.  The map must not be locked.
 */
static long
linux_gup(unsigned long start, unsigned long nr, unsigned int gup_flags,
    struct page **pages)
{
	struct uidinfo *uip;
	unsigned long done, i;
	int error;

	if (gup_flags & ~(FOLL_WRITE | FOLL_LONGTERM))
		return -EINVAL;
	if (nr == 0)
		return 0;

	/* A fault has the map locked.  */
	KASSERT(current->t_vmfault == NULL);
	if (current->mm == NULL)	/* a kernel thread */
		return -EFAULT;

	if (uvm_pin_charge(nr, &uip) != 0)
		return -ENOMEM;
	error = uvm_pin_getpages(current->mm, trunc_page(start), nr,
	    (gup_flags & FOLL_WRITE) ? UVM_PIN_WRITE : UVM_PIN_READ,
	    (struct vm_page **)pages, &done);
	for (i = 0; i < done; i++)
		linux_gup_record(pages[i], uip);
	if (done < nr)
		uvm_pin_uncharge(uip, nr - done);
	if (done > 0)
		return done;
	/* Memory of a kind that cannot be pinned is a bad address there.  */
	return error == ENOMEM ? -ENOMEM : -EFAULT;
}

/*
 * The callers of these two have the mmap lock, and expect to keep the
 * mapping they looked at; none does look, after the call.  Pages may have to
 * be brought in, and an entry of the map changed for that, which cannot be
 * done with the map locked: give the lock up meanwhile, as Linux itself does
 * where it is allowed to (FOLL_UNLOCKABLE).
 *
 * A driver may have buffers reserved here and wait for the map lock, behind
 * a writer that waits for a fault.  So no fault may wait for a reservation
 * with the map locked; none does, since linux_mmap.c lets every fault retry
 * (FAULT_FLAG_ALLOW_RETRY without FAULT_FLAG_TRIED), and drivers unlock
 * the map before they wait then.
 */
long
pin_user_pages(unsigned long start, unsigned long nr_pages,
    unsigned int gup_flags, struct page **pages)
{
	struct mm_struct *const mm = current->mm;
	long ret;

	if (mm == NULL)
		return -EFAULT;
	KASSERT(rw_lock_held(&mm->vm_map.lock));
	mmap_read_unlock(mm);
	ret = linux_gup(start, nr_pages, gup_flags, pages);
	mmap_read_lock(mm);
	return ret;
}

long
get_user_pages(unsigned long start, unsigned long nr_pages,
    unsigned int gup_flags, struct page **pages)
{

	return pin_user_pages(start, nr_pages, gup_flags, pages);
}

/* These are called without the lock.  */
int
pin_user_pages_fast(unsigned long start, int nr_pages,
    unsigned int gup_flags, struct page **pages)
{

	if (nr_pages < 0)
		return -EINVAL;
	return linux_gup(start, nr_pages, gup_flags, pages);
}

int
get_user_pages_fast(unsigned long start, int nr_pages,
    unsigned int gup_flags, struct page **pages)
{

	return pin_user_pages_fast(start, nr_pages, gup_flags, pages);
}

void
unpin_user_pages(struct page **pages, unsigned long npages)
{
	struct uidinfo *uip, *last = NULL;
	unsigned long i, n = 0;

	KASSERT(!cpu_intr_p());

	for (i = 0; i < npages; i++) {
		/* While it is pinned nobody else can have its number.  */
		uip = linux_gup_unrecord(pages[i]);
		uvm_page_unpin(&pages[i]->p_vmp);
		if (uip != last) {
			if (last != NULL)
				uvm_pin_uncharge(last, n);
			last = uip;
			n = 0;
		}
		n++;
	}
	if (last != NULL)
		uvm_pin_uncharge(last, n);
}

void
unpin_user_page(struct page *page)
{

	unpin_user_pages(&page, 1);
}

/*
 * What the device has written needs no mark: a pinned page that can be
 * written has been dirty since it was pinned, and stays so.
 */
void
unpin_user_pages_dirty_lock(struct page **pages, unsigned long npages,
    bool make_dirty)
{

	unpin_user_pages(pages, npages);
}

/*
 * For get_page: one more pin of a page that the caller holds.  It cannot
 * fail, so it is not charged.
 */
void
linux_gup_again(struct page *page)
{
	int error;

	error = uvm_page_repin(&page->p_vmp);
	if (error)
		panic("%s: too many references to page %p", __func__, page);
	linux_gup_record(page, NULL);
}
