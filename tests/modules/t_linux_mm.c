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
 * Memory in the DRM compat layer -- the Linux DMA API and scatterlists
 * on real bus_dma(9) tags, pages, vmap, ioremap -- tested in the kernel
 * by the linux_mm_tester module (which needs drmkms_linux).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/mman.h>
#include <sys/module.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/linux_mm_tester/linux_mm_tester.kmod"
#define	MODULE_NAME	"linux_mm_tester"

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
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.linux_mm_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.linux_mm_test.result", result,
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

TC(masks, 1, "DMA masks: 32/64-bit tags, subregions, refusal of tiny "
    "masks, addressing_limited, segment size")
TC(single, 2, "dma_map_page within the mask maps 1:1; beyond a 32-bit "
    "mask it fails cleanly (no bounce); dma_map_resource")
TC(table, 3, "scatterlist tables from pages: contiguous runs merge up to "
    "the segment size, long tables chain, the page iterator returns them")
TC(map_table, 4, "dma_map_sgtable: segments cover the table, 1:1 "
    "addresses, sync, unmap")
TC(coherent, 5, "dma_alloc_coherent zeroed, in the mask, mapped; "
    "dma_alloc_wc pages write-combining, back to write-back when freed")
TC(pages, 6, "alloc_pages: zeroed, contiguous, naturally aligned, "
    "below 4GB with GFP_DMA32; get_zeroed_page; too large an order fails")
TC(page_fields, 7, "struct page's lru/private/mapping overlay vm_page "
    "fields; pages freed after use come back clean")
TC(vmap, 8, "vmap maps pages contiguously; a write-combining page is "
    "mapped write-combining whatever the protection says")
TC(ioremap, 9, "ioremap/ioremap_wc map device memory uncached/"
    "write-combining, refuse RAM; memremap(WB) of RAM is the direct map")
TC(shmem, 10, "shmem files: data kept across references, references "
    "nest, truncation frees whole pages and zeroes partial ones")
TC(shmem_swap, 11, "shmem pages go to swap under memory pressure and "
    "come back intact; reading a page frees its own swap copy and no "
    "other; truncation frees the swap of paged-out pages (needs swap; "
    "holds most free memory for a while)")
TC(shmem_dma32, 12, "a read with __GFP_DMA32 moves a page above 4GB "
    "below it, contents intact")
TC(shmem_loaned, 14, "wiring a shmem page on loan gives the object a "
    "copy; the borrower keeps the loaned page and its data")
TC(swap_sync, 15, "a synchronous swap write completes once and the "
    "slots read back what was written")
TC(vmalloc, 13, "vmalloc: page-aligned, recognized, walked page by page; "
    "kvmalloc/kvrealloc/kvfree across the kmalloc/vmalloc boundary")
TC(vmap_owned, 16, "is_vmalloc_addr knows vmap and ioremap addresses; "
    "vfree of a VM_MAP_PUT_PAGES mapping puts its pages")
TC(bh_disable, 17, "no tasklet runs on the CPU between local_bh_disable "
    "and local_bh_enable, nested too; irqs_disabled")
TC(gup, 18, "pin_user_pages and get_user_pages: the process's own pages, "
    "with and without the mmap lock, in part, and after it unmapped them")
TC(userptr, 19, "interval notifiers and hmm_range_fault: calls, retries, and "
    "pages that stay until the device is idle")

/*
 * mmap of Linux files: the module's test file (see linux_mm_tester.c)
 * mapped and faulted from user space.
 */
#define	NPAGES	8

static long pgsz;

static int
newfd(const char *node)
{
	char name[64];
	size_t len;
	int fd;

	load();
	pgsz = sysconf(_SC_PAGESIZE);
	snprintf(name, sizeof(name), "kern.linux_mm_test.%s", node);
	len = sizeof(fd);
	ATF_REQUIRE_EQ_MSG(sysctlbyname(name, &fd, &len, NULL, 0), 0,
	    "%s: %s", name, strerror(errno));
	return fd;
}

