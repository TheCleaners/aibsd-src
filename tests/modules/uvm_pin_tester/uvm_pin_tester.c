/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A stand-in for a driver whose device works on user memory, for t_uvm_pin:
 * pins memory of the process that asks and reads and writes it through its
 * physical address, as a device would, whatever has become of the process.
 *
 * It also brings memory into the states that a pin has to deal with, lent or
 * busy, and says which state it is in, so that a test can tell whether it
 * met what it is about.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_amap.h>
#include <uvm/uvm_loan.h>
#include <uvm/uvm_pdpolicy.h>
#include <uvm/uvm_pin.h>

#include "../h_tester_run.h"
#include "uvm_pin_test.h"

__CTASSERT(UVM_PIN_READ == 1);
__CTASSERT(UVM_PIN_WRITE == 2);

#define	NPINS	256

/* Pages pinned or lent */
struct hold {
	struct uvm_pin	*h_pin;		/* NULL: lent */
	struct vm_page	**h_lent;
	u_long		h_npages;
};

static kmutex_t pins_lock;
static struct hold *pins[NPINS];
static bool pins_taken[NPINS];		/* also while it is being made */
static pid_t pins_owner[NPINS];		/* the process that it goes with */
static struct vmspace *held;		/* uvmspace_hold; under pins_lock */

/* The end of an address space; hook_vm under pins_lock */
static struct vmspace *hook_vm;
static struct uvmspace_hook vmhook;
static unsigned hook_calls;
static uint64_t hook_nentries;
static pid_t hook_pid;

/*
 * Eight bytes of a page, through a mapping of its physical address.
 */
static void
device_access(struct vm_page *pg, vsize_t off, uint64_t *valuep, bool write)
{
	const paddr_t pa = VM_PAGE_TO_PHYS(pg);
	volatile uint64_t *p;
	vaddr_t va;

	/* Where caches have aliases it has to be the color the user has. */
	va = uvm_km_alloc(kernel_map, uvmexp.ncolors * PAGE_SIZE,
	    uvmexp.ncolors * PAGE_SIZE, UVM_KMF_VAONLY | UVM_KMF_WAITVA);
	const vaddr_t mva = va + (pg->offset & (ptoa(uvmexp.ncolors) - 1) &
	    ~(voff_t)PAGE_MASK);
	pmap_kenter_pa(mva, pa, VM_PROT_READ | VM_PROT_WRITE, 0);
	pmap_update(pmap_kernel());
	p = (volatile uint64_t *)(mva + off);
	if (write)
		*p = *valuep;
	else
		*valuep = *p;
	pmap_kremove(mva, PAGE_SIZE);
	pmap_update(pmap_kernel());
	uvm_km_free(kernel_map, va, uvmexp.ncolors * PAGE_SIZE,
	    UVM_KMF_VAONLY);
}

/* pr: where to put the counts, or NULL. */
static uint32_t
page_state(struct vm_page *pg, struct pin_req *pr)
{
	uint32_t state = 0;

	mutex_enter(&pg->interlock);
	if (pg->uanon != NULL) {
		state |= PIN_S_ANON;
		/* No #ifdef VMSWAP: a module is not told, the field is there. */
		if (pg->uanon->an_swslot != 0)
			state |= PIN_S_SWAP;
	}
	if (pg->uobject != NULL)
		state |= PIN_S_OBJECT;
	if ((pg->flags & PG_FREE) != 0)
		state |= PIN_S_FREE;
	if (uvmpdpol_pageisqueued_p(pg))
		state |= PIN_S_QUEUED;
	/* Not uvm_pagegetdirty(): it wants the owner's lock; this only looks. */
	if ((pg->flags & (PG_CLEAN | PG_DIRTY)) != PG_DIRTY)
		state |= PIN_S_CLEAN;
	if ((pg->flags & PG_BUSY) != 0)
		state |= PIN_S_BUSY;
	if (pg->loan_count != 0)
		state |= PIN_S_LOANED;
	if (pr != NULL) {
		pr->pr_pa = VM_PAGE_TO_PHYS(pg);
		pr->pr_pins = pg->pin_count;
		pr->pr_wired = pg->wire_count;
		pr->pr_loans = pg->loan_count;
	}
	mutex_exit(&pg->interlock);
	return state;
}

