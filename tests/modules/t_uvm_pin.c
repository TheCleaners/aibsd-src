/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * uvm_pin(9): user memory that a device works on.  The module
 * uvm_pin_tester is the driver; "the device" below is its access to a page by
 * physical address.
 *
 * The rule tested everywhere: as long as this process has the memory mapped,
 * it and the device see the same, and whatever it does with the mapping, the
 * page the device has is nobody else's until it is unpinned.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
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
#include <unistd.h>

#include <atf-c.h>

#include "load.h"
#include "uvm_pin_tester/uvm_pin_test.h"

#define	MODULE_PATH	"/usr/tests/modules/uvm_pin_tester/uvm_pin_tester.kmod"

#define	RD		1
#define	WR		2
#define	RW		(RD | WR)

static size_t pgsz;

/* One request to the module; its error, with nothing checked. */
static int
request(struct pin_req *pr)
{
	size_t len = sizeof(*pr);

	if (sysctlbyname("kern.uvm_pin_test.op", pr, &len, pr,
	    sizeof(*pr)) == -1)
		return errno;
	return pr->pr_error;
}

static int
try_pin(volatile void *va, size_t len, int flags, int *idp)
{
	struct pin_req pr = {
		.pr_op = PIN_PIN,
		.pr_va = (uintptr_t)va,
		.pr_len = len,
		.pr_flags = flags,
	};
	const int error = request(&pr);

	if (error == 0)
		*idp = pr.pr_id;
	return error;
}

static int
pin(volatile void *va, size_t len, int flags)
{
	int id, error;

	error = try_pin(va, len, flags, &id);
	ATF_REQUIRE_EQ_MSG(error, 0, "pin: %s", strerror(error));
	return id;
}

static void
unpin(int id)
{
	struct pin_req pr = { .pr_op = PIN_UNPIN, .pr_id = id };
	const int error = request(&pr);

	ATF_REQUIRE_EQ_MSG(error, 0, "unpin: %s", strerror(error));
}

static uint64_t
dev_read(int id, size_t off)
{
	struct pin_req pr = { .pr_op = PIN_READ, .pr_id = id, .pr_off = off };
	const int error = request(&pr);

	ATF_REQUIRE_EQ_MSG(error, 0, "device read: %s", strerror(error));
	return pr.pr_value;
}

static void
dev_write(int id, size_t off, uint64_t value)
{
	struct pin_req pr = { .pr_op = PIN_WRITE, .pr_id = id, .pr_off = off,
	    .pr_value = value };
	const int error = request(&pr);

	ATF_REQUIRE_EQ_MSG(error, 0, "device write: %s", strerror(error));
}

static struct pin_req
info(int id, size_t off)
{
	struct pin_req pr = { .pr_op = PIN_INFO, .pr_id = id, .pr_off = off };
	const int error = request(&pr);

	ATF_REQUIRE_EQ_MSG(error, 0, "info: %s", strerror(error));
	return pr;
}

/* How many pages of a pin are in one of these states. */
static uint32_t
census(int id, uint32_t state)
{
	struct pin_req pr = { .pr_op = PIN_CENSUS, .pr_id = id,
	    .pr_state = state };
	const int error = request(&pr);

	ATF_REQUIRE_EQ_MSG(error, 0, "census: %s", strerror(error));
	return pr.pr_count;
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

static int64_t
get_mine(void)
{
	int64_t v;
	size_t len = sizeof(v);

	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.uidinfo.pincnt", &v, &len, NULL,
	    0), 0, "kern.uidinfo.pincnt: %s", strerror(errno));
	return v;
}

static volatile uint64_t *
anon(size_t npages, int how)
{
	void *p;

	p = mmap(NULL, npages * pgsz, PROT_READ | PROT_WRITE, MAP_ANON | how,
	    -1, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	return p;
}

#define	WORDS		(pgsz / sizeof(uint64_t))
#define	PAT(i, k)	(((uint64_t)(k) << 32 | (uint32_t)(i)) * \
			    0x9e3779b97f4a7c15ULL)

static void
fill(volatile uint64_t *p, size_t npages, int k)
{

	for (size_t i = 0; i < npages; i++)
		p[i * WORDS] = PAT(i, k);
}

static size_t
differ(volatile uint64_t *p, size_t npages, int k)
{
	size_t n = 0;

	for (size_t i = 0; i < npages; i++)
		n += p[i * WORDS] != PAT(i, k);
	return n;
}

static size_t
dev_differ(int id, size_t npages, int k)
{
	size_t n = 0;

	for (size_t i = 0; i < npages; i++)
		n += dev_read(id, i * pgsz) != PAT(i, k);
	return n;
}

/* The process and the device see each other's writes, in every page. */
static void
together(volatile uint64_t *p, int id, size_t npages, int k)
{

	fill(p, npages, k);
	ATF_CHECK_EQ_MSG(dev_differ(id, npages, k), 0,
	    "the device misses writes of the process");
	for (size_t i = 0; i < npages; i++)
		dev_write(id, i * pgsz, PAT(i, k + 1));
	ATF_CHECK_EQ_MSG(differ(p, npages, k + 1), 0,
	    "the process misses writes of the device");
}

