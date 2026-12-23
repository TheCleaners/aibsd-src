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
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <uvm/uvm_extern.h>

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "load.h"

#define	MODULE_PATH	"/usr/tests/modules/contig_tester/contig_tester.kmod"

static void
load(void)
{
	size_t len;

	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.contig_test.result", NULL, &len, NULL, 0) == 0)
		return;
	load_tester(MODULE_PATH);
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

/* A "uvm contig" event counter, from vmstat -e; 0 while it is zero. */
static uint64_t
contig_count(const char *name)
{
	FILE *f;
	char line[256], want[128];
	size_t len;
	uint64_t n = 0;

	len = snprintf(want, sizeof(want), "uvm contig %s ", name);
	ATF_REQUIRE((f = popen("vmstat -e", "r")) != NULL);
	while (fgets(line, sizeof(line), f) != NULL) {
		if (strncmp(line, want, len) != 0)
			continue;
		/* Not a longer name that starts the same.  */
		if (line[len + strspn(line + len, " ")] < '0' ||
		    line[len + strspn(line + len, " ")] > '9')
			continue;
		n = strtoull(line + len, NULL, 10);
	}
	pclose(f);
	return n;
}

static uint64_t
contig_requests(void)
{

	return contig_count("requests");
}

static void
release(void)
{
	int one = 1;

	(void)sysctlbyname("kern.contig_test.release", NULL, NULL, &one,
	    sizeof(one));
}

/*
 * Ask for every run of 16 pages of physical memory in turn: what can
 * move in each is relocated, the system's own pages included.  Short
 * runs, because whatever owns many pages has kernel memory of its own
 * among them, which cannot move; most runs of 16 pages have none.  Runs
 * with a page that cannot move fail at once.  Returns how far the named
 * counter moved.
 */
static uint64_t
sweep(const char *counter)
{
	char result[128];
	const uint64_t before = contig_count(counter);
	uint64_t moved;

	op("sweep", 16, result, sizeof(result));
	moved = contig_count(counter) - before;
	printf("%s; %s: %" PRIu64 "\n", result, counter, moved);
	return moved;
}

/*
 * Fragment most of memory with movable pages, each holding a pattern,
 * and check that relocation is there to be tested.  Returns the pages
 * held.
 */
static uint64_t
fragment_movable(void)
{
	char result[128];
	bool on;
	size_t len = sizeof(on);
	uint64_t held;

	load();
	if (sysctlbyname("vm.contig.relocate", &on, &len, NULL, 0) != 0)
		atf_tc_skip("no vm.contig.relocate");
	if (!on)
		atf_tc_skip("vm.contig.relocate is off");
	/* Not all: what mapping and running the test take needs room. */
	op("fragment_movable", 90, result, sizeof(result));
	printf("fragment_movable 90%%: %s\n", result);
	if (strstr(result, "not mapped") != NULL)
		atf_tc_skip("%s", result);
	ATF_REQUIRE_MSG(sscanf(result, "pinned %" SCNu64, &held) == 1, "%s",
	    result);
	op("verify", 1, result, sizeof(result));
	ATF_REQUIRE_MSG(strstr(result, " bad 0") != NULL, "before: %s",
	    result);
	return held;
}

/* What byte n of a test region holds in pass gen. */
static inline uint64_t
pattern(size_t n, uint64_t gen)
{

	return (n + gen) * 0x9e3779b97f4a7c15ULL;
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
	struct uvm_contigstat uc0[UVM_CONTIG_ORDERS], uc1[UVM_CONTIG_ORDERS];
	char result[128];
	uint64_t before, after;
	size_t len;
	int k;

	load();
	before = contig_requests();
	len = sizeof(uc0);
	ATF_REQUIRE_EQ_MSG(sysctlbyname("vm.contig.stats", uc0, &len, NULL,
	    0), 0, "vm.contig.stats: %s", strerror(errno));
	ATF_REQUIRE_EQ(len, sizeof(uc0));
	op("alloc", 16, result, sizeof(result));
	after = contig_requests();
	len = sizeof(uc1);
	ATF_REQUIRE_EQ_MSG(sysctlbyname("vm.contig.stats", uc1, &len, NULL,
	    0), 0, "vm.contig.stats: %s", strerror(errno));
	printf("16 pages, no wait: %s\n", result);
	ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0, "%s", result);
	ATF_CHECK_MSG(after >= before + 1, "requests %" PRIu64 " -> %"
	    PRIu64, before, after);

	/*
	 * By size: the request is one of those for 16 to 31 pages, was
	 * served, and took some time; others may come in between, but
	 * nothing is ever taken back.
	 */
	ATF_CHECK_MSG(uc1[4].uc_requests >= uc0[4].uc_requests + 1,
	    "16 to 31 pages: %" PRIu64 " -> %" PRIu64, uc0[4].uc_requests,
	    uc1[4].uc_requests);
	ATF_CHECK(uc1[4].uc_freerun + uc1[4].uc_relocated +
	    uc1[4].uc_aggressive >= uc0[4].uc_freerun + uc0[4].uc_relocated +
	    uc0[4].uc_aggressive + 1);
	ATF_CHECK(uc1[4].uc_ns > uc0[4].uc_ns);
	ATF_CHECK(uc1[4].uc_ns_max > 0);
	for (k = 0; k < UVM_CONTIG_ORDERS; k++) {
		ATF_CHECK_MSG(uc1[k].uc_requests >= uc0[k].uc_requests,
		    "order %d", k);
		ATF_CHECK_MSG(uc1[k].uc_requests == uc1[k].uc_freerun +
		    uc1[k].uc_relocated + uc1[k].uc_aggressive +
		    uc1[k].uc_failed, "order %d: %" PRIu64 " requests, %"
		    PRIu64 " served or failed", k, uc1[k].uc_requests,
		    uc1[k].uc_freerun + uc1[k].uc_relocated +
		    uc1[k].uc_aggressive + uc1[k].uc_failed);
		ATF_CHECK_MSG(uc1[k].uc_nowait <= uc1[k].uc_failed,
		    "order %d", k);
	}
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

ATF_TC(straddle);
ATF_TC_HEAD(straddle, tc)
{
	atf_tc_set_md_var(tc, "descr", "A free run is found when the point "
	    "where the search of its segment starts lies inside it");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(straddle, tc)
{
	static const int sizes[] = { 2, 16, 256 };
	char result[128];
	size_t i;
	int try;

	load();
	for (i = 0; i < __arraycount(sizes); i++) {
		/*
		 * On a busy machine someone else soon takes a page of the
		 * run: try again, for a few seconds.
		 */
		for (try = 0; try < 300; try++) {
			if (try > 0)
				usleep(10000);
			op("straddle", sizes[i], result, sizeof(result));
			if (strcmp(result, "ok") == 0)
				break;
			/*
			 * Step 1 looks for a free run of twice the size to
			 * test with.  Fragmented memory may have no large
			 * one: then there is nothing to check.
			 */
			if (strncmp(result, "step 1:", 7) == 0 &&
			    sizes[i] > 16 && try >= 20)
				break;
		}
		printf("%3d pages: %s\n", sizes[i], result);
		if (strncmp(result, "step 1:", 7) == 0 && sizes[i] > 16) {
			printf("%3d pages: not checked, no free run of %d\n",
			    sizes[i], 2 * sizes[i]);
			continue;
		}
		ATF_CHECK_MSG(strcmp(result, "ok") == 0, "%d pages: %s",
		    sizes[i], result);
	}
}

ATF_TC_WITH_CLEANUP(relocate);
ATF_TC_HEAD(relocate, tc)
{
	atf_tc_set_md_var(tc, "descr", "With most of memory fragmented by "
	    "movable pages, requests that may wait are served by relocating "
	    "pages, and every page keeps its contents");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate, tc)
{
	static const int sizes[] = { 2, 16, 256, 1024 };
	char result[128];
	uint64_t held, moved;
	size_t i;

	held = fragment_movable();
	for (i = 0; i < __arraycount(sizes); i++) {
		op("alloc", -sizes[i], result, sizeof(result));
		printf("%4d pages, may wait: %s\n", sizes[i], result);
		ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0, "%d pages: %s",
		    sizes[i], result);
	}
	/* Those the free memory left may have served; these it cannot. */
	moved = sweep("anonymous object pages relocated");
	ATF_CHECK_MSG(moved >= held / 4, "%" PRIu64 " pages relocated, of %"
	    PRIu64 " held", moved, held);
	op("verify", 1, result, sizeof(result));
	printf("%s\n", result);
	ATF_CHECK_MSG(strstr(result, " bad 0") != NULL, "after: %s", result);
	release();
}
ATF_TC_CLEANUP(relocate, tc)
{

	release();
}

/*
 * Something for the page daemon to free: a file's clean pages, several
 * times what it frees at a go, so that there is memory to come by
 * while the test holds the rest.
 */
static const char reclaim_path[] = "/var/tmp/t_contig.file";

static int
reclaimable_file(void)
{
	const size_t pgsz = sysconf(_SC_PAGESIZE);
	const size_t step = pgsz / sizeof(uint64_t);
	struct uvmexp_sysctl u;
	size_t len = sizeof(u), npages, n;
	volatile uint64_t *mem;
	int fd;

	ATF_REQUIRE_EQ(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0), 0);
	npages = MAX(16384, 4 * (size_t)u.freetarg);
	ATF_REQUIRE_MSG((fd = open(reclaim_path, O_RDWR | O_CREAT | O_TRUNC,
	    0600)) != -1, "%s: %s", reclaim_path, strerror(errno));
	ATF_REQUIRE_EQ(ftruncate(fd, npages * pgsz), 0);
	mem = mmap(NULL, npages * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE(mem != MAP_FAILED);
	for (n = 0; n < npages; n++)
		mem[n * step] = pattern(n, 2);
	ATF_REQUIRE_EQ(msync(__UNVOLATILE(mem), npages * pgsz, MS_SYNC), 0);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(mem), npages * pgsz), 0);
	return fd;
}