/* The page of the caller at va. */
static uint32_t
look_page(struct vm_map *map, vaddr_t va, struct pin_req *pr)
{
	struct vm_map_entry *entry;
	struct uvm_object *uobj;
	struct vm_anon *anon = NULL;
	struct vm_amap *amap;
	struct vm_page *pg = NULL;
	uint32_t state = 0;
	paddr_t pa;

	vm_map_lock_read(map);
	if (!uvm_map_lookup_entry(map, va, &entry)) {
		vm_map_unlock_read(map);
		return PIN_S_AWAY;
	}
	amap = entry->aref.ar_amap;
	uobj = entry->object.uvm_obj;
	if (amap != NULL) {
		amap_lock(amap, RW_READER);
		anon = amap_lookup(&entry->aref, va - entry->start);
	}
	if (anon != NULL) {
		if (anon->an_ref > 1 ||
		    (UVM_ET_ISNEEDSCOPY(entry) && amap_refs(amap) > 1))
			state |= PIN_S_COW;
		pg = anon->an_page;
		if (pg != NULL)
			state |= page_state(pg, pr);
		else if (anon->an_swslot != 0)
			state |= PIN_S_SWAP;
	} else if (uobj != NULL) {
		/* As mapped: tmpfs has the pages in another object. */
		rw_enter(uobj->vmobjlock, RW_READER);
		if (pmap_extract(map->pmap, va, &pa) &&
		    (pg = PHYS_TO_VM_PAGE(pa)) != NULL)
			state |= page_state(pg, pr);
		rw_exit(uobj->vmobjlock);
	}
	if (pg == NULL)
		state |= PIN_S_AWAY;
	if (amap != NULL)
		amap_unlock(amap);
	vm_map_unlock_read(map);
	return state;
}

static int
do_look(struct pin_req *pr)
{
	const uint64_t npages = howmany(pr->pr_len, PAGE_SIZE);
	uint32_t n = 0, state;

	if ((pr->pr_va & PAGE_MASK) != 0 || npages == 0 || npages > 1 << 20)
		return EINVAL;
	for (uint64_t i = 0; i < npages; i++) {
		state = look_page(&curproc->p_vmspace->vm_map,
		    pr->pr_va + ptoa(i), i == 0 ? pr : NULL);
		if (i == 0)
			pr->pr_value = state;
		if ((state & pr->pr_state) != 0)
			n++;
		preempt_point();
	}
	pr->pr_count = n;
	return 0;
}

/* As a page is while it is written to swap, but with no I/O. */
static int
do_busy(struct pin_req *pr)
{
	struct vm_map * const map = &curproc->p_vmspace->vm_map;
	struct vm_map_entry *entry;
	struct vm_anon *anon;
	struct vm_amap *amap;
	struct vm_page *pg;
	krwlock_t *lock;

	if (pr->pr_count == 0 || pr->pr_count > 10000)
		return EINVAL;
	vm_map_lock_read(map);
	if (!uvm_map_lookup_entry(map, trunc_page(pr->pr_va), &entry) ||
	    (amap = entry->aref.ar_amap) == NULL) {
		vm_map_unlock_read(map);
		return EFAULT;
	}
	amap_lock(amap, RW_WRITER);
	anon = amap_lookup(&entry->aref, trunc_page(pr->pr_va) - entry->start);
	if (anon == NULL || (pg = anon->an_page) == NULL ||
	    pg->uobject != NULL || (pg->flags & PG_BUSY) != 0) {
		amap_unlock(amap);
		vm_map_unlock_read(map);
		return EAGAIN;
	}
	pg->flags |= PG_BUSY;
	UVM_PAGE_OWN(pg, "pintest");
	lock = amap->am_lock;
	rw_obj_hold(lock);
	amap_unlock(amap);
	vm_map_unlock_read(map);

	kpause("pinbusy", false, MAX(1, mstohz(pr->pr_count)), NULL);

	rw_enter(lock, RW_WRITER);
	uvm_page_unbusy(&pg, 1);
	rw_exit(lock);
	rw_obj_free(lock);
	return 0;
}

