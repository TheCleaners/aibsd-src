/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A stand-in for a driver whose device shares memory with a process, for
 * t_uvm_mirror.  The device has a page table of its own (d_pages), and reads
 * and writes memory only through that, by physical address.  Each time it
 * looks whether the page is one that it may still use.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_mirror.h>
#include <uvm/uvm_pin.h>

#include "../h_tester_run.h"
#include "uvm_mirror_test.h"

__CTASSERT(UVM_PIN_READ == 1);
__CTASSERT(UVM_PIN_WRITE == 2);

#define	NDEVS	64

struct dev {
	kmutex_t	d_lock;
	struct vmspace	*d_vm;		/* held */
	struct uvm_mirror *d_mirror;
	bool		d_subscribed;
	int		d_flags;
	vaddr_t		d_va;
	u_long		d_npages;
	uintptr_t	*d_pages;	/* the device's page table */
	paddr_t		*d_last;	/* what was there last */
	u_long		d_valid;
	u_long		d_seq;		/* of the last call */
	u_int		d_calls;
	u_int		d_why;
	u_int		d_errors;
	u_int		d_delay;
	uint64_t	d_rounds;
	lwp_t		*d_thread;
	bool		d_stop;
};

static kmutex_t devs_lock;
static kcondvar_t devs_cv;
static struct dev *devs[NDEVS];
static bool devs_taken[NDEVS];
static u_int devs_busy[NDEVS];
static pid_t devs_owner[NDEVS];

/* Eight bytes of a page, through a mapping of its physical address. */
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
page_state(struct vm_page *pg)
{
	uint32_t state = 0;

	mutex_enter(&pg->interlock);
	if ((pg->flags & PG_FREE) != 0)
		state |= MIR_S_FREE;
	if (pg->pin_count != 0)
		state |= MIR_S_PINNED;
	if (pg->uobject != NULL || pg->uanon != NULL)
		state |= MIR_S_OWNED;
	mutex_exit(&pg->interlock);
	return state;
}

/* The device is about to use a page. */
static void
check_page(struct dev *d, u_long i)
{

	KASSERT(mutex_owned(&d->d_lock));
	if ((page_state(UVM_MIRROR_PAGE(d->d_pages[i])) &
	    (MIR_S_FREE | MIR_S_PINNED)) != MIR_S_PINNED)
		d->d_errors++;
}

/* The device works on the last word of every step'th page of [first, last). */
static void
device_work(struct dev *d, u_long first, u_long last, u_long step)
{
	uint64_t v;

	KASSERT(mutex_owned(&d->d_lock));
	for (u_long i = first; i < last; i += step) {
		if (d->d_pages[i] == 0)
			continue;
		check_page(d, i);
		if ((d->d_pages[i] & UVM_MIRROR_WRITE) == 0)
			continue;
		v = d->d_va + ptoa(i);
		device_access(UVM_MIRROR_PAGE(d->d_pages[i]),
		    PAGE_SIZE - sizeof(v), &v, true);
	}
}

static void
dev_invalidate(void *arg, vaddr_t start, vaddr_t end, enum uvm_mirror_why why,
    u_long seq)
{
	struct dev * const d = arg;
	const u_long first = atop(start - d->d_va), last = atop(end - d->d_va);
	int t0;

	mutex_enter(&d->d_lock);
	KASSERT(start >= d->d_va);
	KASSERT(last <= d->d_npages);
	KASSERT(first < last);
	d->d_seq = seq;
	d->d_calls++;
	d->d_why = why;
	t0 = getticks();
	while (d->d_delay != 0 && getticks() - t0 < (int)mstohz(d->d_delay)) {
		device_work(d, first, MIN(last, first + 16), 1);
		(void)kpause("mirdev", false, 1, &d->d_lock);
	}
	for (u_long i = first; i < last; i++) {
		if (d->d_pages[i] == 0)
			continue;
		check_page(d, i);
		d->d_pages[i] = 0;
		d->d_valid--;
	}
	mutex_exit(&d->d_lock);
}

static const struct uvm_mirror_ops dev_ops = {
	.umo_invalidate = dev_invalidate,
};

