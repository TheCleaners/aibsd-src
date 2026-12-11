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

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/module.h>
#include <sys/sysctl.h>

#include <stdlib.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../rump/kernspace/bpf_write_tests.h"

#define	MODULE_PATH	\
	"/usr/tests/modules/bpf_write_tester/bpf_write_tester.kmod"
#define	MODULE_NAME	"bpf_write_tester"
#define	IFNAME		"lo9"

#define	BW_OPEN		open
#define	BW_IOCTL	ioctl
#define	BW_WRITE	write
#define	BW_CLOSE	close
#include "../rump/rumpnet/h_bpf_write.h"

static unsigned int
bw_sysctl(const char *name)
{
	int val;
	size_t len = sizeof(val);

	ATF_REQUIRE_EQ_MSG(sysctlbyname(name, &val, &len, NULL, 0), 0,
	    "%s: %s", name, strerror(errno));
	return (unsigned int)val;
}

static void
bw_result(struct bpf_write_result *res)
{

	res->count = bw_sysctl("kern.bpf_write_tester.count");
	res->len = bw_sysctl("kern.bpf_write_tester.len");
	res->sum = bw_sysctl("kern.bpf_write_tester.sum");
}

ATF_TC_WITH_CLEANUP(write_function);
ATF_TC_HEAD(write_function, tc)
{

	atf_tc_set_md_var(tc, "descr", "What is written to a descriptor of "
	    "a link type with a write function goes to that function, whole");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(write_function, tc)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};

	int count;
	size_t len = sizeof(count);

	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.bpf_write_tester.count", &count, &len, NULL,
		0) != 0
	    && modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
	ATF_REQUIRE_EQ(system("ifconfig " IFNAME " create"), 0);
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.bpf_write_tester.setup", NULL,
	    NULL, IFNAME, sizeof(IFNAME)), 0, "setup: %s", strerror(errno));

	bw_body(IFNAME);

	/* The module stays for as long as its interface. */
	ATF_CHECK_ERRNO(EBUSY,
	    modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME)) == -1);
	ATF_REQUIRE_EQ(system("ifconfig " IFNAME " destroy"), 0);
	ATF_CHECK_EQ(modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME)), 0);
}

ATF_TC_CLEANUP(write_function, tc)
{

	(void)system("ifconfig " IFNAME " destroy 2>/dev/null");
	(void)modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, write_function);

	return atf_no_error();
}
