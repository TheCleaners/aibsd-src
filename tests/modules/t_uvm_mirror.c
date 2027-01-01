/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * uvm_mirror(9): memory of a process that a device uses for as long as the
 * process has it.  The module uvm_mirror_tester is driver and device.
 *
 * The rules tested everywhere: what the device has is what the process has
 * at that address; if the process changes that, the device has nothing, and
 * can get the new pages; and no page that the device has is free or not
 * pinned, which the module looks at whenever the device uses one.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <uvm/uvm_extern.h>

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <atf-c.h>

#include "load.h"
#include "uvm_mirror_tester/uvm_mirror_test.h"

#define	MODULE_PATH							\
	"/usr/tests/modules/uvm_mirror_tester/uvm_mirror_tester.kmod"

#define	RD	1
#define	RW	3

/* enum uvm_mirror_why */
enum { UNMAP, PROTECT, CLEAR, FORK, EXIT, RECLAIM };

static size_t pgsz;

#define	WORDS		(pgsz / sizeof(uint64_t))
#define	PAT(i, k)	(((uint64_t)(k) << 32 | (uint32_t)(i)) * \
			    0x9e3779b97f4a7c15ULL)

static int
request(struct mir_req *mr)
{
	size_t len = sizeof(*mr);

	if (sysctlbyname("kern.uvm_mirror_test.op", mr, &len, mr,
	    sizeof(*mr)) == -1)
		return errno;
	return mr->mr_error;
}

static int
dev_open(volatile void *va, size_t npages, int flags)
{
	struct mir_req mr = { .mr_op = MIR_OPEN, .mr_va = (uintptr_t)va,
	    .mr_len = npages * pgsz, .mr_flags = flags };
	const int error = request(&mr);

	ATF_REQUIRE_EQ_MSG(error, 0, "open: %s", strerror(error));
	return mr.mr_id;
}

static int
dev_fault(int id, size_t first, size_t npages)
{
	struct mir_req mr = { .mr_op = MIR_FAULT, .mr_id = id,
	    .mr_off = first * pgsz, .mr_len = npages * pgsz };

	return request(&mr);
}

static int
op(int id, int what, uint32_t count)
{
	struct mir_req mr = { .mr_op = what, .mr_id = id, .mr_count = count };

	return request(&mr);
}

static struct mir_req
info(int id, size_t page)
{
	struct mir_req mr = { .mr_op = MIR_INFO, .mr_id = id,
	    .mr_off = page * pgsz };
	const int error = request(&mr);

	ATF_REQUIRE_EQ_MSG(error, 0, "info: %s", strerror(error));
	return mr;
}

static uint32_t
page_state(uint64_t pa)
{
	struct mir_req mr = { .mr_op = MIR_PAGE, .mr_pa = pa };
	const int error = request(&mr);

	ATF_REQUIRE_EQ_MSG(error, 0, "page: %s", strerror(error));
	return mr.mr_state;
}

static int
dev_read(int id, size_t page, uint64_t *vp)
{
	struct mir_req mr = { .mr_op = MIR_READ, .mr_id = id,
	    .mr_off = page * pgsz };
	const int error = request(&mr);

	*vp = mr.mr_value;
	return error;
}

static int
dev_write(int id, size_t page, uint64_t v)
{
	struct mir_req mr = { .mr_op = MIR_WRITE, .mr_id = id,
	    .mr_off = page * pgsz, .mr_value = v };

	return request(&mr);
}

/* The device has all of [first, first + n), and sees pattern k there. */
#define	DEV_SEES(id, first, n, k) do {					\
	for (size_t i_ = (first); i_ < (size_t)(first) + (n); i_++) {	\
		uint64_t v_;						\
		const int e_ = dev_read(id, i_, &v_);			\
		ATF_REQUIRE_EQ_MSG(e_, 0, "page %zu: %s", i_,		\
		    strerror(e_));					\
		ATF_REQUIRE_EQ_MSG(v_, PAT(i_, k), "page %zu", i_);	\
	}								\
} while (0)

#define	DEV_GETS(id, first, n) do {					\
	const int e_ = dev_fault(id, first, n);				\
	ATF_REQUIRE_EQ_MSG(e_, 0, "fault: %s", strerror(e_));		\
} while (0)

static void
dev_close(int id)
{
	const int error = op(id, MIR_CLOSE, 0);

	ATF_CHECK_EQ_MSG(error, 0, "the device had pages it must not have");
}

static long
get(const char *name)
{
	long v;
	size_t len = sizeof(v);

	ATF_REQUIRE_EQ_MSG(sysctlbyname(name, &v, &len, NULL, 0), 0, "%s: %s",
	    name, strerror(errno));
	return v;
}

