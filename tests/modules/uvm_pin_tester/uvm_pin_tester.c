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
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_pdpolicy.h>
#include <uvm/uvm_pin.h>

#include "../h_tester_run.h"
#include "uvm_pin_test.h"

__CTASSERT(UVM_PIN_READ == 1);
__CTASSERT(UVM_PIN_WRITE == 2);

#define	NPINS	256

static kmutex_t pins_lock;
static struct uvm_pin *pins[NPINS];
static bool pins_taken[NPINS];		/* also while it is being made */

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

static uint32_t
page_state(struct vm_page *pg, uint32_t *pinsp, uint32_t *wiredp)
{
	uint32_t state = 0;

	mutex_enter(&pg->interlock);
	if (pg->uanon != NULL) {
		state |= PIN_S_ANON;
#ifdef VMSWAP
		if (pg->uanon->an_swslot != 0)
			state |= PIN_S_SWAP;
#endif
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
	*pinsp = pg->pin_count;
	*wiredp = pg->wire_count;
	mutex_exit(&pg->interlock);
	return state;
}

static int
do_pin(struct pin_req *pr)
{
	struct uvm_pin *up = NULL;
	int id, error;

	mutex_enter(&pins_lock);
	for (id = 0; id < NPINS && pins_taken[id]; id++)
		continue;
	if (id == NPINS) {
		mutex_exit(&pins_lock);
		return EMFILE;
	}
	pins_taken[id] = true;
	mutex_exit(&pins_lock);

	error = uvm_pin(curproc->p_vmspace, pr->pr_va, pr->pr_len,
	    pr->pr_flags, &up);

	mutex_enter(&pins_lock);
	if (error != 0) {
		pins_taken[id] = false;
	} else {
		pins[id] = up;
		pr->pr_id = id;
		pr->pr_npages = uvm_pin_npages(up);
	}
	mutex_exit(&pins_lock);
	return error;
}

static int
do_op(struct pin_req *pr)
{
	struct vm_page * const *pgs;
	struct vm_page *pg;
	struct uvm_pin *up;
	uint32_t n, a, b;
	u_long i;
	int error = 0;

	if (pr->pr_op == PIN_PIN)
		return do_pin(pr);

	/* Take it out of the table: nobody else can unpin it meanwhile. */
	if (pr->pr_id < 0 || pr->pr_id >= NPINS)
		return EBADF;
	mutex_enter(&pins_lock);
	while ((up = pins[pr->pr_id]) == NULL && pins_taken[pr->pr_id])
		kpause("pintest", false, 1, &pins_lock);
	pins[pr->pr_id] = NULL;
	mutex_exit(&pins_lock);
	if (up == NULL)
		return EBADF;

	if (pr->pr_op == PIN_UNPIN) {
		uvm_unpin(up);
		up = NULL;
		goto out;
	}

	pgs = uvm_pin_pages(up);
	pr->pr_npages = uvm_pin_npages(up);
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
		pr->pr_pa = VM_PAGE_TO_PHYS(pg);
		pr->pr_state = page_state(pg, &pr->pr_pins, &pr->pr_wired);
		break;
	case PIN_AGAIN:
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
			if ((page_state(pgs[i], &a, &b) & pr->pr_state) != 0)
				n++;
		}
		pr->pr_count = n;
		break;
	default:
		error = EINVAL;
		break;
	}

out:	mutex_enter(&pins_lock);
	pins[pr->pr_id] = up;
	if (up == NULL)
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

MODULE(MODULE_CLASS_MISC, uvm_pin_tester, NULL);

static int
uvm_pin_tester_modcmd(modcmd_t cmd, void *arg)
{
	const struct sysctlnode *rnode;
	int error, i;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&pins_lock, MUTEX_DEFAULT, IPL_NONE);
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
		sysctl_teardown(&clog);
		mutex_destroy(&pins_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