/* Take and overwrite much memory, so that a page freed too early is reused. */
static void
churn(size_t bytes)
{
	const size_t n = bytes / pgsz;
	volatile uint64_t *q;

	for (int round = 0; round < 3; round++) {
		q = anon(n, MAP_PRIVATE);
		for (size_t i = 0; i < n; i++)
			q[i * WORDS] = 0xdeadULL << 32 | i;
		ATF_REQUIRE_EQ(munmap(__UNVOLATILE(q), n * pgsz), 0);
	}
}

static pid_t child_pid;
static int to_child[2], from_child[2];

/*
 * A child that waits: child_begins() returns true in it.  child_waits() ends
 * its first part, and child_goes() in the parent begins the next.
 */
static bool
child_begins(void)
{

	fflush(NULL);
	ATF_REQUIRE_EQ(pipe(to_child), 0);
	ATF_REQUIRE_EQ(pipe(from_child), 0);
	child_pid = fork();
	ATF_REQUIRE(child_pid != -1);
	if (child_pid != 0) {
		close(to_child[0]);
		close(from_child[1]);
	} else {
		close(to_child[1]);
		close(from_child[0]);
	}
	return child_pid == 0;
}

static void
child_waits(void)
{
	char c = 0;

	if (write(from_child[1], &c, 1) != 1 || read(to_child[0], &c, 1) != 1)
		_exit(99);
}

static void
child_ready(void)
{
	char c;

	ATF_REQUIRE_EQ_MSG(read(from_child[0], &c, 1), 1, "the child died");
}

static void
child_goes(void)
{
	char c = 0;

	ATF_REQUIRE_EQ(write(to_child[1], &c, 1), 1);
}

static void
child_ends(void)
{
	int status;

	ATF_REQUIRE_EQ(waitpid(child_pid, &status, 0), child_pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "child: status %#x", status);
	close(to_child[1]);
	close(from_child[0]);
}

static long charged_before, orphaned_before;

static void
begin(void)
{
	size_t len;

	pgsz = sysconf(_SC_PAGESIZE);
	if (sysctlbyname("kern.uvm_pin_test.op", NULL, &len, NULL, 0) == -1 &&
	    errno == ENOENT)
		load_tester(MODULE_PATH);
	charged_before = get("vm.pin.charged");
	orphaned_before = get("vm.pin.orphaned");
}

static void
end(void)
{

	ATF_CHECK_EQ_MSG(get("vm.pin.charged"), charged_before,
	    "charged %ld, was %ld", get("vm.pin.charged"), charged_before);
	ATF_CHECK_EQ_MSG(get("vm.pin.orphaned"), orphaned_before,
	    "orphaned %ld, was %ld", get("vm.pin.orphaned"), orphaned_before);
}

#define	PIN_TC(name, text)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", text);				\
	atf_tc_set_md_var(tc, "require.user", "root");			\
	atf_tc_set_md_var(tc, "timeout", "300");			\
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

PIN_TC(basic, "The process and the device share the pages")
{
	volatile uint64_t *p = anon(16, MAP_PRIVATE);
	struct pin_req pr;
	int id, id2;

	/* Half of it has never been touched. */
	fill(p, 8, 1);
	id = pin(p, 16 * pgsz, RW);
	ATF_CHECK_EQ(get("vm.pin.charged"), charged_before + 16);
	ATF_CHECK_EQ(dev_differ(id, 8, 1), 0);
	ATF_CHECK_EQ(dev_read(id, 9 * pgsz), 0);
	together(p, id, 16, 2);

	pr = info(id, 0);
	ATF_CHECK_EQ(pr.pr_pins, 1);
	ATF_CHECK_EQ(pr.pr_wired, 1);
	ATF_CHECK_EQ_MSG(pr.pr_state, PIN_S_ANON, "state %#x", pr.pr_state);

	/* A second pin of a part: the same pages. */
	id2 = pin((volatile char *)p + pgsz + 100, pgsz, RD);
	ATF_CHECK_EQ(get("vm.pin.charged"), charged_before + 18);
	ATF_CHECK_EQ(info(id2, 0).pr_pa, info(id, pgsz).pr_pa);
	ATF_CHECK_EQ(info(id2, 0).pr_pins, 2);
	ATF_CHECK_EQ(info(id2, 0).pr_wired, 1);
	unpin(id);
	ATF_CHECK_EQ(info(id2, 0).pr_pins, 1);
	p[WORDS] = 77;
	ATF_CHECK_EQ(dev_read(id2, 0), 77);
	unpin(id2);
}

