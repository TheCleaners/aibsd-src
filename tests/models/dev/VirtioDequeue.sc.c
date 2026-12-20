/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * virtio_dequeue (sys/dev/pci/virtio.c) run by two CPUs at once on one
 * queue: a driver polling for its request (ld_virtio's dump and
 * shutdown paths) and the interrupt handler.  The device has put one
 * completion on the used ring.  Each caller tests whether the device's
 * index is ahead of the driver's, and if so claims the next entry by
 * advancing the driver's index under vq_uring_lock.
 *
 * Checked with CBMC under sequential consistency (the question is the
 * order of the two CPUs' turns, not store buffering): the one completion is claimed once, and no caller
 * claims an entry the device has not written.  This holds when the
 * test and the claim are made under the lock together.  With the test
 * before the lock (-DNO_TEST_UNDER_LOCK), both callers can see the one
 * completion, and the second claims an entry the device has not
 * written yet: a stale slot number handed to the driver as a finished
 * request.
 *
 * The lock is a flag taken in an atomic test-and-set, the used ring is
 * its two indices; the slot an entry names is not modelled.
 *
 * Variant NO_TEST_UNDER_LOCK breaks: claimed_once
 */

unsigned short device_idx = 1;	/* vq->vq_used->idx: one completion */
unsigned short driver_idx;	/* vq->vq_used_idx */
int claims;			/* entries claimed */
_Bool claimed_unwritten;	/* an entry past the device's index */
_Bool done1, done2;

_Bool vq_uring_lock;

static void
mutex_enter(void)
{

	__CPROVER_atomic_begin();
	__CPROVER_assume(!vq_uring_lock);
	vq_uring_lock = 1;
	__CPROVER_atomic_end();
}

static void
mutex_exit(void)
{

	vq_uring_lock = 0;
}

static void
dequeue(_Bool *done)
{
	unsigned short usedidx;

#ifndef NO_TEST_UNDER_LOCK
	mutex_enter();
	if (driver_idx == device_idx) {
		mutex_exit();
		*done = 1;
		return;			/* ENOENT */
	}
#else
	if (driver_idx == device_idx) {
		*done = 1;
		return;			/* ENOENT */
	}
	mutex_enter();
#endif
	usedidx = driver_idx++;
	mutex_exit();
	if ((unsigned short)(usedidx - device_idx) < 0x8000)
		claimed_unwritten = 1;
	__CPROVER_atomic_begin();
	claims++;
	__CPROVER_atomic_end();
	*done = 1;
}

int
main(void)
{

__CPROVER_ASYNC_1:
	dequeue(&done1);
	dequeue(&done2);
	__CPROVER_assume(done1 && done2);
	__CPROVER_assert(claims == 1 && !claimed_unwritten, "claimed_once");
	return 0;
}
