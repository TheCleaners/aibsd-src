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

#include <sys/types.h>

#include <stdlib.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"

/* The kernel side panics when a test fails. */
#define	TQ_TC(tname, tdescr)						      \
ATF_TC(tname);								      \
ATF_TC_HEAD(tname, tc)							      \
{									      \
									      \
	atf_tc_set_md_var(tc, "descr", tdescr);				      \
	atf_tc_set_md_var(tc, "timeout", "300");			      \
}									      \
									      \
ATF_TC_BODY(tname, tc)							      \
{									      \
									      \
	setenv("RUMP_NCPU", "8", 0);					      \
	rump_init();							      \
									      \
	rump_schedule();						      \
	rumptest_taskqueue(#tname);					      \
	rump_unschedule();						      \
}

TQ_TC(basic, "A task runs once for several enqueues and is told how many; cancel reports them")
TQ_TC(basic_fast, "The same on a queue with a spin mutex")
TQ_TC(priority, "Tasks run by priority, then in the order of their enqueueing")
TQ_TC(block, "A block keeps idle threads idle; a task can be drained under it")
TQ_TC(drain, "Drain waits for a running task; cancel reports it busy")
TQ_TC(drain_cancel, "A drain of a queued task returns when the task is cancelled")
TQ_TC(quiesce, "Quiesce waits for a task that enqueues itself")
TQ_TC(timeout, "Timeout tasks: fire, cancel, reschedule, drain, free")
TQ_TC(timeout_fast, "Timeout tasks on a queue with a spin mutex")
TQ_TC(system, "The system queues, thread callbacks and taskqueue_member")
TQ_TC(cpuset, "The threads of a queue keep to the CPU set they were started with")
TQ_TC(parallel, "A queue with two threads runs two tasks at once")
TQ_TC(free_runs, "Freeing a queue runs the tasks on it")
TQ_TC(stress, "Threads enqueue, cancel, drain and block at once; every enqueue is accounted for")
TQ_TC(stress_fast, "The same on a queue with a spin mutex")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, basic);
	ATF_TP_ADD_TC(tp, basic_fast);
	ATF_TP_ADD_TC(tp, priority);
	ATF_TP_ADD_TC(tp, block);
	ATF_TP_ADD_TC(tp, drain);
	ATF_TP_ADD_TC(tp, drain_cancel);
	ATF_TP_ADD_TC(tp, quiesce);
	ATF_TP_ADD_TC(tp, timeout);
	ATF_TP_ADD_TC(tp, timeout_fast);
	ATF_TP_ADD_TC(tp, system);
	ATF_TP_ADD_TC(tp, cpuset);
	ATF_TP_ADD_TC(tp, parallel);
	ATF_TP_ADD_TC(tp, free_runs);
	ATF_TP_ADD_TC(tp, stress);
	ATF_TP_ADD_TC(tp, stress_fast);

	return atf_no_error();
}
