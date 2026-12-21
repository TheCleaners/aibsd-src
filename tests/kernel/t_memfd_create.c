/*	$NetBSD: t_memfd_create.c,v 1.8 2026/12/18 22:29:22 christos Exp $	*/

/*-
 * Copyright (c) 2023 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Theodore Preduta.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include <sys/cdefs.h>
__RCSID("$NetBSD: t_memfd_create.c,v 1.8 2026/12/18 22:29:22 christos Exp $");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/event.h>
#include <sys/sysctl.h>
#include <uvm/uvm_extern.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_macros.h"

char name_buf[NAME_MAX];
char *write_buf;
char *read_buf;
size_t rwbuf_size;

static void
setupbufs(void)
{

	rwbuf_size = (size_t)sysconf(_SC_PAGESIZE);
	ATF_REQUIRE_MSG(rwbuf_size < SIZE_MAX/2, "rwbuf_size=%zu", rwbuf_size);
	rwbuf_size *= 2;
	REQUIRE_LIBC(write_buf = calloc(1, rwbuf_size), NULL);
	REQUIRE_LIBC(read_buf = calloc(1, rwbuf_size), NULL);
}

ATF_TC(create_null_name);
ATF_TC_HEAD(create_null_name, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks memfd_create fails with EFAULT when invalid memory"
	    " is provided");
}
ATF_TC_BODY(create_null_name, tc)
{
	int fd;

	ATF_REQUIRE_EQ_MSG(fd = memfd_create(NULL, 0), -1,
	    "Unexpected success");
	ATF_REQUIRE_ERRNO(EFAULT, true);
}

ATF_TC(create_long_name);
ATF_TC_HEAD(create_long_name, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks memfd_create fails for names longer than NAME_MAX-6");
}
ATF_TC_BODY(create_long_name, tc)
{
	int fd;

        memset(name_buf, 'A', sizeof(name_buf));
	name_buf[NAME_MAX-6] = '\0';

	ATF_REQUIRE_EQ_MSG(fd = memfd_create(name_buf, 0), -1,
	    "Unexpected success");
	ATF_REQUIRE_ERRNO(ENAMETOOLONG, true);

	name_buf[NAME_MAX-7] = '\0';

	RL(fd = memfd_create(name_buf, 0));
}

ATF_TC(read_write);
ATF_TC_HEAD(read_write, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that data can be written to/read from a memfd");
}
ATF_TC_BODY(read_write, tc)
{
	int fd;
	off_t offset;

	setupbufs();

	RL(fd = memfd_create("", 0));

	tests_makegarbage(write_buf, rwbuf_size);

	RL(write(fd, write_buf, rwbuf_size));
	offset = lseek(fd, 0, SEEK_CUR);
	ATF_REQUIRE_EQ_MSG(offset, (off_t)rwbuf_size,
	    "File offset not set after write (%jd != %zu)", (intmax_t)offset,
	    rwbuf_size);

	RL(lseek(fd, 0, SEEK_SET));

	RL(read(fd, read_buf, rwbuf_size));
	offset = lseek(fd, 0, SEEK_CUR);
	ATF_REQUIRE_EQ_MSG(offset, (off_t)rwbuf_size,
	    "File offset not set after read (%jd != %zu)", (intmax_t)offset,
	    rwbuf_size);

	for (size_t i = 0; i < rwbuf_size; i++)
		ATF_REQUIRE_EQ_MSG(read_buf[i], write_buf[i],
		    "Data read does not match data written");
}

ATF_TC(truncate);
ATF_TC_HEAD(truncate, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that truncation does result in data removal");
}
ATF_TC_BODY(truncate, tc)
{
	int fd;
	struct stat st;

	setupbufs();

	RL(fd = memfd_create("", 0));

	tests_makegarbage(write_buf, rwbuf_size);
	tests_makegarbage(read_buf, rwbuf_size);

	RL(write(fd, write_buf, rwbuf_size));

	RL(fstat(fd, &st));
	ATF_REQUIRE_EQ_MSG(st.st_size, (off_t)rwbuf_size,
	    "Write did not grow size to %zu (is %jd)", rwbuf_size,
	    (intmax_t)st.st_size);

	RL(ftruncate(fd, rwbuf_size/2));
	RL(fstat(fd, &st));
	ATF_REQUIRE_EQ_MSG(st.st_size, (off_t)rwbuf_size/2,
	    "Truncate did not shrink size to %zu (is %jd)",
	    rwbuf_size/2, (intmax_t)st.st_size);

	RL(ftruncate(fd, rwbuf_size));
	RL(fstat(fd, &st));
	ATF_REQUIRE_EQ_MSG(st.st_size, (off_t)rwbuf_size,
	    "Truncate did not grow size to %zu (is %jd)", rwbuf_size,
	    (intmax_t)st.st_size);

	RL(lseek(fd, 0, SEEK_SET));
	RL(read(fd, read_buf, rwbuf_size));

	for (size_t i = 0; i < rwbuf_size/2; i++)
		ATF_REQUIRE_EQ_MSG(read_buf[i], write_buf[i],
		    "Data read does not match data written");
	for (size_t i = rwbuf_size/2; i < rwbuf_size; i++)
		ATF_REQUIRE_EQ_MSG(read_buf[i], 0,
		    "Data read on growed region is not zeroed");
}

ATF_TC(mmap);
ATF_TC_HEAD(mmap, tc)
{

	atf_tc_set_md_var(tc, "descr", "Check that mmap succeeds");
}
ATF_TC_BODY(mmap, tc)
{
	int fd;
	void *addr;

	setupbufs();

	RL(fd = memfd_create("", 0));
	RL(ftruncate(fd, rwbuf_size));

	addr = mmap(NULL, rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE_MSG(addr != MAP_FAILED,
	    "mmap(NULL, %zu, 0x%x, 0x%x, %d, 0) failed: %s",
	    rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd,
	    strerror(errno));
}

ATF_TC(mmap_partial_page);
ATF_TC_HEAD(mmap_partial_page, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Check that a memfd whose size is not a multiple of the page size"
	    " can be mapped whole, its last page zero past the end (PR 57622)");
}
ATF_TC_BODY(mmap_partial_page, tc)
{
	const size_t pgsz = (size_t)sysconf(_SC_PAGESIZE);
	const size_t sizes[] = { 1, pgsz / 2 + 7, pgsz + 1, 5 * pgsz - 3 };
	size_t i, j;

	for (i = 0; i < __arraycount(sizes); i++) {
		const size_t size = sizes[i];
		const size_t mapped = roundup(size, pgsz);
		unsigned char *data, *addr;
		int fd;

		/*
		 * A full page of non-zero bytes first, then shrunk to size:
		 * what was past the new end must not show through.
		 */
		data = malloc(mapped);
		ATF_REQUIRE(data != NULL);
		memset(data, 0xa5, mapped);
		RL(fd = memfd_create("", 0));
		RL(write(fd, data, mapped));
		RL(ftruncate(fd, size));

		addr = mmap(NULL, size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
		ATF_REQUIRE_MSG(addr != MAP_FAILED,
		    "mmap of a %zu-byte memfd failed: %s", size,
		    strerror(errno));
		ATF_REQUIRE_MSG(memcmp(addr, data, size) == 0,
		    "a %zu-byte memfd maps to other contents", size);
		for (j = size; j < mapped; j++) {
			ATF_REQUIRE_MSG(addr[j] == 0,
			    "a %zu-byte memfd: byte %zu past its end is 0x%x",
			    size, j, addr[j]);
		}

		RL(munmap(addr, size));
		RL(close(fd));
		free(data);
	}
}

