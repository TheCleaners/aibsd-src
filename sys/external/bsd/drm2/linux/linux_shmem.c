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
 * shmem files and folio references on UVM anonymous objects.
 *
 * A shmem file has an anonymous inode whose mapping holds a UVM
 * anonymous object (uao_create) the size of the file; the inode
 * detaches it when its last reference goes (linux_kfile.c).
 *
 * shmem_read_folio_gfp returns a page of the object with a reference:
 * uvm_obj_wirepages brings it in (zero-filled, or from swap) and wires
 * it, which keeps it in memory; folio_put unwires it, after which the
 * page daemon may page it out to swap.  Wirings count, so references
 * nest.  folio_lock is the page's busy bit.
 *
 * Truncation frees resident pages (pgo_put) and the swap copies of the
 * range (uao_dropswap_range), whether the pages are resident or not.
 *
 * The anonymous object's pager allocates pages wherever UVM finds them.
 * A read with __GFP_DMA32 (devices that can only address 4GB) moves a
 * page above 4GB into a page below it, as Linux's shmem_replace_folio
 * moves pages into the zone the mapping needs; a page that comes back
 * from swap is checked again on its next read.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/fcntl.h>
#include <sys/rwlock.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_extern.h>
#include <uvm/uvm_aobj.h>

#include <linux/err.h>
#include <linux/fs.h>
#include <linux/highmem.h>
#include <linux/mm.h>
#include <linux/pagemap.h>
#include <linux/shmem_fs.h>
#include <linux/uio.h>

/*
 * A mapping of the file (a GEM object's pages through its dma-buf):
 * each fault reads the page in, as the file's own reads do, and maps
 * it.  The mapping is the file's pages themselves, so it is shared; a
 * private mapping would have its own copies on write, which are not
 * made here, and is refused.
 */
static vm_fault_t
linux_shmem_fault(struct vm_fault *vmf)
{
	struct file *const file = vmf->vma->vm_file;
	struct address_space *const mapping = file->f_mapping;
	struct page *page;

	if ((loff_t)vmf->pgoff << PAGE_SHIFT >= file->f_inode->i_size)
		return VM_FAULT_SIGBUS;
	page = shmem_read_mapping_page_gfp(mapping, vmf->pgoff,
	    mapping_gfp_mask(mapping));
	if (IS_ERR(page))
		return PTR_ERR(page) == -ENOMEM ? VM_FAULT_OOM :
		    VM_FAULT_SIGBUS;
	if (vmf->flags & FAULT_FLAG_WRITE)
		(void)folio_mark_dirty(page_folio(page));
	vmf->page = page;		/* with the reference it was read with */
	return 0;
}

static const struct vm_operations_struct linux_shmem_vm_ops = {
	.fault = linux_shmem_fault,
};

static int
linux_shmem_mmap(struct file *file, struct vm_area_struct *vma)
{

	if ((vma->vm_flags & VM_SHARED) == 0 && (vma->vm_flags & VM_WRITE))
		return -EINVAL;
	vma->vm_ops = &linux_shmem_vm_ops;
	return 0;
}

/*
 * Writes put the data in the object's pages, allocated (or read in
 * from swap) as needed, as Linux's shmem_file_write_iter does.  The
 * object's size is fixed here: a write ends at its end.
 */
static ssize_t
linux_shmem_write_iter(struct kiocb *kiocb, struct iov_iter *from)
{
	struct file *const file = kiocb->ki_filp;
	struct address_space *const mapping = file->f_mapping;
	const loff_t size = file->f_inode->i_size;
	ssize_t written = 0;

	if (kiocb->ki_pos < 0)
		return -EINVAL;
	while (iov_iter_count(from) > 0 && kiocb->ki_pos < size) {
		const pgoff_t index = kiocb->ki_pos >> PAGE_SHIFT;
		const size_t off = kiocb->ki_pos & (PAGE_SIZE - 1);
		const size_t n = MIN(MIN(PAGE_SIZE - off,
			iov_iter_count(from)), (size_t)(size - kiocb->ki_pos));
		struct folio *folio;
		size_t copied;
		char *va;

		folio = shmem_read_folio_gfp(mapping, index,
		    mapping_gfp_mask(mapping));
		if (IS_ERR(folio))
			return written ? written : PTR_ERR(folio);
		va = kmap_local_page(&folio->page);
		copied = copy_from_iter(va + off, n, from);
		kunmap_local(va);
		if (copied)
			folio_mark_dirty(folio);
		folio_put(folio);
		written += copied;
		kiocb->ki_pos += copied;
		if (copied < n)
			return written ? written : -EFAULT;
	}
	return written;
}

static const struct file_operations linux_shmem_fops = {
	.owner = NULL,
	.mmap = linux_shmem_mmap,
	.write_iter = linux_shmem_write_iter,
};