static long
mirrored(void)
{

	return get("vm.pin.mirrored");
}

static volatile uint64_t *
map(void *at, size_t npages, int how, int fd)
{
	void *p;

	p = mmap(at, npages * pgsz, PROT_READ | PROT_WRITE,
	    how | (at != NULL ? MAP_FIXED : 0) | (fd == -1 ? MAP_ANON : 0),
	    fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	return p;
}

static void
fill(volatile uint64_t *p, size_t npages, int k)
{

	for (size_t i = 0; i < npages; i++)
		p[i * WORDS] = PAT(i, k);
}

/* It and the process see each other's writes. */
#define	TOGETHER(p, id, n, k) do {					\
	fill(p, n, k);							\
	DEV_SEES(id, 0, n, k);						\
	for (size_t j_ = 0; j_ < (size_t)(n); j_++)			\
		ATF_REQUIRE_EQ(dev_write(id, j_, PAT(j_, (k) + 1)), 0);	\
	for (size_t j_ = 0; j_ < (size_t)(n); j_++)			\
		ATF_REQUIRE_EQ_MSG((p)[j_ * WORDS], PAT(j_, (k) + 1),	\
		    "page %zu", j_);					\
} while (0)

static long mirrored_before, orphaned_before;

static void
begin(void)
{
	size_t len;

	pgsz = sysconf(_SC_PAGESIZE);
	if (sysctlbyname("kern.uvm_mirror_test.op", NULL, &len, NULL, 0) == -1
	    && errno == ENOENT)
		load_tester(MODULE_PATH);
	mirrored_before = mirrored();
	orphaned_before = get("vm.pin.orphaned");
}

static void
end(void)
{

	ATF_CHECK_EQ_MSG(mirrored(), mirrored_before,
	    "mirrored %ld, was %ld", mirrored(), mirrored_before);
	ATF_CHECK_EQ_MSG(get("vm.pin.orphaned"), orphaned_before,
	    "orphaned %ld, was %ld", get("vm.pin.orphaned"), orphaned_before);
}

#define	MIR_TC(name, text)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", text);				\
	atf_tc_set_md_var(tc, "require.user", "root");			\
	atf_tc_set_md_var(tc, "timeout", "900");			\
}									\
static void name##_test(void);						\
ATF_TC_BODY(name, tc)							\
{									\
	begin();							\
	name##_test();							\
	end();								\
}									\
static void								\
name##_test(void)

MIR_TC(basic, "The process and the device share the pages")
{
	const size_t n = 700;		/* more than a batch */
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	uint64_t v;
	int id;

	id = dev_open(p, n, RW);
	ATF_CHECK_EQ(dev_read(id, 0, &v), EFAULT);
	fill(p, n / 2, 1);
	DEV_GETS(id, 0, n);
	ATF_CHECK_EQ(mirrored(), mirrored_before + (long)n);
	DEV_SEES(id, 0, n / 2, 1);
	TOGETHER(p, id, n, 2);
	/* Once more: they are there already. */
	DEV_GETS(id, 0, n);
	ATF_CHECK_EQ(mirrored(), mirrored_before + (long)n);
	ATF_CHECK_EQ(info(id, 0).mr_calls, 0);
	dev_close(id);
	ATF_CHECK_EQ(p[0], PAT(0, 3));
}

MIR_TC(unmap, "The device loses what is unmapped, and gets what comes next")
{
	const size_t n = 16;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	struct mir_req mr;
	uint64_t v, pa;
	int id;

	fill(p, n, 1);
	id = dev_open(p, n, RW);
	DEV_GETS(id, 0, n);
	pa = info(id, 5).mr_pa;
	ATF_CHECK(page_state(pa) & MIR_S_PINNED);

	/* Part of it. */
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p + 4 * WORDS), 4 * pgsz), 0);
	mr = info(id, 0);
	ATF_CHECK_EQ(mr.mr_calls, 1);
	ATF_CHECK_EQ(mr.mr_why, UNMAP);
	ATF_CHECK_EQ(mr.mr_count, n - 4);
	ATF_CHECK_EQ(mirrored(), mirrored_before + (long)n - 4);
	ATF_CHECK_EQ(dev_read(id, 5, &v), EFAULT);
	DEV_SEES(id, 0, 4, 1);
	DEV_SEES(id, 8, 8, 1);
	ATF_CHECK_EQ(dev_fault(id, 0, n), EFAULT);

	/* Something else in its place, and over the rest. */
	map(__UNVOLATILE(p + 4 * WORDS), 4, MAP_SHARED, -1);
	DEV_GETS(id, 0, n);
	TOGETHER(p, id, n, 2);
	map(__UNVOLATILE(p), n, MAP_PRIVATE, -1);
	ATF_CHECK_EQ(info(id, 0).mr_count, 0);
	DEV_GETS(id, 0, n);
	ATF_REQUIRE_EQ(dev_read(id, 0, &v), 0);
	ATF_CHECK_EQ(v, 0);
	TOGETHER(p, id, n, 4);

	/* mremap(2) */
	p = mremap(__UNVOLATILE(p), n * pgsz, NULL, 2 * n * pgsz, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	dev_close(id);
}