PIN_TC(unmap, "Unmapped memory stays the device's")
{
	const size_t n = 64;
	volatile uint64_t *p = anon(n, MAP_PRIVATE), *q;
	int id;

	fill(p, n, 1);
	id = pin(p, n * pgsz, RW);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
	ATF_CHECK_EQ(get("vm.pin.orphaned"), orphaned_before + (long)n);
	ATF_CHECK_EQ(census(id, PIN_S_FREE | PIN_S_ANON | PIN_S_OBJECT |
	    PIN_S_QUEUED), 0);

	/* Something else at the same address is something else. */
	q = mmap(__UNVOLATILE(p), n * pgsz, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
	ATF_REQUIRE_EQ(q, p);
	ATF_CHECK_EQ(q[0], 0);
	fill(q, n, 2);
	churn(64 << 20);
	ATF_CHECK_EQ_MSG(dev_differ(id, n, 1), 0,
	    "pinned pages were used for something else");
	dev_write(id, 0, 5);
	ATF_CHECK_EQ(differ(q, n, 2), 0);
	unpin(id);
	ATF_CHECK_EQ(differ(q, n, 2), 0);
}

PIN_TC(exit, "The pins outlive the process")
{
	const size_t n = 64;
	volatile uint64_t *p;
	int *idp;
	int id;

	idp = __UNVOLATILE(anon(1, MAP_SHARED));
	p = anon(n, MAP_PRIVATE);
	if (child_begins()) {
		fill(p, n, 1);
		if (try_pin(p, n * pgsz, RW, idp) != 0)
			_exit(1);
		_exit(0);
	}
	child_ends();
	id = *idp;
	ATF_CHECK_EQ(get("vm.pin.orphaned"), orphaned_before + (long)n);
	churn(64 << 20);
	ATF_CHECK_EQ(dev_differ(id, n, 1), 0);
	ATF_CHECK_EQ(get("vm.pin.charged"), charged_before + (long)n);
	unpin(id);
}

PIN_TC(fork_after, "After fork the parent keeps the pinned pages")
{
	const size_t n = 32;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	int id;

	/* Only the middle is pinned; the rest is shared as always. */
	fill(p, n, 1);
	id = pin(p + 8 * WORDS, 16 * pgsz, RW);
	if (child_begins()) {
		child_waits();
		/* The parent and the device have written since. */
		if (differ(p, n, 1) != 0)
			_exit(1);
		fill(p, n, 7);
		child_waits();
		_exit(differ(p, n, 7) != 0 ? 2 : 0);
	}
	child_ready();
	fill(p, n, 2);
	for (size_t i = 8; i < 24; i++)
		ATF_CHECK_EQ_MSG(dev_read(id, (i - 8) * pgsz), PAT(i, 2),
		    "page %zu: the parent was given a copy", i);
	dev_write(id, 0, 1234);
	ATF_CHECK_EQ(p[8 * WORDS], 1234);
	p[8 * WORDS] = PAT(8, 2);
	child_goes();
	child_ready();
	ATF_CHECK_EQ_MSG(differ(p, n, 2), 0, "the child writes to our pages");
	ATF_CHECK_EQ(dev_read(id, pgsz), PAT(9, 2));
	child_goes();
	child_ends();
	together(p + 8 * WORDS, id, 16, 3);
	unpin(id);

	/* With no pins it is an ordinary fork again. */
	fill(p, n, 4);
	if (child_begins()) {
		child_waits();
		_exit(differ(p, n, 4) != 0);
	}
	child_ready();
	fill(p, n, 5);
	child_goes();
	child_ends();
}

static void
fork_before(int flags)
{
	const size_t n = 16;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	int id;

	fill(p, n, 1);
	if (child_begins()) {
		child_waits();
		if (differ(p, n, 1) != 0)
			_exit(1);
		fill(p, n, 9);
		child_waits();
		_exit(differ(p, n, 9) != 0 ? 2 : 0);
	}
	child_ready();
	id = pin(p, n * pgsz, flags);
	ATF_CHECK_EQ(dev_differ(id, n, 1), 0);
	fill(p, n, 2);
	ATF_CHECK_EQ_MSG(dev_differ(id, n, 2), 0,
	    "our write went to a copy, or the pin had the shared page");
	if ((flags & WR) != 0)
		dev_write(id, 0, PAT(0, 2));
	child_goes();
	child_ready();
	ATF_CHECK_EQ(differ(p, n, 2), 0);
	ATF_CHECK_EQ(dev_differ(id, n, 2), 0);
	child_goes();
	child_ends();
	unpin(id);
}

PIN_TC(fork_before_read, "A pin for reading breaks copy-on-write")
{

	fork_before(RD);
}

PIN_TC(fork_before_write, "A pin for writing breaks copy-on-write")
{

	fork_before(RW);
}

static atomic_bool stop;

static void *
writer(void *arg)
{
	volatile uint64_t *p = arg;

	/* One counter in both pages: the first is always ahead. */
	for (uint64_t i = 1; !atomic_load(&stop); i++) {
		p[0] = i;
		__insn_barrier();
		p[WORDS] = i;
	}
	return NULL;
}

PIN_TC(fork_writing, "Fork while a thread writes to pinned memory")
{
	volatile uint64_t *p = anon(2, MAP_PRIVATE);
	pthread_t t;
	pid_t pid;
	int id, status;

	id = pin(p, 2 * pgsz, RW);
	atomic_store(&stop, false);
	ATF_REQUIRE_EQ(pthread_create(&t, NULL, writer, __UNVOLATILE(p)), 0);
	for (int i = 0; i < 300; i++) {
		pid = fork();
		ATF_REQUIRE(pid != -1);
		if (pid == 0) {
			const uint64_t a = p[0], b = p[WORDS];

			/* Both from one moment, and they stay as they are. */
			if (a != b && a != b + 1)
				_exit(1);
			usleep(1000);
			_exit(p[0] != a || p[WORDS] != b ? 2 : 0);
		}
		ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
		ATF_REQUIRE_EQ_MSG(status, 0, "fork %d: status %#x", i,
		    status);
	}
	atomic_store(&stop, true);
	pthread_join(t, NULL);
	ATF_CHECK_EQ_MSG(dev_read(id, 0), p[0], "fork gave us a copy");
	ATF_CHECK_EQ(dev_read(id, pgsz), p[WORDS]);
	unpin(id);
}

PIN_TC(shared_anon, "Shared anonymous memory")
{
	const size_t n = 16;
	volatile uint64_t *p = anon(n, MAP_SHARED);
	int id;

	id = pin(p, n * pgsz, RW);
	/* A shared amap; shm_truncate has pages of an object. */
	ATF_CHECK_EQ_MSG(info(id, 0).pr_state, PIN_S_ANON, "state %#x",
	    info(id, 0).pr_state);
	together(p, id, n, 1);
	if (child_begins()) {
		child_waits();
		if (differ(p, n, 3) != 0)
			_exit(1);
		fill(p, n, 4);
		_exit(0);
	}
	child_ready();
	for (size_t i = 0; i < n; i++)
		dev_write(id, i * pgsz, PAT(i, 3));
	child_goes();
	child_ends();
	ATF_CHECK_EQ(dev_differ(id, n, 4), 0);
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
	ATF_CHECK_EQ(get("vm.pin.orphaned"), orphaned_before + (long)n);
	churn(64 << 20);
	ATF_CHECK_EQ(dev_differ(id, n, 4), 0);
	unpin(id);
}

PIN_TC(shm_truncate, "A shared memory object that is truncated")
{
	const size_t n = 16;
	volatile uint64_t *p;
	int fd, id;

	fd = shm_open("/t_uvm_pin", O_RDWR | O_CREAT | O_TRUNC, 0600);
	ATF_REQUIRE_MSG(fd != -1, "shm_open: %s", strerror(errno));
	ATF_REQUIRE_EQ(shm_unlink("/t_uvm_pin"), 0);
	ATF_REQUIRE_EQ(ftruncate(fd, n * pgsz), 0);
	p = mmap(NULL, n * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	id = pin(p, n * pgsz, RW);
	together(p, id, n, 1);
	ATF_REQUIRE_EQ(ftruncate(fd, 0), 0);
	ATF_CHECK_EQ(get("vm.pin.orphaned"), orphaned_before + (long)n);
	/* The object has new pages now, and the device the old ones. */
	ATF_REQUIRE_EQ(ftruncate(fd, n * pgsz), 0);
	ATF_CHECK_EQ(p[0], 0);
	fill(p, n, 3);
	ATF_CHECK_EQ(dev_differ(id, n, 2), 0);
	unpin(id);
	ATF_CHECK_EQ(differ(p, n, 3), 0);
	close(fd);
}

PIN_TC(file, "Files: to read in any case, to write if in memory only")
{
	const size_t n = 4;
	struct statvfs vfs;
	struct stat st, st2;
	volatile uint64_t *p;
	uint64_t v;
	int fd, id, error;

	fd = open("file", O_RDWR | O_CREAT | O_TRUNC, 0600);
	ATF_REQUIRE(fd != -1);
	ATF_REQUIRE_EQ(ftruncate(fd, n * pgsz), 0);
	for (size_t i = 0; i < n; i++) {
		v = PAT(i, 1);
		ATF_REQUIRE_EQ(pwrite(fd, &v, sizeof(v), i * pgsz),
		    (ssize_t)sizeof(v));
	}
	ATF_REQUIRE_EQ(fstatvfs(fd, &vfs), 0);

	/* Shared, to read. */
	p = mmap(NULL, n * pgsz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	id = pin(p, n * pgsz, RD);
	ATF_CHECK_EQ(info(id, 0).pr_state & PIN_S_OBJECT, PIN_S_OBJECT);
	ATF_CHECK_EQ(dev_differ(id, n, 1), 0);
	fill(p, n, 2);
	ATF_CHECK_EQ(dev_differ(id, n, 2), 0);
	ATF_REQUIRE_EQ(fsync(fd), 0);
	ATF_CHECK_EQ(dev_differ(id, n, 2), 0);
	unpin(id);

	/* Shared, to write. */
	ATF_REQUIRE_EQ(fsync(fd), 0);
	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	usleep(50000);
	error = try_pin(p, n * pgsz, RW, &id);
	ATF_REQUIRE_EQ(fstat(fd, &st2), 0);
	if (strcmp(vfs.f_fstypename, "tmpfs") == 0) {
		ATF_REQUIRE_EQ_MSG(error, 0, "%s", strerror(error));
		ATF_CHECK_MSG(timespeccmp(&st2.st_mtim, &st.st_mtim, >),
		    "tmpfs did not learn that the file changes");
		dev_write(id, 0, 99);
		ATF_REQUIRE_EQ(pread(fd, &v, sizeof(v), 0),
		    (ssize_t)sizeof(v));
		ATF_CHECK_EQ(v, 99);
		dev_write(id, 0, PAT(0, 2));
		unpin(id);
	} else {
		ATF_CHECK_EQ_MSG(error, EOPNOTSUPP, "%s", strerror(error));
		ATF_CHECK_MSG(timespeccmp(&st2.st_mtim, &st.st_mtim, ==),
		    "a pin that was refused changed the file");
		if (error == 0)
			unpin(id);
	}
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);

	/* Private: what the device writes is not the file's. */
	p = mmap(NULL, n * pgsz, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	id = pin(p, 2 * pgsz, RD);
	ATF_CHECK_EQ(dev_differ(id, 2, 2), 0);
	p[0] = 5;
	ATF_CHECK_EQ_MSG(dev_read(id, 0), 5,
	    "our write went to a copy the device does not have");
	unpin(id);
	id = pin(p + 2 * WORDS, 2 * pgsz, RW);
	ATF_CHECK_EQ(dev_read(id, 0), PAT(2, 2));
	dev_write(id, 0, 6);
	ATF_CHECK_EQ(p[2 * WORDS], 6);
	ATF_REQUIRE_EQ(pread(fd, &v, sizeof(v), 2 * pgsz), (ssize_t)sizeof(v));
	ATF_CHECK_EQ(v, PAT(2, 2));
	unpin(id);
	close(fd);
}

PIN_TC(errors, "What cannot be pinned leaves nothing pinned")
{
	const size_t n = 16;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	struct pin_req pr;
	int fd, id, bad;

	fill(p, n, 1);
	id = pin(p, 8 * pgsz, RD);

	ATF_CHECK_EQ(try_pin(p, 0, RD, &bad), EINVAL);
	ATF_CHECK_EQ(try_pin(p, pgsz, 0, &bad), EINVAL);
	ATF_CHECK_EQ(try_pin(p, pgsz, 4 | RD, &bad), EINVAL);
	ATF_CHECK_EQ(try_pin((void *)-(intptr_t)pgsz, 2 * pgsz, RD, &bad),
	    EINVAL);
	ATF_CHECK_EQ(try_pin(NULL, SIZE_MAX, RD, &bad), EINVAL);

	/* A hole after some good pages. */
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p + 8 * WORDS), pgsz), 0);
	ATF_CHECK_EQ(try_pin(p, n * pgsz, RW, &bad), EFAULT);
	ATF_CHECK_EQ(get("vm.pin.charged"), charged_before + 8);
	pr = info(id, 0);
	ATF_CHECK_EQ_MSG(pr.pr_pins, 1, "%u pins left", pr.pr_pins - 1);
	ATF_CHECK_EQ(pr.pr_wired, 1);

	/* Protection. */
	ATF_REQUIRE_EQ(mprotect(__UNVOLATILE(p + 4 * WORDS), pgsz, PROT_READ),
	    0);
	ATF_CHECK_EQ(try_pin(p, 8 * pgsz, RW, &bad), EFAULT);
	ATF_REQUIRE_EQ(mprotect(__UNVOLATILE(p + 4 * WORDS), pgsz, PROT_NONE),
	    0);
	ATF_CHECK_EQ(try_pin(p, 8 * pgsz, RD, &bad), EFAULT);
	ATF_CHECK_EQ(info(id, 0).pr_pins, 1);
	unpin(id);
	ATF_CHECK_EQ(get("vm.pin.charged"), charged_before);

	/* Memory of a device. */
	if ((fd = open("/dev/mem", O_RDONLY)) != -1) {
		p = mmap(NULL, pgsz, PROT_READ, MAP_SHARED, fd, 0);
		if (p != MAP_FAILED)
			ATF_CHECK_EQ(try_pin(p, pgsz, RD, &bad), EOPNOTSUPP);
		close(fd);
	}
}