ATF_TC(mmap_small);
ATF_TC_HEAD(mmap_small, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Verify read/write, ftruncate, fstat coherency on < PAGE_SIZE");
}

ATF_TC_BODY(mmap_small, tc)
{
	const char msg[] = "small-memfd-test";
	char buf[sizeof(msg)];
	struct stat st;
	void *addr;
	int fd;

	fd = memfd_create("rw_mmap", 0);
	ATF_REQUIRE(fd >= 0);

	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	ATF_REQUIRE_EQ(st.st_size, 0);

	ATF_REQUIRE_EQ(ftruncate(fd, (off_t)sizeof(msg)), 0);
	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	ATF_REQUIRE_EQ(st.st_size, (off_t)sizeof(msg));

	addr = mmap(NULL, sizeof(msg), PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd, 0);
	ATF_REQUIRE(addr != MAP_FAILED);

	memcpy(addr, msg, sizeof(msg));
	ATF_REQUIRE_EQ(msync(addr, sizeof(msg), MS_SYNC), 0);

	memset(buf, 0, sizeof(buf));
	ATF_REQUIRE_EQ(pread(fd, buf, sizeof(buf), 0), (ssize_t)sizeof(buf));
	ATF_REQUIRE_EQ(memcmp(buf, msg, sizeof(msg)), 0);

	ATF_REQUIRE_EQ(munmap(addr, sizeof(msg)), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
}

ATF_TC(create_no_sealing);
ATF_TC_HEAD(create_no_sealing, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that seals cannot be added if MFD_ALLOW_SEALING is"
	    " not specified to memfd_create");
}
ATF_TC_BODY(create_no_sealing, tc)
{
	int fd;

	RL(fd = memfd_create("", 0));

	ATF_REQUIRE_EQ_MSG(fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE), -1,
	    "fcntl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EPERM, true);
}

