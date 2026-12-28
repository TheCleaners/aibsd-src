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
 * Tests of the drm2 Linux tasks (`current', task_struct, struct pid,
 * kthreads).  The tests run inside the rump kernel
 * (liblinux/linux_sched_test.c); this program calls them and reports.
 */

#include <sys/cdefs.h>

#include <stdlib.h>

#include <atf-c.h>

#include <rump/rump.h>

#include "liblinux/drm_linux_tests.h"

static void
run(const char *(*test)(void))
{
	const char *msg;

	/*
	 * The tests start threads; a rump kernel has 2 virtual CPUs by
	 * default and does not preempt.  Virtual CPUs are only scheduling
	 * slots, so more than the host has is fine.
	 */
	setenv("RUMP_NCPU", "8", 0);
	rump_init();
	rump_schedule();
	msg = (*test)();
	rump_unschedule();
	ATF_REQUIRE_MSG(msg == NULL, "%s", msg);
}

#define	TC(name, descr)							      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(rumpns_drm_linux_test_##name);			      \
	}

TC(task_current, "current describes the calling thread; task_tgid and "
    "pid_task round-trip")
TC(task_kthread, "kthreads get their own task, named after the thread; "
    "a placeholder in atomic context; kthread_run/kthread_stop")
TC(task_sleep, "set_current_state/schedule_timeout/wake_up_process: early "
    "wakeup, timeout, and two threads handing a token back and forth "
    "without lost wakeups")
TC(task_exit_pending, "a thread of an exiting process sees a fatal signal")
TC(task_wait_active, "waitqueue_active is true exactly while somebody "
    "waits")
TC(task_wait_walk, "wait_event sleepers woken by a walk of the queue's "
    "entries, without wake_up: none lost, none left on the queue")
TC(task_kthread_create, "kthread_create: the function runs after "
    "wake_up_process only, and never if kthread_stop comes first")
TC(task_completion, "completion_done, completions on the stack")
TC(task_bit_lock, "wait_on_bit_lock, wake_up_bit: one holder at a time, "
    "nobody left asleep")
TC(task_rwsem, "down_write_trylock against readers and writers, held and "
    "waiting; rwsem_is_locked")
TC(task_mmu_notifier, "mmu_notifier_get finds or makes a notifier, the "
    "last put frees it, release is called at the end of the address space")
TC(task_mmu_notifier_race, "the last put against the end of the address "
    "space: freed once, nothing after mmu_notifier_synchronize")
TC(task_pid, "a pid outlives its process: pid_task answers NULL after "
    "exit, the pid stays valid until the last put_pid")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, task_current);
	ATF_TP_ADD_TC(tp, task_kthread);
	ATF_TP_ADD_TC(tp, task_pid);
	ATF_TP_ADD_TC(tp, task_sleep);
	ATF_TP_ADD_TC(tp, task_exit_pending);
	ATF_TP_ADD_TC(tp, task_wait_active);
	ATF_TP_ADD_TC(tp, task_wait_walk);
	ATF_TP_ADD_TC(tp, task_kthread_create);
	ATF_TP_ADD_TC(tp, task_completion);
	ATF_TP_ADD_TC(tp, task_bit_lock);
	ATF_TP_ADD_TC(tp, task_rwsem);
	ATF_TP_ADD_TC(tp, task_mmu_notifier);
	ATF_TP_ADD_TC(tp, task_mmu_notifier_race);

	return atf_no_error();
}