/* Get [first, first + n) for the device. */
static int
dev_fault(struct dev *d, u_long first, u_long n)
{
	uintptr_t *slots;
	u_long seq, i;
	int error;

	if (!uvmspace_tryaddref(d->d_vm))
		return ESRCH;
	slots = kmem_alloc(n * sizeof(*slots), KM_SLEEP);
	for (;;) {
		seq = uvm_mirror_read_begin(d->d_mirror);
		error = uvm_mirror_getpages(d->d_mirror, d->d_va + ptoa(first),
		    n, d->d_flags, seq, slots);
		if (error == EBUSY)
			continue;
		if (error != 0)
			break;
		mutex_enter(&d->d_lock);
		if (d->d_seq != seq) {
			mutex_exit(&d->d_lock);
			continue;
		}
		for (i = 0; i < n; i++) {
			if (d->d_pages[first + i] == 0)
				d->d_valid++;
			else if (UVM_MIRROR_PAGE(d->d_pages[first + i]) !=
			    UVM_MIRROR_PAGE(slots[i]))
				d->d_errors++;
			d->d_pages[first + i] = slots[i];
			d->d_last[first + i] =
			    VM_PAGE_TO_PHYS(UVM_MIRROR_PAGE(slots[i]));
			check_page(d, first + i);
		}
		mutex_exit(&d->d_lock);
		break;
	}
	kmem_free(slots, n * sizeof(*slots));
	uvmspace_free(d->d_vm);
	return error;
}

static void
dev_thread(void *arg)
{
	struct dev * const d = arg;
	u_long step;
	bool all;

	mutex_enter(&d->d_lock);
	while (!d->d_stop) {
		all = d->d_valid == d->d_npages;
		if (all) {
			/* 64 pages or so, others each time. */
			step = d->d_npages / 64 + 1;
			device_work(d, d->d_rounds % step, d->d_npages, step);
			d->d_rounds++;
		}
		mutex_exit(&d->d_lock);
		if (!all)
			(void)dev_fault(d, 0, d->d_npages);
		kpause("mirrun", false, 1, NULL);
		mutex_enter(&d->d_lock);
	}
	mutex_exit(&d->d_lock);
	kthread_exit(0);
}

static void
dev_unsub(struct dev *d)
{
	lwp_t *l;

	mutex_enter(&d->d_lock);
	d->d_stop = true;
	l = d->d_thread;
	d->d_thread = NULL;
	mutex_exit(&d->d_lock);
	if (l != NULL)
		(void)kthread_join(l);
	if (d->d_subscribed) {
		uvm_mirror_remove(d->d_mirror);
		d->d_subscribed = false;
	}
}

static void
dev_close(struct dev *d)
{

	dev_unsub(d);
	mutex_enter(&d->d_lock);
	device_work(d, 0, d->d_npages, 1);
	if (d->d_errors != 0)
		printf("%s: %u errors\n", __func__, d->d_errors);
	mutex_exit(&d->d_lock);
	uvm_mirror_rele(d->d_mirror);
	uvmspace_drop(d->d_vm);
	kmem_free(d->d_pages, d->d_npages * sizeof(*d->d_pages));
	kmem_free(d->d_last, d->d_npages * sizeof(*d->d_last));
	mutex_destroy(&d->d_lock);
	kmem_free(d, sizeof(*d));
}