PIN_TC(limit, "RLIMIT_MEMLOCK and vm.pin.max")
{
	const size_t n = 32;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	const long max = get("vm.pin.max");
	struct rlimit rl, old;
	long v;
	int id, id2;

	ATF_REQUIRE_EQ(getrlimit(RLIMIT_MEMLOCK, &old), 0);
	rl = old;
	rl.rlim_cur = (get_mine() + 20) * pgsz;
	ATF_REQUIRE_EQ(setrlimit(RLIMIT_MEMLOCK, &rl), 0);
	ATF_CHECK_EQ(try_pin(p, 21 * pgsz, RD, &id), ENOMEM);
	ATF_CHECK_EQ(get("vm.pin.charged"), charged_before);
	id = pin(p, 12 * pgsz, RD);
	ATF_CHECK_EQ(try_pin(p, 9 * pgsz, RD, &id2), ENOMEM);
	/* The same pages again count again. */
	id2 = pin(p, 8 * pgsz, RD);
	ATF_CHECK_EQ(try_pin(p, pgsz, RD, &id2), ENOMEM);
	/* Unmapped memory still counts. */
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
	p = anon(n, MAP_PRIVATE);
	ATF_CHECK_EQ(try_pin(p, pgsz, RD, &id2), ENOMEM);
	unpin(id);
	id = pin(p, 12 * pgsz, RD);
	unpin(id);
	unpin(id2);
	ATF_REQUIRE_EQ(setrlimit(RLIMIT_MEMLOCK, &old), 0);

	v = charged_before + 4;
	ATF_REQUIRE_EQ(sysctlbyname("vm.pin.max", NULL, NULL, &v, sizeof(v)),
	    0);
	ATF_CHECK_EQ(try_pin(p, 5 * pgsz, RD, &id2), ENOMEM);
	id = -1;
	ATF_CHECK_EQ(try_pin(p, 4 * pgsz, RD, &id), 0);
	ATF_REQUIRE_EQ(sysctlbyname("vm.pin.max", NULL, NULL, &max,
	    sizeof(max)), 0);
	if (id != -1)
		unpin(id);
}

