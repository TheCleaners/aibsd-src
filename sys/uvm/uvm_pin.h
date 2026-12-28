/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _UVM_UVM_PIN_H_
#define	_UVM_UVM_PIN_H_

/*
 * Long-term pins of user memory: see uvm_pin(9).
 */

#ifdef _KERNEL

struct uidinfo;
struct uvm_pin;
struct vm_page;
struct vmspace;

/* What the holder does with the pages: either or both. */
#define	UVM_PIN_READ	0x1
#define	UVM_PIN_WRITE	0x2
/* Only for uvm_mirror.c, to uvm_pin_getpages(). */
#define	UVM_PIN_MIRROR	0x4

int	uvm_pin(struct vmspace *, vaddr_t, vsize_t, int, struct uvm_pin **);
void	uvm_unpin(struct uvm_pin *);
u_long	uvm_pin_npages(const struct uvm_pin *);
struct vm_page * const *
	uvm_pin_pages(const struct uvm_pin *);

/* For layers that keep their own account of the pages. */
int	uvm_pin_charge(u_long, struct uidinfo **);
void	uvm_pin_uncharge(struct uidinfo *, u_long);
int	uvm_pin_getpages(struct vmspace *, vaddr_t, u_long, int,
	    struct vm_page **, u_long *);
void	uvm_pin_putpages(struct vm_page * const *, u_long);

/* Pages that nobody owns any more but those who pinned them. */
extern u_long uvm_pin_orphaned;

#endif /* _KERNEL */

#endif /* _UVM_UVM_PIN_H_ */