ATF_TC(seal_seal);
ATF_TC_HEAD(seal_seal, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks adding F_SEAL_SEAL prevents adding other seals");
}
ATF_TC_BODY(seal_seal, tc)
{
	int fd;

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_SEAL));

        ATF_REQUIRE_EQ_MSG(fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE), -1,
	    "fcntl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EPERM, true);
}

/*
 * Tests that the seals provided in except to not also prevent some
 * other operation.
 *
 * Note: fd must have a positive size.
 */
static void
test_all_seals_except(int fd, int except)
{
	int rv;
	struct stat st;
	void *addr;

	ATF_REQUIRE(rwbuf_size > 0);

	RL(fstat(fd, &st));
	ATF_REQUIRE(st.st_size > 0);

	if (except & ~F_SEAL_SEAL) {
		rv = fcntl(fd, F_ADD_SEALS, F_SEAL_SEAL);
		if (rv == -1) {
			ATF_REQUIRE_MSG(errno != EPERM,
			    "Seal %x prevented F_ADD_SEALS", except);
			ATF_REQUIRE_MSG(errno == EPERM,
			    "F_ADD_SEALS failed unexpectedly (%s)",
			    strerror(errno));
		}
	}

	if (except & ~(F_SEAL_WRITE|F_SEAL_FUTURE_WRITE)) {
		RL(lseek(fd, 0, SEEK_SET));
		rv = write(fd, write_buf, rwbuf_size);
		if (rv == -1) {
			ATF_REQUIRE_MSG(errno != EPERM,
			    "Seal %x prevented write", except);
		        ATF_REQUIRE_MSG(errno == EPERM,
			    "Write failed unexpectedly (%s)",
			    strerror(errno));
		}

	        addr = mmap(NULL, st.st_size, PROT_READ|PROT_WRITE, MAP_SHARED,
		    fd, 0);
		ATF_REQUIRE_MSG(addr != MAP_FAILED,
		    "mmap(NULL, %llu, 0x%x, 0x%x, %d, 0) failed: %s",
		    (unsigned long long)st.st_size,
		    PROT_READ|PROT_WRITE, MAP_SHARED, fd,
		    strerror(errno));
	}

	if (except & ~F_SEAL_SHRINK) {
		rv = ftruncate(fd, st.st_size - 1);
		if (rv == -1) {
		        ATF_REQUIRE_MSG(errno != EPERM,
			    "Seal %x prevented truncate to shrink", except);
			ATF_REQUIRE_MSG(errno == EPERM,
			    "Truncate failed unexpectedly (%s)",
			    strerror(errno));
		}
	}

	if (except & ~F_SEAL_GROW) {
		rv = ftruncate(fd, st.st_size + 1);
		if (rv == -1) {
		        ATF_REQUIRE_MSG(errno != EPERM,
			    "Seal %x prevented truncate to shrink", except);
		        ATF_REQUIRE_MSG(errno == EPERM,
			    "Truncate failed unexpectedly (%s)",
			    strerror(errno));
		}
	}
}

