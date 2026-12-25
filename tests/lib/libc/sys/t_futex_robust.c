/* $NetBSD: t_futex_robust.c,v 1.2 2020/05/01 01:44:30 thorpej Exp $ */

/*-
 * Copyright (c) 2019 The NetBSD Foundation, Inc.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__COPYRIGHT("@(#) Copyright (c) 2019\
 The NetBSD Foundation, inc. All rights reserved.");
__RCSID("$NetBSD: t_futex_robust.c,v 1.2 2020/05/01 01:44:30 thorpej Exp $");

#include <sys/mman.h>
#include <errno.h>
#include <lwp.h>
#include <sched.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <atf-c.h>

#include <libc/include/futex_private.h>

#define	STACK_SIZE	65536
#define	NLOCKS		16

struct futex_lock_pos {
	struct futex_robust_list	list;
	int				fword;
};
struct futex_lock_pos pos_locks[NLOCKS];

struct futex_lock_neg {
	int				fword;
	struct futex_robust_list	list;
};
struct futex_lock_neg neg_locks[NLOCKS];

struct lwp_data {
	ucontext_t	context;
	void		*stack_base;
	lwpid_t		lwpid;
	lwpid_t		threadid;
	struct futex_robust_list_head rhead;

	/* Results to be asserted by main thread. */
	bool		set_robust_list_failed;
};

struct lwp_data lwp_data;

static void
setup_lwp_context(void (*func)(void *))
{

	memset(&lwp_data, 0, sizeof(lwp_data));
	lwp_data.stack_base = mmap(NULL, STACK_SIZE,
	    PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_STACK | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE(lwp_data.stack_base != MAP_FAILED);
	_lwp_makecontext(&lwp_data.context, func,
	    &lwp_data, NULL, lwp_data.stack_base, STACK_SIZE);
	lwp_data.threadid = 0;
}

static void
do_cleanup(void)
{
	if (lwp_data.stack_base != NULL &&
	    lwp_data.stack_base != MAP_FAILED) {
		(void) munmap(lwp_data.stack_base, STACK_SIZE);
	}
	memset(&lwp_data, 0, sizeof(lwp_data));
	memset(pos_locks, 0, sizeof(pos_locks));
	memset(neg_locks, 0, sizeof(neg_locks));
}

static void
test_pos_robust_list(void *arg)
{
	struct lwp_data *d = arg;
	int i;

	d->rhead.list.next = &d->rhead.list;
	d->rhead.futex_offset = offsetof(struct futex_lock_pos, fword) -
	    offsetof(struct futex_lock_pos, list);
	d->rhead.pending_list = NULL;

	if (__futex_set_robust_list(&d->rhead, sizeof(d->rhead)) != 0) {
		d->set_robust_list_failed = true;
		_lwp_exit();
	}

	memset(pos_locks, 0, sizeof(pos_locks));

	d->threadid = _lwp_self();

	for (i = 0; i < NLOCKS-1; i++) {
		pos_locks[i].fword = _lwp_self();
		pos_locks[i].list.next = d->rhead.list.next;
		d->rhead.list.next = &pos_locks[i].list;
	}

	pos_locks[i].fword = _lwp_self();
	d->rhead.pending_list = &pos_locks[i].list;

	_lwp_exit();
}

static void
test_neg_robust_list(void *arg)
{
	struct lwp_data *d = arg;
	int i;

	d->rhead.list.next = &d->rhead.list;
	d->rhead.futex_offset = offsetof(struct futex_lock_neg, fword) -
	    offsetof(struct futex_lock_neg, list);
	d->rhead.pending_list = NULL;

	if (__futex_set_robust_list(&d->rhead, sizeof(d->rhead)) != 0) {
		d->set_robust_list_failed = true;
		_lwp_exit();
	}

	memset(neg_locks, 0, sizeof(neg_locks));

	d->threadid = _lwp_self();

	for (i = 0; i < NLOCKS-1; i++) {
		neg_locks[i].fword = _lwp_self();
		neg_locks[i].list.next = d->rhead.list.next;
		d->rhead.list.next = &neg_locks[i].list;
	}

	neg_locks[i].fword = _lwp_self();
	d->rhead.pending_list = &neg_locks[i].list;

	_lwp_exit();
}

static void
test_unmapped_robust_list(void *arg)
{
	struct lwp_data *d = arg;

	d->rhead.list.next = &d->rhead.list;
	d->rhead.futex_offset = offsetof(struct futex_lock_pos, fword) -
	    offsetof(struct futex_lock_pos, list);
	d->rhead.pending_list = NULL;

	if (__futex_set_robust_list((void *)sizeof(d->rhead),
				    sizeof(d->rhead)) != 0) {
		d->set_robust_list_failed = true;
		_lwp_exit();
	}

	memset(pos_locks, 0, sizeof(pos_locks));

	d->threadid = _lwp_self();

	_lwp_exit();
}

static void
test_evil_circular_robust_list(void *arg)
{
	struct lwp_data *d = arg;
	int i;

	d->rhead.list.next = &d->rhead.list;
	d->rhead.futex_offset = offsetof(struct futex_lock_pos, fword) -
	    offsetof(struct futex_lock_pos, list);
	d->rhead.pending_list = NULL;

	if (__futex_set_robust_list(&d->rhead, sizeof(d->rhead)) != 0) {
		d->set_robust_list_failed = true;
		_lwp_exit();
	}

	memset(pos_locks, 0, sizeof(pos_locks));

	d->threadid = _lwp_self();

	for (i = 0; i < NLOCKS; i++) {
		pos_locks[i].fword = _lwp_self();
		pos_locks[i].list.next = d->rhead.list.next;
		d->rhead.list.next = &pos_locks[i].list;
	}

	/* Make a loop. */
	pos_locks[0].list.next = pos_locks[NLOCKS-1].list.next;

	_lwp_exit();
}

static void
test_bad_pending_robust_list(void *arg)
{
	struct lwp_data *d = arg;
	int i;

	d->rhead.list.next = &d->rhead.list;
	d->rhead.futex_offset = offsetof(struct futex_lock_pos, fword) -
	    offsetof(struct futex_lock_pos, list);
	d->rhead.pending_list = NULL;

	if (__futex_set_robust_list(&d->rhead, sizeof(d->rhead)) != 0) {
		d->set_robust_list_failed = true;
		_lwp_exit();
	}

	memset(pos_locks, 0, sizeof(pos_locks));

	d->threadid = _lwp_self();

	for (i = 0; i < NLOCKS; i++) {
		pos_locks[i].fword = _lwp_self();
		pos_locks[i].list.next = d->rhead.list.next;
		d->rhead.list.next = &pos_locks[i].list;
	}

	d->rhead.pending_list = (void *)sizeof(d->rhead);

	_lwp_exit();
}

ATF_TC_WITH_CLEANUP(futex_robust_positive);
ATF_TC_HEAD(futex_robust_positive, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "checks futex robust list with positive futex word offset");
}

