/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The page that the kernel shares with every process (sys/kuserpage.h).
 * Here it is made and mapped; kern_tc.c and kern_entropy.c write to it.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/entropy.h>
#include <sys/exec.h>
#include <sys/kuserpage.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <sys/timetc.h>

#include <uvm/uvm_extern.h>

__CTASSERT(sizeof(struct kuserpage) <= MIN_PAGE_SIZE);
/* The same for 32-bit and 64-bit programs, whatever aligns uint64_t. */
__CTASSERT(offsetof(struct kuserpage, kup_clock) == 64);
__CTASSERT(offsetof(struct kup_clock, kc_mask) == 8);
__CTASSERT(sizeof(struct kup_clock) == 72);

static struct uvm_object *kuserpage_object __read_mostly;

/*
 * Make the page.  Before the first exec; without it programs make system
 * calls.
 */
void
kuserpage_init(void)
{
	struct kuserpage *kup;
	struct uvm_object *uobj;
	vaddr_t va;
	int error;

	uobj = uao_create(PAGE_SIZE, 0);
	va = vm_map_min(kernel_map);
	error = uvm_map(kernel_map, &va, PAGE_SIZE, uobj, 0, 0,
	    UVM_MAPFLAG(UVM_PROT_RW, UVM_PROT_RW, UVM_INH_SHARE,
	    UVM_ADV_RANDOM, 0));
	if (error) {
		uao_detach(uobj);
		goto fail;
	}
	/* It is written with spin locks held. */
	error = uvm_map_pageable(kernel_map, va, va + PAGE_SIZE, false, 0);
	if (error) {
		/* This drops the reference, too. */
		uvm_unmap(kernel_map, va, va + PAGE_SIZE);
		goto fail;
	}

	kup = (struct kuserpage *)va;
	memset(kup, 0, PAGE_SIZE);
	kup->kup_version = KUP_VERSION;
	kup->kup_entropy_epoch = (uint32_t)-1;
	kuserpage_object = uobj;
	atomic_store_release(&kuserpage, kup);

	/* Now what is in it. */
	entropy_epoch_publish();
	tc_windup_now();
	return;

fail:	aprint_error("no page shared with programs, error %d\n", error);
}

/*
 * Map it into a process that executes a program; 0 in *vap if there is
 * none.
 */
int
kuserpage_map(struct proc *p, const struct emul *emul, vaddr_t *vap)
{
	struct vmspace *vm = p->p_vmspace;
	vaddr_t va;
	int error;

	*vap = 0;
	if (kuserpage_object == NULL)
		return 0;

	/* Just a hint.  p_emul is that of the program before still. */
	va = emul->e_vm_default_addr(p, (vaddr_t)vm->vm_daddr, PAGE_SIZE,
	    vm->vm_map.flags & VM_MAP_TOPDOWN);
	uao_reference(kuserpage_object);
	error = uvm_map(&vm->vm_map, &va, PAGE_SIZE, kuserpage_object, 0, 0,
	    UVM_MAPFLAG(UVM_PROT_R, UVM_PROT_R, UVM_INH_SHARE,
	    UVM_ADV_RANDOM, 0));
	if (error) {
		uao_detach(kuserpage_object);
		return error;
	}
	*vap = va;
	return 0;
}