/* The value of counter `what' in the module's mmap_stats.  */
static unsigned
stat(const char *what)
{
	char buf[256], *p;
	size_t len = sizeof(buf);

	ATF_REQUIRE_EQ(sysctlbyname("kern.linux_mm_test.mmap_stats", buf,
		&len, NULL, 0), 0);
	p = strstr(buf, what);
	ATF_REQUIRE_MSG(p != NULL, "%s not in \"%s\"", what, buf);
	return (unsigned)strtoul(p + strlen(what) + 1, NULL, 10);
}

static int64_t
cachemode(const void *va)
{
	int64_t v = (int64_t)(uintptr_t)va, r;
	size_t len = sizeof(r);

	ATF_REQUIRE_EQ(sysctlbyname("kern.linux_mm_test.ptebits", NULL, NULL,
		&v, sizeof(v)), 0);
	ATF_REQUIRE_EQ(sysctlbyname("kern.linux_mm_test.ptebits", &r, &len,
		NULL, 0), 0);
	return r;
}

static void
check_page(const char *p, int i)
{
	ATF_CHECK_EQ_MSG(p[i * pgsz], 'a' + i, "page %d: %#x", i,
	    (unsigned char)p[i * pgsz]);
	ATF_CHECK_EQ(p[i * pgsz + pgsz - 1], 'a' + i);
}

/* Run fn in a child; return the signal that killed it, or 0.  */
static int
in_child(void (*fn)(char *), char *p)
{
	pid_t pid;
	int status;

	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		(*fn)(p);
		_exit(0);
	}
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	if (WIFSIGNALED(status))
		return WTERMSIG(status);
	ATF_REQUIRE_EQ_MSG(WEXITSTATUS(status), 0, "child failed");
	return 0;
}