MIR_TC(elsewhere, "Nobody is called for changes elsewhere")
{
	volatile uint64_t *p = map(NULL, 48, MAP_PRIVATE, -1);
	int id;

	fill(p, 48, 1);
	id = dev_open(p + 16 * WORDS, 16, RW);
	DEV_GETS(id, 0, 16);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), 16 * pgsz), 0);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p + 32 * WORDS), 16 * pgsz), 0);
	ATF_CHECK_EQ(info(id, 0).mr_calls, 0);
	ATF_CHECK_EQ(info(id, 0).mr_count, 16);
	dev_close(id);
}

MIR_TC(protect, "The device cannot write where the process cannot")
{
	const size_t n = 16;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	int id, ro;

	fill(p, n, 1);
	id = dev_open(p, n, RW);
	ro = dev_open(p, n, RD);
	DEV_GETS(id, 0, n);
	DEV_GETS(ro, 0, n);
	ATF_CHECK_EQ(dev_write(ro, 0, 0), EFAULT);
	ATF_REQUIRE_EQ(mprotect(__UNVOLATILE(p), n * pgsz, PROT_READ), 0);
	ATF_CHECK_EQ(info(id, 0).mr_count, 0);
	ATF_CHECK_EQ(info(id, 0).mr_why, PROTECT);
	ATF_CHECK_EQ(info(ro, 0).mr_count, 0);
	ATF_CHECK_EQ(dev_fault(id, 0, n), EFAULT);
	DEV_GETS(ro, 0, n);
	DEV_SEES(ro, 0, n, 1);
	ATF_REQUIRE_EQ(mprotect(__UNVOLATILE(p), n * pgsz, PROT_NONE), 0);
	ATF_CHECK_EQ(dev_fault(ro, 0, n), EFAULT);
	ATF_REQUIRE_EQ(mprotect(__UNVOLATILE(p), n * pgsz,
	    PROT_READ | PROT_WRITE), 0);
	DEV_GETS(id, 0, n);
	DEV_GETS(ro, 0, n);
	TOGETHER(p, id, n, 2);
	DEV_SEES(ro, 0, n, 3);
	dev_close(id);
	dev_close(ro);
}

static void
child_ok(pid_t pid)
{
	int status;

	ATF_REQUIRE(pid != -1);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_REQUIRE_EQ_MSG(status, 0, "child: status %#x", status);
}

MIR_TC(forks, "After fork the device goes on with the parent's pages")
{
	const size_t n = 16;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	volatile uint64_t *s = map(NULL, n, MAP_SHARED, -1);
	int id, ids, in[2], out[2];
	char c = 0;
	pid_t pid;

	fill(p, n, 1);
	fill(s, n, 1);
	id = dev_open(p, n, RW);
	ids = dev_open(s, n, RW);
	DEV_GETS(id, 0, n);
	DEV_GETS(ids, 0, n);
	ATF_REQUIRE_EQ(pipe(in), 0);
	ATF_REQUIRE_EQ(pipe(out), 0);
	fflush(NULL);
	if ((pid = fork()) == 0) {
		if (read(in[0], &c, 1) != 1)
			_exit(1);
		for (size_t i = 0; i < n; i++) {
			if (p[i * WORDS] != PAT(i, 1))
				_exit(2);
			p[i * WORDS] = PAT(i, 9);
			if (s[i * WORDS] != PAT(i, 5))
				_exit(3);
		}
		if (write(out[1], &c, 1) != 1 || read(in[0], &c, 1) != 1)
			_exit(4);
		for (size_t i = 0; i < n; i++)
			if (p[i * WORDS] != PAT(i, 9))
				_exit(5);
		_exit(0);
	}
	ATF_CHECK_EQ(info(id, 0).mr_count, 0);
	ATF_CHECK_EQ(info(id, 0).mr_why, FORK);
	/* Half of them the parent writes to first, half the device. */
	for (size_t i = 0; i < n / 2; i++)
		p[i * WORDS] = PAT(i, 1);
	DEV_GETS(id, 0, n);
	DEV_GETS(ids, 0, n);
	TOGETHER(p, id, n, 2);
	TOGETHER(s, ids, n, 4);
	ATF_REQUIRE_EQ(write(in[1], &c, 1), 1);
	ATF_REQUIRE_EQ(read(out[0], &c, 1), 1);
	DEV_SEES(id, 0, n, 3);
	TOGETHER(p, id, n, 6);
	ATF_REQUIRE_EQ(write(in[1], &c, 1), 1);
	child_ok(pid);
	dev_close(id);
	dev_close(ids);
}

