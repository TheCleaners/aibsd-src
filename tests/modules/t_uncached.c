/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A page of RAM mapped uncached or write-combining next to a cacheable
 * mapping of it, tested in the kernel by the uncached_tester module.
 * The checks fail on a CPU whose uncached accesses go past its caches
 * when the pmap does not clean the page around such mappings; QEMU and
 * CPUs that keep the views coherent pass them either way.
 */

#include <sys/cdefs.h>

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/uncached_tester/uncached_tester.kmod"
#define	MODULE_NAME	"uncached_tester"

static void
run(int n)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[512];
	size_t len = sizeof(result);

	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.uncached_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.uncached_test.result", result,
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

TC(kenter_nocache, 1, "pmap_kenter_pa(PMAP_NOCACHE) and pmap_kremove: "
    "cacheable stores are seen uncached, uncached stores cacheable after")
TC(kenter_wc, 2, "The same with PMAP_WRITE_COMBINE")
TC(enter_nocache, 3, "pmap_enter(PMAP_NOCACHE) of a managed page and "
    "pmap_remove")
TC(enter_wc, 4, "pmap_enter(PMAP_WRITE_COMBINE) of a managed page and "
    "pmap_remove, as a DRM buffer's user mapping")
TC(page_protect_wc, 5, "pmap_enter(PMAP_WRITE_COMBINE) removed by "
    "pmap_page_protect(VM_PROT_NONE), as the page daemon does")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, kenter_nocache);
	ATF_TP_ADD_TC(tp, kenter_wc);
	ATF_TP_ADD_TC(tp, enter_nocache);
	ATF_TP_ADD_TC(tp, enter_wc);
	ATF_TP_ADD_TC(tp, page_protect_wc);
	return atf_no_error();
}