ATF_TC(seal_shrink);
ATF_TC_HEAD(seal_shrink, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks F_SEAL_SHRINK prevents shrinking the file");
}
ATF_TC_BODY(seal_shrink, tc)
{
	int fd;

	setupbufs();

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(ftruncate(fd, rwbuf_size));
	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK));

	ATF_REQUIRE_EQ_MSG(ftruncate(fd, rwbuf_size/2), -1,
	    "Truncate succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EPERM, true);

	test_all_seals_except(fd, F_SEAL_SHRINK);
}

ATF_TC(seal_grow);
ATF_TC_HEAD(seal_grow, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks F_SEAL_SHRINK prevents growing the file");
}
ATF_TC_BODY(seal_grow, tc)
{
	int fd;

	setupbufs();

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(ftruncate(fd, rwbuf_size/2));
	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_GROW));

	ATF_REQUIRE_EQ_MSG(ftruncate(fd, rwbuf_size), -1,
	    "Truncate succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EPERM, true);

	test_all_seals_except(fd, F_SEAL_GROW);
}

ATF_TC(seal_write);
ATF_TC_HEAD(seal_write, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks F_SEAL_WRITE prevents writing");
}
ATF_TC_BODY(seal_write, tc)
{
	int fd;

	setupbufs();

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(ftruncate(fd, rwbuf_size/2));
	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE));

	ATF_REQUIRE_EQ_MSG(write(fd, write_buf, rwbuf_size), -1,
	    "Write succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EPERM, true);

	test_all_seals_except(fd, F_SEAL_WRITE);
}

ATF_TC(seal_write_mmap);
ATF_TC_HEAD(seal_write_mmap, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that F_SEAL_WRITE cannot be added with open mmaps");
}
ATF_TC_BODY(seal_write_mmap, tc)
{
	int fd;
	void *addr;

	setupbufs();

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(ftruncate(fd, rwbuf_size));

	addr = mmap(NULL, rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE_MSG(addr != MAP_FAILED,
	    "mmap(NULL, %zu, 0x%x, 0x%x, %d, 0) failed: %s",
	    rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd,
	    strerror(errno));

	ATF_REQUIRE_EQ_MSG(fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE), -1,
	    "fcntl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EBUSY, true);
}

ATF_TC(seal_future_write);
ATF_TC_HEAD(seal_future_write, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks F_SEAL_FUTURE_WRITE prevents writing");
}
ATF_TC_BODY(seal_future_write, tc)
{
	int fd;

	setupbufs();

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(ftruncate(fd, rwbuf_size/2));
	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_FUTURE_WRITE));

	ATF_REQUIRE_EQ_MSG(write(fd, write_buf, rwbuf_size), -1,
	    "Write succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EPERM, true);

	test_all_seals_except(fd, F_SEAL_FUTURE_WRITE);
}

ATF_TC(seal_future_write_mmap);
ATF_TC_HEAD(seal_future_write_mmap, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that F_SEAL_WRITE can be added with open mmaps but"
	    " prevents creating new ones");
}
ATF_TC_BODY(seal_future_write_mmap, tc)
{
	int fd;
	void *addr;

	setupbufs();

	RL(fd = memfd_create("", MFD_ALLOW_SEALING));
	RL(ftruncate(fd, rwbuf_size));
	addr = mmap(NULL, rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE_MSG(addr != MAP_FAILED,
	    "mmap(NULL, %zu, 0x%x, 0x%x, %d, 0) failed: %s",
	    rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd,
	    strerror(errno));

	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_FUTURE_WRITE));

	ATF_REQUIRE_EQ_MSG(mmap(NULL, rwbuf_size, PROT_READ|PROT_WRITE,
		MAP_SHARED, fd, 0), MAP_FAILED,
	    "mmap(NULL, %zu, 0x%x, 0x%x, %d, 0) succeeded unexpectedly",
	    rwbuf_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd);
	ATF_REQUIRE_ERRNO(EPERM, true);
}

static void
drain_and_wait(pid_t pid, int expected_status)
{
	int status;

	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_REQUIRE(WIFEXITED(status));
	ATF_REQUIRE_EQ(WEXITSTATUS(status), expected_status);
}