/* A child that leaves its device behind and goes. */
static int
left_behind(volatile uint64_t *s, bool exec)
{
	pid_t pid;
	int id;

	fflush(NULL);
	if ((pid = fork()) == 0) {
		volatile uint64_t *p = map(NULL, 16, MAP_PRIVATE, -1);

		fill(p, 16, 1);
		s[0] = dev_open(p, 16, RW);
		if (dev_fault(s[0], 0, 16) != 0 ||
		    op(s[0], MIR_KEEP, 0) != 0)
			_exit(1);
		if (exec)
			execl("/usr/bin/true", "true", NULL);
		_exit(exec);
	}
	child_ok(pid);
	id = s[0];
	ATF_CHECK_EQ(info(id, 0).mr_why, EXIT);
	ATF_CHECK_EQ(info(id, 0).mr_count, 0);
	ATF_CHECK_EQ(mirrored(), mirrored_before);
	ATF_CHECK_EQ(dev_fault(id, 0, 16), ESRCH);
	return id;
}

MIR_TC(exits, "Nothing is left for the device when the process exits")
{
	volatile uint64_t *s = map(NULL, 1, MAP_SHARED, -1);

	dev_close(left_behind(s, false));
}

MIR_TC(execs, "Or runs another program")
{
	volatile uint64_t *s = map(NULL, 1, MAP_SHARED, -1);

	dev_close(left_behind(s, true));
}

MIR_TC(advice, "madvise(2) that takes the pages away")
{
	const size_t n = 16;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	uint64_t v;
	int id;

	fill(p, n, 1);
	id = dev_open(p, n, RW);
	DEV_GETS(id, 0, n);
	ATF_REQUIRE_EQ(madvise(__UNVOLATILE(p), n * pgsz, MADV_FREE), 0);
	ATF_CHECK_EQ(info(id, 0).mr_count, 0);
	ATF_CHECK_EQ(info(id, 0).mr_why, CLEAR);
	DEV_GETS(id, 0, n);
	ATF_REQUIRE_EQ(dev_read(id, 3, &v), 0);
	ATF_CHECK_EQ(v, p[3 * WORDS]);
	TOGETHER(p, id, n, 2);
	dev_close(id);
}

#define	FILENAME	"mirrorfile"

static void
cut_short(int fd, int flags)
{
	const size_t n = 16;
	volatile uint64_t *p;
	uint64_t v, pa;
	int id;

	ATF_REQUIRE_EQ(ftruncate(fd, n * pgsz), 0);
	p = map(NULL, n, MAP_SHARED, fd);
	fill(p, n, 1);
	id = dev_open(p, n, flags);
	DEV_GETS(id, 0, n);
	DEV_SEES(id, 0, n, 1);
	pa = info(id, 12).mr_pa;

	/* In the middle of a page. */
	ATF_REQUIRE_EQ(ftruncate(fd, 8 * pgsz + 100), 0);
	ATF_CHECK_EQ(info(id, 0).mr_why, CLEAR);
	ATF_CHECK_EQ(info(id, 0).mr_count, 9);
	ATF_CHECK_EQ(mirrored(), mirrored_before + 9);
	ATF_CHECK_EQ(dev_read(id, 9, &v), EFAULT);
	ATF_CHECK_EQ(page_state(pa) & MIR_S_PINNED, 0);
	DEV_SEES(id, 0, 9, 1);
	ATF_CHECK_EQ(dev_fault(id, 0, n), EFAULT);

	/* Longer again: new pages. */
	ATF_REQUIRE_EQ(ftruncate(fd, n * pgsz), 0);
	DEV_GETS(id, 0, n);
	DEV_SEES(id, 0, 9, 1);
	ATF_REQUIRE_EQ(dev_read(id, 9, &v), 0);
	ATF_CHECK_EQ(v, 0);
	if ((flags & 2) != 0)
		TOGETHER(p, id, n, 2);
	fill(p, n, 4);
	DEV_SEES(id, 0, n, 4);
	dev_close(id);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
}