static struct vm_page * const *
hold_pages(const struct hold *h)
{

	return h->h_pin != NULL ? uvm_pin_pages(h->h_pin) : h->h_lent;
}

static int
hold_get(struct pin_req *pr, struct hold **hp)
{
	struct vmspace * const vm = curproc->p_vmspace;
	struct hold *h;
	int error;

	h = kmem_zalloc(sizeof(*h), KM_SLEEP);
	if (pr->pr_op == PIN_PIN) {
		error = uvm_pin(vm, pr->pr_va, pr->pr_len, pr->pr_flags,
		    &h->h_pin);
		if (error == 0)
			h->h_npages = uvm_pin_npages(h->h_pin);
	} else if ((pr->pr_va & PAGE_MASK) != 0 || pr->pr_len == 0 ||
	    (pr->pr_len & PAGE_MASK) != 0 || pr->pr_len > ptoa(4096)) {
		error = ERANGE;
	} else {
		h->h_npages = atop(pr->pr_len);
		h->h_lent = kmem_zalloc(h->h_npages * sizeof(*h->h_lent),
		    KM_SLEEP);
		error = uvm_loan(&vm->vm_map, pr->pr_va, pr->pr_len,
		    h->h_lent, UVM_LOAN_TOPAGE);
		if (error != 0)
			kmem_free(h->h_lent,
			    h->h_npages * sizeof(*h->h_lent));
	}
	if (error != 0) {
		kmem_free(h, sizeof(*h));
		return error;
	}
	*hp = h;
	return 0;
}

static void
hold_put(struct hold *h)
{

	if (h->h_pin != NULL) {
		uvm_unpin(h->h_pin);
	} else {
		uvm_unloan(h->h_lent, h->h_npages, UVM_LOAN_TOPAGE);
		kmem_free(h->h_lent, h->h_npages * sizeof(*h->h_lent));
	}
	kmem_free(h, sizeof(*h));
}

static int
do_pin(struct pin_req *pr)
{
	struct hold *h = NULL;
	int id, error;

	mutex_enter(&pins_lock);
	for (id = 0; id < NPINS && pins_taken[id]; id++)
		continue;
	if (id == NPINS) {
		mutex_exit(&pins_lock);
		return EMFILE;
	}
	pins_taken[id] = true;
	pins_owner[id] = curproc->p_pid;
	mutex_exit(&pins_lock);

	error = hold_get(pr, &h);

	mutex_enter(&pins_lock);
	if (error != 0) {
		pins_taken[id] = false;
	} else {
		pins[id] = h;
		pr->pr_id = id;
		pr->pr_npages = h->h_npages;
	}
	mutex_exit(&pins_lock);
	return error;
}

/*
 * A process exits, maybe because its test failed: drop what it still has, or
 * the tests after it would start from that.
 */
static void
exit_hook(struct proc *p, void *arg)
{
	struct hold *h;
	int id;

	mutex_enter(&pins_lock);
	for (id = 0; id < NPINS; id++) {
		/* Another process may be using it just now. */
		while (pins_taken[id] && pins_owner[id] == p->p_pid &&
		    pins[id] == NULL)
			kpause("pinexit", false, 1, &pins_lock);
		if (!pins_taken[id] || pins_owner[id] != p->p_pid)
			continue;
		h = pins[id];
		pins[id] = NULL;
		mutex_exit(&pins_lock);
		hold_put(h);
		mutex_enter(&pins_lock);
		pins_taken[id] = false;
	}
	mutex_exit(&pins_lock);
}

/* What a child leaves to its parent stays when the child exits. */
static int
do_give(int id)
{
	struct proc *parent;
	pid_t pid;

	mutex_enter(&proc_lock);
	parent = curproc->p_pptr;
	pid = parent == initproc ? 0 : parent->p_pid;
	mutex_exit(&proc_lock);
	if (pid == 0)
		return ESRCH;
	mutex_enter(&pins_lock);
	pins_owner[id] = pid;
	mutex_exit(&pins_lock);
	return 0;
}

