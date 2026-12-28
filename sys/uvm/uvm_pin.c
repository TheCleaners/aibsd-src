/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * uvm_pin.c: long-term pins of user memory
 *
 * A driver gives pages of a process to a device and keeps them for as long
 * as it likes.  Until it unpins them they are not freed, not paged out and
 * not moved, and as long as the process has the memory mapped, what it sees
 * there is what the device sees.  The process may do what it wants meanwhile:
 *
 *	munmap, exit	uvm_pagefree() takes the page's identity and leaves
 *			the page to its pins; the last uvm_page_unpin() frees
 *			it.
 *	fork		the child gets copies of pinned anonymous pages
 *			(amap_copy), so the parent never has to copy one: the
 *			copy would be the parent's, and the device would go
 *			on with the old page.
 *	pageout,	pinned pages are wired, which all of these respect.
 *	relocation,
 *	loans
 *
 * For a page to be pinned it must be the process's own already: not shared
 * copy-on-write, not on loan.  That holds for a pin that only reads, too: a
 * later write by the process would else make a copy the device does not know.
 * So any pin in a private mapping is of an anon with one reference.
 *
 * Pages of objects are pinned as they are.  Those of anonymous objects (shared
 * memory, tmpfs) can be written; those of vnodes cannot, since writeback makes
 * a page clean and nobody would notice what the device writes after that.
 * Mappings of devices have no pages to pin.
 *
 * tests/models/uvm/UvmPin.tla is a model of this.
 *
 * Lock order: map, amap, object, page interlock, as in a fault.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include "opt_uvm.h"
#include "opt_vmswap.h"

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/proc.h>
#include <sys/resourcevar.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/uidinfo.h>

#include <uvm/uvm.h>
#include <uvm/uvm_mirror.h>
#include <uvm/uvm_pin.h>

/* Pages to pin before the locks are given up for a moment. */
#define	UVM_PIN_BATCH	1024

struct uvm_pin {
	struct uidinfo	*up_uip;	/* who is charged */
	u_long		up_npages;
	struct vm_page	*up_pages[];
};

/*
 * Pages charged, by all users: vm.pin.charged.  A page that is pinned twice
 * is charged twice, as nobody can tell which pin will be the last to go.
 */
static u_long uvm_pin_charged;

/* The most of them, vm.pin.max; 0: as much as can be wired. */
static u_long uvm_pin_max;

/*
 * uvm_pin_charge: charge npages to the current user
 *
 * => the user is who counts, and not the process: pins outlive it.  The limit
 *    is the process's RLIMIT_MEMLOCK, for all pins of its user together, as
 *    RLIMIT_SBSIZE is for socket buffers.
 * => *uipp is what to give to uvm_pin_uncharge().
 * => fails with ENOMEM, and nothing is charged.
 */
int
uvm_pin_charge(u_long npages, struct uidinfo **uipp)
{
	struct uidinfo * const uip =
	    uid_find(kauth_cred_geteuid(curlwp->l_cred));
	const rlim_t limit =
	    curproc->p_rlimit[RLIMIT_MEMLOCK].rlim_cur >> PAGE_SHIFT;
	u_long max = atomic_load_relaxed(&uvm_pin_max);

	if (max == 0)
		max = uvmexp.wiredmax;
	max = MIN(max, LONG_MAX / 2);
	if (npages > max || npages > limit)
		return SET_ERROR(ENOMEM);

	/*
	 * Add first and look then: two that come at once may both fail,
	 * but never both succeed where there is room for one.
	 */
	if (atomic_add_long_nv(&uvm_pin_charged, npages) > max)
		goto fail;
	if (!chgpincnt(uip, npages, limit))
		goto fail;
	*uipp = uip;
	return 0;

fail:	atomic_add_long(&uvm_pin_charged, -(long)npages);
	return SET_ERROR(ENOMEM);
}

/*
 * uvm_pin_uncharge: undo uvm_pin_charge(), in one or more parts
 */
void
uvm_pin_uncharge(struct uidinfo *uip, u_long npages)
{

	KASSERT(npages <= atomic_load_relaxed(&uvm_pin_charged));
	(void)chgpincnt(uip, -(long)npages, 0);
	atomic_add_long(&uvm_pin_charged, -(long)npages);
}