MIR_TC(cut_shm, "A shared memory object is cut short")
{
	int fd;

	ATF_REQUIRE((fd = memfd_create("mirror", 0)) != -1);
	cut_short(fd, RW);
}

MIR_TC(cut_tmpfs, "A file of tmpfs is cut short")
{
	int fd;

	if (system("mkdir -p mnt && mount -t tmpfs -o -s16m tmpfs mnt") != 0)
		atf_tc_skip("no tmpfs");
	ATF_REQUIRE((fd = open("mnt/" FILENAME, O_RDWR | O_CREAT, 0600)) != -1);
	cut_short(fd, RW);
	close(fd);
	ATF_CHECK_EQ(system("umount mnt"), 0);
}

MIR_TC(cut_file, "A file is cut short that the device can only read")
{
	volatile uint64_t *p;
	int fd, id;

	ATF_REQUIRE((fd = open(FILENAME, O_RDWR | O_CREAT, 0600)) != -1);
	cut_short(fd, RD);
	/* Writing back would not notice the device. */
	p = map(NULL, 16, MAP_SHARED, fd);
	id = dev_open(p, 16, RW);
	ATF_CHECK_EQ(dev_fault(id, 0, 16), EOPNOTSUPP);
	dev_close(id);
}

MIR_TC(private_file, "A private mapping of a file")
{
	volatile uint64_t *p;
	int fd, id;

	ATF_REQUIRE((fd = open(FILENAME, O_RDWR | O_CREAT, 0600)) != -1);
	ATF_REQUIRE_EQ(ftruncate(fd, 16 * pgsz), 0);
	p = map(NULL, 16, MAP_SHARED, fd);
	fill(p, 16, 1);
	p = map(NULL, 16, MAP_PRIVATE, fd);
	id = dev_open(p, 16, RW);
	DEV_GETS(id, 0, 16);
	DEV_SEES(id, 0, 16, 1);
	TOGETHER(p, id, 16, 2);
	dev_close(id);
}

static double
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

MIR_TC(slow, "The process waits until the device has stopped")
{
	const size_t n = 16;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	double t;
	int id;

	fill(p, n, 1);
	id = dev_open(p, n, RW);
	DEV_GETS(id, 0, n);
	ATF_REQUIRE_EQ(op(id, MIR_DELAY, 300), 0);
	t = now();
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
	t = now() - t;
	ATF_CHECK_MSG(t >= 0.25, "munmap took %.3f s", t);
	dev_close(id);
}

MIR_TC(after, "A device that goes on after the driver has unsubscribed")
{
	const size_t n = 64;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1), *q;
	const size_t m = 32768;
	uint64_t pas[64], v;
	int id;

	fill(p, n, 1);
	id = dev_open(p, n, RW);
	DEV_GETS(id, 0, n);
	for (size_t i = 0; i < n; i++)
		pas[i] = info(id, i).mr_pa;
	ATF_REQUIRE_EQ(op(id, MIR_UNSUB, 0), 0);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
	ATF_CHECK_EQ(info(id, 0).mr_calls, 0);
	ATF_CHECK_EQ(get("vm.pin.orphaned"), orphaned_before + (long)n);

	/* Take and overwrite much memory: none of it is the device's. */
	for (int k = 0; k < 3; k++) {
		q = map(NULL, m, MAP_PRIVATE, -1);
		fill(q, m, 7);
		for (size_t i = 0; i < n; i++) {
			ATF_CHECK_EQ(page_state(pas[i]), MIR_S_PINNED);
			ATF_REQUIRE_EQ(dev_read(id, i, &v), 0);
			ATF_CHECK_EQ(v, PAT(i, 1));
			ATF_REQUIRE_EQ(dev_write(id, i, PAT(i, 1)), 0);
		}
		for (size_t i = 0; i < m; i++)
			ATF_REQUIRE_EQ(q[i * WORDS], PAT(i, 7));
		ATF_REQUIRE_EQ(munmap(__UNVOLATILE(q), m * pgsz), 0);
	}
	dev_close(id);
}

MIR_TC(many, "Many mirrors of the same memory")
{
	const size_t n = 32;
	volatile uint64_t *p = map(NULL, n, MAP_PRIVATE, -1);
	int id[20];

	fill(p, n, 1);
	/* All that begin at the same page, and those that begin before. */
	for (size_t i = 0; i < __arraycount(id); i++) {
		id[i] = dev_open(p + (i % 2) * i * WORDS, n - (i % 2) * i, RW);
		DEV_GETS(id[i], 0, n - (i % 2) * i);
	}
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p + 30 * WORDS), pgsz), 0);
	for (size_t i = 0; i < __arraycount(id); i++) {
		ATF_CHECK_EQ(info(id[i], 0).mr_calls, 1);
		ATF_CHECK_EQ(info(id[i], 0).mr_count, n - (i % 2) * i - 1);
	}
	for (size_t i = 0; i < __arraycount(id); i++)
		dev_close(id[i]);
}

