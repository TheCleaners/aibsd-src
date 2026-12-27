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
 * ACPI notifies to Linux drivers through the DRM compat layer: the
 * layer listens only while a Linux notifier is registered; notifies
 * reach the chain with Linux's class and bus id; a failed driver load
 * leaves nothing behind that a later notify would run into.  Tested in
 * the kernel by the linux_acpi_tester module (which needs drmkms_linux
 * and ACPI).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/module.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/linux_acpi_tester/linux_acpi_tester.kmod"
#define	MODULE_NAME	"linux_acpi_tester"

static void
load(void)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};

	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
}

static void
run(int n)
{
	char result[256];
	size_t len = sizeof(result);

	load();
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.linux_acpi_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.linux_acpi_test.result", result,
		&len, NULL, 0), 0);
	if (strncmp(result, "skip: ", 6) == 0)
		atf_tc_skip("%s", result + 6);
	ATF_CHECK_STREQ_MSG(result, "ok", "%s", result);
}

#define	TC(name, n, descr)						      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
		atf_tc_set_md_var(tc, "require.user", "root");		      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(n);							      \
	}

TC(idle, 1, "without a Linux notifier the layer does not listen to "
    "ACPI notifies, and display/AC notifies go by")
TC(chain, 2, "a registered notifier hears display and AC notifies with "
    "Linux's class, bus id and type, consumes them with NOTIFY_BAD; "
    "listening stops with the last notifier")
TC(storm, 3, "thousands of display and AC notifies with and without "
    "a notifier; the layer is idle afterwards")

/*
 * Whether module name is loaded: its line in modstat(8)'s list
 * (modstat NAME exits 0 whether NAME is loaded or not).
 */
static bool
module_loaded(const char *name)
{
	char line[256], first[64];
	bool found = false;
	FILE *f;

	ATF_REQUIRE((f = popen("modstat", "r")) != NULL);
	while (fgets(line, sizeof(line), f) != NULL) {
		if (sscanf(line, "%63s", first) == 1 &&
		    strcmp(first, name) == 0)
			found = true;
	}
	(void)pclose(f);
	return found;
}

/*
 * Whether module name is in the module path (kern.module.path, which
 * cannot be changed at run time here), where modload(8) finds it by
 * name.
 */
static bool
module_installed(const char *name)
{
	char path[MAXPATHLEN], file[MAXPATHLEN * 2];
	size_t len = sizeof(path);
	struct stat st;

	if (sysctlbyname("kern.module.path", path, &len, NULL, 0) != 0)
		return false;
	snprintf(file, sizeof(file), "%s/%s/%s.kmod", path, name, name);
	return stat(file, &st) == 0;
}

/*
 * A GPU driver that fails to initialize (i915 with modeset=0: its init
 * call fails before it registers anything) is unloaded at once; then
 * notifies of every kind must find nothing of it, now and a while
 * later.
 */
ATF_TC(after_failed_driver_load);
ATF_TC_HEAD(after_failed_driver_load, tc)
{
	atf_tc_set_md_var(tc, "descr", "ACPI notifies after a failed "
	    "i915drmkms load (modeset=0) find nothing left of it");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(after_failed_driver_load, tc)
{
	int status, i;

	if (!module_installed("i915drmkms"))
		atf_tc_skip("i915drmkms is not in the module path "
		    "(kern.module.path)");
	if (module_loaded("i915drmkms"))
		atf_tc_skip("i915drmkms is loaded");
	status = system("modload -i modeset=0 i915drmkms 2>/dev/null");
	if (module_loaded("i915drmkms")) {
		if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
			(void)system("modunload i915drmkms");
			atf_tc_skip("i915drmkms loaded with modeset=0");
		}
		atf_tc_fail("i915drmkms stayed loaded after its init failed");
	}
	ATF_REQUIRE_MSG(!WIFEXITED(status) || WEXITSTATUS(status) != 0,
	    "modload succeeded but the module is not loaded");
	for (i = 0; i < 4; i++) {
		run(1);
		run(3);
		run(2);
		sleep(5);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, idle);
	ATF_TP_ADD_TC(tp, chain);
	ATF_TP_ADD_TC(tp, storm);
	ATF_TP_ADD_TC(tp, after_failed_driver_load);
	return atf_no_error();
}