PIN_TC(count, "One page can only be pinned so often")
{
	volatile uint64_t *p = anon(1, MAP_PRIVATE);
	struct pin_req pr = { .pr_op = PIN_AGAIN, .pr_count = 100000 };
	int id;

	id = pin(p, pgsz, RW);
	pr.pr_id = id;
	ATF_CHECK_EQ(request(&pr), EBUSY);
	ATF_CHECK_EQ_MSG(pr.pr_count, 65534, "%u", pr.pr_count);
	ATF_CHECK_EQ(info(id, 0).pr_pins, 1);
	unpin(id);
}

PIN_TC(wired, "Memory that is locked as well")
{
	const size_t n = 8;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	int fd, id, bad;

	ATF_REQUIRE_EQ_MSG(mlock(__UNVOLATILE(p), n * pgsz), 0, "%s",
	    strerror(errno));
	id = pin(p, n * pgsz, RW);
	ATF_CHECK_EQ(info(id, 0).pr_wired, 2);
	together(p, id, n, 1);
	/* Fork copies locked memory at once, the pinned pages too. */
	if (child_begins()) {
		child_waits();
		_exit(differ(p, n, 2) != 0);
	}
	child_ready();
	together(p, id, n, 3);
	child_goes();
	child_ends();
	ATF_REQUIRE_EQ(munlock(__UNVOLATILE(p), n * pgsz), 0);
	ATF_CHECK_EQ(info(id, 0).pr_wired, 1);
	ATF_CHECK_EQ(info(id, 0).pr_state, PIN_S_ANON);
	ATF_REQUIRE_EQ(mlock(__UNVOLATILE(p), n * pgsz), 0);
	unpin(id);
	ATF_CHECK_EQ(differ(p, n, 4), 0);
	id = pin(p, pgsz, RD);
	ATF_CHECK_EQ(info(id, 0).pr_wired, 2);
	/* Unmapping drops the one wiring and leaves the other. */
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p), n * pgsz), 0);
	ATF_CHECK_EQ(info(id, 0).pr_wired, 1);
	unpin(id);

	/* The page of the file is the one that is locked. */
	fd = open("file", O_RDWR | O_CREAT | O_TRUNC, 0600);
	ATF_REQUIRE(fd != -1);
	ATF_REQUIRE_EQ(ftruncate(fd, pgsz), 0);
	p = mmap(NULL, pgsz, PROT_READ, MAP_PRIVATE, fd, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	ATF_REQUIRE_EQ(mlock(__UNVOLATILE(p), pgsz), 0);
	ATF_CHECK_EQ(try_pin(p, pgsz, RD, &bad), EOPNOTSUPP);
	close(fd);
}

