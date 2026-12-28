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
 * for each removed.  To the driver that is one VMA's life: its ->mmap
 * handler, then ->close once the last entry is gone, and no ->open.
 * Linux would open a VMA of its own for each copy and close each, but
 * here the copies share the one: a handler that clears what ->close
 * leaves behind (TTM sets vm_private_data to NULL) would take it from
 * every copy still mapped, and a fault there would find nothing.
 *
 * Locks.  UVM calls pgo_fault with the maps read-locked (Linux's
 * mmap_lock) and the object locked; we drop the object lock at once.  A
 * handler that must sleep long calls mmap_read_unlock(vmf->vma->vm_mm)
 * and returns VM_FAULT_RETRY: that unlocks the maps (uvmfault_unlockall)
 * and the fault is restarted (ERESTART), as in Linux.
 *
 * Pages entered at mmap time (remap_pfn_range) are recorded and entered
 * at fault time, since there is no address yet.  The records stand for
 * Linux's page table entries, so unmap_mapping_range drops them: later
 * faults there go to the VMA's ->fault, or are SIGBUS without one.
 *
 * Revocation.  unmap_mapping_range(mapping, ...) must remove every user
 * mapping of a range of a file's address space (TTM before it moves a
 * buffer), as Linux does by walking the VMAs on the mapping.  So each
 * address_space lists the VMAs mapping it (a_vmas), and each VMA records
 * where it was faulted in: the process, its vmspace and the faulting
 * map entry's range (a "span").  Revoking looks those spans up again --
 * the process must still have that vmspace, the entries there must still
 * map this VMA's object -- and pmap_removes the range's pages from them.
 * Spans can be stale (the range unmapped, or split); removing too much
 * only causes faults.  Nothing is missed: a fault records its span
 * before entering pages, and drivers serialize faults and revocation of
 * a buffer with the buffer's lock (TTM: the reservation lock).  This
 * works for RAM and device memory alike, needing no pv tracking.
 * Faults in another process's address space (debugger access) are
 * refused: their span could not be found again.
 *
 * Copy-on-write (private, writable) mappings: the handlers refuse them,
 * as on Linux; a fault in one is SIGBUS.
 *
 * Offsets that are addresses.  A driver that shares a process's address
 * space with a device (nvidia-uvm) wants a mapping of its file at address
 * a to have offset a, uses VMA addresses as real ones, and enters and
 * removes pages outside faults, holding locks of its own.  Files opened
 * with FMODE_NB_VADDR work so:
 *
 *	- vm_start is the offset, thus the address, and vm_end its end.
 *	  Where UVM puts the mapping is not known when the handler runs,
 *	  so it cannot be refused then: elsewhere (no MAP_FIXED, or moved
 *	  by mremap), every fault is SIGBUS.
 *	- Each such VMA belongs to one address space for all its life,
 *	  because fork does not copy it (VM_DONTCOPY, below), so vm_mm
 *	  stays valid until ->close has returned.
 *	- So unmap_mapping_range needs no spans and, more important, not
 *	  the lock of the map: it removes the range from vm_mm's pmap.
 *	  The driver calls it with locks held that its fault handler
 *	  takes, under that map's lock, and often with the map's lock held
 *	  for reading: taking it here would be a deadlock.  Part of the
 *	  range may be mapped by something else by now (after munmap of a
 *	  part, which UVM does not tell us): that only faults again.
 *	- vm_insert_page enters a page at once, given the map's lock, if
 *	  the VMA is still mapped at the address.
 *
 * Fork.  UVM copies shared map entries to the child.  For a VMA with
 * VM_DONTCOPY, a fork hook removes the copies before the child runs.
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
#include <sys/rbtree.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_fault.h>
#include <uvm/uvm_fault_i.h>

#include <linux/fs.h>
#include <linux/highmem.h>
#include <linux/interval_tree.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/sched.h>

#include <asm/pgtable.h>

/*
 * A range of the mapping entered at mmap time (remap_pfn_range).  The
 * ranges of a VMA are disjoint.
 */
struct linux_vma_remap {
	struct rb_node	lr_node;
	unsigned long	lr_start;	/* mapping offset, bytes */
	unsigned long	lr_end;
	unsigned long	lr_pfn;		/* at lr_start */
	pgprot_t	lr_prot;
};

/* Where a VMA was faulted in.  */
struct linux_vma_span {
	SLIST_ENTRY(linux_vma_span) ls_next;
	pid_t			ls_pid;
	struct vmspace		*ls_vm;		/* not a reference */
	vaddr_t			ls_start;
	vaddr_t			ls_end;
};

struct linux_vma {
	struct uvm_object		lv_uobj;	/* first */
	struct vm_area_struct		lv_vma;
	bool				lv_vaddr;	/* FMODE_NB_VADDR */
	bool				lv_dontcopy;	/* VM_DONTCOPY */
	bool				lv_mmapped;	/* ->mmap is done */