static long max_before;

static void
set_max(long v)
{

	ATF_REQUIRE_EQ_MSG(sysctlbyname("vm.pin.mirrored_max", NULL, NULL, &v,
	    sizeof(v)), 0, "vm.pin.mirrored_max: %s", strerror(errno));
}

MIR_TC(limit, "vm.pin.mirrored_max")
{
	volatile uint64_t *p = map(NULL, 64, MAP_PRIVATE, -1);
	int id;

	fill(p, 64, 1);
	max_before = get("vm.pin.mirrored_max");
	id = dev_open(p, 64, RW);
	set_max(mirrored_before + 32);
	ATF_CHECK_EQ(dev_fault(id, 0, 64), ENOMEM);
	ATF_CHECK_EQ(dev_fault(id, 0, 32), 0);
	ATF_CHECK_EQ(dev_fault(id, 32, 1), ENOMEM);
	set_max(max_before);
	DEV_GETS(id, 0, 64);
	DEV_SEES(id, 0, 64, 1);
	dev_close(id);
}

static struct uvmexp_sysctl
memory(void)
{
	struct uvmexp_sysctl u;
	size_t len = sizeof(u);

	ATF_REQUIRE_EQ(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0), 0);
	return u;
}

#define	NMIRRORS	16

/*
 * Other memory, held by processes of its own: the mirrors and the rest
 * together may be more than one address space of 32 bits holds.  They
 * are forked before there is anything to share with them.  Each takes
 * its part when told, says so, and then reads it over and over until the
 * pipe "stop" is closed.
 */
#define	HOLD		((size_t)256 << 20)
#define	NHOLDERS	64

struct holders {
	int go[2], ready[2], stop[2];
	int n;
	pid_t pid[NHOLDERS];
};

static void __dead
holder(const struct holders *h, size_t npages, size_t first)
{
	volatile uint64_t *q;
	char c;

	(void)close(h->go[1]);
	(void)close(h->ready[0]);
	(void)close(h->stop[1]);
	if (read(h->go[0], &c, 1) != 1)
		_exit(0);
	q = mmap(NULL, npages * pgsz, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	if (q == MAP_FAILED)
		_exit(1);
	for (size_t i = 0; i < npages; i++)
		q[i * WORDS] = PAT(first + i, 2);
	if (write(h->ready[1], "", 1) != 1)
		_exit(3);
	for (size_t i = 0, k = 0;; i = (i + 7) % npages, k++) {
		if (q[i * WORDS] != PAT(first + i, 2))
			_exit(2);
		if (k % 64 == 0 && read(h->stop[0], &c, 1) == 0)
			_exit(0);
	}
}

static void
holders_fork(struct holders *h, size_t npages)
{
	const size_t each = HOLD / pgsz;

	ATF_REQUIRE((npages + each - 1) / each <= NHOLDERS);
	ATF_REQUIRE_EQ(pipe(h->go), 0);
	ATF_REQUIRE_EQ(pipe(h->ready), 0);
	ATF_REQUIRE_EQ(pipe(h->stop), 0);
	ATF_REQUIRE_EQ(fcntl(h->stop[0], F_SETFL, O_NONBLOCK), 0);
	h->n = 0;
	for (size_t first = 0; first < npages; first += each) {
		const pid_t pid = fork();

		ATF_REQUIRE(pid != -1);
		if (pid == 0)
			holder(h, npages - first < each ?
			    npages - first : each, first);
		h->pid[h->n++] = pid;
	}
	(void)close(h->ready[1]);
}

/* All of them take their parts, and have them. */
static void
holders_take(const struct holders *h)
{
	char c[NHOLDERS] = { 0 };

	ATF_REQUIRE_EQ(write(h->go[1], c, h->n), h->n);
	for (int i = 0; i < h->n; i++)
		ATF_REQUIRE_MSG(read(h->ready[0], c, 1) == 1,
		    "a holder of other memory died");
}

static void
holders_end(const struct holders *h)
{
	int status;

	(void)close(h->stop[1]);
	for (int i = 0; i < h->n; i++) {
		ATF_REQUIRE_EQ(waitpid(h->pid[i], &status, 0), h->pid[i]);
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "holder %d: wait status %#x", i, status);
	}
	(void)close(h->go[0]);
	(void)close(h->go[1]);
	(void)close(h->ready[0]);
	(void)close(h->stop[0]);
}