PIN_TC(advice, "madvise(2) does not take pinned pages away")
{
	const size_t n = 16;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	int id;

	fill(p, n, 1);
	id = pin(p, n * pgsz, RW);
	ATF_REQUIRE_EQ(madvise(__UNVOLATILE(p), n * pgsz, MADV_DONTNEED), 0);
	ATF_REQUIRE_EQ(madvise(__UNVOLATILE(p), n * pgsz, MADV_FREE), 0);
	ATF_CHECK_EQ(census(id, PIN_S_QUEUED | PIN_S_FREE), 0);
	ATF_CHECK_EQ(dev_differ(id, n, 1), 0);
	together(p, id, n, 2);
	unpin(id);
}

PIN_TC(large, "Large pages")
{
	const size_t size = 8 << 20, n = size / pgsz;
	volatile uint64_t *p;
	int id;

	p = mmap(NULL, size, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_ALIGNED(21), -1, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	if (madvise(__UNVOLATILE(p), size, MADV_HUGEPAGE) == -1)
		printf("no large pages here: %s\n", strerror(errno));
	fill(p, n / 2, 1);
	id = pin(p, size, RW);	/* the pin's own faults make the other half */
	ATF_CHECK_EQ(census(id, PIN_S_ANON), n);
	fill(p, n, 2);
	for (size_t i = 0; i < n; i += 61)
		ATF_CHECK_EQ(dev_read(id, i * pgsz), PAT(i, 2));
	if (child_begins()) {
		child_waits();
		_exit(differ(p, n, 2) != 0);
	}
	child_ready();
	fill(p, n, 3);
	for (size_t i = 0; i < n; i += 61)
		ATF_CHECK_EQ(dev_read(id, i * pgsz), PAT(i, 3));
	child_goes();
	child_ends();
	/* Take the middle away. */
	ATF_REQUIRE_EQ(munmap(__UNVOLATILE(p + n / 4 * WORDS), size / 2), 0);
	ATF_CHECK_EQ(get("vm.pin.orphaned"), orphaned_before + (long)(n / 2));
	churn(64 << 20);
	for (size_t i = 0; i < n; i += 61)
		ATF_CHECK_EQ(dev_read(id, i * pgsz), PAT(i, 3));
	unpin(id);
	ATF_CHECK_EQ(differ(p, n / 4, 3), 0);
}

PIN_TC(loan, "Pages that are on loan to the network")
{
	const size_t size = 64 << 10, n = size / pgsz;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	int s[2], big = 256 << 10, id;
	char *buf;
	size_t got;
	ssize_t r;

	ATF_REQUIRE_EQ(socketpair(AF_LOCAL, SOCK_STREAM, 0, s), 0);
	(void)setsockopt(s[0], SOL_SOCKET, SO_SNDBUF, &big, sizeof(big));
	(void)setsockopt(s[1], SOL_SOCKET, SO_RCVBUF, &big, sizeof(big));
	ATF_REQUIRE_EQ(fcntl(s[0], F_SETFL, O_NONBLOCK), 0);
	fill(p, n, 1);
	r = write(s[0], __UNVOLATILE(p), size);
	ATF_REQUIRE(r > 0);

	/* The device must not write to what is still to be sent. */
	id = pin(p, size, RW);
	together(p, id, n, 2);
	ATF_REQUIRE((buf = malloc(size)) != NULL);
	for (got = 0; got < (size_t)r; got += pgsz) {
		uint64_t v;

		ATF_REQUIRE_EQ(recv(s[1], buf, MIN(pgsz, (size_t)r - got),
		    MSG_WAITALL), (ssize_t)MIN(pgsz, (size_t)r - got));
		memcpy(&v, buf, sizeof(v));
		ATF_CHECK_EQ_MSG(v, PAT(got / pgsz, 1),
		    "data on its way was changed");
	}

	/* And pinned pages can be sent. */
	r = write(s[0], __UNVOLATILE(p), size);
	ATF_CHECK(r > 0);
	together(p, id, n, 4);
	unpin(id);
	close(s[0]);
	close(s[1]);
}

PIN_TC(inherit_shared, "Memory shared by minherit(2)")
{
	const size_t n = 8;
	volatile uint64_t *p = anon(n, MAP_PRIVATE);
	pid_t pid;
	int id, status;

	fill(p, n, 1);
	ATF_REQUIRE_EQ(minherit(__UNVOLATILE(p), n * pgsz, MAP_INHERIT_SHARE),
	    0);
	id = pin(p, 4 * pgsz, RW);	/* half of it */
	if (child_begins()) {		/* shares it with us */
		child_waits();
		if (differ(p, n, 2) != 0)
			_exit(1);
		fill(p, n, 3);
		child_waits();
		_exit(0);
	}
	child_ready();

	/* Another child, with a copy, while the first shares the memory. */
	ATF_REQUIRE_EQ(minherit(__UNVOLATILE(p), n * pgsz, MAP_INHERIT_COPY),
	    0);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		sleep(2);		/* the others write meanwhile */
		_exit(differ(p, n, 1) != 0);
	}
	fill(p, n, 2);
	ATF_CHECK_EQ_MSG(dev_differ(id, 4, 2), 0, "fork gave us a copy");
	child_goes();
	child_ready();
	ATF_CHECK_EQ_MSG(differ(p, n, 3), 0,
	    "fork ended the sharing with the first child");
	ATF_CHECK_EQ(dev_differ(id, 4, 3), 0);
	child_goes();
	child_ends();
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK_EQ_MSG(status, 0, "the copy changed: status %#x", status);
	unpin(id);
}

