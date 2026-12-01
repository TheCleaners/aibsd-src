/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Reclaim hooks (see uvm_reclaim.h).
 *
 * The page daemon wakes its pool drain thread when free memory runs
 * short; after the buffer cache and before the pools, that thread calls
 * uvm_reclaim_run(deficit).  Each registered hook is asked for its
 * share of the deficit, in proportion to the pages it reports it could
 * free.  Hooks run in thread context and may sleep, but must not wait
 * for memory, nor add or remove hooks.  Removing a hook waits until no
 * hook is running, so its owner may free what the hook uses afterwards.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/once.h>
#include <sys/rwlock.h>
#include <sys/systm.h>

#include <uvm/uvm_reclaim.h>

static krwlock_t uvm_reclaim_lock;	/* readers: running; writer: list */
static TAILQ_HEAD(, uvm_reclaim_hook) uvm_reclaim_hooks =
    TAILQ_HEAD_INITIALIZER(uvm_reclaim_hooks);
static ONCE_DECL(uvm_reclaim_once);

static int
uvm_reclaim_init(void)
{

	rw_init(&uvm_reclaim_lock);
	return 0;
}

void
uvm_reclaim_hook_add(struct uvm_reclaim_hook *h)
{

	KASSERT(h->urh_count != NULL && h->urh_reclaim != NULL);
	RUN_ONCE(&uvm_reclaim_once, uvm_reclaim_init);
	rw_enter(&uvm_reclaim_lock, RW_WRITER);
	TAILQ_INSERT_TAIL(&uvm_reclaim_hooks, h, urh_entry);
	rw_exit(&uvm_reclaim_lock);
}

/* Waits for hooks that are running to return.  */
void
uvm_reclaim_hook_remove(struct uvm_reclaim_hook *h)
{

	rw_enter(&uvm_reclaim_lock, RW_WRITER);
	TAILQ_REMOVE(&uvm_reclaim_hooks, h, urh_entry);
	rw_exit(&uvm_reclaim_lock);
}

/* Wait until no hook that started before is still running.  */
void
uvm_reclaim_barrier(void)
{

	RUN_ONCE(&uvm_reclaim_once, uvm_reclaim_init);
	rw_enter(&uvm_reclaim_lock, RW_WRITER);
	rw_exit(&uvm_reclaim_lock);
}

/*
 * uvm_reclaim_run(target)
 *
 *	Ask the hooks to free about target pages in all, each in
 *	proportion to what it could free (at least one page from any that
 *	has some).  Returns the pages freed.
 */
size_t
uvm_reclaim_run(size_t target)
{
	struct uvm_reclaim_hook *h;
	size_t total = 0, freed = 0, n, share;

	if (target == 0)
		return 0;
	RUN_ONCE(&uvm_reclaim_once, uvm_reclaim_init);
	rw_enter(&uvm_reclaim_lock, RW_READER);
	TAILQ_FOREACH(h, &uvm_reclaim_hooks, urh_entry)
		total += (*h->urh_count)(h->urh_arg);
	if (total != 0) {
		TAILQ_FOREACH(h, &uvm_reclaim_hooks, urh_entry) {
			if (freed >= target)
				break;
			n = (*h->urh_count)(h->urh_arg);
			if (n == 0)
				continue;
			/* n/total of target, without overflowing.  */
			share = (size_t)(((uint64_t)target * n + total - 1) /
			    total);
			share = MAX(1, MIN(share, target - freed));
			freed += (*h->urh_reclaim)(h->urh_arg, share);
		}
	}
	rw_exit(&uvm_reclaim_lock);
	return freed;
}
