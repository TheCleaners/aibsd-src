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
#define	CO_TC(tname, tdescr)						      \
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
	rumptest_callout_lock(#tname);					      \
	rump_unschedule();						      \
}

CO_TC(fire_mtx,
    "The function of a callout with a mutex runs with it held and schedules itself")
CO_TC(fire_mtx_unlocked,
    "The function of a callout with a mutex runs with it held and schedules itself (the function releases the lock)")
CO_TC(fire_rec,
    "The function of a callout with a recursive mutex runs with it held and schedules itself")
CO_TC(fire_rec_unlocked,
    "The function of a callout with a recursive mutex runs with it held and schedules itself (the function releases the lock)")
CO_TC(stop_mtx,
    "callout_stop by the holder of a mutex prevents a call that was due")
CO_TC(stop_rec,
    "callout_stop by the holder of a recursive mutex prevents a call that was due")
CO_TC(stop_rec_recursed,
    "callout_stop by the holder of a recursive mutex prevents a call that was due, from a recursed section")
CO_TC(schedule_mtx,
    "callout_schedule by the holder of a mutex replaces a call that was due")
CO_TC(schedule_rec,
    "callout_schedule by the holder of a recursive mutex replaces a call that was due")
CO_TC(schedule_rec_recursed,
    "callout_schedule by the holder of a recursive mutex replaces a call that was due, from a recursed section")
CO_TC(halt_mtx,
    "callout_halt by the holder of a mutex prevents a call that was due")
CO_TC(halt_rec,
    "callout_halt by the holder of a recursive mutex prevents a call that was due")
CO_TC(stress_mtx,
    "Threads schedule, stop and halt a callout with a mutex; no call that was not asked for")
CO_TC(stress_mtx_unlocked,
    "Threads schedule, stop and halt a callout with a mutex; no call that was not asked for (the function releases the lock)")
CO_TC(stress_rec,
    "Threads schedule, stop and halt a callout with a recursive mutex; no call that was not asked for")
CO_TC(stress_rec_unlocked,
    "Threads schedule, stop and halt a callout with a recursive mutex; no call that was not asked for (the function releases the lock)")
CO_TC(destroy_mtx,
    "A callout with a mutex is destroyed right after callout_stop")
CO_TC(destroy_rec,
    "A callout with a recursive mutex is destroyed right after callout_stop")
CO_TC(halt_stopped,
    "callout_halt after callout_stop waits for a soft interrupt that has the lock to take")
CO_TC(barrier_mtx,
    "After callout_lock_barrier the mutex of a stopped and freed callout is destroyed")
CO_TC(barrier_rec,
    "After callout_lock_barrier the recursive mutex of a stopped and freed callout is destroyed")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fire_mtx);
	ATF_TP_ADD_TC(tp, fire_mtx_unlocked);
	ATF_TP_ADD_TC(tp, fire_rec);
	ATF_TP_ADD_TC(tp, fire_rec_unlocked);
	ATF_TP_ADD_TC(tp, stop_mtx);
	ATF_TP_ADD_TC(tp, stop_rec);
	ATF_TP_ADD_TC(tp, stop_rec_recursed);
	ATF_TP_ADD_TC(tp, schedule_mtx);
	ATF_TP_ADD_TC(tp, schedule_rec);
	ATF_TP_ADD_TC(tp, schedule_rec_recursed);
	ATF_TP_ADD_TC(tp, halt_mtx);
	ATF_TP_ADD_TC(tp, halt_rec);
	ATF_TP_ADD_TC(tp, stress_mtx);
	ATF_TP_ADD_TC(tp, stress_mtx_unlocked);
	ATF_TP_ADD_TC(tp, stress_rec);
	ATF_TP_ADD_TC(tp, stress_rec_unlocked);
	ATF_TP_ADD_TC(tp, destroy_mtx);
	ATF_TP_ADD_TC(tp, destroy_rec);
	ATF_TP_ADD_TC(tp, halt_stopped);
	ATF_TP_ADD_TC(tp, barrier_mtx);
	ATF_TP_ADD_TC(tp, barrier_rec);

	return atf_no_error();
}