PIN_TC(pressure, "Pinned pages are not paged out")
{
	const size_t n = 1024;
	volatile uint64_t *p = anon(n, MAP_PRIVATE), *s, *o, *q;
	struct uvmexp_sysctl u;
	size_t len = sizeof(u), want, i;
	int64_t out;
	int id, ids;

	ATF_REQUIRE_EQ(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0), 0);
	want = u.free + u.inactive / 2 + 8192;
	if (u.swpages - u.swpginuse < (int64_t)(want / 2 + 16384))
		atf_tc_skip("needs swap space for %zu pages", want / 2 + 16384);
	out = u.pdpageouts;

	s = anon(n, MAP_SHARED);
	o = anon(n, MAP_PRIVATE);
	fill(p, n, 1);
	fill(s, n, 2);
	fill(o, n, 3);
	id = pin(p, n * pgsz, RW);
	ids = pin(s, n * pgsz, RD);
	fflush(NULL);
	child_pid = fork();
	ATF_REQUIRE(child_pid != -1);
	if (child_pid == 0) {
		q = mmap(NULL, want * pgsz, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		if (q == MAP_FAILED)
			_exit(1);
		for (int round = 0; round < 2; round++)
			for (i = 0; i < want; i++)
				q[i * WORDS] += i;
		_exit(0);
	}
	/* The device goes on writing. */
	while (waitpid(child_pid, NULL, WNOHANG) == 0) {
		for (i = 0; i < n; i += 16) {
			dev_write(id, i * pgsz, PAT(i, 1));
			ATF_REQUIRE_EQ(p[i * WORDS], PAT(i, 1));
		}
		ATF_REQUIRE_EQ_MSG(census(id, PIN_S_QUEUED | PIN_S_FREE |
		    PIN_S_SWAP | PIN_S_CLEAN), 0, "on its way out");
		ATF_REQUIRE_EQ(census(ids, PIN_S_QUEUED | PIN_S_FREE |
		    PIN_S_CLEAN), 0);
	}
	len = sizeof(u);
	ATF_REQUIRE_EQ(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0), 0);
	printf("%" PRId64 " pageouts meanwhile\n", u.pdpageouts - out);
	ATF_CHECK_MSG(u.pdpageouts > out, "there was no pressure");
	ATF_CHECK_EQ(census(id, PIN_S_ANON), n);
	ATF_CHECK_EQ(census(ids, PIN_S_OBJECT), n);
	ATF_CHECK_EQ(dev_differ(id, n, 1), 0);
	ATF_CHECK_EQ(dev_differ(ids, n, 2), 0);
	together(p, id, n, 5);
	together(s, ids, n, 6);
	ATF_CHECK_EQ(differ(o, n, 3), 0);
	unpin(id);
	unpin(ids);
	ATF_CHECK_EQ(differ(p, n, 6), 0);
	ATF_CHECK_EQ(differ(s, n, 7), 0);
}

