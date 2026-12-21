/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * shm_open(2) and shm_unlink(2): names, flags, permissions, the life of
 * an object after its name goes, and concurrent exclusive creation.
 */

#include <sys/types.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

static char shmname[64];

/*
 * Names carry the test process's ID, taken at the start, so that forked
 * children use the same names as their parent.
 */
static pid_t testpid;

static const char *
nm(const char *tag)
{

	(void)snprintf(shmname, sizeof(shmname), "/t_shm_open.%d.%s",
	    (int)testpid, tag);
	return shmname;
}

static void
cleanup(const char *tag)
{

	(void)shm_unlink(nm(tag));
}

static ino_t
inode(int fd)
{
	struct stat st;

	ATF_REQUIRE(fstat(fd, &st) == 0);
	return st.st_ino;
}

ATF_TC_WITH_CLEANUP(names);
ATF_TC_HEAD(names, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "leading slashes are skipped; empty names, inner slashes and "
	    "names past NAME_MAX are refused");
}
ATF_TC_BODY(names, tc)
{
	char longname[NAME_MAX + 3], path[PATH_MAX];
	int fd, fd2, fd3;

	ATF_REQUIRE((fd = shm_open(nm("n"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	ATF_REQUIRE((fd2 = shm_open(nm("n") + 1, O_RDWR, 0)) != -1);
	(void)snprintf(longname, sizeof(longname), "/%s", nm("n"));
	ATF_REQUIRE((fd3 = shm_open(longname, O_RDWR, 0)) != -1);
	ATF_CHECK_EQ(inode(fd), inode(fd2));
	ATF_CHECK_EQ(inode(fd), inode(fd3));

	errno = 0;
	ATF_CHECK(shm_open("", O_RDWR | O_CREAT, 0600) == -1 &&
	    errno == EINVAL);
	errno = 0;
	ATF_CHECK(shm_open("/", O_RDWR | O_CREAT, 0600) == -1 &&
	    errno == EINVAL);
	errno = 0;
	ATF_CHECK(shm_open("/a/b", O_RDWR | O_CREAT, 0600) == -1 &&
	    errno == EINVAL);
	errno = 0;
	ATF_CHECK(shm_unlink("/a/b") == -1 && errno == EINVAL);

	longname[0] = '/';
	memset(longname + 1, 'x', NAME_MAX);
	longname[NAME_MAX + 1] = '\0';
	ATF_REQUIRE((fd = shm_open(longname, O_RDWR | O_CREAT, 0600)) != -1);
	/* F_GETPATH gives the whole name back, slash and all. */
	ATF_REQUIRE(fcntl(fd, F_GETPATH, path) != -1);
	ATF_CHECK_STREQ(path, longname);
	ATF_CHECK(shm_unlink(longname) == 0);
	longname[NAME_MAX + 1] = 'x';
	longname[NAME_MAX + 2] = '\0';
	errno = 0;
	ATF_CHECK(shm_open(longname, O_RDWR | O_CREAT, 0600) == -1 &&
	    errno == ENAMETOOLONG);
	RL(shm_unlink(nm("n")));
}
ATF_TC_CLEANUP(names, tc)
{
	cleanup("n");
}

ATF_TC_WITH_CLEANUP(flags);
ATF_TC_HEAD(flags, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "access modes, O_CREAT/O_EXCL/O_TRUNC and FD_CLOEXEC");
}
ATF_TC_BODY(flags, tc)
{
	struct stat st;
	int fd, fd2;

	errno = 0;
	ATF_CHECK(shm_open(nm("f"), O_RDWR, 0) == -1 && errno == ENOENT);
	errno = 0;
	ATF_CHECK(shm_open(nm("f"), O_WRONLY | O_CREAT, 0600) == -1 &&
	    errno == EINVAL);
	errno = 0;
	ATF_CHECK(shm_open(nm("f"), O_RDONLY | O_CREAT | O_TRUNC, 0600) ==
	    -1 && errno == EINVAL);
	errno = 0;
	ATF_CHECK(shm_open(nm("f"), O_RDWR | O_CREAT | O_APPEND, 0600) ==
	    -1 && errno == EINVAL);

	ATF_REQUIRE((fd = shm_open(nm("f"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	ATF_CHECK(fcntl(fd, F_GETFD) & FD_CLOEXEC);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 0);
	errno = 0;
	ATF_CHECK(shm_open(nm("f"), O_RDWR | O_CREAT | O_EXCL, 0600) ==
	    -1 && errno == EEXIST);

	ATF_REQUIRE(ftruncate(fd, 12345) == 0);
	ATF_REQUIRE((fd2 = shm_open(nm("f"), O_RDWR | O_CREAT, 0600)) != -1);
	ATF_REQUIRE(fstat(fd2, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 12345);
	ATF_REQUIRE(close(fd2) == 0);
	ATF_REQUIRE((fd2 = shm_open(nm("f"), O_RDWR | O_TRUNC, 0)) != -1);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 0);
	RL(shm_unlink(nm("f")));
}
ATF_TC_CLEANUP(flags, tc)
{
	cleanup("f");
}

ATF_TC_WITH_CLEANUP(attributes);
ATF_TC_HEAD(attributes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a new object: S_IFREG, mode less the umask, the caller's IDs, "
	    "one link while named and none after");
}
ATF_TC_BODY(attributes, tc)
{
	struct stat st;
	int fd;

	(void)umask(022);
	ATF_REQUIRE((fd = shm_open(nm("a"), O_RDWR | O_CREAT | O_EXCL,
	    0666)) != -1);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ_MSG(st.st_mode, S_IFREG | 0644, "mode %o", st.st_mode);
	ATF_CHECK_EQ(st.st_uid, geteuid());
	ATF_CHECK_EQ(st.st_gid, getegid());
	ATF_CHECK_EQ(st.st_nlink, 1);
	ATF_REQUIRE(fchmod(fd, 0600) == 0);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ_MSG(st.st_mode, S_IFREG | 0600, "mode %o", st.st_mode);

	ATF_REQUIRE(shm_unlink(nm("a")) == 0);
	ATF_REQUIRE(fstat(fd, &st) == 0);
	ATF_CHECK_EQ(st.st_nlink, 0);
	errno = 0;
	ATF_CHECK(shm_unlink(nm("a")) == -1 && errno == ENOENT);
}
ATF_TC_CLEANUP(attributes, tc)
{
	cleanup("a");
}

ATF_TC_WITH_CLEANUP(unlink_keeps_object);
ATF_TC_HEAD(unlink_keeps_object, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "after shm_unlink the open and mapped object keeps its data, "
	    "and O_CREAT of the name makes a new, empty object");
}
ATF_TC_BODY(unlink_keeps_object, tc)
{
	const size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	struct stat st;
	char *p, c;
	int fd, fd2;

	ATF_REQUIRE((fd = shm_open(nm("u"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	ATF_REQUIRE(ftruncate(fd, (off_t)pg) == 0);
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	memcpy(p, "hello", 6);
	ATF_REQUIRE(shm_unlink(nm("u")) == 0);
	ATF_REQUIRE(close(fd) == 0);

	/* Only the mapping is left; it still sees the data. */
	ATF_CHECK_STREQ(p, "hello");

	ATF_REQUIRE((fd2 = shm_open(nm("u"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	ATF_REQUIRE(fstat(fd2, &st) == 0);
	ATF_CHECK_EQ(st.st_size, 0);
	ATF_REQUIRE(ftruncate(fd2, (off_t)pg) == 0);
	ATF_REQUIRE(pread(fd2, &c, 1, 0) == 1);
	ATF_CHECK_EQ(c, 0);
	ATF_CHECK_STREQ(p, "hello");
	ATF_REQUIRE(munmap(p, pg) == 0);
	RL(shm_unlink(nm("u")));
}
ATF_TC_CLEANUP(unlink_keeps_object, tc)
{
	cleanup("u");
}

ATF_TC_WITH_CLEANUP(shared_between_processes);
ATF_TC_HEAD(shared_between_processes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "two processes opening one name share its memory");
}
ATF_TC_BODY(shared_between_processes, tc)
{
	const size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	volatile int *p;
	pid_t pid;
	int fd, status;

	ATF_REQUIRE((fd = shm_open(nm("s"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	ATF_REQUIRE(ftruncate(fd, (off_t)pg) == 0);
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	ATF_REQUIRE(p != MAP_FAILED);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		int cfd = shm_open(nm("s"), O_RDWR, 0);
		volatile int *q;

		if (cfd == -1)
			_exit(10);
		q = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, cfd, 0);
		if (q == MAP_FAILED)
			_exit(11);
		q[1] = 4242;
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	ATF_CHECK_EQ(p[1], 4242);
	RL(shm_unlink(nm("s")));
}
ATF_TC_CLEANUP(shared_between_processes, tc)
{
	cleanup("s");
}

ATF_TC_WITH_CLEANUP(read_only);
ATF_TC_HEAD(read_only, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "an O_RDONLY descriptor neither writes, truncates nor maps "
	    "shared writable");
}
ATF_TC_BODY(read_only, tc)
{
	const size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	int fd, rfd;
	void *p;

	ATF_REQUIRE((fd = shm_open(nm("r"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	ATF_REQUIRE(ftruncate(fd, (off_t)pg) == 0);
	ATF_REQUIRE((rfd = shm_open(nm("r"), O_RDONLY, 0)) != -1);

	errno = 0;
	ATF_CHECK(write(rfd, "x", 1) == -1 && errno == EBADF);
	errno = 0;
	ATF_CHECK(ftruncate(rfd, 0) == -1 && errno == EINVAL);
	errno = 0;
	ATF_CHECK(mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, rfd, 0) ==
	    MAP_FAILED && errno == EACCES);
	p = mmap(NULL, pg, PROT_READ, MAP_SHARED, rfd, 0);
	ATF_CHECK(p != MAP_FAILED);
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_PRIVATE, rfd, 0);
	ATF_CHECK(p != MAP_FAILED);
	RL(shm_unlink(nm("r")));
}
ATF_TC_CLEANUP(read_only, tc)
{
	cleanup("r");
}

ATF_TC_WITH_CLEANUP(permissions);
ATF_TC_HEAD(permissions, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "opening checks the mode against the caller; only the owner "
	    "removes the name");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(permissions, tc)
{
	pid_t pid;
	int fd, status;

	ATF_REQUIRE((fd = shm_open(nm("p"), O_RDWR | O_CREAT | O_EXCL,
	    0644)) != -1);
	ATF_REQUIRE(fchown(fd, 4242, 4242) == 0);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		/* Another user: the others' bits, r--. */
		if (setgid(4444) == -1 || setuid(4444) == -1)
			_exit(10);
		if (shm_open(nm("p"), O_RDONLY, 0) == -1)
			_exit(11);
		if (shm_open(nm("p"), O_RDWR, 0) != -1 || errno != EACCES)
			_exit(12);
		if (shm_unlink(nm("p")) != -1 || errno != EACCES)
			_exit(13);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "other user: status %#x", status);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		/* The owner: rw-, and may remove the name. */
		if (setgid(4242) == -1 || setuid(4242) == -1)
			_exit(10);
		if (shm_open(nm("p"), O_RDWR, 0) == -1)
			_exit(11);
		if (shm_unlink(nm("p")) == -1)
			_exit(12);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "owner: status %#x", status);
}
ATF_TC_CLEANUP(permissions, tc)
{
	cleanup("p");
}

ATF_TC_WITH_CLEANUP(no_file_system);
ATF_TC_HEAD(no_file_system, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shared memory needs no file system: it works in an empty "
	    "chroot, and names are not files");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(no_file_system, tc)
{
	pid_t pid;
	int status;

	ATF_REQUIRE(mkdir("emptyroot", 0755) == 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		int fd;

		if (chroot("emptyroot") == -1 || chdir("/") == -1)
			_exit(10);
		fd = shm_open(nm("c"), O_RDWR | O_CREAT | O_EXCL, 0600);
		if (fd == -1)
			_exit(11);
		if (ftruncate(fd, 100) == -1)
			_exit(12);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "in an empty chroot: status %#x", status);
	/* The object made in the chroot is the one seen outside. */
	ATF_CHECK_MSG(shm_unlink(nm("c")) == 0, "shm_unlink %s: %s",
	    nm("c"), strerror(errno));
}
ATF_TC_CLEANUP(no_file_system, tc)
{
	cleanup("c");
}

ATF_TC_WITH_CLEANUP(no_seals);
ATF_TC_HEAD(no_seals, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "seals are for memfd: a named object refuses them");
}
ATF_TC_BODY(no_seals, tc)
{
	int fd;

	ATF_REQUIRE((fd = shm_open(nm("z"), O_RDWR | O_CREAT | O_EXCL,
	    0600)) != -1);
	errno = 0;
	ATF_CHECK(fcntl(fd, F_ADD_SEALS, F_SEAL_GROW) == -1 &&
	    errno == EPERM);
	RL(shm_unlink(nm("z")));
}
ATF_TC_CLEANUP(no_seals, tc)
{
	cleanup("z");
}

/*
 * Exclusive creation from many threads: each round, exactly one wins.
 */
#define	XTHREADS	8
#define	XROUNDS		200

static pthread_barrier_t xbar;
static int xwins[XROUNDS];
static pthread_mutex_t xlock = PTHREAD_MUTEX_INITIALIZER;
static int xerrors;

static void *
excl_thread(void *arg)
{
	char name[64];
	int r, fd;

	for (r = 0; r < XROUNDS; r++) {
		(void)snprintf(name, sizeof(name), "/t_shm_open.%d.x%d",
		    (int)getpid(), r);
		(void)pthread_barrier_wait(&xbar);
		fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
		pthread_mutex_lock(&xlock);
		if (fd != -1)
			xwins[r]++;
		else if (errno != EEXIST)
			xerrors++;
		pthread_mutex_unlock(&xlock);
		if (fd != -1)
			(void)close(fd);
		(void)pthread_barrier_wait(&xbar);
		if (arg != NULL)
			(void)shm_unlink(name);
	}
	return NULL;
}

ATF_TC(excl_race);
ATF_TC_HEAD(excl_race, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "of threads creating one name with O_EXCL at once, exactly one "
	    "succeeds and the others get EEXIST");
}
ATF_TC_BODY(excl_race, tc)
{
	pthread_t t[XTHREADS];
	int i, r;

	ATF_REQUIRE(pthread_barrier_init(&xbar, NULL, XTHREADS) == 0);
	for (i = 0; i < XTHREADS; i++)
		ATF_REQUIRE(pthread_create(&t[i], NULL, excl_thread,
		    i == 0 ? (void *)1 : NULL) == 0);
	for (i = 0; i < XTHREADS; i++)
		ATF_REQUIRE(pthread_join(t[i], NULL) == 0);
	ATF_CHECK_EQ(xerrors, 0);
	for (r = 0; r < XROUNDS; r++)
		ATF_CHECK_EQ_MSG(xwins[r], 1, "round %d: %d winners", r,
		    xwins[r]);
}

static int64_t
shmctl_get(const char *leaf)
{
	char name[64];
	int64_t v;
	size_t len = sizeof(v);

	(void)snprintf(name, sizeof(name), "kern.posix.%s", leaf);
	ATF_REQUIRE_MSG(sysctlbyname(name, &v, &len, NULL, 0) == 0,
	    "%s: %s", name, strerror(errno));
	return v;
}

static void
shmctl_set(const char *leaf, int64_t v)
{
	char name[64];

	(void)snprintf(name, sizeof(name), "kern.posix.%s", leaf);
	ATF_REQUIRE_MSG(sysctlbyname(name, NULL, NULL, &v, sizeof(v)) == 0,
	    "%s: %s", name, strerror(errno));
}

ATF_TC(accounting);
ATF_TC_HEAD(accounting, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A named object counts, in whole pages, from creation until it "
	    "is freed, after its name is gone; a memfd does not count");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}

ATF_TC_BODY(accounting, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	int64_t names, objects, bytes;
	int fd, mfd;

	names = shmctl_get("shm_names");
	objects = shmctl_get("shm_objects");
	bytes = shmctl_get("shm_bytes");
	ATF_CHECK(shmctl_get("shm_maxbytes") > 0);
	ATF_CHECK(shmctl_get("shm_maxobjects") > 0);

	RL(fd = shm_open(nm("a"), O_RDWR | O_CREAT | O_EXCL, 0600));
	ATF_CHECK_EQ(shmctl_get("shm_names"), names + 1);
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects + 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes);

	RL(ftruncate(fd, 1));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + pg);
	RL(ftruncate(fd, 3 * pg + 1));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 4 * pg);
	RL(ftruncate(fd, 2 * pg));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 2 * pg);

	RL(shm_unlink(nm("a")));
	ATF_CHECK_EQ(shmctl_get("shm_names"), names);
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects + 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 2 * pg);

	RL(mfd = memfd_create("acct", 0));
	RL(ftruncate(mfd, 8 * pg));
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects + 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 2 * pg);
	RL(close(mfd));

	RL(close(fd));
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes);
}

ATF_TC_WITH_CLEANUP(limits);
ATF_TC_HEAD(limits, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Past the limits shm_open, ftruncate and posix_fallocate fail "
	    "with ENOSPC and a write fills what fits");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}

ATF_TC_BODY(limits, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	int64_t maxbytes, maxobjects;
	char *buf;
	FILE *f;
	int fd, fd2;

	maxbytes = shmctl_get("shm_maxbytes");
	maxobjects = shmctl_get("shm_maxobjects");
	ATF_REQUIRE((f = fopen("saved", "w")) != NULL);
	fprintf(f, "%lld %lld\n", (long long)maxbytes,
	    (long long)maxobjects);
	ATF_REQUIRE(fclose(f) == 0);

	/* Room for 4 more pages and 1 more object. */
	shmctl_set("shm_maxbytes", shmctl_get("shm_bytes") + 4 * pg);
	shmctl_set("shm_maxobjects", shmctl_get("shm_objects") + 1);

	RL(fd = shm_open(nm("l"), O_RDWR | O_CREAT | O_EXCL, 0600));
	ATF_CHECK_ERRNO(ENOSPC,
	    shm_open(nm("l2"), O_RDWR | O_CREAT, 0600) == -1);
	/* Opening an existing name takes no new object. */
	RL(fd2 = shm_open(nm("l"), O_RDWR, 0));
	RL(close(fd2));

	ATF_CHECK_ERRNO(ENOSPC, ftruncate(fd, 5 * pg) == -1);
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 5 * pg), ENOSPC);
	RL(ftruncate(fd, 3 * pg));

	/* 3 pages asked for at 2: only the 2 pages up to the limit. */
	buf = calloc(3, pg);
	ATF_REQUIRE(buf != NULL);
	ATF_CHECK_EQ(pwrite(fd, buf, 3 * pg, 2 * pg), 2 * pg);
	ATF_CHECK_ERRNO(ENOSPC, pwrite(fd, buf, 1, 4 * pg) == -1);
	/* Within the size there is always room. */
	ATF_CHECK_EQ(pwrite(fd, buf, pg, 0), pg);
	free(buf);

	RL(shm_unlink(nm("l")));
	RL(close(fd));
	/* Freed: its object and pages are back. */
	RL(fd = shm_open(nm("l2"), O_RDWR | O_CREAT | O_EXCL, 0600));
	RL(ftruncate(fd, 4 * pg));
	RL(shm_unlink(nm("l2")));
	RL(close(fd));

	shmctl_set("shm_maxbytes", maxbytes);
	shmctl_set("shm_maxobjects", maxobjects);
}

