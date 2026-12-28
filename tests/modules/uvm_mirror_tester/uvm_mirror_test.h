/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What t_uvm_mirror and its module say to each other: one structure, written
 * to kern.uvm_mirror_test.op and read back from it.
 */

#ifndef _TESTS_MODULES_UVM_MIRROR_TEST_H_
#define	_TESTS_MODULES_UVM_MIRROR_TEST_H_

#include <sys/types.h>

enum mir_op {
	MIR_OPEN,	/* mirror [va, va + len) of the caller: id */
	MIR_FAULT,	/* give the device the pages [off, off + len) */
	MIR_READ,	/* 8 bytes at off, by the device: value.  EFAULT if
			   it does not have the page */
	MIR_WRITE,	/* the same, write value */
	MIR_INFO,	/* count: pages the device has; calls, why: calls back
			   and the reason of the last; errors: pages it had
			   that were free or not pinned; pa: of the one at off,
			   which is not checked to be there still */
	MIR_DELAY,	/* the device takes count ms to stop, and goes on
			   writing to its pages meanwhile */
	MIR_RUN,	/* a thread that works on the pages and gets them back
			   at once whenever it is called back; value: how
			   often it went over them, from MIR_INFO */
	MIR_UNSUB,	/* no calls any more, but the device goes on */
	MIR_KEEP,	/* id does not go when the caller exits */
	MIR_CLOSE,	/* the device is idle: all goes */
	MIR_PAGE,	/* state: MIR_S_* of the page at physical address pa */
};

#define	MIR_S_FREE	0x1	/* is free */
#define	MIR_S_PINNED	0x2
#define	MIR_S_OWNED	0x4	/* belongs to an anon or object */

struct mir_req {
	int32_t		mr_op;
	int32_t		mr_error;	/* out */
	int32_t		mr_id;
	int32_t		mr_flags;	/* 1 read, 2 write, as UVM_PIN_* */
	uint64_t	mr_va;
	uint64_t	mr_len;
	uint64_t	mr_off;
	uint64_t	mr_value;
	uint64_t	mr_pa;
	uint32_t	mr_count;
	uint32_t	mr_calls;
	uint32_t	mr_why;
	uint32_t	mr_errors;
	uint32_t	mr_state;
	uint32_t	mr_pad;
};

#endif /* _TESTS_MODULES_UVM_MIRROR_TEST_H_ */