ATF_TC_BODY(futex_robust_positive, tc)
{
	int i;

	setup_lwp_context(test_pos_robust_list);

	ATF_REQUIRE(_lwp_create(&lwp_data.context, 0, &lwp_data.lwpid) == 0);
	ATF_REQUIRE(_lwp_wait(lwp_data.lwpid, NULL) == 0);

	ATF_REQUIRE(lwp_data.set_robust_list_failed == false);

	for (i = 0; i < NLOCKS; i++) {
		ATF_REQUIRE((pos_locks[i].fword & FUTEX_TID_MASK) ==
		    lwp_data.threadid);
		ATF_REQUIRE((pos_locks[i].fword & FUTEX_OWNER_DIED) != 0);
	}
}

ATF_TC_CLEANUP(futex_robust_positive, tc)
{
	do_cleanup();
}

ATF_TC_WITH_CLEANUP(futex_robust_negative);
ATF_TC_HEAD(futex_robust_negative, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "checks futex robust list with negative futex word offset");
}

ATF_TC_BODY(futex_robust_negative, tc)
{
	int i;

	setup_lwp_context(test_neg_robust_list);

	ATF_REQUIRE(_lwp_create(&lwp_data.context, 0, &lwp_data.lwpid) == 0);
	ATF_REQUIRE(_lwp_wait(lwp_data.lwpid, NULL) == 0);

	ATF_REQUIRE(lwp_data.set_robust_list_failed == false);

	for (i = 0; i < NLOCKS; i++) {
		ATF_REQUIRE((neg_locks[i].fword & FUTEX_TID_MASK) ==
		    lwp_data.threadid);
		ATF_REQUIRE((neg_locks[i].fword & FUTEX_OWNER_DIED) != 0);
	}
}

ATF_TC_CLEANUP(futex_robust_negative, tc)
{
	do_cleanup();
}

ATF_TC_WITH_CLEANUP(futex_robust_unmapped);
ATF_TC_HEAD(futex_robust_unmapped, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "checks futex robust list with unmapped robust list pointer");
}