/*
 * As a driver that remembers the address space of the process that opened
 * its device.
 */
static int
do_held(struct pin_req *pr)
{
	int error = 0;

	mutex_enter(&pins_lock);
	if (pr->pr_op == PIN_HOLD) {
		if (held != NULL) {
			error = EBUSY;
		} else {
			held = curproc->p_vmspace;
			uvmspace_hold(held);
		}
	} else if (held == NULL) {
		error = EBADF;
	} else if (pr->pr_op == PIN_HELD) {
		pr->pr_count = uvmspace_tryaddref(held);
		vm_map_lock_read(&held->vm_map);
		pr->pr_value = held->vm_map.nentries;
		vm_map_unlock_read(&held->vm_map);
		if (pr->pr_count != 0)
			uvmspace_free(held);
	} else {
		uvmspace_drop(held);
		held = NULL;
	}
	mutex_exit(&pins_lock);
	return error;
}

static void
hook_called(struct vmspace *vm, struct uvmspace_hook *vh)
{

	KASSERT(vh == &vmhook);
	KASSERT(vm == hook_vm);
	/* It may sleep, and the mappings are all there. */
	kpause("pinhook", false, 1, NULL);
	vm_map_lock_read(&vm->vm_map);
	hook_nentries = vm->vm_map.nentries;
	vm_map_unlock_read(&vm->vm_map);
	hook_pid = curproc->p_pid;
	atomic_store_release(&hook_calls, hook_calls + 1);
}

static int
do_hook(struct pin_req *pr)
{
	int error = 0;

	mutex_enter(&pins_lock);
	if (pr->pr_op == PIN_HOOK) {
		if (hook_vm != NULL) {
			error = EBUSY;
		} else {
			hook_vm = curproc->p_vmspace;
			hook_calls = 0;
			hook_nentries = 0;
			hook_pid = 0;
			vmhook.vh_func = hook_called;
			uvmspace_hold(hook_vm);
			uvmspace_hook(hook_vm, &vmhook);
		}
	} else if (hook_vm == NULL) {
		error = EBADF;
	} else if (pr->pr_op == PIN_HOOKED) {
		pr->pr_state = uvmspace_hooked(hook_vm, &vmhook);
		pr->pr_count = atomic_load_acquire(&hook_calls);
		pr->pr_value = hook_nentries;
		pr->pr_pa = hook_pid;
	} else {
		pr->pr_count = uvmspace_unhook(hook_vm, &vmhook);
		/* Not to come any more is not yet over. */
		while (pr->pr_count == 0 &&
		    atomic_load_acquire(&hook_calls) == 0)
			kpause("pinunhk", false, 1, NULL);
		uvmspace_drop(hook_vm);
		hook_vm = NULL;
	}
	mutex_exit(&pins_lock);
	return error;
}

