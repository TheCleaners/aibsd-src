/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Page relocation: move an in-use page's contents and identity to
 * another physical page, so that the first can be used for something
 * that needs that particular page, such as a contiguous run.
 *
 * A page may be relocated exactly when the page daemon may reclaim it:
 * it belongs to an anon, an anonymous object or a vnode, its owner can
 * be locked, it is on the paging queues, and it is not busy, wired or
 * loaned.  Whatever holds a page in a way that reclaim must respect
 * holds it against relocation too, so relocation adds no rule for the
 * rest of the kernel to follow.  Unlike reclaim, nothing is written or
 * read back: the owner keeps a valid page throughout.
 *
 * Owners are only try-locked, and nothing here sleeps for memory.  The
 * pmap may wait for its own locks and for other CPUs to drop their
 * mappings, so the caller holds no pmap lock and is somewhere it may
 * wait for those.
 *
 * The page is copied as soon as pmap_page_protect(pg, VM_PROT_NONE)
 * returns, so by then no CPU may still write through an old mapping.
 * Not every pmap promises that: some leave other CPUs' TLB entries
 * for a later pmap_update(), or ask the other CPUs to drop them and
 * do not wait.  A write could then land in the old page after the
 * copy and be lost.  Pages are relocated only where the port says its
 * pmap is done when it returns, by defining PMAP_PAGE_PROTECT_SYNC.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pdpolicy.h>

#ifdef PMAP_PAGE_PROTECT_SYNC
const bool uvm_page_relocate_safe = true;
#else
const bool uvm_page_relocate_safe = false;
#endif

/*
 * uvm_page_relocate: give pg's contents and identity to a new page.
 *
 * => on UVM_RELOC_OK, pg belongs to the caller: unowned, dequeued (the
 *    paging queues drop it in their own time, as they do a page that
 *    is freed), mapped nowhere, flags PG_CLEAN, as a page from
 *    uvm_pglistalloc; free it with uvm_pagefree
 * => on any other result nothing has changed
 * => UVM_RELOC_FREE: the page is free; take it from the free list
 * => the new page is allocated, of pg's colour; when none can be and
 *    spare has pages, one of those is used and taken off spare (they
 *    are as uvm_pagealloc(NULL, ...) returned them but for PG_PGLCA,
 *    which marks them as set aside and is cleared here)
 */