ATF_TC_BODY(futex_robust_unmapped, tc)
{

	setup_lwp_context(test_unmapped_robust_list);

	ATF_REQUIRE(_lwp_create(&lwp_data.context, 0, &lwp_data.lwpid) == 0);
	ATF_REQUIRE(_lwp_wait(lwp_data.lwpid, NULL) == 0);

	ATF_REQUIRE(lwp_data.set_robust_list_failed == false);

	/*
	 * No additional validation; just exercises a code path
	 * in the kernel.
	 */
}

ATF_TC_CLEANUP(futex_robust_unmapped, tc)
{
	do_cleanup();
}

ATF_TC_WITH_CLEANUP(futex_robust_evil_circular);
ATF_TC_HEAD(futex_robust_evil_circular, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "checks futex robust list processing faced with a deliberately "
	    "ciruclar list");
}

ATF_TC_BODY(futex_robust_evil_circular, tc)
{
	int i;

	setup_lwp_context(test_evil_circular_robust_list);

	ATF_REQUIRE(_lwp_create(&lwp_data.context, 0, &lwp_data.lwpid) == 0);
	ATF_REQUIRE(_lwp_wait(lwp_data.lwpid, NULL) == 0);

	ATF_REQUIRE(lwp_data.set_robust_list_failed == false);

	for (i = 0; i < NLOCKS; i++) {
		ATF_REQUIRE((pos_locks[i].fword & FUTEX_TID_MASK) ==
		    lwp_data.threadid);
		ATF_REQUIRE((pos_locks[i].fword & FUTEX_OWNER_DIED) != 0);
	}
}

ATF_TC_CLEANUP(futex_robust_evil_circular, tc)
{
	do_cleanup();
}

ATF_TC_WITH_CLEANUP(futex_robust_bad_pending);
ATF_TC_HEAD(futex_robust_bad_pending, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "checks futex robust list processing with a bad pending pointer");
}

ATF_TC_BODY(futex_robust_bad_pending, tc)
{
	int i;

	setup_lwp_context(test_bad_pending_robust_list);

	ATF_REQUIRE(_lwp_create(&lwp_data.context, 0, &lwp_data.lwpid) == 0);
	ATF_REQUIRE(_lwp_wait(lwp_data.lwpid, NULL) == 0);

	ATF_REQUIRE(lwp_data.set_robust_list_failed == false);

	for (i = 0; i < NLOCKS; i++) {
		ATF_REQUIRE((pos_locks[i].fword & FUTEX_TID_MASK) ==
		    lwp_data.threadid);
		ATF_REQUIRE((pos_locks[i].fword & FUTEX_OWNER_DIED) != 0);
	}
}

ATF_TC_CLEANUP(futex_robust_bad_pending, tc)
{
	do_cleanup();
}

/*
 * A dead thread's pending entry: the futex it was taking or giving up.
 * Waiters sleep on a shared word in a shared mapping (the robust list
 * names no private keys), a raw LWP registers a robust list whose
 * pending entry is that word and exits, and the waiters must wake.
 */
#define	NWAITERS	3

struct pending_test {
	struct futex_robust_list_head	rhead;
	struct futex_lock_pos		*lock;	/* in the shared mapping */
	int				sleepval;
	int				exitval;	/* word at exit */
	int				woken[NWAITERS];
	int				waited[NWAITERS];
	ucontext_t			wctx[NWAITERS];
	void				*wstack[NWAITERS];
	ucontext_t			dctx;
	void				*dstack;
};
static struct pending_test pt;

static void
pending_waiter(void *arg)
{
	const int i = (int)(intptr_t)arg;
	const struct timespec ts = { .tv_sec = 5, .tv_nsec = 0 };

	/* FUTEX_WAIT without FUTEX_PRIVATE_FLAG: a shared key. */
	pt.waited[i] = 1;
	if (__futex(&pt.lock->fword, FUTEX_WAIT, pt.sleepval, &ts,
	    NULL, 0, 0) == 0)
		pt.woken[i] = 1;
	_lwp_exit();
}

static void
pending_dier(void *arg)
{

	pt.rhead.list.next = &pt.rhead.list;
	pt.rhead.futex_offset = offsetof(struct futex_lock_pos, fword) -
	    offsetof(struct futex_lock_pos, list);
	pt.rhead.pending_list = &pt.lock->list;
	if (__futex_set_robust_list(&pt.rhead, sizeof(pt.rhead)) != 0)
		_lwp_exit();
	pt.lock->fword = pt.exitval;
	_lwp_exit();
}

static void *
lwp_stack(void)
{
	void *p = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_STACK | MAP_PRIVATE, -1, 0);

	ATF_REQUIRE(p != MAP_FAILED);
	return p;
}

