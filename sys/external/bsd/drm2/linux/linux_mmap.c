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
 * Mapping Linux files into processes: Linux's mmap and fault handlers
 * on UVM.
 *
 * mmap(2) on a Linux file (fo_mmap: linux_file_mmap) builds a
 * vm_area_struct and calls the file's f_op->mmap, which sets vm_ops,
 * vm_private_data, vm_page_prot, ...; the mapping is a UVM object of
 * our own (struct linux_vma) holding the VMA, whose pager calls the
 * VMA's ->fault.
 *
 * Addresses.  When fo_mmap runs, UVM has not chosen an address yet, and
 * later munmap, mprotect, fork and mremap split, copy and move the map
 * entries.  So the VMA's addresses are relative to the mapping: vm_start
 * is 0, vm_end the size, and a fault at byte offset o of the mapping has
 * vmf->address = o and vmf->pgoff = vm_pgoff + o / PAGE_SIZE.  Handlers
 * use addresses only relative to vm_start, so they cannot tell.
 * vmf_insert_pfn_prot(vma, address, pfn, prot) then enters the page at
 * the faulting entry's address for that offset, if the entry covers it
 * (TTM prefaults the pages around the fault).
 *
 * One VMA per mmap, shared by all its map entries: UVM takes a reference
 * on the object for each new entry (split, fork, mremap) and drops one
 * for each removed, which are Linux's vm_ops->open and ->close.  The
 * first reference is the mmap itself, as Linux opens no new VMA for it.
 *
 * Locks.  UVM calls pgo_fault with the maps read-locked (Linux's
 * mmap_lock) and the object locked; we drop the object lock at once.  A
 * handler that must sleep long calls mmap_read_unlock(vmf->vma->vm_mm)
 * and returns VM_FAULT_RETRY: that unlocks the maps (uvmfault_unlockall)
 * and the fault is restarted (ERESTART), as in Linux.
 *
 * Pages entered at mmap time (remap_pfn_range) are recorded and entered
 * at fault time, since there is no address yet.
 *
 * Copy-on-write (private, writable) mappings: the handlers refuse them,
 * as on Linux; a fault in one is SIGBUS.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/file.h>
#include <sys/kmem.h>
#include <sys/mman.h>
#include <sys/proc.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_fault.h>
#include <uvm/uvm_fault_i.h>

#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/sched.h>

#include <asm/pgtable.h>

/* A range of the mapping entered at mmap time (remap_pfn_range).  */
struct linux_vma_remap {
	SLIST_ENTRY(linux_vma_remap) lr_next;
	unsigned long	lr_start;	/* mapping offset, bytes */
	unsigned long	lr_end;
	unsigned long	lr_pfn;		/* at lr_start */
	pgprot_t	lr_prot;
};

struct linux_vma {
	struct uvm_object		lv_uobj;	/* first */
	struct vm_area_struct		lv_vma;
	SLIST_HEAD(, linux_vma_remap)	lv_remaps;
};

/* The fault in progress on this thread (current->t_vmfault).  */
struct linux_vmfault {
	struct vm_fault		lf_vmf;
	struct uvm_faultinfo	*lf_ufi;
	bool			lf_unlocked;	/* maps unlocked */
	bool			lf_entered;	/* something entered */
	struct linux_vmfault	*lf_prev;	/* a fault inside a fault */
};

static void	linux_vma_reference(struct uvm_object *);
static void	linux_vma_detach(struct uvm_object *);
static int	linux_vma_fault(struct uvm_faultinfo *, vaddr_t,
		    struct vm_page **, int, int, vm_prot_t, int);

static const struct uvm_pagerops linux_vma_pagerops = {
	.pgo_reference = linux_vma_reference,
	.pgo_detach = linux_vma_detach,
	.pgo_fault = linux_vma_fault,
};

static struct linux_vma *
uobj_to_lv(struct uvm_object *uobj)
{

	KASSERT(uobj->pgops == &linux_vma_pagerops);
	return container_of(uobj, struct linux_vma, lv_uobj);
}

/*
 * mmap
 */