/*
 * uvm_pin_anon: pin the page of an anon, if it can be as it is
 *
 * => amap write locked.
 * => returns ERESTART if it needs a fault first.
 */
static int
uvm_pin_anon(struct vm_amap *amap, struct vm_anon *anon, struct vm_page **pgp)
{
	struct vm_page * const pg = anon->an_page;
	int error;

	KASSERT(rw_write_held(amap->am_lock));
	KASSERT(anon->an_lock == amap->am_lock);

	if (anon->an_ref != 1 || pg == NULL ||
	    (pg->flags & PG_BUSY) != 0 || pg->loan_count != 0 ||
	    pg->uobject != NULL)
		return ERESTART;
	KASSERT(pg->uanon == anon);

	error = uvm_page_pin(pg);
	if (error != 0)
		return error;

	/* For fork, which would share the page otherwise. */
	amap->am_flags |= AMAP_PINNED;

	/*
	 * As when it is wired: it has no use for its swap slot, and nobody
	 * will see from the page what the device writes.
	 */
	uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
	uvm_anon_dropswap(anon);
	*pgp = pg;
	return 0;
}

/*
 * uvm_pin_object: pin a page of an object that is mapped shared
 *
 * => object write locked.
 * => marked: there was a write fault for this page just now.
 * => returns ERESTART if it needs a fault first, for *accessp.
 */
static int
uvm_pin_object(struct uvm_object *uobj, voff_t off, int advice, int flags,
    bool marked, vm_prot_t *accessp, struct vm_page **pgp)
{
	struct uvm_object *owner;
	struct vm_page *pg = NULL;
	int npages = 1, error;

	KASSERT(rw_write_held(uobj->vmobjlock));

	(void)(*uobj->pgops->pgo_get)(uobj, off, &pg, &npages, 0,
	    VM_PROT_READ, advice, PGO_LOCKED);
	KASSERT(rw_write_held(uobj->vmobjlock));
	if (npages == 0 || pg == NULL || pg == PGO_DONTCARE)
		return ERESTART;
	KASSERT((pg->flags & (PG_BUSY|PG_RELEASED)) == 0);

	/* tmpfs has the pages in another object, with the same lock. */
	owner = pg->uobject;
	KASSERT(owner->vmobjlock == uobj->vmobjlock);

	if (UVM_OBJ_IS_VNODE(owner)) {
		if ((flags & UVM_PIN_WRITE) != 0)
			return EOPNOTSUPP;
	} else if (!UVM_OBJ_IS_AOBJ(owner)) {
		return EOPNOTSUPP;
	}
	if (pg->loan_count != 0)
		return ERESTART;
	if (owner != uobj && (flags & UVM_PIN_WRITE) != 0 && !marked) {
		/* The file system has to learn that the file changes. */
		*accessp = VM_PROT_WRITE;
		return ERESTART;
	}
	if ((flags & UVM_PIN_MIRROR) != 0 && !uvm_mirror_object_use(owner))
		return EAGAIN;

	error = uvm_page_pin(pg);
	if (error != 0)
		return error;
	if (UVM_OBJ_IS_AOBJ(owner)) {
		uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
		uao_dropswap(owner, pg->offset >> PAGE_SHIFT);
	}
	*pgp = pg;
	return 0;
}

/*
 * uvm_pin_entry: pin up to npages pages at ufi->orig_rvaddr, all in the map
 * entry that ufi has
 *
 * => maps read locked, and stay so.
 * => *donep is how many were pinned, also with an error.
 * => ERESTART: the next one needs a fault for *accessp first.
 */