/* Run nwaiters waiters on sleepval, then a thread dying with exitval. */
static int
run_pending(int nwaiters, int sleepval, int exitval)
{
	lwpid_t wl[NWAITERS], dl;
	int i, n;

	memset(&pt, 0, sizeof(pt));
	pt.lock = mmap(NULL, sizeof(*pt.lock), PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	ATF_REQUIRE(pt.lock != MAP_FAILED);
	pt.lock->fword = pt.sleepval = sleepval;
	pt.exitval = exitval;
	for (i = 0; i < nwaiters; i++) {
		pt.wstack[i] = lwp_stack();
		_lwp_makecontext(&pt.wctx[i], pending_waiter,
		    (void *)(intptr_t)i, NULL, pt.wstack[i], STACK_SIZE);
		ATF_REQUIRE(_lwp_create(&pt.wctx[i], 0, &wl[i]) == 0);
	}
	/* Let them get to sleep: a wake before the wait is lost. */
	for (i = 0; i < nwaiters; i++)
		while (!pt.waited[i])
			usleep(1000);
	usleep(200000);
	pt.dstack = lwp_stack();
	_lwp_makecontext(&pt.dctx, pending_dier, NULL, NULL, pt.dstack,
	    STACK_SIZE);
	ATF_REQUIRE(_lwp_create(&pt.dctx, 0, &dl) == 0);
	ATF_REQUIRE(_lwp_wait(dl, NULL) == 0);
	for (n = i = 0; i < nwaiters; i++) {
		ATF_REQUIRE(_lwp_wait(wl[i], NULL) == 0);
		n += pt.woken[i];
		munmap(pt.wstack[i], STACK_SIZE);
	}
	munmap(pt.dstack, STACK_SIZE);
	/* The kernel only wakes: the word is as the dead thread left it. */
	ATF_CHECK_EQ(pt.lock->fword, exitval);
	munmap(pt.lock, sizeof(*pt.lock));
	return n;
}

ATF_TC(futex_robust_pending_dead_owner);
ATF_TC_HEAD(futex_robust_pending_dead_owner, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a thread woken to take a dead owner's futex dies first: "
	    "the next waiter is woken");
}

ATF_TC_BODY(futex_robust_pending_dead_owner, tc)
{
	/* An owner ID no live LWP has, released for its death. */
	const int w = 0x0abcdef | FUTEX_OWNER_DIED | FUTEX_WAITERS;

	ATF_CHECK_EQ_MSG(run_pending(1, w, w), 1,
	    "the waiter was not woken");
}

ATF_TC(futex_robust_pending_new_owner);
ATF_TC_HEAD(futex_robust_pending_new_owner, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a thread dies after giving a futex up, before its wake, and "
	    "another has taken the futex meanwhile: a waiter is woken");
}

ATF_TC_BODY(futex_robust_pending_new_owner, tc)
{

	/*
	 * The waiter slept on the word of the dead thread; the new owner
	 * took it when it was 0 and so does not know of the waiter.
	 */
	ATF_CHECK_EQ_MSG(run_pending(1, 0x0abcdef | FUTEX_WAITERS, 0x0abcdee),
	    1, "the waiter was not woken");
}

ATF_TC(futex_robust_pending_notrecoverable);
ATF_TC_HEAD(futex_robust_pending_notrecoverable, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a thread dies after marking a robust mutex not recoverable, "
	    "before its wake: every waiter is woken");
}

ATF_TC_BODY(futex_robust_pending_notrecoverable, tc)
{

	/* The waiters slept on the owned word; unlock stored the mark. */
	ATF_CHECK_EQ_MSG(run_pending(NWAITERS, 0x0abcdef | FUTEX_WAITERS,
	    FUTEX_TID_NOTRECOVERABLE), NWAITERS,
	    "not every waiter was woken");
}

/*
 * The walk of a dead thread's robust list reads each link before it
 * releases the entry: from then on the entry belongs to the next owner,
 * which links it into its own list.  A thread spinning on the first
 * entry rewrites its link the moment the kernel marks it, as such an
 * owner would; the second entry must still be released.
 */
#define	WALK_ROUNDS	200

static struct {
	struct futex_robust_list_head	rhead;
	struct futex_lock_pos		lk[2];
	struct futex_robust_list_head	other;	/* the new owner's list */
	int				go, done;
	lwpid_t				dier;
} wk;