	/* linux_vma_lock */
	rb_tree_t			lv_remaps;	/* linux_vma_remap */
	struct address_space		*lv_mapping;	/* registered on */
	LIST_ENTRY(linux_vma)		lv_list;	/* a_vmas */
	struct interval_tree_node	lv_itree;	/* a_vaddr_vmas */
	SLIST_HEAD(, linux_vma_span)	lv_spans;
};

static kmutex_t linux_vma_lock;	/* a_vmas lists, spans, remaps */

static int
linux_vma_remap_compare_nodes(void *cookie __unused, const void *na,
    const void *nb)
{
	const struct linux_vma_remap *a = na, *b = nb;

	return a->lr_start < b->lr_start ? -1 : a->lr_start > b->lr_start;
}

static int
linux_vma_remap_compare_key(void *cookie __unused, const void *n,
    const void *key)
{
	const struct linux_vma_remap *lr = n;
	const unsigned long off = *(const unsigned long *)key;

	return lr->lr_start < off ? -1 : lr->lr_start > off;
}

static const rb_tree_ops_t linux_vma_remap_ops = {
	.rbto_compare_nodes = linux_vma_remap_compare_nodes,
	.rbto_compare_key = linux_vma_remap_compare_key,
	.rbto_node_offset = offsetof(struct linux_vma_remap, lr_node),
};

static volatile unsigned linux_vma_ndontcopy;	/* VMAs with lv_dontcopy */
static void *linux_mmap_forkhook;

static void	linux_mmap_fork(struct proc *, struct proc *);

void
linux_mmap_init(void)
{

	mutex_init(&linux_vma_lock, MUTEX_DEFAULT, IPL_NONE);
	linux_mmap_forkhook = forkhook_establish(linux_mmap_fork);
}

void
linux_mmap_fini(void)
{

	forkhook_disestablish(linux_mmap_forkhook);
	mutex_destroy(&linux_vma_lock);
}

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

/* Have unmap_mapping_range(mapping, ...) find lv.  */
static void
linux_vma_register(struct linux_vma *lv, struct address_space *mapping)
{

	KASSERT(lv->lv_mapping == NULL);
	if (mapping == NULL)
		return;
	mutex_enter(&linux_vma_lock);
	lv->lv_mapping = mapping;
	if (lv->lv_vaddr) {
		lv->lv_itree.start = lv->lv_vma.vm_start;
		lv->lv_itree.last = lv->lv_vma.vm_end - 1;
		interval_tree_insert(&lv->lv_itree, &mapping->a_vaddr_vmas);
	} else {
		LIST_INSERT_HEAD(&mapping->a_vmas, lv, lv_list);
	}
	mutex_exit(&linux_vma_lock);
}

