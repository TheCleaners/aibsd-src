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
 * Tests of small drm2 Linux compat helpers.  The tests run inside the
 * rump kernel (liblinux/linux_misc_test.c); this program calls them
 * and reports.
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

TC(misc_strings, "strscpy with and without a size, strscpy_pad, strnchr")
TC(misc_lists, "list_cut_before, llist node states, range_overflows, "
    "smp_store_release/smp_load_acquire")
TC(misc_static, "DEFINE_MUTEX, DEFINE_SPINLOCK and DEFINE_STATIC_SRCU "
    "work after the static initializers run")

TC(misc_small, "atomic_dec_and_mutex_lock, ksize, device numbers, "
    "ida_alloc_min, pseudo-fs pins, hrtimer expiry, strtomem_pad")

TC(misc_kfifo, "byte FIFOs: partial transfers, wrap-around, peek, full, reset")
TC(misc_parse, "kstrto*, time64_to_tm, rate limits, bitmaps")
TC(misc_idr, "idr_alloc with and without idr_preload")
TC(misc_idr_null, "ids with NULL entries stay allocated; idr_for_each "
    "and idr_get_next skip them, as on Linux")
TC(misc_div, "division: to nearest, unsigned, top bit set")
TC(misc_maple, "the maple tree range map: gaps, trimming and splitting "
    "stores, iteration with erasure, ULONG_MAX")
TC(misc_printk, "Linux printf pointer extensions: V (nested format), e (errno), h (hex), 4cc, ad (address)")
TC(misc_hrtimer, "hrtimers: absolute expiry, forwarding, periodic restart")
TC(misc_hrtimer_cancel, "hrtimer_cancel says whether an expiry was pending, "
    "and waits for a running callback")
TC(misc_timer_delete, "timer_delete_sync waits for a running callback and "
    "stops a timer that arms itself again")
TC(misc_tasklet_disabled, "a tasklet scheduled while disabled does not keep "
    "the soft interrupt busy, and runs once enabled")
TC(misc_tasklet_again, "a tasklet that keeps scheduling itself leaves time "
    "to others")
TC(misc_radix_walk, "radix tree: walks that delete nothing end, a key in use "
    "is -EEXIST")
TC(misc_sg_iter, "scatterlist page walks of a mapped list whose entries were merged")
TC(misc_work_disable, "a disabled work item is refused, not pending and "
    "does not run, also while other threads keep queueing it")
TC(misc_ww_mutex, "wound/wait mutexes locked with and without a "
    "context at once: no waiter left asleep, -EALREADY, -EDEADLK")
TC(misc_initcalls, "initcalls run per module by level; module_exit "
    "undoes; a failed init unwinds without its own exit")

TC(shrinker_list_lru, "LRU lists: add, del, count, and walks that "
    "remove, rotate, skip and stop, within the walk limit")
TC(shrinker_reclaim, "shrinkers on UVM reclaim hooks: batches, "
    "proportional shares, SHRINK_STOP, SHRINK_EMPTY, unregistering")
TC(backlight_brightness, "panel brightness for wscons: 0-255 scaling, "
    "clamping, key steps, the first backlight registered")
TC(hwmon_groups, "sensors given as sysfs attributes, in envsys(4): names, "
    "units, limits, a sleeping device, unregistering")
TC(hwmon_info, "sensors given as channels with hwmon_ops, in envsys(4)")
TC(hwmon_churn, "sensors that go while their registration is under way")
TC(hwmon_timer, "sensors that go while they are being checked")

TC(node_numbers, "memory nodes: numbers, sets, walks and table indices "
    "agree with each other")
TC(node_zero_size, "kmalloc(0) is ZERO_SIZE_PTR, which kfree, ksize and "
    "krealloc take")
TC(node_sysctl_names, "module parameters with names too long for a sysctl "
    "node")
TC(node_sysctl_text, "module parameters that are texts: read, written, set "
    "when a module is loaded")
TC(work_depend, "workqueues: work that waits for other work on its queue")
TC(work_limit, "workqueues: max_active work items at a time, and no more")
TC(work_flush, "workqueues: a flush waits for what was queued before it")
TC(work_once, "workqueues: a work item never runs twice at a time")
TC(work_idle, "workqueues: idle workers go and come again")

ATF_TC(node_schedule);
ATF_TC_HEAD(node_schedule, tc)
{
	atf_tc_set_md_var(tc, "descr", "schedule lets another thread run on "
	    "the only CPU");
}
ATF_TC_BODY(node_schedule, tc)
{

	setenv("RUMP_NCPU", "1", 1);
	run(rumpns_drm_linux_test_node_schedule);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, node_numbers);
	ATF_TP_ADD_TC(tp, node_zero_size);
	ATF_TP_ADD_TC(tp, node_schedule);
	ATF_TP_ADD_TC(tp, node_sysctl_names);
	ATF_TP_ADD_TC(tp, node_sysctl_text);
	ATF_TP_ADD_TC(tp, work_depend);
	ATF_TP_ADD_TC(tp, work_limit);
	ATF_TP_ADD_TC(tp, work_flush);
	ATF_TP_ADD_TC(tp, work_once);
	ATF_TP_ADD_TC(tp, work_idle);
	ATF_TP_ADD_TC(tp, misc_strings);
	ATF_TP_ADD_TC(tp, misc_lists);
	ATF_TP_ADD_TC(tp, misc_static);
	ATF_TP_ADD_TC(tp, misc_small);
	ATF_TP_ADD_TC(tp, misc_kfifo);
	ATF_TP_ADD_TC(tp, misc_parse);
	ATF_TP_ADD_TC(tp, misc_printk);
	ATF_TP_ADD_TC(tp, misc_idr);
	ATF_TP_ADD_TC(tp, misc_idr_null);
	ATF_TP_ADD_TC(tp, misc_div);
	ATF_TP_ADD_TC(tp, misc_maple);
	ATF_TP_ADD_TC(tp, misc_hrtimer);
	ATF_TP_ADD_TC(tp, misc_hrtimer_cancel);
	ATF_TP_ADD_TC(tp, misc_timer_delete);
	ATF_TP_ADD_TC(tp, misc_tasklet_disabled);
	ATF_TP_ADD_TC(tp, misc_tasklet_again);
	ATF_TP_ADD_TC(tp, misc_radix_walk);
	ATF_TP_ADD_TC(tp, misc_sg_iter);
	ATF_TP_ADD_TC(tp, misc_work_disable);
	ATF_TP_ADD_TC(tp, misc_ww_mutex);
	ATF_TP_ADD_TC(tp, misc_initcalls);
	ATF_TP_ADD_TC(tp, shrinker_list_lru);
	ATF_TP_ADD_TC(tp, shrinker_reclaim);
	ATF_TP_ADD_TC(tp, backlight_brightness);
	ATF_TP_ADD_TC(tp, hwmon_groups);
	ATF_TP_ADD_TC(tp, hwmon_info);
	ATF_TP_ADD_TC(tp, hwmon_churn);
	ATF_TP_ADD_TC(tp, hwmon_timer);

	return atf_no_error();
}