static void
walk_spinner(void *arg)
{

	while (!__atomic_load_n(&wk.done, __ATOMIC_ACQUIRE)) {
		if (!__atomic_load_n(&wk.go, __ATOMIC_ACQUIRE))
			continue;
		if ((__atomic_load_n(&wk.lk[0].fword, __ATOMIC_ACQUIRE) &
		    FUTEX_OWNER_DIED) != 0) {
			__atomic_store_n(&wk.lk[0].list.next, &wk.other.list,
			    __ATOMIC_RELEASE);
			__atomic_store_n(&wk.go, 0, __ATOMIC_RELEASE);
		}
	}
	_lwp_exit();
}

static void
walk_dier(void *arg)
{

	wk.rhead.list.next = &wk.rhead.list;
	wk.rhead.futex_offset = offsetof(struct futex_lock_pos, fword) -
	    offsetof(struct futex_lock_pos, list);
	wk.rhead.pending_list = NULL;
	if (__futex_set_robust_list(&wk.rhead, sizeof(wk.rhead)) != 0)
		_lwp_exit();
	wk.dier = _lwp_self();
	/*
	 * head -> lk[0] -> lk[1] -> head, both held.  lk[0] says it has
	 * waiters: the kernel's wake for it widens the window between its
	 * release and the read of its link.
	 */
	wk.lk[0].fword = _lwp_self() | FUTEX_WAITERS;
	wk.lk[1].fword = _lwp_self();
	wk.lk[1].list.next = &wk.rhead.list;
	wk.lk[0].list.next = &wk.lk[1].list;
	wk.rhead.list.next = &wk.lk[0].list;
	__atomic_store_n(&wk.go, 1, __ATOMIC_RELEASE);
	_lwp_exit();
}

ATF_TC(futex_robust_walk_rewrite);
ATF_TC_HEAD(futex_robust_walk_rewrite, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the robust list walk is not misled by a new owner relinking "
	    "an entry it has just released");
}

ATF_TC_BODY(futex_robust_walk_rewrite, tc)
{
	ucontext_t sctx, dctx;
	void *sstack, *dstack;
	lwpid_t sl, dl;
	int r, missed = 0;
	int ncpu = (int)sysconf(_SC_NPROCESSORS_ONLN);

	if (ncpu < 2)
		atf_tc_skip("needs two CPUs");
	memset(&wk, 0, sizeof(wk));
	/* The new owner's list: its own head, empty. */
	wk.other.list.next = &wk.other.list;
	sstack = lwp_stack();
	dstack = lwp_stack();
	_lwp_makecontext(&sctx, walk_spinner, NULL, NULL, sstack, STACK_SIZE);
	ATF_REQUIRE(_lwp_create(&sctx, 0, &sl) == 0);
	for (r = 0; r < WALK_ROUNDS; r++) {
		_lwp_makecontext(&dctx, walk_dier, NULL, NULL, dstack,
		    STACK_SIZE);
		ATF_REQUIRE(_lwp_create(&dctx, 0, &dl) == 0);
		ATF_REQUIRE(_lwp_wait(dl, NULL) == 0);
		ATF_REQUIRE_MSG((__atomic_load_n(&wk.lk[0].fword,
		    __ATOMIC_ACQUIRE) & FUTEX_OWNER_DIED) != 0,
		    "the first entry was left held in round %d", r);
		/*
		 * Let the spinner finish this round: a store of its that
		 * comes late would cut the list of the next one.
		 */
		while (__atomic_load_n(&wk.go, __ATOMIC_ACQUIRE))
			sched_yield();
		if ((wk.lk[1].fword & FUTEX_OWNER_DIED) == 0)
			missed++;
	}
	__atomic_store_n(&wk.done, 1, __ATOMIC_RELEASE);
	ATF_REQUIRE(_lwp_wait(sl, NULL) == 0);
	munmap(sstack, STACK_SIZE);
	munmap(dstack, STACK_SIZE);
	ATF_CHECK_EQ_MSG(missed, 0, "the second entry was left held in "
	    "%d of %d rounds", missed, WALK_ROUNDS);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, futex_robust_positive);
	ATF_TP_ADD_TC(tp, futex_robust_negative);
	ATF_TP_ADD_TC(tp, futex_robust_unmapped);
	ATF_TP_ADD_TC(tp, futex_robust_evil_circular);
	ATF_TP_ADD_TC(tp, futex_robust_bad_pending);
	ATF_TP_ADD_TC(tp, futex_robust_pending_dead_owner);
	ATF_TP_ADD_TC(tp, futex_robust_pending_new_owner);
	ATF_TP_ADD_TC(tp, futex_robust_pending_notrecoverable);
	ATF_TP_ADD_TC(tp, futex_robust_walk_rewrite);

	return atf_no_error();
}