/*
 * Whether it is a page of a process, from get_user_pages.  The caller holds
 * the page, so that does not change; pages of our own objects are never
 * pinned.
 */
static bool
folio_is_user(struct folio *folio)
{

	return atomic_load_relaxed(&folio->page.p_vmp.pin_count) != 0;
}

static struct uvm_object *
folio_object(struct folio *folio)
{
	struct uvm_object *uobj = folio->page.p_vmp.uobject;

	KASSERTMSG(uobj != NULL,
	    "folio %p: only shmem pages are reference counted", folio);
	return uobj;
}

void
folio_get(struct folio *folio)
{
	struct uvm_object *uobj;
	voff_t off;
	int error;

	if (folio_is_user(folio)) {
		linux_gup_again(&folio->page);
		return;
	}
	uobj = folio_object(folio);
	off = folio->page.p_vmp.offset;

	/* Resident and wired already: this only counts one more.  */
	error = uvm_obj_wirepages(uobj, off, off + PAGE_SIZE, NULL);
	KASSERTMSG(error == 0, "folio_get of a held page failed: %d", error);
}

void
folio_put(struct folio *folio)
{
	struct uvm_object *uobj;
	voff_t off;

	if (folio_is_user(folio)) {
		unpin_user_page(&folio->page);
		return;
	}
	uobj = folio_object(folio);
	off = folio->page.p_vmp.offset;
	uvm_obj_unwirepages(uobj, off, off + PAGE_SIZE);
}

void
folio_lock(struct folio *folio)
{
	struct uvm_object *uobj = folio_object(folio);
	struct vm_page *pg = &folio->page.p_vmp;

	rw_enter(uobj->vmobjlock, RW_WRITER);
	while (pg->flags & PG_BUSY) {
		uvm_pagewait(pg, uobj->vmobjlock, "folio");
		rw_enter(uobj->vmobjlock, RW_WRITER);
	}
	pg->flags |= PG_BUSY;
	rw_exit(uobj->vmobjlock);
}

/*
 * Drivers lock a page that they pinned only to mark it dirty.  A page of
 * a process is dirty for as long as it is pinned: there is nothing to
 * mark, and no lock to be had.
 */
bool
folio_trylock(struct folio *folio)
{
	struct vm_page *pg = &folio->page.p_vmp;
	struct uvm_object *uobj;
	bool locked;

	if (folio_is_user(folio))
		return false;
	uobj = folio_object(folio);
	rw_enter(uobj->vmobjlock, RW_WRITER);
	locked = (pg->flags & PG_BUSY) == 0;
	if (locked)
		pg->flags |= PG_BUSY;
	rw_exit(uobj->vmobjlock);
	return locked;
}

void
folio_unlock(struct folio *folio)
{
	struct uvm_object *uobj = folio_object(folio);
	struct vm_page *pg = &folio->page.p_vmp;

	rw_enter(uobj->vmobjlock, RW_WRITER);
	KASSERT(pg->flags & PG_BUSY);
	uvm_page_unbusy(&pg, 1);
	rw_exit(uobj->vmobjlock);
}

bool
folio_mark_dirty(struct folio *folio)
{
	struct vm_page *pg = &folio->page.p_vmp;
	struct uvm_object *uobj;
	bool was;

	if (folio_is_user(folio))	/* dirty all the time it is pinned */
		return false;
	uobj = pg->uobject;
	if (uobj == NULL)		/* not file-backed: nothing to track */
		return false;
	rw_enter(uobj->vmobjlock, RW_WRITER);
	was = uvm_pagegetdirty(pg) == UVM_PAGE_STATUS_DIRTY;
	uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
	rw_exit(uobj->vmobjlock);
	return !was;
}

struct file *
shmem_file_setup(const char *name __unused, loff_t size,
    vma_flags_t flags __unused)
{
	struct inode *inode;
	struct file *file;

	if (size < 0)
		return ERR_PTR(-EINVAL);
	inode = alloc_anon_inode(NULL);
	if (IS_ERR(inode))
		return ERR_CAST(inode);
	inode->i_size = size;
	inode->i_data.a_obj = uao_create(MAX(round_page(size), PAGE_SIZE), 0);
	inode->i_data.a_gfp = GFP_HIGHUSER | __GFP_MOVABLE;
	file = linux_file_alloc(&linux_shmem_fops, NULL, O_RDWR, inode);
	iput(inode);			/* the file holds it now */
	if (file == NULL)
		return ERR_PTR(-ENOMEM);
	return file;
}

struct file *
shmem_file_setup_with_mnt(struct vfsmount *mnt __unused, const char *name,
    loff_t size, vma_flags_t flags)
{
	return shmem_file_setup(name, size, flags);
}

#define	DMA32_LIMIT	LINUX_DMA32_LIMIT

/*
 * Move the page at off, wired once (by us), below 4GB: copy it into a
 * new page and put that in the object in its place.  If someone else
 * holds the page too, it cannot move; leave it.
 */
