/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _UVM_UVM_PGSTORE_H_
#define	_UVM_UVM_PGSTORE_H_

/*
 * The free pages of a bucket (struct pgflbucket), kept as blocks of 2^order
 * pages that are contiguous and aligned to their size.
 */

void	uvm_pgstore_init(struct pgflbucket *);
void	uvm_pgstore_add(struct pgflbucket *, struct vm_page *, u_int);
void	uvm_pgstore_forget(struct pgflbucket *);
struct vm_page *
	uvm_pgstore_get(struct pgflbucket *, u_int);
struct vm_page *
	uvm_pgstore_get_color(struct pgflbucket *, u_int, u_int);
u_int	uvm_pgstore_get_pages(struct pgflbucket *, struct vm_page **, u_int);
struct vm_page *
	uvm_pgstore_lookup(struct pgflbucket *, struct vm_page *, u_int *);
void	uvm_pgstore_take(struct pgflbucket *, struct vm_page *);

#endif /* _UVM_UVM_PGSTORE_H_ */