int
uvm_page_relocate(struct vm_page *pg, struct uvm_page_spare *spare)
{
	struct uvm_object *uobj;
	struct vm_anon *anon;
	struct vm_page *npg;
	krwlock_t *slock;
	unsigned int status, nstatus;

	KASSERT(!cpu_intr_p());
	KASSERT(!cpu_softintr_p());

	if (!uvm_page_relocate_safe)
		return UVM_RELOC_UNMOVABLE;

	/*
	 * Find and lock the owner, as the page daemon does: a page's
	 * identity changes only with its interlock held, and an owner
	 * with pages is not destroyed, so the owner's lock can be
	 * reached and tried under the interlock.
	 */
	mutex_enter(&pg->interlock);
	if ((atomic_load_relaxed(&pg->flags) & PG_FREE) != 0) {
		mutex_exit(&pg->interlock);
		return UVM_RELOC_FREE;
	}
	uobj = pg->uobject;
	anon = pg->uanon;
#ifdef DEBUG
	/* Just freed: the free list poisons these outside the interlock. */
	if (uobj == (void *)0xdeadbeef || anon == (void *)0xdeadbeef) {
		mutex_exit(&pg->interlock);
		return UVM_RELOC_FREE;
	}
#endif
	/*
	 * Only pages on the paging queues, the ones the page daemon
	 * meets.  Others may have an owner that is none of UVM's, with
	 * a lock that protects nothing: a pmap keeps its page table
	 * pages in objects of its own.  Those are never queued.
	 */
	if ((atomic_load_relaxed(&pg->flags) & PG_STAT) == 0 ||
	    !uvmpdpol_pageisqueued_p(pg)) {
		mutex_exit(&pg->interlock);
		return UVM_RELOC_UNMOVABLE;
	}
	if (uobj != NULL)
		slock = uobj->vmobjlock;
	else if (anon != NULL)
		slock = anon->an_lock;
	else
		slock = NULL;
	if (slock == NULL) {
		mutex_exit(&pg->interlock);
		return UVM_RELOC_UNMOVABLE;
	}
	if (!rw_tryenter(slock, RW_WRITER)) {
		mutex_exit(&pg->interlock);
		return UVM_RELOC_LOCKED;
	}
	mutex_exit(&pg->interlock);

	/* The owner is locked: the page's state holds still. */
	if (pg->uobject != uobj || pg->uanon != anon ||
	    (pg->flags & PG_STAT) == 0 ||
	    (uobj != NULL && anon != NULL) ||
	    (uobj == NULL && ((pg->flags & PG_ANON) == 0 ||
	    anon->an_page != pg)) ||
	    !uvmpdpol_pageisqueued_p(pg)) {
		rw_exit(slock);
		return UVM_RELOC_UNMOVABLE;
	}
	if ((pg->flags & (PG_BUSY | PG_RELEASED | PG_PAGEOUT | PG_FAKE)) != 0) {
		rw_exit(slock);
		return UVM_RELOC_BUSY;
	}
	if (pg->wire_count != 0 || pg->loan_count != 0) {
		rw_exit(slock);
		return UVM_RELOC_PINNED;
	}

	/*
	 * A page of the same colour, if there is one.  Not out of the
	 * reserve, which a kernel thread would be given, for a caller
	 * that keeps what it gets while it waits for memory.
	 */
	npg = NULL;
	if (spare == NULL ||
	    uvm_availmem(false) > (int)uvmexp.reserve_kernel) {
		npg = uvm_pagealloc(NULL, ptoa((voff_t)VM_PGCOLOR(pg)), NULL,
		    UVM_FLAG_COLORMATCH);
	}
	if (npg == NULL && spare != NULL && spare->n > 0) {
		/*
		 * One the caller set aside, of whatever colour: as the
		 * allocator itself gives another colour when it has none
		 * of the one asked for.
		 */
		npg = TAILQ_FIRST(&spare->list);
		TAILQ_REMOVE(&spare->list, npg, pageq.queue);
		spare->n--;
		npg->flags &= ~PG_PGLCA;
	}
	if (npg == NULL) {
		rw_exit(slock);
		return UVM_RELOC_NOMEM;
	}
	KASSERT(npg->flags == (PG_BUSY | PG_CLEAN | PG_FAKE));
	npg->offset = pg->offset;

	/*
	 * Unmap the page everywhere.  Faults on it now wait for the
	 * owner's lock and will find the new page.  With no mapping
	 * left, the pmap's modified bit says all there is to know about
	 * a page of unknown status: a modification moves to the new
	 * page as DIRTY, and otherwise the new page stays unknown, with
	 * a clear modified bit of its own.  Unknown never becomes CLEAN
	 * here.  For a swap-backed page, unknown means its contents are
	 * also in swap, and a resident one that is CLEAN is not a state
	 * UVM has: the fault code asserts an anon page never is.
	 */
	pmap_page_protect(pg, VM_PROT_NONE);
	status = uvm_pagegetdirty(pg);
	nstatus = status;
	if (status == UVM_PAGE_STATUS_UNKNOWN && pmap_is_modified(pg))
		nstatus = UVM_PAGE_STATUS_DIRTY;
	if (nstatus != UVM_PAGE_STATUS_DIRTY)
		pmap_clear_modify(npg);
	pmap_copy_page(VM_PAGE_TO_PHYS(pg), VM_PAGE_TO_PHYS(npg));

	/* The new page: still busy, with the old one's state. */
	npg->flags = PG_BUSY | nstatus |
	    (pg->flags & (PG_RDONLY | PG_READAHEAD | PG_PAGER1));

	uvm_pagelock2(pg, npg);
	uvm_pagedequeue(pg);
	if (uobj != NULL) {
		/* Takes the old page's place in the tree and the counts. */
		uvm_pagereplace(pg, npg);
	} else {
		pg->flags &= ~PG_ANON;
		pg->uanon = NULL;
		anon->an_page = npg;
		npg->uanon = anon;
		npg->flags |= PG_ANON;
		if (nstatus != status) {
			kpreempt_disable();
			CPU_COUNT(CPU_COUNT_ANONUNKNOWN + status, -1);
			CPU_COUNT(CPU_COUNT_ANONUNKNOWN + nstatus, 1);
			kpreempt_enable();
		}
	}
	/*
	 * The new page starts cold.  Its mappings are gone, so whoever
	 * uses it next faults and activates it; a page nobody uses is
	 * not made to look used by having been moved.  A policy that
	 * counts the page as queued from here on puts new pages with
	 * the active ones, so it is told otherwise; one that does not
	 * yet, enqueues new pages cold by itself.
	 */
	uvm_pageenqueue(npg);
	if (uvmpdpol_pageisqueued_p(npg))
		uvm_pagedeactivate(npg);
	uvm_pageunlock2(pg, npg);

	npg->flags &= ~PG_BUSY;
	UVM_PAGE_OWN(npg, NULL);
	rw_exit(slock);

#ifdef PMAP_PAGE_FREE
	/* The old page starts over, as a page that was freed would. */
	PMAP_PAGE_FREE(pg);
#endif
	pg->flags = PG_CLEAN;
	return UVM_RELOC_OK;
}