MIR_TC(pressure, "Mirrors and other memory together are more than there is")
{
	const struct uvmexp_sysctl u = memory();
	const int64_t swap = u.swpages - u.swpginuse;
	/* Half of memory, but 1 GB of an address space of 32 bits. */
	const size_t half = u.npages / 2;
	const size_t most = sizeof(void *) > 4 ? half :
	    ((size_t)1 << 30) / pgsz;
	const size_t each = (half < most ? half : most) / NMIRRORS;
	const size_t n = each * NMIRRORS;
	/*
	 * What can be had without paging out: free pages and those of
	 * files, which include what is inactive of them.
	 */
	const size_t m = u.free + u.filepages > u.npages ?
	    u.npages : u.free + u.filepages;
	const size_t want = m + swap / 4 - n;	/* besides the mirrors */
	volatile uint64_t *p;
	struct holders h;
	const struct timespec rounds_time = { .tv_sec = 20 };
	const long before = get("vm.pin.reclaims");
	uint64_t rounds[NMIRRORS], calls = 0;
	int id[NMIRRORS], idle = 0;
	double t0;

	if (swap * (int64_t)pgsz < (int64_t)256 << 20)
		atf_tc_skip("needs 256 MB of free swap space");
	if (m + swap / 4 <= n)
		atf_tc_skip("too little of memory is free or in files");
	printf("%zu MB mirrored, %zu MB besides, of %zu MB; %zu MB swap\n",
	    n * pgsz >> 20, want * pgsz >> 20, m * pgsz >> 20,
	    (size_t)swap * pgsz >> 20);
	holders_fork(&h, want);
	p = map(NULL, n, MAP_PRIVATE, -1);
	fill(p, n, 1);
	for (int i = 0; i < NMIRRORS; i++) {
		id[i] = dev_open(p + i * each * WORDS, each, RW);
		DEV_GETS(id[i], 0, each);
		/* It gets its pages back as soon as they are gone. */
		ATF_REQUIRE_EQ(op(id[i], MIR_RUN, 0), 0);
	}
	ATF_CHECK_EQ(get("vm.pin.reclaims"), before);

	t0 = now();
	holders_take(&h);
	printf("the other memory took %.1f s, %ld calls back\n", now() - t0,
	    get("vm.pin.reclaims") - before);
	ATF_CHECK_MSG(get("vm.pin.reclaims") > before, "no pressure");
	fflush(stdout);

	/* Both go on. */
	for (int i = 0; i < NMIRRORS; i++)
		rounds[i] = info(id[i], 0).mr_value;
	(void)nanosleep(&rounds_time, NULL);
	for (int i = 0; i < NMIRRORS; i++) {
		const struct mir_req mr = info(id[i], 0);

		calls += mr.mr_calls;
		if (mr.mr_value == rounds[i])
			idle++;
		printf("mirror %d: called back %u times, %" PRIu64
		    " rounds in 20 s\n", i, mr.mr_calls,
		    mr.mr_value - rounds[i]);
		ATF_CHECK_EQ(mr.mr_errors, 0);
	}
	ATF_CHECK_MSG(idle < NMIRRORS, "no device got anywhere");
	/* 20 s and some: with no pause it is a call for each tick. */
	ATF_CHECK_MSG(calls < NMIRRORS * 60, "%" PRIu64 " calls", calls);

	holders_end(&h);
	for (int i = 0; i < NMIRRORS; i++) {
		DEV_GETS(id[i], 0, each);
		dev_close(id[i]);
	}
	for (size_t i = 0; i < n; i++)
		ATF_REQUIRE_EQ_MSG(p[i * WORDS], PAT(i, 1), "page %zu", i);
}

#define	AREA	64
static volatile uint64_t *area;
static atomic_bool stop;
static int shmfd;

static void *
changer(void *arg)
{
	unsigned int seed = (uintptr_t)arg;
	size_t a, l;
	void *at;

	while (!atomic_load(&stop)) {
		a = rand_r(&seed) % AREA;
		l = 1 + rand_r(&seed) % (AREA - a);
		at = __UNVOLATILE(area + a * WORDS);
		switch (rand_r(&seed) % 8) {
		case 0:
			/* Not munmap: malloc might get the hole. */
			(void)mmap(at, l * pgsz, PROT_NONE,
			    MAP_ANON | MAP_FIXED | MAP_PRIVATE, -1, 0);
			break;
		case 1:
		case 2:
			(void)mmap(at, l * pgsz, PROT_READ | PROT_WRITE,
			    MAP_ANON | MAP_FIXED | MAP_PRIVATE, -1, 0);
			break;
		case 3:
			(void)mprotect(at, l * pgsz, PROT_READ);
			break;
		case 4:
			(void)mprotect(at, l * pgsz, PROT_READ | PROT_WRITE);
			break;
		case 5:
			(void)madvise(at, l * pgsz, MADV_FREE);
			break;
		case 6:
			(void)mmap(at, l * pgsz, PROT_READ | PROT_WRITE,
			    MAP_FIXED | MAP_SHARED, shmfd, a * pgsz);
			break;
		case 7:
			(void)ftruncate(shmfd, l * pgsz);
			(void)ftruncate(shmfd, AREA * pgsz);
			break;
		}
	}
	return NULL;
}