int
linux_file_mmap(struct file *file, off_t *offp, size_t size, int prot,
    int *flagsp, int *advicep, struct uvm_object **uobjp, int *maxprotp)
{
	struct linux_vma *lv;
	struct vm_area_struct *vma;
	vm_flags_t flags = 0;
	int error;

	if (file->f_op->mmap == NULL)
		return ENODEV;
	if (*offp < 0 || (*offp & (PAGE_SIZE - 1)) != 0 || size == 0)
		return EINVAL;

	if (prot & VM_PROT_READ)
		flags |= VM_READ;
	if (prot & VM_PROT_WRITE)
		flags |= VM_WRITE;
	if (prot & VM_PROT_EXECUTE)
		flags |= VM_EXEC;
	if (file->f_mode & FMODE_READ)
		flags |= VM_MAYREAD | VM_MAYEXEC;
	if (file->f_mode & FMODE_WRITE)
		flags |= VM_MAYWRITE;
	if (*flagsp & MAP_SHARED)
		flags |= VM_SHARED | VM_MAYSHARE;
	if ((flags & VM_WRITE) && !(flags & VM_MAYWRITE))
		return EACCES;

	lv = kmem_zalloc(sizeof(*lv), KM_SLEEP);
	uvm_obj_init(&lv->lv_uobj, &linux_vma_pagerops, true, 1);
	SLIST_INIT(&lv->lv_remaps);
	vma = &lv->lv_vma;
	vma->vm_start = 0;
	vma->vm_end = round_page(size);
	vma->vm_mm = curproc->p_vmspace;
	vma->vm_flags = flags;
	vma->vm_page_prot = vm_get_page_prot(flags);
	vma->vm_pgoff = *offp >> PAGE_SHIFT;
	vma->vm_file = get_file(file);
	vma->vm_nb = lv;

	error = -(*file->f_op->mmap)(file, vma);
	if (error) {
		vma->vm_ops = NULL;	/* a failed mmap is never closed */
		linux_vma_detach(&lv->lv_uobj);
		return error;
	}

	*offp = 0;			/* object offsets = mapping offsets */
	*advicep = UVM_ADV_RANDOM;
	*maxprotp = VM_PROT_READ | VM_PROT_EXECUTE |
	    ((vma->vm_flags & VM_MAYWRITE) ? VM_PROT_WRITE : 0);
	*uobjp = &lv->lv_uobj;
	return 0;
}

static void
linux_vma_reference(struct uvm_object *uobj)
{
	struct linux_vma *lv = uobj_to_lv(uobj);

	atomic_inc_uint(&uobj->uo_refs);
	if (lv->lv_vma.vm_ops != NULL && lv->lv_vma.vm_ops->open != NULL)
		(*lv->lv_vma.vm_ops->open)(&lv->lv_vma);
}

static void
linux_vma_detach(struct uvm_object *uobj)
{
	struct linux_vma *lv = uobj_to_lv(uobj);
	struct linux_vma_remap *lr;

	/*
	 * Every reference is a VMA: close it.  (linux_file_mmap's failure
	 * path comes here before vm_ops is set: nothing to close.)
	 */
	if (lv->lv_vma.vm_ops != NULL && lv->lv_vma.vm_ops->close != NULL)
		(*lv->lv_vma.vm_ops->close)(&lv->lv_vma);
	if (atomic_dec_uint_nv(&uobj->uo_refs) > 0)
		return;
	while ((lr = SLIST_FIRST(&lv->lv_remaps)) != NULL) {
		SLIST_REMOVE_HEAD(&lv->lv_remaps, lr_next);
		kmem_free(lr, sizeof(*lr));
	}
	fput(lv->lv_vma.vm_file);
	uvm_obj_destroy(uobj, true);
	kmem_free(lv, sizeof(*lv));
}

int
remap_pfn_range(struct vm_area_struct *vma, unsigned long addr,
    unsigned long pfn, unsigned long size, pgprot_t prot)
{
	struct linux_vma_remap *lr;

	KASSERT(vma->vm_nb != NULL);
	if ((addr & (PAGE_SIZE - 1)) != 0 || addr < vma->vm_start ||
	    addr + size > vma->vm_end || addr + size < addr)
		return -EINVAL;
	lr = kmem_alloc(sizeof(*lr), KM_SLEEP);
	lr->lr_start = addr - vma->vm_start;
	lr->lr_end = lr->lr_start + round_page(size);
	lr->lr_pfn = pfn;
	lr->lr_prot = prot;
	SLIST_INSERT_HEAD(&vma->vm_nb->lv_remaps, lr, lr_next);
	vm_flags_set(vma, VM_IO | VM_PFNMAP | VM_DONTEXPAND | VM_DONTDUMP);
	return 0;
}