ATF_TC_CLEANUP(limits, tc)
{
	long long maxbytes, maxobjects;
	FILE *f;

	(void)shm_unlink(nm("l"));
	(void)shm_unlink(nm("l2"));
	if ((f = fopen("saved", "r")) == NULL)
		return;
	if (fscanf(f, "%lld %lld", &maxbytes, &maxobjects) == 2) {
		int64_t b = maxbytes, o = maxobjects;

		(void)sysctlbyname("kern.posix.shm_maxbytes", NULL, NULL,
		    &b, sizeof(b));
		(void)sysctlbyname("kern.posix.shm_maxobjects", NULL, NULL,
		    &o, sizeof(o));
	}
	(void)fclose(f);
}

ATF_TC(file_size_limit);
ATF_TC_HEAD(file_size_limit, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "RLIMIT_FSIZE bounds growth by ftruncate, posix_fallocate and "
	    "write (EFBIG, SIGXFSZ), for shm_open and memfd objects");
}

static volatile sig_atomic_t xfsz;

static void
on_xfsz(int signo)
{

	xfsz++;
}

static void
check_fsize(int fd, long pg)
{
	char buf[64] = { 0 };

	xfsz = 0;
	ATF_CHECK_ERRNO(EFBIG, ftruncate(fd, 4 * pg) == -1);
	ATF_CHECK_EQ(xfsz, 1);
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4 * pg), EFBIG);
	RL(ftruncate(fd, 3 * pg));
	/* Crossing the limit: only what fits below it. */
	ATF_CHECK_EQ(pwrite(fd, buf, sizeof(buf), 3 * pg - 10), 10);
	ATF_CHECK_ERRNO(EFBIG, pwrite(fd, buf, 1, 3 * pg) == -1);
	/* Shrinking past it is fine. */
	RL(ftruncate(fd, pg));
}