static void *
opener(void *arg)
{
	unsigned int seed = (uintptr_t)arg;
	int id;

	while (!atomic_load(&stop)) {
		const size_t a = rand_r(&seed) % AREA;
		const size_t l = 1 + rand_r(&seed) % (AREA - a);

		id = dev_open(area + a * WORDS, l, RW);
		(void)dev_fault(id, 0, l);
		if (rand_r(&seed) % 2)
			(void)op(id, MIR_UNSUB, 0);
		else
			(void)dev_fault(id, l / 2, l - l / 2);
		if (op(id, MIR_CLOSE, 0) != 0)
			return __UNCONST("the device had pages it must not");
	}
	return NULL;
}

static void *
forker(void *arg)
{
	pid_t pid;

	while (!atomic_load(&stop)) {
		if ((pid = fork()) == 0)
			_exit(0);
		if (pid != -1)
			(void)waitpid(pid, NULL, 0);
	}
	return NULL;
}

MIR_TC(stress, "Everything at once")
{
	void *(*const what[])(void *) = { changer, changer, changer, opener,
	    opener, opener, forker };
	pthread_t t[__arraycount(what)];
	int id[8];
	void *ret;

	area = map(NULL, AREA, MAP_PRIVATE, -1);
	ATF_REQUIRE((shmfd = memfd_create("mirror", 0)) != -1);
	ATF_REQUIRE_EQ(ftruncate(shmfd, AREA * pgsz), 0);
	for (size_t i = 0; i < __arraycount(id); i++) {
		id[i] = dev_open(area + i * 4 * WORDS, AREA / 2, RW);
		ATF_REQUIRE_EQ(op(id[i], MIR_RUN, 0), 0);
		if (i % 4 == 0)
			ATF_REQUIRE_EQ(op(id[i], MIR_DELAY, 10), 0);
	}
	for (size_t i = 0; i < __arraycount(t); i++)
		ATF_REQUIRE_EQ(pthread_create(&t[i], NULL, what[i],
		    (void *)(uintptr_t)(i + 1)), 0);
	sleep(60);
	atomic_store(&stop, true);
	for (size_t i = 0; i < __arraycount(t); i++) {
		ATF_REQUIRE_EQ(pthread_join(t[i], &ret), 0);
		ATF_CHECK_MSG(ret == NULL, "%s", (char *)ret);
	}
	map(__UNVOLATILE(area), AREA, MAP_PRIVATE, -1);
	for (size_t i = 0; i < __arraycount(id); i++) {
		const struct mir_req mr = info(id[i], 0);

		printf("mirror %zu: %u calls, %" PRIu64 " rounds\n", i,
		    mr.mr_calls, mr.mr_value);
		ATF_CHECK_EQ(mr.mr_errors, 0);
		DEV_GETS(id[i], 0, AREA / 2);
		dev_close(id[i]);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, basic);
	ATF_TP_ADD_TC(tp, unmap);
	ATF_TP_ADD_TC(tp, elsewhere);
	ATF_TP_ADD_TC(tp, protect);
	ATF_TP_ADD_TC(tp, forks);
	ATF_TP_ADD_TC(tp, exits);
	ATF_TP_ADD_TC(tp, execs);
	ATF_TP_ADD_TC(tp, advice);
	ATF_TP_ADD_TC(tp, cut_shm);
	ATF_TP_ADD_TC(tp, cut_tmpfs);
	ATF_TP_ADD_TC(tp, cut_file);
	ATF_TP_ADD_TC(tp, private_file);
	ATF_TP_ADD_TC(tp, slow);
	ATF_TP_ADD_TC(tp, after);
	ATF_TP_ADD_TC(tp, many);
	ATF_TP_ADD_TC(tp, limit);
	ATF_TP_ADD_TC(tp, pressure);
	ATF_TP_ADD_TC(tp, stress);
	return atf_no_error();
}