/* Bring the file's pages back into memory. */
static void
reclaimable_touch(int fd)
{
	const size_t pgsz = sysconf(_SC_PAGESIZE);
	volatile char *mem;
	struct stat st;
	size_t n;

	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	mem = mmap(NULL, st.st_size, PROT_READ, MAP_SHARED, fd, 0);
	ATF_REQUIRE(mem != MAP_FAILED);
	for (n = 0; n < (size_t)st.st_size; n += pgsz)
		(void)mem[n];
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(mem), st.st_size), 0);
}

/*
 * The tester takes all free memory as pages that can move, asks for a
 * run of them (or for two, by two requests at once), and keeps memory
 * short until a request waits: nothing is in the way but the want of
 * memory, which the page daemon ends by freeing the file's pages.
 *
 * The requests have to be served every time.  They also have to have
 * found memory short, and that is not in the tester's hands alone:
 * the page daemon may free what a request needs in the moment before
 * it looks.  Go round until it has happened.
 */
static void
served(const char *opname, size_t pages)
{
	static const char *const why[] = {
		"relocation refused: no memory",
		"waits for memory to relocate to",
		"relocation refused: owner locked",
		"relocation refused: page busy",
		"relocation refused: page wired or loaned",
		"relocation refused: page not movable",
		"searches repeated: pages in use",
		"searches repeated: pools drained",
		"searches repeated: another request's pages",
	};
	uint64_t before[__arraycount(why)], n[__arraycount(why)];
	unsigned long long ns;
	size_t len, moved, bad, taken, i;
	char result[128];
	uint64_t short_of = 0;
	bool on;
	int fd, round, err, voids = 0;

	load();
	len = sizeof(on);
	if (sysctlbyname("vm.contig.relocate", &on, &len, NULL, 0) != 0 || !on)
		atf_tc_skip("pages are not relocated here");
	fd = reclaimable_file();

	for (round = 0; round < 7 && short_of == 0; round++) {
		if (round > 0)
			reclaimable_touch(fd);
		for (i = 0; i < __arraycount(why); i++)
			before[i] = contig_count(why[i]);
		op(opname, 64, result, sizeof(result));
		for (i = 0; i < __arraycount(why); i++)
			n[i] = contig_count(why[i]) - before[i];
		printf("%s 64: %s; short of memory: %" PRIu64 ", waits: %"
		    PRIu64 "; refused for a locked owner %" PRIu64
		    ", busy %" PRIu64 ", pinned %" PRIu64 ", not movable %"
		    PRIu64 "; searches repeated %" PRIu64 ", pools drained %"
		    PRIu64 ", for another request %" PRIu64 "\n", opname,
		    result, n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7],
		    n[8]);
		if (strncmp(result, "no free run", 11) == 0)
			atf_tc_skip("%s", result);
		/*
		 * A request frees the pages it has emptied when it gives
		 * a run up without having been short of memory, or gives
		 * way to another request.  The tester's thread takes
		 * what is free, and what it takes never moves: with a
		 * page of the run gone that way, a request is right to
		 * fail, and the round says nothing.  Not every round may
		 * go so.
		 */
		if (sscanf(result, "%d %*u moved %*u bad %*u taken %zu",
		    &err, &taken) == 2 && err != 0 && taken > 0) {
			printf("round %d void: %zu pages of a run were taken "
			    "meanwhile\n", round, taken);
			ATF_REQUIRE_MSG(++voids <= 2, "%s", result);
			continue;
		}
		ATF_REQUIRE_MSG(sscanf(result, "ok %llu moved %zu bad %zu",
		    &ns, &moved, &bad) == 3, "%s", result);
		ATF_CHECK_EQ_MSG(moved, pages, "%s", result);
		ATF_CHECK_EQ_MSG(bad, 0, "%s", result);
		short_of += n[0];
	}
	ATF_CHECK_MSG(short_of >= 1, "memory was not short in %d rounds",
	    round);
	(void)close(fd);
	(void)unlink(reclaim_path);
}