static void
linux_vma_unregister(struct linux_vma *lv)
{

	if (lv->lv_mapping == NULL)
		return;
	mutex_enter(&linux_vma_lock);
	if (lv->lv_vaddr) {
		interval_tree_remove(&lv->lv_itree,
		    &lv->lv_mapping->a_vaddr_vmas);
	} else {
		LIST_REMOVE(lv, lv_list);
	}
	lv->lv_mapping = NULL;
	mutex_exit(&linux_vma_lock);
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
	/*
	 * An offset is only a number to the driver, and may use the top
	 * bit (KFD's doorbells): it is unsigned, but must not wrap.
	 */
	if ((*offp & (PAGE_SIZE - 1)) != 0 || size == 0 ||
	    round_page(size) < size ||
	    round_page(size) - 1 > UINT64_MAX - (uint64_t)*offp)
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
	if (file->f_mode & FMODE_NB_VADDR) {
		if (size > VM_MAXUSER_ADDRESS ||
		    (uint64_t)*offp > VM_MAXUSER_ADDRESS - round_page(size))
			return EINVAL;
		flags |= VM_DONTCOPY;
	}

	lv = kmem_zalloc(sizeof(*lv), KM_SLEEP);
	uvm_obj_init(&lv->lv_uobj, &linux_vma_pagerops, true, 1);
	rb_tree_init(&lv->lv_remaps, &linux_vma_remap_ops);
	SLIST_INIT(&lv->lv_spans);
	vma = &lv->lv_vma;
	lv->lv_vaddr = (file->f_mode & FMODE_NB_VADDR) != 0;
	vma->vm_start = lv->lv_vaddr ? *offp : 0;
	vma->vm_end = vma->vm_start + round_page(size);
	vma->vm_mm = curproc->p_vmspace;
	vma->vm_flags = flags;
	vma->vm_page_prot = vm_get_page_prot(flags);
	vma->vm_pgoff = (uint64_t)*offp >> PAGE_SHIFT;
	vma->vm_file = get_file(file);
	vma->vm_nb = lv;

	/*
	 * Register first: what the handler enters may be revoked as soon
	 * as it drops the driver's locks.
	 */
	linux_vma_register(lv, file->f_mapping);
	error = -(*file->f_op->mmap)(file, vma);
	if (error) {
		vma->vm_ops = NULL;	/* a failed mmap is never closed */
		linux_vma_detach(&lv->lv_uobj);
		return error;
	}

	/* The handler may have switched the file (dma-buf).  */
	if (vma->vm_file->f_mapping != lv->lv_mapping) {
		KASSERT(!lv->lv_vaddr);
		linux_vma_unregister(lv);
		linux_vma_register(lv, vma->vm_file->f_mapping);
	}
	lv->lv_mmapped = true;
	if (lv->lv_vaddr || (vma->vm_flags & VM_DONTCOPY)) {
		lv->lv_dontcopy = true;
		atomic_inc_uint(&linux_vma_ndontcopy);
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

	/* Another map entry of the same VMA: nothing for the driver.  */
	atomic_inc_uint(&uobj->uo_refs);
}

static void
linux_vma_detach(struct uvm_object *uobj)
{
	struct linux_vma *lv = uobj_to_lv(uobj);
	struct linux_vma_remap *lr;
	struct linux_vma_span *ls;

	if (atomic_dec_uint_nv(&uobj->uo_refs) > 0)
		return;
	/*
	 * The last entry is gone: the VMA closes.  (linux_file_mmap's
	 * failure path comes here before vm_ops is set: nothing to close.)
	 */
	if (lv->lv_vma.vm_ops != NULL && lv->lv_vma.vm_ops->close != NULL)
		(*lv->lv_vma.vm_ops->close)(&lv->lv_vma);
	linux_vma_unregister(lv);
	if (lv->lv_dontcopy)
		atomic_dec_uint(&linux_vma_ndontcopy);
	while ((ls = SLIST_FIRST(&lv->lv_spans)) != NULL) {
		SLIST_REMOVE_HEAD(&lv->lv_spans, ls_next);
		kmem_free(ls, sizeof(*ls));
	}
	while ((lr = RB_TREE_MIN(&lv->lv_remaps)) != NULL) {
		rb_tree_remove_node(&lv->lv_remaps, lr);
		kmem_free(lr, sizeof(*lr));
	}
	fput(lv->lv_vma.vm_file);
	uvm_obj_destroy(uobj, true);
	kmem_free(lv, sizeof(*lv));
}

/*
 * Fork hook: p2 has a copy of p1's address space, and does not run yet.
 * Remove the mappings that are not to be copied.  The VMAs live on in p1.
 */
static void
linux_mmap_fork(struct proc *p2, struct proc *p1)
{
	struct vm_map *map = &p2->p_vmspace->vm_map;
	struct vm_map_entry *entry;
	vaddr_t start, end = 0;
	bool found;

	if (p2->p_vmspace == p1->p_vmspace ||
	    atomic_load_relaxed(&linux_vma_ndontcopy) == 0)
		return;
	do {
		found = false;
		vm_map_lock_read(map);
		if (!uvm_map_lookup_entry(map, end, &entry))
			entry = entry->next;
		for (; entry != &map->header; entry = entry->next) {
			if (!UVM_ET_ISOBJ(entry) ||
			    entry->object.uvm_obj->pgops !=
			    &linux_vma_pagerops ||
			    !uobj_to_lv(entry->object.uvm_obj)->lv_dontcopy)
				continue;
			start = entry->start;
			end = entry->end;
			found = true;
			break;
		}
		vm_map_unlock_read(map);
		if (found)
			uvm_unmap(map, start, end);
	} while (found);
}

/*
 * Record that [start, start + size) of the mapping is the memory at pfn.
 * Pages recorded one by one, in order, become one range.
 */
static int
linux_vma_remap(struct linux_vma *lv, unsigned long start, unsigned long size,
    unsigned long pfn, pgprot_t prot)
{
	struct linux_vma_remap *lr, *new;
	const unsigned long end = start + round_page(size);
	unsigned long key;
	int error = 0;

	new = kmem_alloc(sizeof(*new), KM_SLEEP);
	mutex_enter(&linux_vma_lock);
	key = end - 1;
	lr = rb_tree_find_node_leq(&lv->lv_remaps, &key);
	if (lr != NULL && lr->lr_end > start) {
		error = -EBUSY;		/* something is there already */
	} else if (lr != NULL && lr->lr_end == start && lr->lr_prot == prot &&
	    lr->lr_pfn + atop(lr->lr_end - lr->lr_start) == pfn) {
		lr->lr_end = end;
	} else {
		new->lr_start = start;
		new->lr_end = end;
		new->lr_pfn = pfn;
		new->lr_prot = prot;
		rb_tree_insert_node(&lv->lv_remaps, new);
		new = NULL;
	}
	mutex_exit(&linux_vma_lock);
	if (new != NULL)
		kmem_free(new, sizeof(*new));
	return error;
}

/* Drop what is recorded for [start, end) of the mapping.  */
static void
linux_vma_unremap(struct linux_vma *lv, unsigned long start, unsigned long end)
{
	struct linux_vma_remap *lr, *tail;
	unsigned long key = end - 1;

	KASSERT(mutex_owned(&linux_vma_lock));
	KASSERT(start < end);
	while ((lr = rb_tree_find_node_leq(&lv->lv_remaps, &key)) != NULL &&
	    lr->lr_end > start) {
		if (lr->lr_end > end) {
			/* Keep what is behind the hole.  */
			tail = kmem_alloc(sizeof(*tail), KM_SLEEP);
			tail->lr_start = end;
			tail->lr_end = lr->lr_end;
			tail->lr_pfn = lr->lr_pfn + atop(end - lr->lr_start);
			tail->lr_prot = lr->lr_prot;
			lr->lr_end = end;
			rb_tree_insert_node(&lv->lv_remaps, tail);
		}
		if (lr->lr_start < start) {
			/* Keep what is before it.  */
			lr->lr_end = start;
			break;
		}
		rb_tree_remove_node(&lv->lv_remaps, lr);
		kmem_free(lr, sizeof(*lr));
	}
}

int
remap_pfn_range(struct vm_area_struct *vma, unsigned long addr,
    unsigned long pfn, unsigned long size, pgprot_t prot)
{
	int error;

	KASSERT(vma->vm_nb != NULL);
	if ((addr & (PAGE_SIZE - 1)) != 0 || addr < vma->vm_start ||
	    size == 0 || addr + size > vma->vm_end || addr + size < addr)
		return -EINVAL;
	error = linux_vma_remap(vma->vm_nb, addr - vma->vm_start, size, pfn,
	    prot);
	if (error)
		return error;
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
	error = pmap_enter(pmap, va, pa, vmprot, PMAP_CANFAIL | vmprot | cache);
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

/* The entry that maps address addr of a FMODE_NB_VADDR file's VMA there.  */
static struct vm_map_entry *
linux_vma_vaddr_entry(struct linux_vma *lv, struct vm_map *map, vaddr_t addr)
{
	struct vm_map_entry *entry;

	KASSERT(lv->lv_vaddr);
	if (!uvm_map_lookup_entry(map, addr, &entry) ||
	    !UVM_ET_ISOBJ(entry) ||
	    entry->object.uvm_obj != &lv->lv_uobj ||
	    lv->lv_vma.vm_start + entry->offset != entry->start)
		return NULL;
	return entry;
}

/*
 * vm_insert_page(vma, addr, page)
 *
 *	Map page at addr, with vma->vm_page_prot: in the VMA's mmap
 *	handler, or later, for a FMODE_NB_VADDR file's VMA, with
 *	vma->vm_mm locked.  The driver keeps the page until it has
 *	revoked it (unmap_mapping_range) or the VMA is closed: there is
 *	no reference for the mapping.
 *
 *	If the process has unmapped the address, or taken away its
 *	access, nothing is entered.  That is no error: the next access,
 *	if there can be one, faults.
 */
int
vm_insert_page(struct vm_area_struct *vma, unsigned long addr,
    struct page *page)
{
	struct linux_vma *lv = vma->vm_nb;
	struct linux_vmfault *lf;
	struct vm_map *map;
	struct vm_map_entry *entry;
	vm_prot_t prot;

	if ((addr & (PAGE_SIZE - 1)) != 0 || addr < vma->vm_start ||
	    addr >= vma->vm_end)
		return -EFAULT;
	if (!lv->lv_mmapped) {
		vm_flags_set(vma, VM_MIXEDMAP);
		return linux_vma_remap(lv, addr - vma->vm_start, PAGE_SIZE,
		    page_to_pfn(page), vma->vm_page_prot);
	}

	KASSERTMSG(lv->lv_vaddr, "vm_insert_page after mmap");
	map = &vma->vm_mm->vm_map;
	KASSERT(rw_lock_held(&map->lock));
	if ((entry = linux_vma_vaddr_entry(lv, map, addr)) == NULL)
		return 0;
	prot = vma->vm_page_prot & VM_PROT_ALL & entry->protection;
	if (prot == VM_PROT_NONE)
		return 0;
	if (pmap_enter(map->pmap, addr, page_to_phys(page), prot,
	    PMAP_CANFAIL | prot | (vma->vm_page_prot & PMAP_CACHE_MASK)) != 0)
		return -ENOMEM;
	lf = linux_vmfault_current();
	if (lf != NULL && lf->lf_vmf.vma == vma)
		lf->lf_entered = true;	/* updated once, after the fault */
	else
		pmap_update(map->pmap);
	return 0;
}

/*
 * apply_to_page_range(mm, addr, size, fn, data)
 *
 *	Have fn fill the entry of each page of [addr, addr + size) and
 *	enter it.  Only in a fault of a mapping of mm, and only within
 *	the faulting VMA: drivers fill pages from their fault handlers
 *	(i915's remap_io_mapping).  An error of fn stops the walk and is
 *	returned; pages entered so far stay (zap_special_vma_range).
 */
int
apply_to_page_range(struct mm_struct *mm, unsigned long addr,
    unsigned long size, pte_fn_t fn, void *data)
{
	struct linux_vmfault *lf = linux_vmfault_current();
	struct vm_area_struct *vma;
	unsigned long a;
	pte_t pte;
	vm_fault_t ret;
	int error;

	KASSERTMSG(lf != NULL && lf->lf_vmf.vma->vm_mm == mm,
	    "apply_to_page_range outside a fault of this mm");
	vma = lf->lf_vmf.vma;
	if ((addr & (PAGE_SIZE - 1)) != 0 || addr < vma->vm_start ||
	    size > vma->vm_end - addr)
		return -EINVAL;
	for (a = addr; a < addr + size; a += PAGE_SIZE) {
		pte = (pte_t){ .pte_present = false };
		if ((error = (*fn)(&pte, a, data)) != 0)
			return error;
		if (pte_none(pte))
			continue;
		ret = linux_vma_enter(lf, a - vma->vm_start, pte.pte_pa,
		    pte.pte_prot);
		if (ret & VM_FAULT_OOM)
			return -ENOMEM;
	}
	return 0;
}

/*
 * linux_kthread_copyin, linux_kthread_copyout
 *
 *	copy_from_user and copy_to_user of a kernel thread, on the address
 *	space it uses (kthread_use_mm); EFAULT without one.
 *
 *	A driver's buffers cannot be faulted in from here (linux_vma_fault
 *	refuses other processes' maps), but what drivers read this way is
 *	usually in one and mapped: so reading takes pages that are there
 *	directly, without the map's lock, which the caller may not be able to
 *	wait for (pagefault_disable).  Such a page can be taken from the
 *	process meanwhile; what is read is of no use then, but the driver has
 *	to expect anything from the process anyway.  Writing goes through UVM,
 *	for copy on write.
 */
static bool
linux_mm_read_mapped(struct vmspace *vm, vaddr_t va, void *buf, size_t len)
{
	struct vm_page *pg;
	paddr_t pa;
	char *kva;

	KASSERT(trunc_page(va) == trunc_page(va + len - 1));
	if (!pmap_extract(vm->vm_map.pmap, trunc_page(va), &pa) ||
	    (pg = PHYS_TO_VM_PAGE(pa)) == NULL)
		return false;
	kva = kmap_atomic(container_of(pg, struct page, p_vmp));
	memcpy(buf, kva + (va & PAGE_MASK), len);
	kunmap_atomic(kva);
	return true;
}

int
linux_kthread_copyin(const void *uaddr, void *kaddr, size_t len)
{
	struct vmspace *const vm = get_current()->t_use_mm;
	vaddr_t va = (vaddr_t)uaddr;
	char *buf = kaddr;
	size_t n;
	int error;

	if (vm == NULL || va > VM_MAXUSER_ADDRESS ||
	    len > VM_MAXUSER_ADDRESS - va)
		return EFAULT;
	for (; len > 0; va += n, buf += n, len -= n) {
		n = MIN(len, PAGE_SIZE - (va & PAGE_MASK));
		if (linux_mm_read_mapped(vm, va, buf, n))
			continue;
		if (curlwp->l_pflag & LP_NOFAULT)
			return EFAULT;
		error = copyin_vmspace(vm, (const void *)va, buf, n);
		if (error)
			return error;
	}
	return 0;
}

int
linux_kthread_copyout(const void *kaddr, void *uaddr, size_t len)
{
	struct vmspace *const vm = get_current()->t_use_mm;

	if (vm == NULL || (curlwp->l_pflag & LP_NOFAULT) != 0)
		return EFAULT;
	return copyout_vmspace(vm, kaddr, uaddr, len);
}

/*
 * Remove the pages entered at [addr, addr + size) of vma, in its fault
 * (after a failed apply_to_page_range).
 */
void
zap_special_vma_range(struct vm_area_struct *vma, unsigned long addr,
    unsigned long size)
{
	struct linux_vmfault *lf = linux_vmfault_current();
	struct vm_map_entry *entry;
	unsigned long off, end;

	KASSERTMSG(lf != NULL && lf->lf_vmf.vma == vma,
	    "zap_special_vma_range outside this VMA's fault");
	entry = lf->lf_ufi->entry;
	off = MAX(addr - vma->vm_start, (unsigned long)entry->offset);
	end = MIN(addr - vma->vm_start + size,
	    (unsigned long)(entry->offset + (entry->end - entry->start)));
	if (off >= end)
		return;
	pmap_remove(lf->lf_ufi->orig_map->pmap,
	    entry->start + (off - entry->offset),
	    entry->start + (end - entry->offset));
	pmap_update(lf->lf_ufi->orig_map->pmap);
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

/*
 * Enter the page recorded at off by the mmap, if there is one.  Under
 * linux_vma_lock, so that unmap_mapping_range, which drops the record
 * and then removes the pages, cannot miss it.
 */
static bool
linux_vma_enter_remapped(struct linux_vma *lv, struct linux_vmfault *lf,
    unsigned long off, vm_fault_t *retp)
{
	const struct linux_vma_remap *lr;

	mutex_enter(&linux_vma_lock);
	lr = rb_tree_find_node_leq(&lv->lv_remaps, &off);
	if (lr != NULL && off >= lr->lr_end)
		lr = NULL;
	if (lr != NULL) {
		*retp = linux_vma_enter(lf, off,
		    ptoa((paddr_t)lr->lr_pfn) + (off - lr->lr_start),
		    lr->lr_prot);
	}
	mutex_exit(&linux_vma_lock);
	return lr != NULL;
}

/* Remember that lv is mapped by entry of the current process.  */
static void
linux_vma_record(struct linux_vma *lv, struct vm_map_entry *entry)
{
	struct proc *p = curproc;
	struct linux_vma_span *ls, *new;

	new = kmem_alloc(sizeof(*new), KM_SLEEP);
	mutex_enter(&linux_vma_lock);
	SLIST_FOREACH(ls, &lv->lv_spans, ls_next) {
		if (ls->ls_pid != p->p_pid || ls->ls_vm != p->p_vmspace)
			continue;
		if (entry->start > ls->ls_end || entry->end < ls->ls_start)
			continue;
		/* Overlapping or adjacent: one span covers both.  */
		ls->ls_start = MIN(ls->ls_start, entry->start);
		ls->ls_end = MAX(ls->ls_end, entry->end);
		break;
	}
	if (ls == NULL) {
		new->ls_pid = p->p_pid;
		new->ls_vm = p->p_vmspace;
		new->ls_start = entry->start;
		new->ls_end = entry->end;
		SLIST_INSERT_HEAD(&lv->lv_spans, new, ls_next);
		new = NULL;
	}
	mutex_exit(&linux_vma_lock);
	if (new != NULL)
		kmem_free(new, sizeof(*new));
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
	int error;

	/* Thanks, but we need no object lock: the VMA is ours.  */
	rw_exit(uobj->vmobjlock);

	if (UVM_ET_ISCOPYONWRITE(ufi->entry)) {
		uvmfault_unlockall(ufi, ufi->entry->aref.ar_amap, NULL);
		return EINVAL;			/* SIGBUS */
	}
	off = ufi->entry->offset +
	    (vaddr + ptoa(centeridx) - ufi->entry->start);
	if (lv->lv_vaddr) {
		if (ufi->orig_map != &vma->vm_mm->vm_map ||
		    vma->vm_start + off != vaddr + ptoa(centeridx)) {
			uvmfault_unlockall(ufi, ufi->entry->aref.ar_amap,
			    NULL);
			return EINVAL;		/* not where it belongs */
		}
	} else {
		if (ufi->orig_map != &curproc->p_vmspace->vm_map) {
			uvmfault_unlockall(ufi, ufi->entry->aref.ar_amap,
			    NULL);
			return EFAULT;		/* another process's map */
		}
		linux_vma_record(lv, ufi->entry);
	}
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

	if (linux_vma_enter_remapped(lv, &lf, trunc_page(off), &ret))
		/* done */;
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

/*
 * Revocation
 */

struct linux_revoke {
	pid_t			lr_pid;
	struct vmspace		*lr_vm;
	vaddr_t			lr_start, lr_end;	/* span */
	struct uvm_object	*lr_uobj;
	voff_t			lr_off, lr_offend;	/* object offsets */
};

/* Collect what to revoke; returns how many there are (maybe > max).  */
static size_t
linux_revoke_collect(struct address_space *mapping, unsigned long first,
    unsigned long last, struct linux_revoke *lrv, size_t max)
{
	struct linux_vma *lv;
	struct linux_vma_span *ls;
	size_t n = 0;

	KASSERT(mutex_owned(&linux_vma_lock));
	LIST_FOREACH(lv, &mapping->a_vmas, lv_list) {
		const struct vm_area_struct *vma = &lv->lv_vma;
		unsigned long lo = MAX(first, vma->vm_pgoff);
		unsigned long hi = MIN(last, vma_end_pgoff(vma));

		if (lo >= hi)
			continue;
		SLIST_FOREACH(ls, &lv->lv_spans, ls_next) {
			if (n < max) {
				lrv[n].lr_pid = ls->ls_pid;
				lrv[n].lr_vm = ls->ls_vm;
				lrv[n].lr_start = ls->ls_start;
				lrv[n].lr_end = ls->ls_end;
				lrv[n].lr_uobj = &lv->lv_uobj;
				lrv[n].lr_off = ptoa((voff_t)(lo - vma->vm_pgoff));
				lrv[n].lr_offend =
				    ptoa((voff_t)(hi - vma->vm_pgoff));
			}
			n++;
		}
	}
	return n;
}

/* Remove the object range's pages from the entries of one span.  */
static void
linux_revoke_one(const struct linux_revoke *lr)
{
	struct vm_map *map;
	struct vm_map_entry *entry;
	struct proc *p;
	bool alive, removed = false;

	/* Only if the process still has that address space.  */
	mutex_enter(&proc_lock);
	p = proc_find(lr->lr_pid);
	alive = p != NULL && p->p_vmspace == lr->lr_vm;
	if (alive)
		uvmspace_addref(lr->lr_vm);
	mutex_exit(&proc_lock);
	if (!alive)
		return;

	map = &lr->lr_vm->vm_map;
	vm_map_lock_read(map);
	if (!uvm_map_lookup_entry(map, lr->lr_start, &entry))
		entry = entry->next;
	for (; entry != &map->header && entry->start < lr->lr_end;
	     entry = entry->next) {
		voff_t eoff, eend, a, b;

		if (UVM_ET_ISSUBMAP(entry) ||
		    entry->object.uvm_obj != lr->lr_uobj)
			continue;
		eoff = entry->offset;
		eend = eoff + (entry->end - entry->start);
		a = MAX(lr->lr_off, eoff);
		b = MIN(lr->lr_offend, eend);
		if (a >= b)
			continue;
		pmap_remove(vm_map_pmap(map), entry->start + (a - eoff),
		    entry->start + (b - eoff));
		removed = true;
	}
	if (removed)
		pmap_update(vm_map_pmap(map));
	vm_map_unlock_read(map);
	uvmspace_free(lr->lr_vm);
}

/* Remove [start, last] from the VMAs whose offsets are addresses.  */
static void
linux_revoke_vaddr(struct address_space *mapping, unsigned long start,
    unsigned long last)
{
	struct interval_tree_node *it;

	KASSERT(mutex_owned(&linux_vma_lock));
	for (it = interval_tree_iter_first(&mapping->a_vaddr_vmas, start, last);
	     it != NULL;
	     it = interval_tree_iter_next(it, start, last)) {
		struct linux_vma *lv = container_of(it, struct linux_vma,
		    lv_itree);
		const struct vm_area_struct *vma = &lv->lv_vma;
		const vaddr_t lo = MAX(start, vma->vm_start);
		const vaddr_t hi = MIN(last, vma->vm_end - 1) + 1;
		struct pmap *pmap = vma->vm_mm->vm_map.pmap;

		linux_vma_unremap(lv, lo - vma->vm_start, hi - vma->vm_start);
		pmap_remove(pmap, lo, hi);
		pmap_update(pmap);
	}
}

void
unmap_mapping_range(struct address_space *mapping, loff_t holebegin,
    loff_t holelen, int even_cows __unused)
{
	const unsigned long first = (uint64_t)holebegin >> PAGE_SHIFT;
	/* No length, or one beyond any file (~0): up to the end.  */
	const unsigned long last = holelen <= 0 ? ULONG_MAX :
	    (unsigned long)(((uint64_t)holebegin + holelen + PAGE_SIZE - 1) >>
		PAGE_SHIFT);
	struct linux_revoke *lrv = NULL;
	struct linux_vma *lv;
	size_t n, max = 0, i;

	if (first >= last)
		return;
	/*
	 * Drop the records of pages entered at mmap time, then take a
	 * snapshot under the lock; revoke without it (maps lock first).
	 */
	mutex_enter(&linux_vma_lock);
	LIST_FOREACH(lv, &mapping->a_vmas, lv_list) {
		const struct vm_area_struct *vma = &lv->lv_vma;
		unsigned long lo = MAX(first, vma->vm_pgoff);
		unsigned long hi = MIN(last, vma_end_pgoff(vma));

		if (lo < hi)
			linux_vma_unremap(lv, ptoa(lo - vma->vm_pgoff),
			    ptoa(hi - vma->vm_pgoff));
	}
	linux_revoke_vaddr(mapping, ptoa(first),
	    last > atop(ULONG_MAX) ? ULONG_MAX : ptoa(last) - 1);
	mutex_exit(&linux_vma_lock);
	for (;;) {
		mutex_enter(&linux_vma_lock);
		n = linux_revoke_collect(mapping, first, last, lrv, max);
		mutex_exit(&linux_vma_lock);
		if (n <= max)
			break;
		if (lrv != NULL)
			kmem_free(lrv, max * sizeof(*lrv));
		max = n + 4;
		lrv = kmem_alloc(max * sizeof(*lrv), KM_SLEEP);
	}
	for (i = 0; i < n; i++)
		linux_revoke_one(&lrv[i]);
	if (lrv != NULL)
		kmem_free(lrv, max * sizeof(*lrv));
}

/*
 * What is mapped
 */

struct vm_area_struct *
find_vma_intersection(struct mm_struct *mm, unsigned long start,
    unsigned long end)
{
	struct vm_map *map = &mm->vm_map;
	struct vm_map_entry *entry;
	struct linux_vma *lv = NULL;
	struct vm_area_struct *vma;
	struct task_struct *task;

	KASSERT(rw_lock_held(&map->lock));
	if (!uvm_map_lookup_entry(map, start, &entry))
		entry = entry->next;
	if (entry == &map->header || entry->start >= end)
		return NULL;

	if (UVM_ET_ISOBJ(entry) &&
	    entry->object.uvm_obj->pgops == &linux_vma_pagerops)
		lv = uobj_to_lv(entry->object.uvm_obj);
	if (lv != NULL && lv->lv_vaddr &&
	    linux_vma_vaddr_entry(lv, map, entry->start) != NULL)
		return &lv->lv_vma;

	/* No VMA with addresses exists for the others: describe the entry.  */
	task = get_current();
	if ((vma = task->t_vma) == NULL) {
		KASSERT(!task->t_static);
		vma = task->t_vma = kmem_alloc(sizeof(*vma), KM_SLEEP);
	}
	memset(vma, 0, sizeof(*vma));
	vma->vm_start = entry->start;
	vma->vm_end = entry->end;
	vma->vm_mm = mm;
	if (entry->protection & VM_PROT_READ)
		vma->vm_flags |= VM_READ;
	if (entry->protection & VM_PROT_WRITE)
		vma->vm_flags |= VM_WRITE;
	if (entry->protection & VM_PROT_EXECUTE)
		vma->vm_flags |= VM_EXEC;
	if (!UVM_ET_ISCOPYONWRITE(entry))
		vma->vm_flags |= VM_SHARED;
	if (lv != NULL) {
		vma->vm_flags |= lv->lv_vma.vm_flags & ~VM_ACCESS_FLAGS;
		vma->vm_pgoff = lv->lv_vma.vm_pgoff + atop(entry->offset);
		vma->vm_file = lv->lv_vma.vm_file;
		vma->vm_ops = lv->lv_vma.vm_ops;
		vma->vm_private_data = lv->lv_vma.vm_private_data;
	} else if (UVM_ET_ISOBJ(entry) &&
	    entry->object.uvm_obj->pgops == &uvm_deviceops) {
		vma->vm_flags |= VM_IO | VM_PFNMAP;
	}
	vma->vm_page_prot = vm_get_page_prot(vma->vm_flags);
	return vma;
}

/*
 * As find_vma_intersection, with what a driver asks about a buffer in the
 * process's memory: is it all in one mapping, and is that of a file?  vm_file
 * is only good for that where the file is not a Linux driver's.
 */
struct vm_area_struct *
vma_lookup(struct mm_struct *mm, unsigned long addr)
{
	static struct file nofile;
	struct vm_map *map = &mm->vm_map;
	struct vm_area_struct *vma;
	struct vm_map_entry *entry;

	vma = find_vma_intersection(mm, addr, addr + 1);
	if (vma == NULL || vma->vm_file != NULL)
		return vma;
	if (!uvm_map_lookup_entry(map, addr, &entry))
		return NULL;
	if (UVM_ET_ISOBJ(entry)) {
		vma->vm_file = &nofile;
		return vma;
	}
	/* UVM may have several entries for what Linux would have merged.  */
	for (; entry->next != &map->header; entry = entry->next) {
		if (entry->next->start != entry->end ||
		    UVM_ET_ISOBJ(entry->next) ||
		    UVM_ET_ISSUBMAP(entry->next) ||
		    entry->next->protection != entry->protection)
			break;
		vma->vm_end = entry->next->end;
	}
	return vma;
}