static int
dev_open(struct mir_req *mr, struct dev **dp)
{
	struct dev *d;
	int error;

	if ((mr->mr_va & PAGE_MASK) != 0 || (mr->mr_len & PAGE_MASK) != 0 ||
	    mr->mr_len == 0 || mr->mr_len > (uint64_t)4 << 30 ||
	    mr->mr_flags < 1 || mr->mr_flags > 3)
		return EINVAL;
	d = kmem_zalloc(sizeof(*d), KM_SLEEP);
	mutex_init(&d->d_lock, MUTEX_DEFAULT, IPL_NONE);
	d->d_vm = curproc->p_vmspace;
	uvmspace_hold(d->d_vm);
	d->d_flags = mr->mr_flags;
	d->d_va = mr->mr_va;
	d->d_npages = atop(mr->mr_len);
	d->d_pages = kmem_zalloc(d->d_npages * sizeof(*d->d_pages), KM_SLEEP);
	d->d_last = kmem_zalloc(d->d_npages * sizeof(*d->d_last), KM_SLEEP);
	error = uvm_mirror_create(d->d_vm, d->d_va, mr->mr_len, &dev_ops, d,
	    &d->d_mirror, &d->d_seq);
	if (error != 0) {
		uvmspace_drop(d->d_vm);
		kmem_free(d->d_pages, d->d_npages * sizeof(*d->d_pages));
		kmem_free(d->d_last, d->d_npages * sizeof(*d->d_last));
		mutex_destroy(&d->d_lock);
		kmem_free(d, sizeof(*d));
		return error;
	}
	d->d_subscribed = true;
	/* What the device has stays until it is idle. */
	uvm_mirror_hold(d->d_mirror);
	*dp = d;
	return 0;
}

/* Take a device out of the table, once nobody else is at it. */
static struct dev *
devs_take(int id)
{
	struct dev *d;

	KASSERT(mutex_owned(&devs_lock));
	d = devs[id];
	devs[id] = NULL;
	while (devs_busy[id] != 0)
		cv_wait(&devs_cv, &devs_lock);
	return d;
}

static void
exit_hook(struct proc *p, void *arg)
{
	struct dev *d;

	mutex_enter(&devs_lock);
	for (int id = 0; id < NDEVS; id++) {
		if (devs_owner[id] != p->p_pid || devs[id] == NULL)
			continue;
		d = devs_take(id);
		mutex_exit(&devs_lock);
		dev_close(d);
		mutex_enter(&devs_lock);
		devs_taken[id] = false;
	}
	mutex_exit(&devs_lock);
}

static int
do_open(struct mir_req *mr)
{
	struct dev *d = NULL;
	int id, error;

	mutex_enter(&devs_lock);
	for (id = 0; id < NDEVS && devs_taken[id]; id++)
		continue;
	if (id == NDEVS) {
		mutex_exit(&devs_lock);
		return EMFILE;
	}
	devs_taken[id] = true;
	mutex_exit(&devs_lock);
	error = dev_open(mr, &d);
	mutex_enter(&devs_lock);
	if (error != 0) {
		devs_taken[id] = false;
	} else {
		devs[id] = d;
		devs_owner[id] = curproc->p_pid;
		mr->mr_id = id;
	}
	mutex_exit(&devs_lock);
	return error;
}

static int
do_page(struct mir_req *mr)
{
	struct vm_page *pg;

	pg = PHYS_TO_VM_PAGE(mr->mr_pa);
	if (pg == NULL)
		return EINVAL;
	mr->mr_state = page_state(pg);
	return 0;
}

static int
dev_op(struct dev *d, struct mir_req *mr)
{
	const u_long i = atop(mr->mr_off);
	int error = 0;

	if (i >= d->d_npages)
		return EINVAL;
	switch (mr->mr_op) {
	case MIR_FAULT:
		if (mr->mr_len == 0 || (mr->mr_len & PAGE_MASK) != 0 ||
		    atop(mr->mr_len) > d->d_npages - i || !d->d_subscribed)
			return EINVAL;
		return dev_fault(d, i, atop(mr->mr_len));
	case MIR_READ:
	case MIR_WRITE:
		if ((mr->mr_off & 7) != 0)
			return EINVAL;
		mutex_enter(&d->d_lock);
		if (d->d_pages[i] == 0 || (mr->mr_op == MIR_WRITE &&
		    (d->d_pages[i] & UVM_MIRROR_WRITE) == 0)) {
			error = EFAULT;
		} else {
			check_page(d, i);
			device_access(UVM_MIRROR_PAGE(d->d_pages[i]),
			    mr->mr_off & PAGE_MASK, &mr->mr_value,
			    mr->mr_op == MIR_WRITE);
		}
		mutex_exit(&d->d_lock);
		return error;
	case MIR_INFO:
		mutex_enter(&d->d_lock);
		mr->mr_count = d->d_valid;
		mr->mr_calls = d->d_calls;
		mr->mr_why = d->d_why;
		mr->mr_errors = d->d_errors;
		mr->mr_pa = d->d_last[i];
		mr->mr_value = d->d_rounds;
		mutex_exit(&d->d_lock);
		return 0;
	case MIR_DELAY:
		d->d_delay = MIN(mr->mr_count, 5000);
		return 0;
	case MIR_RUN:
		if (d->d_thread != NULL || !d->d_subscribed)
			return EBUSY;
		return kthread_create(PRI_NONE, KTHREAD_MPSAFE |
		    KTHREAD_MUSTJOIN, NULL, dev_thread, d, &d->d_thread,
		    "mirrordev");
	case MIR_UNSUB:
		dev_unsub(d);
		return 0;
	default:
		return EINVAL;
	}
}

