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
 * Tests of the drm2 Linux device model: kobjects, devices, managed
 * resources.  The tests run inside the rump kernel
 * (liblinux/linux_device_test.c); this program calls them and reports.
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

TC(device_lifetime, "registration, names, parents kept alive by "
    "children, release via device or type, dynamic kobjects")
TC(device_devres, "managed resources released newest first on driver "
    "detach and device release; remove vs release of actions")
TC(device_sysfs, "sysfs_streq, sysfs_emit and sysfs_emit_at")

TC(sysfs_device, "a device's place, links, files, modes and uevent in "
    "sysfs, and that they go with it")
TC(sysfs_kobject, "a driver's own kobjects and sets in sysfs")
TC(sysfs_claim, "a device whose bus has its directory already adds to it, "
    "and removes what it added and no more")
TC(sysfs_hwmon, "sensors in sysfs, from attributes and from chip info")
TC(sysfs_race, "no show function runs once its device, group or managed "
    "group is removed")
TC(sysfs_race_claimed, "no show function runs once a claimed directory "
    "is released")
TC(sysfs_race_broken, "the race test catches a removal that does not wait")

TC(pci_bridge, "Linux PCI drivers: id matching as Linux does, "
    "registration, system sleep through dev_pm_ops in Linux order with "
    "unwinding")

TC(platform_bus, "platform devices and drivers: matching by id_table "
    "or name in either order, probe/remove, platform data copied, "
    "automatic ids, failing probes")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, device_lifetime);
	ATF_TP_ADD_TC(tp, device_devres);
	ATF_TP_ADD_TC(tp, device_sysfs);
	ATF_TP_ADD_TC(tp, sysfs_device);
	ATF_TP_ADD_TC(tp, sysfs_kobject);
	ATF_TP_ADD_TC(tp, sysfs_claim);
	ATF_TP_ADD_TC(tp, sysfs_hwmon);
	ATF_TP_ADD_TC(tp, sysfs_race);
	ATF_TP_ADD_TC(tp, sysfs_race_claimed);
	ATF_TP_ADD_TC(tp, sysfs_race_broken);
	ATF_TP_ADD_TC(tp, pci_bridge);
	ATF_TP_ADD_TC(tp, platform_bus);

	return atf_no_error();
}