static int
uvm_pin_entry(struct uvm_faultinfo *ufi, u_long npages, int flags,
    bool marked, vm_prot_t *accessp, struct vm_page **pgs, u_long *donep)
{
	struct vm_map_entry * const entry = ufi->entry;
	struct vm_amap * const amap = entry->aref.ar_amap;
	struct uvm_object * const uobj = entry->object.uvm_obj;
	const bool private = uobj == NULL || UVM_ET_ISCOPYONWRITE(entry);
	const bool wired = VM_MAPENT_ISWIRED(entry);
	const vaddr_t start = ufi->orig_rvaddr - entry->start;
	bool uobjlocked = false;
	struct vm_anon *anon;
	u_long i;
	int error = 0;

	*donep = 0;
	*accessp = (flags & UVM_PIN_WRITE) != 0 ? VM_PROT_WRITE : VM_PROT_READ;

	if (uobj != NULL && (uobj->pgops->pgo_get == NULL ||
	    uobj->pgops->pgo_fault != NULL))
		return EOPNOTSUPP;

	/*
	 * A wired entry has one wiring of each page.  A fault that replaces
	 * a page cannot tell whether that one was wired already, and leaves
	 * it wired for good.  Where the entry can be written wiring has made
	 * all pages the process's own and there is none to replace.
	 */
	if (UVM_ET_ISNEEDSCOPY(entry))
		return wired ? EOPNOTSUPP : ERESTART;

	if (amap != NULL)
		amap_lock(amap, RW_WRITER);
	for (i = 0; i < npages; i++) {
		anon = amap == NULL ? NULL :
		    amap_lookup(&entry->aref, start + ptoa(i));
		if (anon != NULL) {
			error = uvm_pin_anon(amap, anon, &pgs[i]);
			if (error == ERESTART && wired && anon->an_ref > 1)
				error = EOPNOTSUPP;
		} else if (private) {
			error = wired && uobj != NULL ? EOPNOTSUPP : ERESTART;
		} else {
			if (!uobjlocked) {
				rw_enter(uobj->vmobjlock, RW_WRITER);
				uobjlocked = true;
			}
			/* Not to change a file that is refused then. */
			if ((entry->protection & VM_PROT_READ) != 0)
				*accessp = VM_PROT_READ;
			error = uvm_pin_object(uobj,
			    entry->offset + start + ptoa(i), entry->advice,
			    flags, marked && i == 0, accessp, &pgs[i]);
		}
		if (error != 0)
			break;
	}
	if (uobjlocked)
		rw_exit(uobj->vmobjlock);
	if (amap != NULL)
		amap_unlock(amap);
	*donep = i;
	return error;
}

/*
 * uvm_pin_getpages: pin npages pages of a process, from va on
 *
 * => nothing is charged: that is the caller's to do, before.
 * => nothing may be locked, and the vmspace must not go away.
 * => *donep is how many were pinned, in pgs[], also if there is an error.
 *    What to do with those is up to the caller.
 * => EAGAIN, only with UVM_PIN_MIRROR: an object is giving up pages.
 */
int
uvm_pin_getpages(struct vmspace *vm, vaddr_t va, u_long npages, int flags,
    struct vm_page **pgs, u_long *donep)
{
	struct vm_map * const map = &vm->vm_map;
	const vm_prot_t prot =
	    ((flags & UVM_PIN_READ) != 0 ? VM_PROT_READ : 0) |
	    ((flags & UVM_PIN_WRITE) != 0 ? VM_PROT_WRITE : 0);
	struct uvm_faultinfo ufi;
	u_long done, n;
	vm_prot_t access;
	bool marked = false;
	int error;

	ASSERT_SLEEPABLE();
	KASSERT(!VM_MAP_IS_KERNEL(map));
	KASSERT((va & PAGE_MASK) == 0);
	KASSERT(prot != 0);
	KASSERT((flags & ~(UVM_PIN_READ|UVM_PIN_WRITE|UVM_PIN_MIRROR)) == 0);

	error = 0;
	for (done = 0; done < npages; ) {
		ufi.orig_map = map;
		ufi.orig_rvaddr = va + ptoa(done);
		ufi.orig_size = PAGE_SIZE;
		if (!uvmfault_lookup(&ufi, false)) {
			error = EFAULT;
			break;
		}
		if ((ufi.entry->protection & prot) != prot) {
			uvmfault_unlockmaps(&ufi, false);
			error = EFAULT;
			break;
		}
		n = MIN(npages - done,
		    atop(ufi.entry->end - ufi.orig_rvaddr));
		error = uvm_pin_entry(&ufi, MIN(n, UVM_PIN_BATCH), flags,
		    marked, &access, pgs + done, &n);
		uvmfault_unlockmaps(&ufi, false);
		done += n;
		marked = false;
		if (error == 0) {
			preempt_point();
			continue;
		}
		if (error != ERESTART)
			break;

		/*
		 * Have the fault make a page that can be pinned.  The next
		 * look may still find something else, if others were faster.
		 */
		error = uvm_fault_internal(map, va + ptoa(done), access,
		    UVM_FAULT_PIN);
		if (error != 0) {
			if (error != ENOMEM && error != EIO)
				error = EFAULT;
			break;
		}
		marked = (access & VM_PROT_WRITE) != 0;
	}