ATF_TC_WITH_CLEANUP(relocate_served);
ATF_TC_HEAD(relocate_served, tc)
{
	atf_tc_set_md_var(tc, "descr", "With no free page to move a run's "
	    "pages to, a request that may wait is served once the page "
	    "daemon has freed some; no page loses its contents");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate_served, tc)
{

	served("served", 64);
}
ATF_TC_CLEANUP(relocate_served, tc)
{

	release();
	(void)unlink(reclaim_path);
}

ATF_TC_WITH_CLEANUP(relocate_served_two);
ATF_TC_HEAD(relocate_served_two, tc)
{
	atf_tc_set_md_var(tc, "descr", "Two requests at once that both "
	    "have to wait for memory to move their runs' pages to are "
	    "both served");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate_served_two, tc)
{

	served("served2", 128);
}
ATF_TC_CLEANUP(relocate_served_two, tc)
{

	release();
	(void)unlink(reclaim_path);
}

ATF_TC_WITH_CLEANUP(relocate_served_same);
ATF_TC_HEAD(relocate_served_same, tc)
{
	atf_tc_set_md_var(tc, "descr", "Two requests at once for the same "
	    "run, which have to wait for memory to move its pages to and "
	    "each give it back at once, are both served: neither loses "
	    "to what the other has gathered of the run");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate_served_same, tc)
{

	served("served_same", 64);
}
ATF_TC_CLEANUP(relocate_served_same, tc)
{

	release();
	(void)unlink(reclaim_path);
}