static int
shmem_move_below_4g(struct uvm_object *uobj, voff_t off)
{
	struct vm_page *pg, *npg;
	struct pglist pl;
	int error;

	TAILQ_INIT(&pl);
	error = uvm_pglistalloc(PAGE_SIZE, 0, DMA32_LIMIT, PAGE_SIZE, 0, &pl,
	    1, 1);
	if (error)
		return error;
	npg = TAILQ_FIRST(&pl);

	rw_enter(uobj->vmobjlock, RW_WRITER);
	pg = uvm_pagelookup(uobj, off);
	KASSERT(pg != NULL);
	while (pg->flags & PG_BUSY) {
		uvm_pagewait(pg, uobj->vmobjlock, "shmem32");
		rw_enter(uobj->vmobjlock, RW_WRITER);
	}
	if (VM_PAGE_TO_PHYS(pg) < DMA32_LIMIT || pg->wire_count != 1) {
		rw_exit(uobj->vmobjlock);
		uvm_pagefree(npg);
		return 0;
	}
	uvm_pagecopy(pg, npg);
	pmap_page_protect(pg, VM_PROT_NONE);
	uvm_pagelock2(pg, npg);
	uvm_pagereplace(pg, npg);
	uvm_pagewire(npg);		/* our reference moves along */
	uvm_pageunlock2(pg, npg);
	uvm_pagemarkdirty(npg, UVM_PAGE_STATUS_DIRTY);
	rw_exit(uobj->vmobjlock);
	uvm_pagefree(pg);		/* unowned now; drops its wiring */
	return 0;
}

struct folio *
shmem_read_folio_gfp(struct address_space *mapping, pgoff_t index,
    gfp_t gfp)
{
	struct uvm_object *uobj = mapping->a_obj;
	const voff_t off = ptoa((voff_t)index);
	struct vm_page *pg;
	int error;

	KASSERT(uobj != NULL);
	if (off >= round_page(mapping->host->i_size))
		return ERR_PTR(-EINVAL);
	error = uvm_obj_wirepages(uobj, off, off + PAGE_SIZE, NULL);
	if (error)
		return ERR_PTR(-error);
	if ((gfp & __GFP_DMA32) &&
	    (error = shmem_move_below_4g(uobj, off)) != 0) {
		uvm_obj_unwirepages(uobj, off, off + PAGE_SIZE);
		return ERR_PTR(-error);
	}
	rw_enter(uobj->vmobjlock, RW_READER);
	pg = uvm_pagelookup(uobj, off);
	rw_exit(uobj->vmobjlock);
	KASSERT(pg != NULL);
	return page_folio(container_of(pg, struct page, p_vmp));
}

/* Zero [from, to) of the page at off, if the object has one.  */
static void
shmem_zero_partial(struct address_space *mapping, pgoff_t index,
    size_t from, size_t to)
{
	struct folio *folio;
	char *va;

	folio = shmem_read_folio_gfp(mapping, index, mapping_gfp_mask(mapping));
	if (IS_ERR(folio))
		return;
	va = kmap_local_page(&folio->page);
	memset(va + from, 0, to - from);
	kunmap_local(va);
	folio_mark_dirty(folio);
	folio_put(folio);
}

/* Free [lstart, lend] (lend inclusive; -1: to the end).  */
void
shmem_truncate_range(struct inode *inode, loff_t lstart, loff_t lend)
{
	struct address_space *mapping = inode->i_mapping;
	struct uvm_object *uobj = mapping->a_obj;
	const loff_t size = round_page(inode->i_size);
	loff_t start, end;

	KASSERT(uobj != NULL);
	if (lend < 0 || lend >= size)
		lend = size - 1;
	if (lstart >= size || lstart > lend)
		return;
	start = round_page(lstart);
	end = trunc_page(lend + 1);
	if (lstart != start)			/* partial first page */
		shmem_zero_partial(mapping, atop(lstart),
		    lstart & (PAGE_SIZE - 1),
		    MIN(PAGE_SIZE, (lstart & (PAGE_SIZE - 1)) +
			(lend + 1 - lstart)));
	if (lend + 1 != end && end >= start)	/* partial last page */
		shmem_zero_partial(mapping, atop(end), 0, (lend + 1) - end);
	if (end <= start)
		return;
	rw_enter(uobj->vmobjlock, RW_WRITER);
	(void)(*uobj->pgops->pgo_put)(uobj, start, end, PGO_FREE);
	/* pgo_put released the lock; it freed only resident pages.  */
	rw_enter(uobj->vmobjlock, RW_WRITER);
	uao_dropswap_range(uobj, atop(start), atop(end));	/* in pages */
	rw_exit(uobj->vmobjlock);
}

/* Leave writing out to the page daemon; the caller unlocks the folio.  */
int
shmem_write_folio(struct folio *folio __unused)
{
	return AOP_WRITEPAGE_ACTIVATE;
}