ATF_TC(cloexec);
ATF_TC_HEAD(cloexec, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Verify MFD_CLOEXEC sets FD_CLOEXEC and closes across exec");
}

ATF_TC_BODY(cloexec, tc)
{
	char fdbuf[32];
	pid_t pid;
	int fd, flags;

	fd = memfd_create("cloexec_test", MFD_CLOEXEC);
	ATF_REQUIRE(fd >= 0);

	flags = fcntl(fd, F_GETFD);
	ATF_REQUIRE(flags >= 0);
	ATF_REQUIRE((flags & FD_CLOEXEC) != 0);

	snprintf(fdbuf, sizeof(fdbuf), "%d", fd);

	pid = fork();
	ATF_REQUIRE(pid >= 0);
	if (pid == 0) {
		execl("/bin/sh", "sh", "-c",
		    "eval \"export fd=$1\"; (exec 0<&$fd) 2>/dev/null "
		    "&& exit 1 || exit 0",
		    "sh", fdbuf, (char *)NULL);
		_exit(127);
	}

	drain_and_wait(pid, 0);
	ATF_REQUIRE_EQ(close(fd), 0);
}

ATF_TC(clofork);
ATF_TC_HEAD(clofork, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Verify MFD_CLOFORK closes descriptor in forked child");
}

ATF_TC_BODY(clofork, tc)
{
	pid_t pid;
	int fd;

	fd = memfd_create("clofork_test", MFD_CLOFORK);
	ATF_REQUIRE(fd >= 0);

	pid = fork();
	ATF_REQUIRE(pid >= 0);
	if (pid == 0) {
		errno = 0;
		if (fcntl(fd, F_GETFD) == -1 && errno == EBADF)
			_exit(0);
		_exit(1);
	}

	drain_and_wait(pid, 0);
	/* Parent descriptor must remain open. */
	ATF_REQUIRE(fcntl(fd, F_GETFD) >= 0);
	ATF_REQUIRE_EQ(close(fd), 0);
}


/*
 * A memfd is a regular file to fstat(2): S_IFREG with the mode a Linux
 * memfd has, no links, and the creator as owner.  Its mode and owner
 * change with fchmod(2) and fchown(2), and stay with the object, not
 * with whoever asks.
 */
ATF_TC(stat_attributes);
ATF_TC_HEAD(stat_attributes, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "fstat of a memfd: S_IFREG|0777, no links, the creator's IDs");
}
ATF_TC_BODY(stat_attributes, tc)
{
	struct stat st, st2;
	int fd, fd2;

	RL(fd = memfd_create("attr", 0));
	RL(fstat(fd, &st));
	ATF_CHECK_EQ_MSG(st.st_mode, S_IFREG | 0777, "mode %o", st.st_mode);
	ATF_CHECK_EQ(st.st_nlink, 0);
	ATF_CHECK_EQ(st.st_uid, geteuid());
	ATF_CHECK_EQ(st.st_gid, getegid());
	ATF_CHECK_EQ(st.st_size, 0);

	RL(fchmod(fd, 0640));
	RL(fstat(fd, &st));
	ATF_CHECK_EQ_MSG(st.st_mode, S_IFREG | 0640, "mode %o", st.st_mode);

	/* Two memfds are two objects. */
	RL(fd2 = memfd_create("attr", 0));
	RL(fstat(fd2, &st2));
	ATF_CHECK(st.st_ino != st2.st_ino);
	ATF_CHECK_EQ_MSG(st2.st_mode, S_IFREG | 0777, "mode %o",
	    st2.st_mode);
}