ATF_TC_WITH_CLEANUP(relocate_wait);
ATF_TC_HEAD(relocate_wait, tc)
{
	atf_tc_set_md_var(tc, "descr", "With no free page to move pages to, "
	    "a request that may wait is served once the page daemon has "
	    "freed some, or fails; no page loses its contents");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate_wait, tc)
{
	const uint64_t waits = contig_count("waits for memory to relocate to");
	size_t len;
	char result[128];
	bool on;
	int fd;

	load();
	len = sizeof(on);
	if (sysctlbyname("vm.contig.relocate", &on, &len, NULL, 0) != 0 || !on)
		atf_tc_skip("pages are not relocated here");

	fd = reclaimable_file();

	/*
	 * Movable pages, then every free page taken, and the first ones
	 * the page daemon frees too: a run can only be made of the
	 * movable pages, and there is nowhere to move them until the page
	 * daemon has freed more of the file's.
	 *
	 * Whether the request is then served depends on the machine:
	 * where the movable pages lie (pages taken in between them rule
	 * out the runs they are in), and how the page daemon gets on.  It
	 * may fail for want of memory; what it must not do is hang, or
	 * cost a page its contents.
	 */
	op("fill_movable", 10, result, sizeof(result));
	printf("fill_movable 10%%: %s\n", result);
	if (strstr(result, "not mapped") != NULL)
		atf_tc_skip("%s", result);
	op("squeeze", 256, result, sizeof(result));
	printf("256 pages, may wait: %s\n", result);
	printf("waits: %" PRIu64 "\n",
	    contig_count("waits for memory to relocate to") - waits);
	ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0 ||
	    strncmp(result, "12 ", 3) == 0, "%s", result);
	op("verify", 1, result, sizeof(result));
	printf("%s\n", result);
	ATF_CHECK_MSG(strstr(result, " bad 0") != NULL, "after: %s", result);
	release();
	(void)close(fd);
	(void)unlink(reclaim_path);
}
ATF_TC_CLEANUP(relocate_wait, tc)
{

	release();
	(void)unlink(reclaim_path);
}