static int
do_op(struct pin_req *pr)
{
	struct vm_page * const *pgs;
	struct vm_page *pg;
	struct hold *h;
	uint32_t n;
	u_long i;
	int error = 0;

	switch (pr->pr_op) {
	case PIN_PIN:
	case PIN_LEND:
		return do_pin(pr);
	case PIN_LOOK:
		return do_look(pr);
	case PIN_BUSY:
		return do_busy(pr);
	case PIN_HOLD:
	case PIN_HELD:
	case PIN_DROP:
		return do_held(pr);
	case PIN_HOOK:
	case PIN_HOOKED:
	case PIN_UNHOOK:
		return do_hook(pr);
	default:
		break;
	}

	/* Take it out of the table: nobody else can unpin it meanwhile. */
	if (pr->pr_id < 0 || pr->pr_id >= NPINS)
		return EBADF;
	mutex_enter(&pins_lock);
	while ((h = pins[pr->pr_id]) == NULL && pins_taken[pr->pr_id])
		kpause("pintest", false, 1, &pins_lock);
	pins[pr->pr_id] = NULL;
	mutex_exit(&pins_lock);
	if (h == NULL)
		return EBADF;

	if (pr->pr_op == PIN_GIVE) {
		error = do_give(pr->pr_id);
		goto out;
	}
	if (pr->pr_op == PIN_UNPIN) {
		hold_put(h);
		h = NULL;
		goto out;
	}

	pgs = hold_pages(h);
	pr->pr_npages = h->h_npages;
	if (atop(pr->pr_off) >= pr->pr_npages ||
	    (pr->pr_off & (sizeof(uint64_t) - 1)) != 0) {
		error = EINVAL;
		goto out;
	}
	pg = pgs[atop(pr->pr_off)];

	switch (pr->pr_op) {
	case PIN_READ:
	case PIN_WRITE:
		device_access(pg, pr->pr_off & PAGE_MASK, &pr->pr_value,
		    pr->pr_op == PIN_WRITE);
		break;
	case PIN_INFO:
		pr->pr_state = page_state(pg, pr);
		break;
	case PIN_AGAIN:
		if (h->h_pin == NULL) {
			error = EINVAL;
			break;
		}
		for (n = 0; n < pr->pr_count; n++) {
			error = uvm_page_repin(pg);
			if (error != 0)
				break;
		}
		pr->pr_count = n;
		while (n-- > 0)
			uvm_page_unpin(pg);
		break;
	case PIN_CENSUS:
		for (n = 0, i = 0; i < pr->pr_npages; i++) {
			if ((page_state(pgs[i], NULL) & pr->pr_state) != 0)
				n++;
		}
		pr->pr_count = n;
		break;
	default:
		error = EINVAL;
		break;
	}

out:	mutex_enter(&pins_lock);
	pins[pr->pr_id] = h;
	if (h == NULL)
		pins_taken[pr->pr_id] = false;
	mutex_exit(&pins_lock);
	return error;
}

/*
 * One call both gives the request and gets the answer, so that threads do
 * not get each other's.
 */
static int
sysctl_op(SYSCTLFN_ARGS)
{
	struct pin_req pr;
	int error;

	if (newp == NULL || newlen != sizeof(pr) ||
	    oldp == NULL || *oldlenp != sizeof(pr))
		return EINVAL;
	error = sysctl_copyin(l, newp, &pr, sizeof(pr));
	if (error != 0)
		return error;
	if (!tester_begin())
		return ENXIO;
	pr.pr_error = do_op(&pr);
	tester_end();
	return sysctl_copyout(l, &pr, oldp, sizeof(pr));
}

static struct sysctllog *clog;
static void *hook;

MODULE(MODULE_CLASS_MISC, uvm_pin_tester, NULL);

static int
uvm_pin_tester_modcmd(modcmd_t cmd, void *arg)
{
	const struct sysctlnode *rnode;
	int error, i;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&pins_lock, MUTEX_DEFAULT, IPL_NONE);
		hook = exithook_establish(exit_hook, NULL);
		if (hook == NULL) {
			mutex_destroy(&pins_lock);
			return ENOMEM;
		}
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "uvm_pin_test",
		    SYSCTL_DESCR("Pins of user memory test"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_STRUCT, "op",
			    SYSCTL_DESCR("Do what the structure says"),
			    sysctl_op, 0, NULL, sizeof(struct pin_req),
			    CTL_CREATE, CTL_EOL);
		if (error != 0) {
			sysctl_teardown(&clog);
			exithook_disestablish(hook);
			mutex_destroy(&pins_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		for (i = 0; i < NPINS; i++) {
			if (pins_taken[i]) {
				tester_reopen();
				return EBUSY;
			}
		}
		if (held != NULL)
			uvmspace_drop(held);
		if (hook_vm != NULL) {
			struct pin_req pr = { .pr_op = PIN_UNHOOK };

			(void)do_hook(&pr);
		}
		sysctl_teardown(&clog);
		exithook_disestablish(hook);
		mutex_destroy(&pins_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