PIN_TC(relocate, "Pinned pages are not moved")
{
	const size_t n = 256;
	volatile uint64_t *p = anon(n, MAP_PRIVATE), *o;
	uint64_t *pas;
	int id, npages = 512;
	size_t len;

	if (sysctlbyname("kern.contig_test.result", NULL, &len, NULL, 0) == -1)
		load_tester("/usr/tests/modules/contig_tester/"
		    "contig_tester.kmod");
	o = anon(n, MAP_PRIVATE);
	fill(p, n, 1);
	fill(o, n, 2);
	id = pin(p, n * pgsz, RW);
	ATF_REQUIRE((pas = calloc(n, sizeof(*pas))) != NULL);
	for (size_t i = 0; i < n; i++)
		pas[i] = info(id, i * pgsz).pr_pa;
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.contig_test.sweep", NULL, NULL,
	    &npages, sizeof(npages)), 0, "sweep: %s", strerror(errno));
	for (size_t i = 0; i < n; i++)
		ATF_CHECK_EQ(info(id, i * pgsz).pr_pa, pas[i]);
	ATF_CHECK_EQ(differ(p, n, 1), 0);
	ATF_CHECK_EQ(differ(o, n, 2), 0);
	together(p, id, n, 3);
	unpin(id);
}

#define	NTHREADS	8
#define	AREA		64

static volatile uint64_t *area;
static atomic_uint failures;
static atomic_ulong npins;

static void *
pinner(void *arg)
{
	unsigned int seed = (unsigned int)(uintptr_t)arg;
	volatile uint64_t *mine;
	size_t at, n;
	int id, error;

	while (!atomic_load(&stop)) {
		/* What all of them use, and one throws away: any outcome but
		 * a wrong error is good. */
		at = rand_r(&seed) % AREA;
		n = 1 + rand_r(&seed) % (AREA - at);
		error = try_pin(area + at * WORDS, n * pgsz,
		    rand_r(&seed) % 2 ? RW : RD, &id);
		if (error == 0) {
			atomic_fetch_add(&npins, 1);
			if (rand_r(&seed) % 4 == 0)
				sched_yield();
			unpin(id);
		} else if (error != EFAULT && error != EMFILE) {
			printf("pin: %s\n", strerror(error));
			atomic_fetch_add(&failures, 1);
		}

		/* What only this one has must be right, forks or not. */
		mine = anon(4, MAP_PRIVATE);
		fill(mine, 4, 1);
		if (try_pin(mine, 4 * pgsz, RW, &id) != 0)
			continue;
		fill(mine, 4, 2);
		if (dev_differ(id, 4, 2) != 0)
			atomic_fetch_add(&failures, 1);
		munmap(__UNVOLATILE(mine), 4 * pgsz);
		if (dev_differ(id, 4, 2) != 0)
			atomic_fetch_add(&failures, 1);
		unpin(id);
	}
	return NULL;
}

PIN_TC(threads, "Pin, unpin, write, unmap and fork, all at once")
{
	pthread_t t[NTHREADS];
	const time_t until = time(NULL) + 20;
	unsigned int seed = 1;
	size_t at;
	pid_t pid;
	void *p;
	int status;

	area = anon(AREA, MAP_PRIVATE);
	atomic_store(&stop, false);
	for (uintptr_t i = 0; i < NTHREADS; i++)
		ATF_REQUIRE_EQ(pthread_create(&t[i], NULL, pinner,
		    (void *)(i + 2)), 0);
	while (time(NULL) < until) {
		at = rand_r(&seed) % AREA;
		switch (rand_r(&seed) % 4) {
		case 0:
			p = mmap(__UNVOLATILE(area + at * WORDS), pgsz,
			    PROT_READ | PROT_WRITE,
			    MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
			ATF_REQUIRE(p != MAP_FAILED);
			break;
		case 1:
			pid = fork();
			ATF_REQUIRE(pid != -1);
			if (pid == 0) {
				for (at = 0; at < AREA; at++)
					area[at * WORDS] = at;
				_exit(0);
			}
			ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
			ATF_REQUIRE_EQ(status, 0);
			break;
		default:
			area[at * WORDS] = at;
			break;
		}
	}
	atomic_store(&stop, true);
	for (int i = 0; i < NTHREADS; i++)
		pthread_join(t[i], NULL);
	printf("%lu pins of the common area\n", atomic_load(&npins));
	ATF_CHECK_EQ_MSG(atomic_load(&failures), 0, "%u failures",
	    atomic_load(&failures));
	ATF_CHECK(atomic_load(&npins) > 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, basic);
	ATF_TP_ADD_TC(tp, unmap);
	ATF_TP_ADD_TC(tp, exit);
	ATF_TP_ADD_TC(tp, fork_after);
	ATF_TP_ADD_TC(tp, fork_before_read);
	ATF_TP_ADD_TC(tp, fork_before_write);
	ATF_TP_ADD_TC(tp, fork_writing);
	ATF_TP_ADD_TC(tp, shared_anon);
	ATF_TP_ADD_TC(tp, shm_truncate);
	ATF_TP_ADD_TC(tp, file);
	ATF_TP_ADD_TC(tp, errors);
	ATF_TP_ADD_TC(tp, limit);
	ATF_TP_ADD_TC(tp, count);
	ATF_TP_ADD_TC(tp, wired);
	ATF_TP_ADD_TC(tp, advice);
	ATF_TP_ADD_TC(tp, large);
	ATF_TP_ADD_TC(tp, loan);
	ATF_TP_ADD_TC(tp, inherit_shared);
	ATF_TP_ADD_TC(tp, pressure);
	ATF_TP_ADD_TC(tp, relocate);
	ATF_TP_ADD_TC(tp, threads);

	return atf_no_error();
}