ATF_TC_WITH_CLEANUP(unmovable);
ATF_TC_HEAD(unmovable, tc)
{
	atf_tc_set_md_var(tc, "descr", "With memory fragmented by pages that "
	    "cannot move, a request that may wait fails without taking the "
	    "system's free memory first");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(unmovable, tc)
{
	char result[128];
	uint64_t runs;
	bool on;
	size_t len = sizeof(on);

	load();
	if (sysctlbyname("vm.contig.relocate", &on, &len, NULL, 0) != 0 || !on)
		atf_tc_skip("pages are not relocated here");
	op("fragment", 100, result, sizeof(result));
	printf("fragment 100%%: %s\n", result);
	runs = contig_count("aggressive loop runs");
	/* More than what the fragmenter leaves free in one piece, mostly. */
	op("alloc", -4096, result, sizeof(result));
	printf("4096 pages, may wait: %s\n", result);
	ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0 ||
	    strncmp(result, "12 ", 3) == 0, "%s", result);
	ATF_CHECK_EQ_MSG(contig_count("aggressive loop runs"), runs,
	    "the aggressive loop ran");
	release();
}
ATF_TC_CLEANUP(unmovable, tc)
{

	release();
}

ATF_TC(relocate_status);
ATF_TC_HEAD(relocate_status, tc)
{
	atf_tc_set_md_var(tc, "descr", "A relocated page keeps its dirty "
	    "state: an unknown one, as of a page read back from swap, is "
	    "not made clean");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(relocate_status, tc)
{
	char result[128];

	load();
	op("relocate_status", 1, result, sizeof(result));
	printf("%s\n", result);
	if (strncmp(result, "skip: ", 6) == 0)
		atf_tc_skip("%s", result + 6);
	ATF_CHECK_MSG(strcmp(result, "ok") == 0, "%s", result);
}

ATF_TC_WITH_CLEANUP(relocate_anon);
ATF_TC_HEAD(relocate_anon, tc)
{
	atf_tc_set_md_var(tc, "descr", "A process's memory keeps its "
	    "contents while the process writes it and runs are made out of "
	    "the pages it lies in");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate_anon, tc)
{
	const size_t pgsz = sysconf(_SC_PAGESIZE);
	struct uvmexp_sysctl u;
	size_t len = sizeof(u), npages, n;
	volatile uint64_t *mem;
	uint64_t gen, bad = 0, moved;
	char result[128];
	sigset_t set;
	int pfd[2], status, sig;
	pid_t pid;
	char c;

	/* The child says when it has filled its memory. */
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	ATF_REQUIRE_EQ(sigprocmask(SIG_BLOCK, &set, NULL), 0);

	(void)fragment_movable();

	/*
	 * Half of what is free now: it lies in the gaps between the held
	 * pages, so every run made from here on has our pages in it.
	 */
	ATF_REQUIRE_EQ(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0), 0);
	npages = (size_t)u.free / 2;
	mem = mmap(NULL, npages * pgsz, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE_MSG(mem != MAP_FAILED, "mmap %zu pages: %s", npages,
	    strerror(errno));
	ATF_REQUIRE_EQ(pipe(pfd), 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		/*
		 * Each pass checks what the last one wrote in each page
		 * and writes anew, until the parent closes the pipe.
		 */
		const size_t step = pgsz / sizeof(*mem);

		close(pfd[1]);
		(void)fcntl(pfd[0], F_SETFL, O_NONBLOCK);
		for (n = 0; n < npages; n++)
			mem[n * step] = pattern(n, 0);
		(void)kill(getppid(), SIGUSR1);		/* filled */
		for (gen = 0;; gen++) {
			for (n = 0; n < npages; n++) {
				if (mem[n * step] != pattern(n, gen))
					bad++;
				mem[n * step] = pattern(n, gen + 1);
			}
			if (read(pfd[0], &c, 1) == 0)
				break;
		}
		for (n = 0; n < npages; n++) {
			if (mem[n * step] != pattern(n, gen + 1))
				bad++;
		}
		printf("child: %" PRIu64 " passes over %zu pages, %" PRIu64
		    " bad\n", gen + 1, npages, bad);
		fflush(stdout);
		_exit(bad != 0);
	}
	close(pfd[0]);
	ATF_REQUIRE_EQ(sigwait(&set, &sig), 0);
	moved = sweep("anon pages relocated");
	ATF_CHECK_MSG(moved >= npages / 8, "%" PRIu64 " anon pages relocated, "
	    "of the child's %zu", moved, npages);
	close(pfd[1]);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "the child's memory changed under it (status %#x)", status);
	op("verify", 1, result, sizeof(result));
	printf("%s\n", result);
	ATF_CHECK_MSG(strstr(result, " bad 0") != NULL, "after: %s", result);
	release();
}
ATF_TC_CLEANUP(relocate_anon, tc)
{

	release();
}