ATF_TC(chown_owner);
ATF_TC_HEAD(chown_owner, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "the super-user changes a memfd's owner, which then decides "
	    "who may change its mode");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(chown_owner, tc)
{
	struct stat st;
	pid_t pid;
	int fd, status;

	RL(fd = memfd_create("owner", 0));
	RL(fchown(fd, 4242, 4343));
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_uid, 4242);
	ATF_CHECK_EQ(st.st_gid, 4343);

	RL(pid = fork());
	if (pid == 0) {
		/* Not the owner: no mode change, no owner change. */
		if (setgid(4444) == -1 || setuid(4444) == -1)
			_exit(10);
		if (fchmod(fd, 0600) != -1 || errno != EPERM)
			_exit(11);
		if (fchown(fd, 4444, (gid_t)-1) != -1 || errno != EPERM)
			_exit(12);
		_exit(0);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "non-owner child: status %#x", status);

	RL(pid = fork());
	if (pid == 0) {
		/* The owner: mode yes, owner no, group only to its own. */
		if (setgid(4343) == -1 || setuid(4242) == -1)
			_exit(10);
		if (fchmod(fd, 0600) == -1)
			_exit(11);
		if (fchown(fd, 4444, (gid_t)-1) != -1 || errno != EPERM)
			_exit(12);
		if (fchown(fd, (uid_t)-1, 4545) != -1 || errno != EPERM)
			_exit(13);
		if (fchown(fd, (uid_t)-1, 4343) == -1)
			_exit(14);
		_exit(0);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "owner child: status %#x", status);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ_MSG(st.st_mode, S_IFREG | 0600, "mode %o", st.st_mode);
}

ATF_TC(nonblock_poll);
ATF_TC_HEAD(nonblock_poll, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "a memfd takes O_NONBLOCK and is always ready to poll(2) and "
	    "kqueue(2), as a regular file is");
}
ATF_TC_BODY(nonblock_poll, tc)
{
	const struct timespec ts = { 0, 0 };
	struct pollfd pfd;
	struct kevent ev;
	int fd, fl, kq;

	RL(fd = memfd_create("poll", 0));
	RL(fl = fcntl(fd, F_GETFL));
	RL(fcntl(fd, F_SETFL, fl | O_NONBLOCK));
	RL(fl = fcntl(fd, F_GETFL));
	ATF_CHECK(fl & O_NONBLOCK);

	pfd.fd = fd;
	pfd.events = POLLIN | POLLOUT;
	pfd.revents = 0;
	ATF_CHECK_EQ(poll(&pfd, 1, 0), 1);
	ATF_CHECK_EQ(pfd.revents, POLLIN | POLLOUT);

	RL(kq = kqueue());
	EV_SET(&ev, fd, EVFILT_READ, EV_ADD, 0, 0, 0);
	RL(kevent(kq, &ev, 1, NULL, 0, NULL));
	ATF_CHECK_EQ(kevent(kq, NULL, 0, &ev, 1, &ts), 1);
}

ATF_TC(seek_negative);
ATF_TC_HEAD(seek_negative, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "lseek to a negative offset fails with EINVAL and leaves the "
	    "offset");
}
ATF_TC_BODY(seek_negative, tc)
{
	int fd;

	RL(fd = memfd_create("seek", 0));
	RL(lseek(fd, 10, SEEK_SET));
	ATF_CHECK_ERRNO(EINVAL, lseek(fd, -11, SEEK_CUR) == -1);
	ATF_CHECK_ERRNO(EINVAL, lseek(fd, -1, SEEK_END) == -1);
	ATF_CHECK_ERRNO(EINVAL, lseek(fd, -1, SEEK_SET) == -1);
	ATF_CHECK_EQ(lseek(fd, 0, SEEK_CUR), 10);
}

ATF_TC(mprotect_write);
ATF_TC_HEAD(mprotect_write, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "a read-only shared mapping of a writable memfd may be made "
	    "writable, as for a file opened for writing (PROT_MPROTECT "
	    "asks for it when PaX MPROTECT is on)");
}
ATF_TC_BODY(mprotect_write, tc)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	char *p, c;
	int fd;

	RL(fd = memfd_create("prot", 0));
	RL(ftruncate(fd, (off_t)pg));
	REQUIRE_LIBC(p = mmap(NULL, pg, PROT_READ | PROT_MPROTECT(PROT_WRITE),
	    MAP_SHARED, fd, 0), MAP_FAILED);
	RL(mprotect(p, pg, PROT_READ | PROT_WRITE));
	p[0] = 'x';
	RL(pread(fd, &c, 1, 0));
	ATF_CHECK_EQ(c, 'x');
}

static uint64_t
freepages(void)
{
	struct uvmexp_sysctl u;
	size_t len = sizeof(u);

	RL(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0));
	return (uint64_t)u.free;
}

