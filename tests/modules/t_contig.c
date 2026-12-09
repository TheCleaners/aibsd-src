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
 * UVM's contiguous allocator: the fragmentation report, the
 * allocation counters, and a baseline of requests under controlled
 * fragmentation (the contig_tester module).  The baseline cases
 * print their figures; they fail only on what must always work.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/param.h>
#include <sys/sysctl.h>

#include <uvm/uvm_extern.h>

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/contig_tester/contig_tester.kmod"
#define	MODULE_NAME	"contig_tester"

static void
load(void)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};

	size_t len;

	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.contig_test.result", NULL, &len, NULL, 0) == 0)
		return;
	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
}

static void
op(const char *name, int n, char *result, size_t len)
{
	char node[64];

	snprintf(node, sizeof(node), "kern.contig_test.%s", name);
	ATF_REQUIRE_EQ_MSG(sysctlbyname(node, NULL, NULL, &n, sizeof(n)), 0,
	    "%s: %s", node, strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.contig_test.result", result, &len,
		NULL, 0), 0);
}

/*
 * Read vm.fragmentation.stats, check it adds up, print it; free pages.
 * As root, walk afresh first.
 */
static uint64_t
fragreport(const char *when)
{
	struct uvm_fragstat *uf;
	size_t len, i;
	uint64_t total = 0, lo, hi, nruns;
	int k, one = 1;

	if (geteuid() == 0)
		ATF_REQUIRE_EQ_MSG(sysctlbyname("vm.fragmentation.refresh",
			NULL, NULL, &one, sizeof(one)), 0, "refresh: %s",
		    strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("vm.fragmentation.stats", NULL, &len,
		NULL, 0), 0);
	ATF_REQUIRE((uf = malloc(len)) != NULL);
	ATF_REQUIRE_EQ(sysctlbyname("vm.fragmentation.stats", uf, &len,
		NULL, 0), 0);
	ATF_REQUIRE(len > 0 && len % sizeof(*uf) == 0);
	printf("%s:\n", when);
	for (i = 0; i < len / sizeof(*uf); i++) {
		lo = hi = nruns = 0;
		printf("  seg %zu: %" PRIu64 " pages, %" PRIu64 " free, "
		    "longest %" PRIu64 ";", i, uf[i].uf_npages,
		    uf[i].uf_nfree, uf[i].uf_maxrun);
		for (k = 0; k < UVM_FRAG_ORDERS; k++) {
			if (uf[i].uf_runs[k] == 0)
				continue;
			printf(" %s%ju:%" PRIu64,
			    k == UVM_FRAG_ORDERS - 1 ? ">=" : "",
			    (uintmax_t)1 << k, uf[i].uf_runs[k]);
			lo += uf[i].uf_runs[k] << k;
			hi += uf[i].uf_runs[k] << (k + 1);
			nruns += uf[i].uf_runs[k];
		}
		printf("\n");
		/*
		 * One pass counts each free page in exactly one run, so
		 * the figures agree exactly even on a busy system.  The
		 * top order also holds longer runs: no upper bound there.
		 */
		ATF_CHECK(uf[i].uf_nfree <= uf[i].uf_npages);
		ATF_CHECK(uf[i].uf_maxrun <= uf[i].uf_nfree);
		if (uf[i].uf_runs[UVM_FRAG_ORDERS - 1] != 0)
			hi = UINT64_MAX;
		else
			hi -= nruns;
		ATF_CHECK_MSG(lo <= uf[i].uf_nfree && uf[i].uf_nfree <= hi,
		    "seg %zu: runs give %" PRIu64 "..%" PRIu64 " free pages, "
		    "count says %" PRIu64, i, lo, hi, uf[i].uf_nfree);
		total += uf[i].uf_nfree;
	}
	free(uf);
	return total;
}

/* The "uvm contig requests" event counter, from vmstat -e. */
static uint64_t
contig_requests(void)
{
	FILE *f;
	char line[256];
	uint64_t n = 0;

	ATF_REQUIRE((f = popen("vmstat -e", "r")) != NULL);
	while (fgets(line, sizeof(line), f) != NULL)
		if (strncmp(line, "uvm contig requests ", 20) == 0)
			n = strtoull(line + 20, NULL, 10);
	pclose(f);
	return n;
}

ATF_TC(report);
ATF_TC_HEAD(report, tc)
{
	atf_tc_set_md_var(tc, "descr", "vm.fragmentation.stats is "
	    "consistent");
}
ATF_TC_BODY(report, tc)
{

	ATF_CHECK(fragreport("now") > 0);
}

ATF_TC(counters);
ATF_TC_HEAD(counters, tc)
{
	atf_tc_set_md_var(tc, "descr", "A contiguous request succeeds on "
	    "an idle system and is counted");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(counters, tc)
{
	char result[128];
	uint64_t before, after;

	load();
	before = contig_requests();
	op("alloc", 16, result, sizeof(result));
	after = contig_requests();
	printf("16 pages, no wait: %s\n", result);
	ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0, "%s", result);
	ATF_CHECK_MSG(after >= before + 1, "requests %" PRIu64 " -> %"
	    PRIu64, before, after);
}

ATF_TC_WITH_CLEANUP(fragmented);
ATF_TC_HEAD(fragmented, tc)
{
	atf_tc_set_md_var(tc, "descr", "Baseline: contiguous requests of "
	    "growing size with every other page of half of each free list "
	    "pinned");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "600");
}
ATF_TC_BODY(fragmented, tc)
{
	/* Two pages up: one page takes the simple allocator.  */
	static const int sizes[] = { 2, 4, 16, 64, 256, 1024 };
	char result[128];
	size_t i;

	load();
	fragreport("before");
	op("fragment", 50, result, sizeof(result));
	printf("fragment 50%%: %s\n", result);
	fragreport("fragmented");
	for (i = 0; i < __arraycount(sizes); i++) {
		op("alloc", sizes[i], result, sizeof(result));
		printf("%4d pages, no wait: %s\n", sizes[i], result);
	}
	for (i = 0; i < __arraycount(sizes); i++) {
		op("alloc", -sizes[i], result, sizeof(result));
		printf("%4d pages, may wait: %s\n", sizes[i], result);
	}
	fragreport("after");
	op("release", 1, result, sizeof(result));
}
ATF_TC_CLEANUP(fragmented, tc)
{
	int one = 1;

	(void)sysctlbyname("kern.contig_test.release", NULL, NULL, &one,
	    sizeof(one));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, report);
	ATF_TP_ADD_TC(tp, counters);
	ATF_TP_ADD_TC(tp, fragmented);
	return atf_no_error();
}