	KASSERT(error == 0 || done < npages);
	KASSERT(error != 0 || done == npages);
	*donep = done;
	return error == 0 ? 0 : SET_ERROR(error);
}

/*
 * uvm_pin_putpages: unpin pages
 */
void
uvm_pin_putpages(struct vm_page * const *pgs, u_long npages)
{

	for (u_long i = 0; i < npages; i++) {
		uvm_page_unpin(pgs[i]);
		if ((i & (UVM_PIN_BATCH - 1)) == UVM_PIN_BATCH - 1 &&
		    !cpu_softintr_p())
			preempt_point();
	}
}

/*
 * uvm_pin: pin the pages of [va, va + len) of a process, all or none
 */
int
uvm_pin(struct vmspace *vm, vaddr_t va, vsize_t len, int flags,
    struct uvm_pin **upp)
{
	const vaddr_t start = trunc_page(va);
	struct uidinfo *uip;
	struct uvm_pin *up;
	u_long npages, done;
	int error;

	if (len == 0 || va + (len - 1) < va ||
	    round_page(va + len) <= start || VM_MAP_IS_KERNEL(&vm->vm_map) ||
	    (flags & (UVM_PIN_READ|UVM_PIN_WRITE)) == 0 ||
	    (flags & ~(UVM_PIN_READ|UVM_PIN_WRITE)) != 0)
		return SET_ERROR(EINVAL);
	npages = atop(round_page(va + len) - start);

	/* This comes first: it bounds the array as well. */
	error = uvm_pin_charge(npages, &uip);
	if (error != 0)
		return error;

	up = kmem_alloc(offsetof(struct uvm_pin, up_pages[npages]), KM_SLEEP);
	up->up_uip = uip;
	up->up_npages = npages;
	error = uvm_pin_getpages(vm, start, npages, flags, up->up_pages,
	    &done);
	if (error != 0) {
		up->up_npages = done;
		uvm_pin_putpages(up->up_pages, done);
		uvm_pin_uncharge(uip, npages);
		kmem_free(up, offsetof(struct uvm_pin, up_pages[npages]));
		return error;
	}
	*upp = up;
	return 0;
}

/*
 * uvm_unpin: give the pages of uvm_pin() back
 *
 * => the process may be long gone.
 */
void
uvm_unpin(struct uvm_pin *up)
{
	const u_long npages = up->up_npages;

	uvm_pin_putpages(up->up_pages, npages);
	uvm_pin_uncharge(up->up_uip, npages);
	kmem_free(up, offsetof(struct uvm_pin, up_pages[npages]));
}

u_long
uvm_pin_npages(const struct uvm_pin *up)
{

	return up->up_npages;
}

struct vm_page * const *
uvm_pin_pages(const struct uvm_pin *up)
{

	return up->up_pages;
}

SYSCTL_SETUP(sysctl_vm_pin_setup, "vm.pin")
{
	const struct sysctlnode *rnode;

	if (sysctl_createv(clog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "pin",
	    SYSCTL_DESCR("User memory pinned by drivers"),
	    NULL, 0, NULL, 0,
	    CTL_VM, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
	    CTLTYPE_LONG, "max",
	    SYSCTL_DESCR("Most pages that can be pinned; 0: as many as can "
		"be wired"),
	    NULL, 0, &uvm_pin_max, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READONLY,
	    CTLTYPE_LONG, "charged",
	    SYSCTL_DESCR("Pages charged to users for pins"),
	    NULL, 0, &uvm_pin_charged, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READONLY,
	    CTLTYPE_LONG, "orphaned",
	    SYSCTL_DESCR("Pinned pages that no process or object has any more"),
	    NULL, 0, &uvm_pin_orphaned, 0,
	    CTL_CREATE, CTL_EOL);
}