ATF_TC(truncate_grow_lazy);
ATF_TC_HEAD(truncate_grow_lazy, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "growing a memfd with ftruncate takes no memory until the pages "
	    "are touched, and the new range reads as zero");
	/* Free pages are a system-wide count. */
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(truncate_grow_lazy, tc)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	int64_t maxbytes, used;
	size_t len;
	uint64_t before, after;
	struct stat st;
	off_t big;
	char c = 1;
	int fd;

	/*
	 * As big as the memfd limit leaves room for, up to 512 MiB: large
	 * enough that allocating it would show in the free page count.
	 */
	len = sizeof(maxbytes);
	RL(sysctlbyname("kern.posix.shm_maxbytes", &maxbytes, &len, NULL, 0));
	len = sizeof(used);
	RL(sysctlbyname("kern.posix.shm_bytes", &used, &len, NULL, 0));
	big = MIN((off_t)512 << 20, (off_t)(maxbytes - used) / 2);
	big = big / (off_t)pg * (off_t)pg;
	if (big < (off_t)16 << 20)
		atf_tc_skip("room for only %jd bytes of memfd memory",
		    (intmax_t)big);

	RL(fd = memfd_create("lazy", 0));
	RL(write(fd, "abc", 3));
	before = freepages();
	RL(ftruncate(fd, big));
	after = freepages();
	ATF_CHECK_MSG(before < after ||
	    (before - after) * pg < (uint64_t)(big / 8),
	    "free pages fell by %ju", (uintmax_t)(before - after));
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, big);
	RL(pread(fd, &c, 1, big - 1));
	ATF_CHECK_EQ(c, 0);
	RL(pread(fd, &c, 1, 3));
	ATF_CHECK_EQ(c, 0);
}

ATF_TC(shrink_grow_zero);
ATF_TC_HEAD(shrink_grow_zero, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "bytes cut off by a shrink read as zero after growing again, "
	    "through read and through a new mapping");
}
ATF_TC_BODY(shrink_grow_zero, tc)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	char buf[64], *p;
	int fd;

	RL(fd = memfd_create("zero", 0));
	memset(buf, 'y', sizeof(buf));
	RL(write(fd, buf, sizeof(buf)));
	RL(ftruncate(fd, 8));
	RL(ftruncate(fd, (off_t)pg));
	RL(pread(fd, buf, sizeof(buf), 0));
	ATF_CHECK_EQ(buf[7], 'y');
	for (size_t i = 8; i < sizeof(buf); i++)
		ATF_CHECK_EQ_MSG(buf[i], 0, "byte %zu", i);
	REQUIRE_LIBC(p = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, 0),
	    MAP_FAILED);
	for (size_t i = 8; i < sizeof(buf); i++)
		ATF_CHECK_EQ_MSG(p[i], 0, "mapped byte %zu", i);
}

/* Touch *p in a child; the signal that ended it, or 0. */
static int
touch_signal(volatile char *p, bool write)
{
	pid_t pid;
	int status;

	RL(pid = fork());
	if (pid == 0) {
		if (write)
			*p = 'w';
		else
			(void)*p;
		_exit(0);
	}
	RL(waitpid(pid, &status, 0));
	if (WIFSIGNALED(status))
		return WTERMSIG(status);
	ATF_REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	return 0;
}

ATF_TC(mmap_past_end);
ATF_TC_HEAD(mmap_past_end, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A mapping may reach past the end of the object; its whole pages "
	    "there give SIGBUS, also after a shrink, and read zero once the "
	    "object grows over them (POSIX mmap, ftruncate)");
}