ATF_TC_WITH_CLEANUP(relocate_file);
ATF_TC_HEAD(relocate_file, tc)
{
	atf_tc_set_md_var(tc, "descr", "A file's cached pages keep their "
	    "contents while runs are made out of the pages they lie in");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "900");
}
ATF_TC_BODY(relocate_file, tc)
{
	static const char path[] = "/var/tmp/t_contig.file";
	const size_t pgsz = sysconf(_SC_PAGESIZE);
	const size_t npages = 16384, step = pgsz / sizeof(uint64_t);
	volatile uint64_t *mem;
	uint64_t bad = 0, moved;
	char result[128];
	size_t n;
	int fd;

	(void)fragment_movable();

	/*
	 * A file written now has its pages in the gaps between the held
	 * pages.  Not in the work directory: that may be memory itself.
	 */
	ATF_REQUIRE_MSG((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600))
	    != -1, "%s: %s", path, strerror(errno));
	ATF_REQUIRE_EQ(ftruncate(fd, npages * pgsz), 0);
	mem = mmap(NULL, npages * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE(mem != MAP_FAILED);
	for (n = 0; n < npages; n++)
		mem[n * step] = pattern(n, 1);
	ATF_REQUIRE_EQ(msync(__UNVOLATILE(mem), npages * pgsz, MS_SYNC), 0);

	moved = sweep("file pages relocated");
	ATF_CHECK_MSG(moved >= npages / 8, "%" PRIu64 " file pages relocated, "
	    "of the file's %zu", moved, npages);
	for (n = 0; n < npages; n++) {
		if (mem[n * step] != pattern(n, 1))
			bad++;
	}
	printf("%zu pages of the file checked, %" PRIu64 " bad\n", npages,
	    bad);
	ATF_CHECK_EQ(bad, 0);
	op("verify", 1, result, sizeof(result));
	ATF_CHECK_MSG(strstr(result, " bad 0") != NULL, "after: %s", result);
	(void)munmap(__UNVOLATILE(mem), npages * pgsz);
	(void)close(fd);
	(void)unlink(path);
	release();
}
ATF_TC_CLEANUP(relocate_file, tc)
{

	(void)unlink("/var/tmp/t_contig.file");
	release();
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, report);
	ATF_TP_ADD_TC(tp, counters);
	ATF_TP_ADD_TC(tp, fragmented);
	ATF_TP_ADD_TC(tp, straddle);
	ATF_TP_ADD_TC(tp, relocate);
	ATF_TP_ADD_TC(tp, relocate_served);
	ATF_TP_ADD_TC(tp, relocate_served_two);
	ATF_TP_ADD_TC(tp, relocate_served_same);
	ATF_TP_ADD_TC(tp, relocate_wait);
	ATF_TP_ADD_TC(tp, unmovable);
	ATF_TP_ADD_TC(tp, relocate_anon);
	ATF_TP_ADD_TC(tp, relocate_status);
	ATF_TP_ADD_TC(tp, relocate_file);
	return atf_no_error();
}