/*
 * Faults
 */

static struct linux_vmfault *
linux_vmfault_current(void)
{

	return get_current()->t_vmfault;
}

/* Enter pa at the faulting entry's address for mapping offset off.  */
static vm_fault_t
linux_vma_enter(struct linux_vmfault *lf, unsigned long off, paddr_t pa,
    pgprot_t prot)
{
	struct uvm_faultinfo *ufi = lf->lf_ufi;
	struct vm_map_entry *entry = ufi->entry;
	struct pmap *pmap = ufi->orig_map->pmap;
	vm_prot_t vmprot;
	vaddr_t va;
	u_int cache;
	int error;

	KASSERTMSG(!lf->lf_unlocked,
	    "inserting a page after mmap_read_unlock");
	/* Outside this entry (it was split off, or never mapped): skip.  */
	if (off < entry->offset ||
	    off - entry->offset >= entry->end - entry->start)
		return VM_FAULT_NOPAGE;
	va = entry->start + (off - entry->offset);
	vmprot = (prot & VM_PROT_ALL) & entry->protection;
	cache = prot & PMAP_CACHE_MASK;
#if defined(__x86_64__) || defined(__i386__)
	/* pmap_enter is a weak alias, which modules cannot link.  */
	error = pmap_enter_ma(pmap, va, pa, pa, vmprot,
	    PMAP_CANFAIL | vmprot | cache, 0);
#else
	error = pmap_enter(pmap, va, pa, vmprot, PMAP_CANFAIL | vmprot | cache);
#endif
	if (error)
		return VM_FAULT_OOM;
	lf->lf_entered = true;
	return VM_FAULT_NOPAGE;
}

vm_fault_t
vmf_insert_pfn_prot(struct vm_area_struct *vma, unsigned long addr,
    unsigned long pfn, pgprot_t prot)
{
	struct linux_vmfault *lf = linux_vmfault_current();

	KASSERTMSG(lf != NULL && lf->lf_vmf.vma == vma,
	    "vmf_insert_pfn outside this VMA's fault");
	if (addr < vma->vm_start || addr >= vma->vm_end)
		return VM_FAULT_SIGBUS;
	return linux_vma_enter(lf, addr - vma->vm_start, ptoa((paddr_t)pfn),
	    prot);
}

vm_fault_t
vmf_insert_pfn(struct vm_area_struct *vma, unsigned long addr,
    unsigned long pfn)
{
	return vmf_insert_pfn_prot(vma, addr, pfn, vma->vm_page_prot);
}

vm_fault_t
vmf_insert_page(struct vm_area_struct *vma, unsigned long addr,
    struct page *page)
{
	return vmf_insert_pfn_prot(vma, addr, page_to_pfn(page),
	    vma->vm_page_prot);
}

void
mmap_read_lock(struct mm_struct *mm)
{

	vm_map_lock_read(&mm->vm_map);
}

bool
mmap_read_trylock(struct mm_struct *mm)
{

	return rw_tryenter(&mm->vm_map.lock, RW_READER);
}

/*
 * In a fault, the maps are UVM's to unlock: do it once, and remember,
 * so that the fault is restarted.
 */
void
mmap_read_unlock(struct mm_struct *mm)
{
	struct linux_vmfault *lf = linux_vmfault_current();

	if (lf != NULL && lf->lf_vmf.vma->vm_mm == mm) {
		if (!lf->lf_unlocked) {
			if (lf->lf_entered)
				pmap_update(lf->lf_ufi->orig_map->pmap);
			uvmfault_unlockall(lf->lf_ufi,
			    lf->lf_ufi->entry->aref.ar_amap, NULL);
			lf->lf_unlocked = true;
		}
		return;
	}
	vm_map_unlock_read(&mm->vm_map);
}

void
mmap_write_lock(struct mm_struct *mm)
{

	vm_map_lock(&mm->vm_map);
}

void
mmap_write_unlock(struct mm_struct *mm)
{

	vm_map_unlock(&mm->vm_map);
}