ATF_TC_BODY(mmap_past_end, tc)
{
	const size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	struct stat st;
	char *p;
	int fd;

	RL(fd = memfd_create("past", 0));
	RL(ftruncate(fd, (off_t)pg));
	REQUIRE_LIBC(p = mmap(NULL, 3 * pg, PROT_READ | PROT_WRITE,
	    MAP_SHARED, fd, 0), MAP_FAILED);

	ATF_CHECK_EQ(touch_signal(p, true), 0);
	ATF_CHECK_EQ(touch_signal(p + pg, false), SIGBUS);
	ATF_CHECK_EQ(touch_signal(p + 2 * pg, true), SIGBUS);
	/* No page came into being: the size is still one page. */
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, (off_t)pg);
	ATF_CHECK(st.st_blocks <= (blkcnt_t)(pg / 512));

	RL(ftruncate(fd, (off_t)(3 * pg)));
	ATF_CHECK_EQ(touch_signal(p + 2 * pg, false), 0);
	ATF_CHECK_EQ(p[2 * pg], 0);
	ATF_CHECK_EQ(p[0], 'w');
	RL(munmap(p, 3 * pg));
	RL(close(fd));
}

ATF_TC(shrink_discards_pages);
ATF_TC_HEAD(shrink_discards_pages, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "After ftruncate shrinks an object, its mapped whole pages past "
	    "the new end give SIGBUS and allocate nothing, and read zero "
	    "once it grows again (POSIX ftruncate)");
}

ATF_TC_BODY(shrink_discards_pages, tc)
{
	const size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	struct stat st;
	char *p;
	int fd;

	RL(fd = memfd_create("shrink", 0));
	RL(ftruncate(fd, (off_t)(3 * pg)));
	REQUIRE_LIBC(p = mmap(NULL, 3 * pg, PROT_READ | PROT_WRITE,
	    MAP_SHARED, fd, 0), MAP_FAILED);
	memset(p, 'x', 3 * pg);
	/* A wired page goes too, and unwiring it afterwards is harmless. */
	RL(mlock(p + 2 * pg, pg));

	RL(ftruncate(fd, (off_t)pg));
	RL(munlock(p + 2 * pg, pg));
	ATF_CHECK_EQ(touch_signal(p + pg, false), SIGBUS);
	ATF_CHECK_EQ(touch_signal(p + 2 * pg, true), SIGBUS);
	RL(fstat(fd, &st));
	ATF_CHECK_MSG(st.st_blocks <= (blkcnt_t)(pg / 512),
	    "%jd blocks for a one-page object", (intmax_t)st.st_blocks);

	RL(ftruncate(fd, (off_t)(3 * pg)));
	for (size_t i = pg; i < 3 * pg; i++) {
		if (p[i] != 0) {
			atf_tc_fail("byte %zu is %#x after shrink and grow",
			    i, (unsigned char)p[i]);
		}
	}
	ATF_CHECK_EQ(p[0], 'x');
	RL(munmap(p, 3 * pg));
	RL(close(fd));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, create_null_name);
	ATF_TP_ADD_TC(tp, create_long_name);
	ATF_TP_ADD_TC(tp, read_write);
	ATF_TP_ADD_TC(tp, truncate);
	ATF_TP_ADD_TC(tp, mmap);
	ATF_TP_ADD_TC(tp, mmap_partial_page);
	ATF_TP_ADD_TC(tp, mmap_past_end);
	ATF_TP_ADD_TC(tp, shrink_discards_pages);
	ATF_TP_ADD_TC(tp, mmap_small);
	ATF_TP_ADD_TC(tp, create_no_sealing);
	ATF_TP_ADD_TC(tp, seal_seal);
	ATF_TP_ADD_TC(tp, seal_shrink);
	ATF_TP_ADD_TC(tp, seal_grow);
	ATF_TP_ADD_TC(tp, seal_write);
	ATF_TP_ADD_TC(tp, seal_write_mmap);
	ATF_TP_ADD_TC(tp, seal_future_write);
	ATF_TP_ADD_TC(tp, seal_future_write_mmap);
	ATF_TP_ADD_TC(tp, clofork);
	ATF_TP_ADD_TC(tp, cloexec);
	ATF_TP_ADD_TC(tp, stat_attributes);
	ATF_TP_ADD_TC(tp, chown_owner);
	ATF_TP_ADD_TC(tp, nonblock_poll);
	ATF_TP_ADD_TC(tp, seek_negative);
	ATF_TP_ADD_TC(tp, mprotect_write);
	ATF_TP_ADD_TC(tp, truncate_grow_lazy);
	ATF_TP_ADD_TC(tp, shrink_grow_zero);

	return atf_no_error();
}