static int
do_op(struct mir_req *mr)
{
	const int id = mr->mr_id;
	struct dev *d;
	int error;

	if (mr->mr_op == MIR_OPEN)
		return do_open(mr);
	if (mr->mr_op == MIR_PAGE)
		return do_page(mr);
	if (id < 0 || id >= NDEVS)
		return EBADF;
	mutex_enter(&devs_lock);
	if (devs[id] == NULL) {
		mutex_exit(&devs_lock);
		return EBADF;
	}
	if (mr->mr_op == MIR_KEEP) {
		devs_owner[id] = 0;
		mutex_exit(&devs_lock);
		return 0;
	}
	if (mr->mr_op == MIR_CLOSE) {
		d = devs_take(id);
		mutex_exit(&devs_lock);
		error = d->d_errors != 0 ? EIO : 0;
		dev_close(d);
		mutex_enter(&devs_lock);
		devs_taken[id] = false;
		mutex_exit(&devs_lock);
		return error;
	}
	d = devs[id];
	devs_busy[id]++;
	mutex_exit(&devs_lock);
	error = dev_op(d, mr);
	mutex_enter(&devs_lock);
	if (--devs_busy[id] == 0)
		cv_broadcast(&devs_cv);
	mutex_exit(&devs_lock);
	return error;
}

static int
sysctl_op(SYSCTLFN_ARGS)
{
	struct mir_req mr;
	int error;

	if (newp == NULL || newlen != sizeof(mr) ||
	    oldp == NULL || *oldlenp != sizeof(mr))
		return EINVAL;
	error = sysctl_copyin(l, newp, &mr, sizeof(mr));
	if (error != 0)
		return error;
	if (!tester_begin())
		return ENXIO;
	mr.mr_error = do_op(&mr);
	tester_end();
	return sysctl_copyout(l, &mr, oldp, sizeof(mr));
}

static struct sysctllog *clog;
static void *hook;

MODULE(MODULE_CLASS_MISC, uvm_mirror_tester, NULL);

static int
uvm_mirror_tester_modcmd(modcmd_t cmd, void *arg)
{
	const struct sysctlnode *rnode;
	struct dev *d;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&devs_lock, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&devs_cv, "mirdevs");
		hook = exithook_establish(exit_hook, NULL);
		error = hook == NULL ? ENOMEM : 0;
		if (error == 0)
			error = sysctl_createv(&clog, 0, NULL, &rnode,
			    CTLFLAG_PERMANENT, CTLTYPE_NODE, "uvm_mirror_test",
			    SYSCTL_DESCR("Mirrors of user memory test"),
			    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_STRUCT, "op",
			    SYSCTL_DESCR("Do what the structure says"),
			    sysctl_op, 0, NULL, sizeof(struct mir_req),
			    CTL_CREATE, CTL_EOL);
		if (error != 0) {
			sysctl_teardown(&clog);
			if (hook != NULL)
				exithook_disestablish(hook);
			cv_destroy(&devs_cv);
			mutex_destroy(&devs_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		exithook_disestablish(hook);
		for (int id = 0; id < NDEVS; id++) {
			mutex_enter(&devs_lock);
			d = devs[id] != NULL ? devs_take(id) : NULL;
			mutex_exit(&devs_lock);
			if (d != NULL)
				dev_close(d);
		}
		sysctl_teardown(&clog);
		cv_destroy(&devs_cv);
		mutex_destroy(&devs_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
