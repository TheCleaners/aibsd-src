/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <dlfcn.h>
#include <string.h>

static char order[32];
static size_t norder;

void	fini_order_log(char);

/* Called by the library. */
void
fini_order_log(char c)
{

	if (norder < sizeof(order) - 1)
		order[norder++] = c;
}

ATF_TC(dlclose);
ATF_TC_HEAD(dlclose, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Termination functions of a library run in the order opposite "
	    "to the initialization functions: DT_FINI_ARRAY from its end, "
	    "then DT_FINI");
}
ATF_TC_BODY(dlclose, tc)
{
	void *handle;

	handle = dlopen("libh_helper_fini_order.so", RTLD_NOW | RTLD_LOCAL);
	ATF_REQUIRE_MSG(handle != NULL, "%s", dlerror());
	ATF_CHECK_STREQ(order, "iabc");

	norder = 0;
	memset(order, 0, sizeof(order));
	ATF_REQUIRE_EQ_MSG(dlclose(handle), 0, "%s", dlerror());
	ATF_CHECK_STREQ(order, "CBAI");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, dlclose);

	return atf_no_error();
}