ATF_TC(mmap_fault);
ATF_TC_HEAD(mmap_fault, tc)
{
	atf_tc_set_md_var(tc, "descr", "mmap of a Linux file: ->fault "
	    "enters pages (prefault, retry after mmap_read_unlock, NOPAGE), "
	    "writes go through, a write-combining page is mapped so, "
	    "->close and release balance");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_fault, tc)
{
	char *p;
	int fd, i;

	fd = newfd("mmapfd");
	p = mmap(NULL, NPAGES * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	for (i = 0; i < NPAGES; i++)
		check_page(p, i);
	p[pgsz + 10] = 'X';
	ATF_CHECK_EQ(p[pgsz + 10], 'X');
	ATF_CHECK_EQ(cachemode(p), 0);
	ATF_CHECK_EQ(cachemode(p + 7 * pgsz), 1);
	ATF_CHECK_EQ(stat("retries"), 1);
	ATF_CHECK_EQ(stat("nopages"), 1);
	ATF_CHECK_EQ(stat("prefaults"), 1);
	ATF_REQUIRE_EQ(munmap(p, NPAGES * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("mmaps"), 1);
	ATF_CHECK_EQ(stat("closes"), stat("opens") + 1);
	ATF_CHECK_EQ(stat("releases"), 1);
}

static void
touch_page8(char *p)
{
	volatile char c = p[8 * pgsz];

	(void)c;
}

ATF_TC(mmap_sigbus);
ATF_TC_HEAD(mmap_sigbus, tc)
{
	atf_tc_set_md_var(tc, "descr", "a fault the handler refuses "
	    "(VM_FAULT_SIGBUS) is SIGBUS; private writable mappings refused");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_sigbus, tc)
{
	char *p;
	int fd;

	fd = newfd("mmapfd");
	ATF_CHECK(mmap(NULL, pgsz, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd,
	    0) == MAP_FAILED);
	p = mmap(NULL, (NPAGES + 1) * pgsz, PROT_READ, MAP_SHARED, fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	ATF_CHECK_EQ(in_child(touch_page8, p), SIGBUS);
	check_page(p, 0);
	ATF_REQUIRE_EQ(munmap(p, (NPAGES + 1) * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("releases"), 1);
}

static void
read_all_but_3(char *p)
{
	int i;

	for (i = 0; i < NPAGES; i++)
		if (i != 3 && p[i * pgsz] != 'a' + i)
			_exit(1);
}

static void
touch_page3(char *p)
{
	volatile char c = p[3 * pgsz];

	(void)c;
}

ATF_TC(mmap_split_fork);
ATF_TC_HEAD(mmap_split_fork, tc)
{
	atf_tc_set_md_var(tc, "descr", "a mapping split by munmap and "
	    "mprotect and copied by fork keeps working after the children "
	    "are gone, even where ->close clears the VMA's private data as "
	    "TTM's does; a prefault into the unmapped hole is skipped; the "
	    "driver sees one VMA: no ->open, one ->close");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_split_fork, tc)
{
	char *p;
	int fd, i;

	fd = newfd("mmapfd");
	p = mmap(NULL, NPAGES * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	ATF_REQUIRE_EQ(munmap(p + 3 * pgsz, pgsz), 0);
	ATF_REQUIRE_EQ(mprotect(p + 5 * pgsz, pgsz, PROT_READ), 0);
	check_page(p, 2);		/* prefaults page 3: not mapped */
	ATF_CHECK_EQ(in_child(touch_page3, p), SIGSEGV);
	ATF_CHECK_EQ(in_child(read_all_but_3, p), 0);
	/* The children's copies are gone: the parent's must still fault.  */
	for (i = 0; i < NPAGES; i++)
		if (i != 3)
			check_page(p, i);
	ATF_CHECK_EQ(stat("orphans"), 0);
	ATF_CHECK_EQ(stat("opens"), 0);
	ATF_CHECK_EQ(stat("closes"), 0);
	ATF_REQUIRE_EQ(munmap(p, NPAGES * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("closes"), 1);
	ATF_CHECK_EQ(stat("releases"), 1);
}

ATF_TC(mmap_remap);
ATF_TC_HEAD(mmap_remap, tc)
{
	atf_tc_set_md_var(tc, "descr", "pages entered at mmap time "
	    "(remap_pfn_range) are mapped at fault time without ->fault");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_remap, tc)
{
	char *p;
	int fd, i;

	fd = newfd("mmapfd_remap");
	p = mmap(NULL, NPAGES * pgsz, PROT_READ, MAP_SHARED, fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	for (i = 0; i < NPAGES; i++)
		check_page(p, i);
	ATF_CHECK_EQ(stat("faults"), 0);
	ATF_REQUIRE_EQ(munmap(p, NPAGES * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("releases"), 1);
}

/* Move page i (-1: all) in the test file and revoke its mappings.  */
static void
revoke_page(int i)
{
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.linux_mm_test.mmap_revoke",
		NULL, NULL, &i, sizeof(i)), 0, "revoke: %s", strerror(errno));
}

static void
check_moved(const char *p, int i, bool moved)
{
	char want = (moved ? 'A' : 'a') + i;

	ATF_CHECK_EQ_MSG(p[i * pgsz], want, "page %d: %c, want %c", i,
	    p[i * pgsz], want);
}

ATF_TC(mmap_revoke);
ATF_TC_HEAD(mmap_revoke, tc)
{
	atf_tc_set_md_var(tc, "descr", "unmap_mapping_range removes the "
	    "mappings of a range: the next access faults and sees the moved "
	    "page; the rest stays mapped");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_revoke, tc)
{
	char *p;
	int fd, i;

	fd = newfd("mmapfd");
	p = mmap(NULL, NPAGES * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	for (i = 0; i < NPAGES; i++)
		check_page(p, i);
	revoke_page(2);
	for (i = 0; i < NPAGES; i++)
		check_moved(p, i, i == 2);
	revoke_page(-1);
	for (i = 0; i < NPAGES; i++)
		check_moved(p, i, true);
	ATF_REQUIRE_EQ(munmap(p, NPAGES * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("releases"), 1);
}

ATF_TC(mmap_revoke_fork_split);
ATF_TC_HEAD(mmap_revoke_fork_split, tc)
{
	atf_tc_set_md_var(tc, "descr", "revocation reaches a forked child's "
	    "mapping and both pieces of a mapping split by munmap");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_revoke_fork_split, tc)
{
	char *p;
	int fd, i, tochild[2], toparent[2], status;
	char c;
	pid_t pid;

	fd = newfd("mmapfd");
	p = mmap(NULL, NPAGES * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	ATF_REQUIRE_EQ(munmap(p + 3 * pgsz, pgsz), 0);	/* split */
	for (i = 0; i < NPAGES; i++)
		if (i != 3)
			check_page(p, i);
	ATF_REQUIRE_EQ(pipe(tochild), 0);
	ATF_REQUIRE_EQ(pipe(toparent), 0);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		/* Fault everything in, report, wait, check the moves.  */
		for (i = 0; i < NPAGES; i++)
			if (i != 3 && p[i * pgsz] != 'a' + i)
				_exit(1);
		(void)write(toparent[1], "x", 1);
		if (read(tochild[0], &c, 1) != 1)
			_exit(2);
		for (i = 0; i < NPAGES; i++)
			if (i != 3 && p[i * pgsz] != 'A' + i)
				_exit(3);
		_exit(0);
	}
	ATF_REQUIRE_EQ(read(toparent[0], &c, 1), 1);
	revoke_page(-1);
	ATF_REQUIRE_EQ(write(tochild[1], "x", 1), 1);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "child saw stale pages (status %#x)", status);
	for (i = 0; i < NPAGES; i++)
		if (i != 3)
			check_moved(p, i, true);
	ATF_REQUIRE_EQ(munmap(p, NPAGES * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("closes"), stat("opens") + 1);
	ATF_CHECK_EQ(stat("releases"), 1);
}

ATF_TC(mmap_revoke_mremap);
ATF_TC_HEAD(mmap_revoke_mremap, tc)
{
	atf_tc_set_md_var(tc, "descr", "revocation follows a mapping moved "
	    "by mremap");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mmap_revoke_mremap, tc)
{
	char *p, *q;
	int fd, i;

	fd = newfd("mmapfd");
	p = mmap(NULL, NPAGES * pgsz, PROT_READ, MAP_SHARED, fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	for (i = 0; i < NPAGES; i++)
		check_page(p, i);
	q = mremap(p, NPAGES * pgsz, NULL, NPAGES * pgsz, 0);
	ATF_REQUIRE_MSG(q != MAP_FAILED, "mremap: %s", strerror(errno));
	for (i = 0; i < NPAGES; i++)
		check_page(q, i);
	revoke_page(5);
	for (i = 0; i < NPAGES; i++)
		check_moved(q, i, i == 5);
	ATF_REQUIRE_EQ(munmap(q, NPAGES * pgsz), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_CHECK_EQ(stat("releases"), 1);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, masks);
	ATF_TP_ADD_TC(tp, single);
	ATF_TP_ADD_TC(tp, table);
	ATF_TP_ADD_TC(tp, map_table);
	ATF_TP_ADD_TC(tp, coherent);
	ATF_TP_ADD_TC(tp, pages);
	ATF_TP_ADD_TC(tp, page_fields);
	ATF_TP_ADD_TC(tp, vmap);
	ATF_TP_ADD_TC(tp, ioremap);
	ATF_TP_ADD_TC(tp, shmem);
	ATF_TP_ADD_TC(tp, shmem_swap);
	ATF_TP_ADD_TC(tp, shmem_dma32);
	ATF_TP_ADD_TC(tp, shmem_loaned);
	ATF_TP_ADD_TC(tp, swap_sync);
	ATF_TP_ADD_TC(tp, vmalloc);
	ATF_TP_ADD_TC(tp, vmap_owned);
	ATF_TP_ADD_TC(tp, bh_disable);
	ATF_TP_ADD_TC(tp, gup);
	ATF_TP_ADD_TC(tp, userptr);
	ATF_TP_ADD_TC(tp, mmap_fault);
	ATF_TP_ADD_TC(tp, mmap_sigbus);
	ATF_TP_ADD_TC(tp, mmap_split_fork);
	ATF_TP_ADD_TC(tp, mmap_remap);
	ATF_TP_ADD_TC(tp, mmap_revoke);
	ATF_TP_ADD_TC(tp, mmap_revoke_fork_split);
	ATF_TP_ADD_TC(tp, mmap_revoke_mremap);
	return atf_no_error();
}