ATF_TC_BODY(file_size_limit, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	struct rlimit rl;
	int fd;

	ATF_REQUIRE(signal(SIGXFSZ, on_xfsz) != SIG_ERR);
	rl.rlim_cur = rl.rlim_max = 3 * pg;
	RL(setrlimit(RLIMIT_FSIZE, &rl));

	RL(fd = shm_open(nm("z"), O_RDWR | O_CREAT | O_EXCL, 0600));
	RL(shm_unlink(nm("z")));
	check_fsize(fd, pg);
	RL(close(fd));

	RL(fd = memfd_create("fsize", 0));
	check_fsize(fd, pg);
	RL(close(fd));
}

ATF_TP_ADD_TCS(tp)
{

	testpid = getpid();
	ATF_TP_ADD_TC(tp, names);
	ATF_TP_ADD_TC(tp, flags);
	ATF_TP_ADD_TC(tp, attributes);
	ATF_TP_ADD_TC(tp, unlink_keeps_object);
	ATF_TP_ADD_TC(tp, shared_between_processes);
	ATF_TP_ADD_TC(tp, read_only);
	ATF_TP_ADD_TC(tp, permissions);
	ATF_TP_ADD_TC(tp, no_file_system);
	ATF_TP_ADD_TC(tp, no_seals);
	ATF_TP_ADD_TC(tp, excl_race);
	ATF_TP_ADD_TC(tp, accounting);
	ATF_TP_ADD_TC(tp, limits);
	ATF_TP_ADD_TC(tp, file_size_limit);

	return atf_no_error();
}