/* A page the mmap entered with remap_pfn_range, if any.  */
static bool
linux_vma_remapped(struct linux_vma *lv, unsigned long off, paddr_t *pap,
    pgprot_t *protp)
{
	struct linux_vma_remap *lr;

	SLIST_FOREACH(lr, &lv->lv_remaps, lr_next) {
		if (off >= lr->lr_start && off < lr->lr_end) {
			*pap = ptoa((paddr_t)lr->lr_pfn) + (off - lr->lr_start);
			*protp = lr->lr_prot;
			return true;
		}
	}
	return false;
}

static int
linux_vma_fault(struct uvm_faultinfo *ufi, vaddr_t vaddr,
    struct vm_page **pps, int npages, int centeridx, vm_prot_t access_type,
    int flags)
{
	struct uvm_object *uobj = ufi->entry->object.uvm_obj;
	struct linux_vma *lv = uobj_to_lv(uobj);
	struct vm_area_struct *vma = &lv->lv_vma;
	struct task_struct *task;
	struct linux_vmfault lf;
	unsigned long off;
	vm_fault_t ret;
	paddr_t pa;
	pgprot_t prot;
	int error;

	/* Thanks, but we need no object lock: the VMA is ours.  */
	rw_exit(uobj->vmobjlock);

	if (UVM_ET_ISCOPYONWRITE(ufi->entry)) {
		uvmfault_unlockall(ufi, ufi->entry->aref.ar_amap, NULL);
		return EINVAL;			/* SIGBUS */
	}

	off = ufi->entry->offset +
	    (vaddr + ptoa(centeridx) - ufi->entry->start);
	memset(&lf, 0, sizeof(lf));
	lf.lf_ufi = ufi;
	lf.lf_vmf.vma = vma;
	lf.lf_vmf.address = vma->vm_start + off;
	lf.lf_vmf.pgoff = vma->vm_pgoff + (off >> PAGE_SHIFT);
	lf.lf_vmf.gfp_mask = GFP_KERNEL;
	lf.lf_vmf.flags = FAULT_FLAG_ALLOW_RETRY | FAULT_FLAG_KILLABLE |
	    FAULT_FLAG_INTERRUPTIBLE | FAULT_FLAG_USER |
	    ((access_type & VM_PROT_WRITE) ? FAULT_FLAG_WRITE : 0);

	task = get_current();
	lf.lf_prev = task->t_vmfault;
	task->t_vmfault = &lf;

	if (linux_vma_remapped(lv, off, &pa, &prot))
		ret = linux_vma_enter(&lf, off, pa, prot);
	else if (vma->vm_ops != NULL && vma->vm_ops->fault != NULL)
		ret = (*vma->vm_ops->fault)(&lf.lf_vmf);
	else
		ret = VM_FAULT_SIGBUS;

	/* ->fault returned a page with a reference: enter it, drop it.  */
	if ((ret & (VM_FAULT_ERROR | VM_FAULT_NOPAGE | VM_FAULT_RETRY)) == 0) {
		if (lf.lf_vmf.page == NULL)
			ret = VM_FAULT_SIGBUS;
		else {
			ret = linux_vma_enter(&lf, off,
			    page_to_phys(lf.lf_vmf.page), vma->vm_page_prot);
			if (ret & VM_FAULT_LOCKED)
				folio_unlock(page_folio(lf.lf_vmf.page));
			put_page(lf.lf_vmf.page);
		}
	}

	task->t_vmfault = lf.lf_prev;

	if (ret & VM_FAULT_OOM)
		error = ENOMEM;			/* UVM waits for memory */
	else if (ret & (VM_FAULT_SIGBUS | VM_FAULT_HWPOISON |
		VM_FAULT_FALLBACK))
		error = EINVAL;			/* SIGBUS */
	else if (ret & VM_FAULT_SIGSEGV)
		error = EACCES;			/* SIGSEGV */
	else if (ret & VM_FAULT_RETRY)
		error = ERESTART;
	else
		error = 0;			/* NOPAGE: retry the access */

	if (lf.lf_unlocked) {
		/* The maps are gone: whatever happened, look again.  */
		return error == 0 || error == ERESTART ? ERESTART : error;
	}
	if (lf.lf_entered)
		pmap_update(ufi->orig_map->pmap);
	uvmfault_unlockall(ufi, ufi->entry->aref.ar_amap, NULL);
	return error;
}
