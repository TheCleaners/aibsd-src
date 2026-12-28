/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What t_uvm_pin and its module say to each other: one structure, written to
 * kern.uvm_pin_test.op and read back from it.
 */

#ifndef _TESTS_MODULES_UVM_PIN_TEST_H_
#define	_TESTS_MODULES_UVM_PIN_TEST_H_

#include <sys/types.h>

enum pin_op {
	PIN_PIN,	/* pin [va, va + len) of the caller: id */
	PIN_UNPIN,	/* unpin id */
	PIN_READ,	/* 8 bytes at off, as a device sees them: value */
	PIN_WRITE,	/* the same, write value */
	PIN_INFO,	/* the page at off: pa, state, pins, wirings */
	PIN_AGAIN,	/* pin the page at off count times more, until that
			   fails: count is how often it went, and undo it */
	PIN_CENSUS,	/* count the pages of id that have PIN_S_* state */
	PIN_LEND,	/* lend [va, va + len) of the caller to the kernel:
			   id, for all of the above but PIN_AGAIN */
	PIN_LOOK,	/* the caller's own [va, va + len), not pinned for it:
			   count of the pages that have PIN_S_* state; and
			   pa, value (the state), pins, wirings and loans of
			   the first */
	PIN_BUSY,	/* keep the anon's page at va busy for count ms */
	PIN_GIVE,	/* id is the parent's from now on: what a process has
			   goes when it exits */
	PIN_HOLD,	/* hold the caller's address space, only one at a time */
	PIN_HELD,	/* count: 1 if a reference to the one held can still
			   be had; value: how many mappings it has */
	PIN_DROP,	/* do not hold it any more */
	PIN_HOOK,	/* have a call at the end of the caller's address space,
			   which is held too; only one at a time */
	PIN_HOOKED,	/* count: how often it was called; value: how many
			   mappings there were then; pid of the caller in pa;
			   state: 1 while the call is still to come */
	PIN_UNHOOK,	/* take it back; count: 1 if it was still to come */
};

/* state */
#define	PIN_S_ANON	0x01	/* belongs to an anon */
#define	PIN_S_OBJECT	0x02	/* belongs to an object */
#define	PIN_S_FREE	0x04	/* is free! */
#define	PIN_S_QUEUED	0x08	/* the page daemon can take it! */
#define	PIN_S_CLEAN	0x10	/* not marked dirty */
#define	PIN_S_SWAP	0x20	/* its anon has a swap slot */
#define	PIN_S_LOANED	0x40	/* is on loan */
#define	PIN_S_BUSY	0x80	/* is busy */
/* only from PIN_LOOK */
#define	PIN_S_COW	0x100	/* shared until somebody writes */
#define	PIN_S_AWAY	0x200	/* there is none in memory */

struct pin_req {
	int32_t		pr_op;
	int32_t		pr_error;	/* out */
	int32_t		pr_id;
	int32_t		pr_flags;	/* 1 read, 2 write, as UVM_PIN_* */
	uint64_t	pr_va;
	uint64_t	pr_len;
	uint64_t	pr_off;
	uint64_t	pr_value;
	uint64_t	pr_pa;
	uint32_t	pr_state;
	uint32_t	pr_pins;
	uint32_t	pr_wired;
	uint32_t	pr_count;
	uint32_t	pr_loans;
	uint32_t	pr_pad;
	uint64_t	pr_npages;
};

#endif /* _TESTS_MODULES_UVM_PIN_TEST_H_ */
