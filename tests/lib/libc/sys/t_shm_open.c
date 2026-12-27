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

#include <uvm/uvm_extern.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

static char shmname[64];

/*
 * Names carry the identity of the test's work directory, taken at the
 * start: forked children use the same names as their parent, and a
 * cleanup, which runs in another process but in the same directory,
 * finds the names its body made.
 */
static unsigned long long testid;

static const char *
nm(const char *tag)
{

	(void)snprintf(shmname, sizeof(shmname), "/t_shm_open.%llx.%s",
	    testid, tag);
	return shmname;
}

static void
cleanup(const char *tag)
{

	(void)shm_unlink(nm(tag));
}

/*
 * A name of exactly NAME_MAX bytes after the slash, still this run's:
 * the usual prefix padded with 'x'.  extra adds that many more bytes.
 */
static void
longnm(char *buf, size_t size, size_t extra)
{
	size_t len;

	ATF_REQUIRE(size >= NAME_MAX + extra + 2);
	len = strlcpy(buf, nm("L."), size);
	memset(buf + len, 'x', NAME_MAX + 1 + extra - len);
	buf[NAME_MAX + 1 + extra] = '\0';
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

	longnm(longname, sizeof(longname), 0);
	ATF_REQUIRE((fd = shm_open(longname, O_RDWR | O_CREAT, 0600)) != -1);
	/* F_GETPATH gives the whole name back, slash and all. */
	ATF_REQUIRE(fcntl(fd, F_GETPATH, path) != -1);
	ATF_CHECK_STREQ(path, longname);
	ATF_CHECK(shm_unlink(longname) == 0);
	RL(close(fd));
	longnm(longname, sizeof(longname), 1);
	errno = 0;
	ATF_CHECK(shm_open(longname, O_RDWR | O_CREAT, 0600) == -1 &&
	    errno == ENAMETOOLONG);
	RL(shm_unlink(nm("n")));
}
ATF_TC_CLEANUP(names, tc)
{
	char longname[NAME_MAX + 3];

	cleanup("n");
	longnm(longname, sizeof(longname), 0);
	(void)shm_unlink(longname);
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
	    "chroot; names belong to the root directory, so a chroot and "
	    "the host do not see each other's");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(no_file_system, tc)
{
	pid_t pid;
	int status, hfd;

	ATF_REQUIRE(mkdir("emptyroot", 0755) == 0);
	RL(hfd = shm_open(nm("h"), O_RDWR | O_CREAT | O_EXCL, 0666));
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		int fd, fd2;

		if (chroot("emptyroot") == -1 || chdir("/") == -1)
			_exit(10);
		/* The host's name is not there. */
		if (shm_open(nm("h"), O_RDWR, 0) != -1 || errno != ENOENT)
			_exit(13);
		if (shm_unlink(nm("h")) != -1 || errno != ENOENT)
			_exit(14);
		fd = shm_open(nm("c"), O_RDWR | O_CREAT | O_EXCL, 0600);
		if (fd == -1)
			_exit(11);
		if (ftruncate(fd, 100) == -1)
			_exit(12);
		/* The same root sees the same name. */
		fd2 = shm_open(nm("c"), O_RDWR, 0);
		if (fd2 == -1)
			_exit(15);
		/* Only this root can remove it: the cleanup outside cannot. */
		if (shm_unlink(nm("c")) == -1)
			_exit(16);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "in an empty chroot: status %#x", status);
	/* The chroot's name is not the host's. */
	errno = 0;
	ATF_CHECK_MSG(shm_unlink(nm("c")) == -1 && errno == ENOENT,
	    "shm_unlink %s outside the chroot: %s", nm("c"),
	    strerror(errno));
	RL(shm_unlink(nm("h")));
	RL(close(hfd));
}
ATF_TC_CLEANUP(no_file_system, tc)
{
	cleanup("c");
	cleanup("h");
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
	    "An object counts from creation until it is freed, after its "
	    "name is gone, and its pages count from their first use, not "
	    "its size; a memfd counts its pages but is no named object");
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

	RL(ftruncate(fd, 3 * pg + 1));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes);
	ATF_REQUIRE_EQ(pwrite(fd, "x", 1, 3 * pg), 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + pg);
	ATF_REQUIRE_EQ(pwrite(fd, "xy", 2, pg - 1), 2);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 3 * pg);
	ATF_REQUIRE_EQ(pwrite(fd, "z", 1, pg), 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 3 * pg);
	RL(ftruncate(fd, 2 * pg));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 2 * pg);

	RL(shm_unlink(nm("a")));
	ATF_CHECK_EQ(shmctl_get("shm_names"), names);
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects + 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 2 * pg);

	RL(mfd = memfd_create("acct", 0));
	ATF_REQUIRE_EQ(posix_fallocate(mfd, 0, 8 * pg), 0);
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects + 1);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 10 * pg);
	RL(close(mfd));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes + 2 * pg);

	RL(close(fd));
	ATF_CHECK_EQ(shmctl_get("shm_objects"), objects);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), bytes);
}

/*
 * Tests that change the limits keep the old ones in a file for the cleanup,
 * which runs whatever becomes of the body.
 */
static void
limits_save(void)
{
	FILE *f;

	ATF_REQUIRE((f = fopen("saved", "w")) != NULL);
	fprintf(f, "%lld %lld\n", (long long)shmctl_get("shm_maxbytes"),
	    (long long)shmctl_get("shm_maxobjects"));
	ATF_REQUIRE(fclose(f) == 0);
}

static void
limits_restore(void)
{
	long long maxbytes, maxobjects;
	FILE *f;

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

/* Leave room for so many pages more. */
static void
limit_room(int64_t pages)
{

	shmctl_set("shm_maxbytes", shmctl_get("shm_bytes") +
	    pages * sysconf(_SC_PAGESIZE));
}

static void
limit_head(atf_tc_t *tc, const char *descr)
{

	atf_tc_set_md_var(tc, "descr", "%s", descr);
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}

static int64_t
blocks(int fd)
{
	struct stat st;

	RL(fstat(fd, &st));
	return (int64_t)st.st_blocks * 512;
}

ATF_TC_WITH_CLEANUP(limits);
ATF_TC_HEAD(limits, tc)
{
	limit_head(tc,
	    "Past the limits shm_open and posix_fallocate fail with ENOSPC, "
	    "a write fills what fits, and a size alone needs no room");
}

ATF_TC_BODY(limits, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	struct stat st;
	int64_t b;
	char *buf;
	int fd, fd2;

	limits_save();
	/* Room for 4 more pages and 1 more object. */
	b = shmctl_get("shm_bytes");
	limit_room(4);
	shmctl_set("shm_maxobjects", shmctl_get("shm_objects") + 1);

	RL(fd = shm_open(nm("l"), O_RDWR | O_CREAT | O_EXCL, 0600));
	ATF_CHECK_ERRNO(ENOSPC,
	    shm_open(nm("l2"), O_RDWR | O_CREAT, 0600) == -1);
	/* Opening an existing name takes no new object. */
	RL(fd2 = shm_open(nm("l"), O_RDWR, 0));
	RL(close(fd2));

	/* All or nothing. */
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 5 * pg), ENOSPC);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, 0);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b);

	/* A write past the end grows the object by what it wrote. */
	ATF_REQUIRE((buf = calloc(8, pg)) != NULL);
	memset(buf, 'w', 8 * pg);
	ATF_CHECK_EQ(pwrite(fd, buf, 6 * pg, 10 * pg), 4 * pg);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, 14 * pg);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 4 * pg);

	/* Full: nothing new anywhere, and no change of the size. */
	ATF_CHECK_ERRNO(ENOSPC, pwrite(fd, buf, 1, 14 * pg) == -1);
	ATF_CHECK_ERRNO(ENOSPC, pwrite(fd, buf, 1, 0) == -1);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, 14 * pg);
	/* What is there can be written again, up to where it ends. */
	ATF_CHECK_EQ(pwrite(fd, buf, 4 * pg, 10 * pg), 4 * pg);
	ATF_CHECK_EQ(pwrite(fd, buf, 3 * pg, 13 * pg + 1), pg - 1);
	/* The size is free, and holes are read without room. */
	RL(ftruncate(fd, 1000 * pg));
	ATF_CHECK_EQ(pread(fd, buf, 8 * pg, 8 * pg), 8 * pg);
	ATF_CHECK_EQ(buf[0], 0);
	ATF_CHECK_EQ(buf[2 * pg - 1], 0);
	ATF_CHECK_EQ(buf[2 * pg], 'w');
	ATF_CHECK_EQ(buf[6 * pg - 1], 'w');
	ATF_CHECK_EQ(buf[6 * pg], 0);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 4 * pg);
	/* An end inside a hole or a page: nothing to pay for either. */
	RL(ftruncate(fd, 500 * pg + 1));
	RL(ftruncate(fd, 600 * pg));
	RL(ftruncate(fd, 12 * pg + 1));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 3 * pg);
	free(buf);

	RL(shm_unlink(nm("l")));
	RL(close(fd));
	/* Freed: its object and pages are back. */
	RL(fd = shm_open(nm("l2"), O_RDWR | O_CREAT | O_EXCL, 0600));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4 * pg), 0);
	RL(shm_unlink(nm("l2")));
	RL(close(fd));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b);
	limits_restore();
}

ATF_TC_CLEANUP(limits, tc)
{

	(void)shm_unlink(nm("l"));
	(void)shm_unlink(nm("l2"));
	limits_restore();
}

ATF_TC(sparse);
ATF_TC_HEAD(sparse, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "objects can be much larger than the limit; only the pages "
	    "touched count, in shm_bytes and in st_blocks");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(sparse, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	/* 2^31 pages: past what an int can count. */
	const off_t far = (off_t)pg << 31;
	const int64_t base = shmctl_get("shm_bytes");
	const off_t big = (off_t)shmctl_get("shm_maxbytes") * 4;
	const size_t win = 64 * pg;
	char c, *p, *q;
	int fd[4], i;

	/* As a graphics driver does: several large ones, little used. */
	for (i = 0; i < 4; i++) {
		RL(fd[i] = memfd_create("sparse", 0));
		RL(ftruncate(fd[i], big));
	}
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base);

	REQUIRE_LIBC(p = mmap(NULL, win, PROT_READ | PROT_WRITE, MAP_SHARED,
	    fd[0], big / 2 / pg * pg), MAP_FAILED);
	p[0] = p[7 * pg] = p[63 * pg] = 'x';
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base + 3 * pg);
	ATF_CHECK_EQ(blocks(fd[0]), 3 * pg);
	p[1] = p[7 * pg + 1] = 'y';
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base + 3 * pg);

	/* Reading a hole with read(2) makes no page. */
	c = 'c';
	ATF_CHECK_EQ(pread(fd[0], &c, 1, big - 1), 1);
	ATF_CHECK_EQ(c, 0);
	ATF_CHECK_EQ(blocks(fd[0]), 3 * pg);

	RL(ftruncate(fd[1], far + pg));
	ATF_REQUIRE_EQ(pwrite(fd[1], "near", 4, 0), 4);
	ATF_REQUIRE_EQ(pwrite(fd[1], "far!", 4, far), 4);
	REQUIRE_LIBC(q = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd[1], 0),
	    MAP_FAILED);
	ATF_CHECK(memcmp(q, "near", 4) == 0);
	RL(munmap(q, pg));
	REQUIRE_LIBC(q = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd[1], far),
	    MAP_FAILED);
	ATF_CHECK(memcmp(q, "far!", 4) == 0);
	RL(munmap(q, pg));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base + 5 * pg);

	RL(munmap(p, win));
	for (i = 0; i < 4; i++)
		RL(close(fd[i]));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base);
}

static volatile sig_atomic_t bus_code;
static void * volatile bus_addr;
static sigjmp_buf bus_env;

static void
on_bus(int signo, siginfo_t *si, void *ctx)
{

	bus_code = si->si_code;
	bus_addr = si->si_addr;
	siglongjmp(bus_env, 1);
}

static void
catch_bus(void)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = on_bus;
	sa.sa_flags = SA_SIGINFO;
	RL(sigaction(SIGBUS, &sa, NULL));
}

/* Store to *p: false if that gave a SIGBUS. */
static bool
store(volatile char *p, char c)
{

	if (sigsetjmp(bus_env, 1) != 0)
		return false;
	*p = c;
	return true;
}

ATF_TC_WITH_CLEANUP(fault_past_limit);
ATF_TC_HEAD(fault_past_limit, tc)
{
	limit_head(tc,
	    "touching a new page past the limit gives SIGBUS, a system call "
	    "that does so fails, and the object goes on working");
}
ATF_TC_BODY(fault_past_limit, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	int fd, fds[2];
	char *p;

	limits_save();
	limit_room(2);
	catch_bus();
	RL(fd = memfd_create("bus", 0));
	RL(ftruncate(fd, 10 * pg));
	REQUIRE_LIBC(p = mmap(NULL, 10 * pg, PROT_READ | PROT_WRITE,
	    MAP_SHARED, fd, 0), MAP_FAILED);
	ATF_REQUIRE(store(p, 'a'));
	ATF_REQUIRE(store(p + 5 * pg, 'b'));

	ATF_REQUIRE(!store(p + 7 * pg + 3, 'c'));
	ATF_CHECK_EQ_MSG(bus_code, BUS_ADRERR, "si_code %d", (int)bus_code);
	ATF_CHECK_EQ_MSG(bus_addr, p + 7 * pg + 3, "si_addr %p, not %p",
	    bus_addr, p + 7 * pg + 3);

	/* The kernel touches one: an error, no signal, no hang. */
	RL(pipe(fds));
	ATF_REQUIRE_EQ(write(fds[1], "data", 4), 4);
	ATF_CHECK_EQ(read(fds[0], p + 8 * pg, 4), -1);
	ATF_CHECK_EQ(write(fds[1], p + 8 * pg, 4), -1);

	/* No harm done. */
	ATF_CHECK_EQ(blocks(fd), 2 * pg);
	ATF_CHECK(p[0] == 'a' && p[5 * pg] == 'b');
	ATF_CHECK(store(p + 1, 'd'));

	/* Give a page back, and there is room for another. */
	RL(ftruncate(fd, 5 * pg));
	RL(ftruncate(fd, 10 * pg));
	ATF_CHECK(store(p + 7 * pg, 'e'));
	ATF_CHECK(!store(p + 5 * pg, 'f'));
	RL(munmap(p, 10 * pg));
	RL(close(fd));
	limits_restore();
}
ATF_TC_CLEANUP(fault_past_limit, tc)
{

	limits_restore();
}

ATF_TC_WITH_CLEANUP(fallocate_reserves);
ATF_TC_HEAD(fallocate_reserves, tc)
{
	limit_head(tc,
	    "after posix_fallocate no store or write in the range fails, "
	    "whatever others use; without room for all of it nothing "
	    "changes");
}
ATF_TC_BODY(fallocate_reserves, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	int64_t b;
	int fd, fd2, i;
	char c, *p;

	limits_save();
	b = shmctl_get("shm_bytes");
	limit_room(8);
	catch_bus();
	RL(fd = memfd_create("reserve", 0));
	RL(fd2 = memfd_create("other", 0));
	RL(ftruncate(fd, 20 * pg));
	RL(ftruncate(fd2, 20 * pg));
	REQUIRE_LIBC(p = mmap(NULL, 20 * pg, PROT_READ | PROT_WRITE,
	    MAP_SHARED, fd, 0), MAP_FAILED);

	/* One page written, one only read, both in the range. */
	ATF_REQUIRE(store(p + 3 * pg, 'x'));
	c = *(volatile char *)(p + 4 * pg);
	ATF_CHECK_EQ(c, 0);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 2 * pg);

	/* 9 pages are too many, though 2 of them are there. */
	ATF_CHECK_EQ(posix_fallocate(fd, 2 * pg, 9 * pg), ENOSPC);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 2 * pg);
	/* So is a range larger than any memory. */
	ATF_CHECK_EQ(posix_fallocate(fd, 0, (off_t)1 << 60), ENOSPC);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 2 * pg);

	/* From the last byte of page 2 to the first of page 7. */
	ATF_REQUIRE_EQ(posix_fallocate(fd, 3 * pg - 1, 4 * pg + 2), 0);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 6 * pg);
	ATF_CHECK_EQ(p[3 * pg], 'x');

	/* Somebody else takes the rest. */
	while (pwrite(fd2, "o", 1, lseek(fd2, pg, SEEK_CUR)) == 1)
		continue;
	ATF_CHECK_EQ(errno, ENOSPC);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + 8 * pg);

	for (i = 2; i <= 7; i++)
		ATF_CHECK_MSG(store(p + i * pg + 1, 'r'), "page %d", i);
	ATF_CHECK_EQ(pwrite(fd, "w", 1, 6 * pg), 1);
	ATF_CHECK(!store(p + pg, 'r'));
	ATF_CHECK(!store(p + 8 * pg, 'r'));
	/* A second time there is nothing left to do. */
	ATF_CHECK_EQ(posix_fallocate(fd, 2 * pg, 6 * pg), 0);

	RL(munmap(p, 20 * pg));
	RL(close(fd));
	RL(close(fd2));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b);
	limits_restore();
}
ATF_TC_CLEANUP(fallocate_reserves, tc)
{

	limits_restore();
}

#define	PPROCS		16
#define	PPAGES		32

ATF_TC_WITH_CLEANUP(limit_parallel);
ATF_TC_HEAD(limit_parallel, tc)
{
	limit_head(tc,
	    "processes that touch pages of one object at once get exactly "
	    "as many as the limit has room for");
}
ATF_TC_BODY(limit_parallel, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	const int room = PPROCS * PPAGES / 3;
	int64_t b;
	pid_t pid[PPROCS];
	int fd, i, n, round, status, total;
	char *p;

	limits_save();
	b = shmctl_get("shm_bytes");
	catch_bus();
	RL(fd = memfd_create("parallel", 0));
	for (round = 0; round < 50; round++) {
		RL(ftruncate(fd, (off_t)PPROCS * PPAGES * pg));
		limit_room(room);
		REQUIRE_LIBC(p = mmap(NULL, PPROCS * PPAGES * pg,
		    PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0), MAP_FAILED);
		for (i = 0; i < PPROCS; i++) {
			RL(pid[i] = fork());
			if (pid[i] != 0)
				continue;
			for (n = 0; n < PPAGES; n++)
				(void)store(p + (n * PPROCS + i) * pg, 1);
			_exit(0);
		}
		for (i = 0; i < PPROCS; i++) {
			RL(waitpid(pid[i], &status, 0));
			ATF_REQUIRE_EQ(status, 0);
		}
		ATF_REQUIRE_EQ(blocks(fd), room * pg);
		ATF_REQUIRE_EQ(shmctl_get("shm_bytes"), b + room * pg);
		for (n = total = 0; n < PPROCS * PPAGES; n++) {
			char c;

			ATF_REQUIRE_EQ(pread(fd, &c, 1, n * pg), 1);
			total += c;
		}
		ATF_REQUIRE_EQ(total, room);
		RL(munmap(p, PPROCS * PPAGES * pg));
		RL(ftruncate(fd, 0));
		ATF_REQUIRE_EQ(shmctl_get("shm_bytes"), b);
	}
	RL(close(fd));
	limits_restore();
}
ATF_TC_CLEANUP(limit_parallel, tc)
{

	limits_restore();
}

ATF_TC(count_parallel);
ATF_TC_HEAD(count_parallel, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "faults, writes, posix_fallocate, reads and truncations of the "
	    "same objects from many processes leave the count right");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(count_parallel, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	const int64_t base = shmctl_get("shm_bytes");
	pid_t pid[PPROCS];
	int fd[2], i, n, status;
	char *p;

	catch_bus();		/* past the end, after a truncation */
	for (i = 0; i < 2; i++)
		RL(fd[i] = memfd_create("count", 0));
	for (i = 0; i < PPROCS; i++) {
		RL(pid[i] = fork());
		if (pid[i] != 0)
			continue;
		p = mmap(NULL, 256 * pg, PROT_READ | PROT_WRITE, MAP_SHARED,
		    fd[i % 2], 0);
		if (p == MAP_FAILED)
			_exit(1);
		srandom(i);
		for (n = 0; n < 5000; n++) {
			const int f = fd[random() % 2];
			const off_t at = random() % (256 * pg);
			char buf[3000];

			switch (random() % 8) {
			case 0:
				(void)ftruncate(f, at);
				break;
			case 1:
				(void)posix_fallocate(f, at, 5 * pg);
				break;
			case 2:
				memset(buf, 'b', sizeof(buf));
				(void)pwrite(f, buf, sizeof(buf), at);
				break;
			case 3:
				(void)pread(f, buf, sizeof(buf), at);
				break;
			default:
				(void)store(p + at, 's');
				break;
			}
		}
		_exit(0);
	}
	for (i = 0; i < PPROCS; i++) {
		RL(waitpid(pid[i], &status, 0));
		ATF_CHECK_EQ_MSG(status, 0, "status %#x", status);
	}
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base + blocks(fd[0]) +
	    blocks(fd[1]));
	RL(ftruncate(fd[0], 0));
	ATF_CHECK_EQ(blocks(fd[0]), 0);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base + blocks(fd[1]));
	RL(close(fd[0]));
	RL(close(fd[1]));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), base);
}

static struct uvmexp_sysctl
uvmexp2(void)
{
	struct uvmexp_sysctl u;
	size_t len = sizeof(u);

	RL(sysctlbyname("vm.uvmexp2", &u, &len, NULL, 0));
	return u;
}

ATF_TC_WITH_CLEANUP(swap);
ATF_TC_HEAD(swap, tc)
{
	limit_head(tc,
	    "pages count the same in memory, in swap and back in memory "
	    "(needs swap and at most 4 GB of memory)");
	atf_tc_set_md_var(tc, "timeout", "1200");
}
ATF_TC_BODY(swap, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	struct uvmexp_sysctl u;
	int64_t b, npages, i, out;
	int64_t v;
	int fd;

	u = uvmexp2();
	/* All that is not in use, and 64 MB: so much has to go out. */
	npages = u.free + u.filepages + u.execpages + (64 << 20) / pg;
	if (u.npages > ((int64_t)4 << 30) / pg)
		atf_tc_skip("too much memory to fill");
	if (u.swpages - u.swpginuse < npages / 2 + (64 << 20) / pg)
		atf_tc_skip("needs %jd MB of free swap",
		    (intmax_t)(npages / 2 * pg >> 20) + 64);

	limits_save();
	b = shmctl_get("shm_bytes");
	shmctl_set("shm_maxbytes", b + npages * pg);
	RL(fd = memfd_create("swap", 0));
	for (i = 0; i < npages; i++)
		ATF_REQUIRE_EQ(pwrite(fd, &i, sizeof(i), i * pg),
		    (ssize_t)sizeof(i));
	out = uvmexp2().swpgonly - u.swpgonly;
	ATF_CHECK_MSG(out > 0, "nothing went to swap");
	ATF_CHECK_EQ(blocks(fd), npages * pg);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + npages * pg);
	ATF_CHECK_ERRNO(ENOSPC, pwrite(fd, &i, 1, npages * pg) == -1);

	/* Back in, which sends others out. */
	for (i = 0; i < npages; i++) {
		ATF_REQUIRE_EQ(pread(fd, &v, sizeof(v), i * pg),
		    (ssize_t)sizeof(v));
		ATF_REQUIRE_EQ(v, i);
	}
	ATF_CHECK_EQ(blocks(fd), npages * pg);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + npages * pg);

	/* Pages in memory and in swap are given back alike. */
	RL(ftruncate(fd, npages / 2 * pg));
	ATF_CHECK_EQ(blocks(fd), npages / 2 * pg);
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b + npages / 2 * pg);
	RL(close(fd));
	ATF_CHECK_EQ(shmctl_get("shm_bytes"), b);
	limits_restore();
}
ATF_TC_CLEANUP(swap, tc)
{

	limits_restore();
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

ATF_TC(fsize_below_size);
ATF_TC_HEAD(fsize_below_size, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "below the current size there is room whatever RLIMIT_FSIZE "
	    "says: a write there succeeds without SIGXFSZ");
}
ATF_TC_BODY(fsize_below_size, tc)
{
	const long pg = sysconf(_SC_PAGESIZE);
	char buf[10] = { 0 };
	struct rlimit rl;
	int fd;

	ATF_REQUIRE(signal(SIGXFSZ, on_xfsz) != SIG_ERR);
	RL(fd = memfd_create("below", 0));
	RL(ftruncate(fd, 4 * pg));
	rl.rlim_cur = rl.rlim_max = 2 * pg;
	RL(setrlimit(RLIMIT_FSIZE, &rl));
	xfsz = 0;
	ATF_CHECK_EQ(pwrite(fd, buf, sizeof(buf), 3 * pg), (ssize_t)sizeof(buf));
	ATF_CHECK_EQ(xfsz, 0);
	/* Crossing the end: what fits below it. */
	ATF_CHECK_EQ(pwrite(fd, buf, sizeof(buf), 4 * pg - 4), 4);
	ATF_CHECK_ERRNO(EFBIG, pwrite(fd, buf, 1, 4 * pg) == -1);
	ATF_CHECK_EQ(xfsz, 1);
	RL(close(fd));
}

ATF_TC(failed_write_keeps_size);
ATF_TC_HEAD(failed_write_keeps_size, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a write that copies nothing leaves the size as it was, under "
	    "F_SEAL_SHRINK too");
}
ATF_TC_BODY(failed_write_keeps_size, tc)
{
	void *bad = (void *)1;	/* unmapped */
	struct stat st;
	int fd, seals;

	for (seals = 0; seals <= 1; seals++) {
		RL(fd = memfd_create("fault", MFD_ALLOW_SEALING));
		if (seals)
			RL(fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK));
		ATF_CHECK_ERRNO(EFAULT, pwrite(fd, bad, 10, 1000) == -1);
		RL(fstat(fd, &st));
		ATF_CHECK_EQ_MSG(st.st_size, 0, "seals %d: size %jd", seals,
		    (intmax_t)st.st_size);
		RL(close(fd));
	}
}

ATF_TC(max_size);
ATF_TC_HEAD(max_size, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a size past the largest an object can have fails with EFBIG "
	    "and leaves the data alone; the largest does not");
}
ATF_TC_BODY(max_size, tc)
{
	char buf[4];
	int fd;

	RL(fd = memfd_create("max", 0));
	ATF_REQUIRE_EQ(pwrite(fd, "data", 4, 0), 4);
	ATF_CHECK_ERRNO(EFBIG, ftruncate(fd, INT64_MAX) == -1);
	ATF_CHECK_ERRNO(EFBIG, ftruncate(fd, INT64_MAX - 100) == -1);
	ATF_CHECK_ERRNO(EFBIG, pwrite(fd, "x", 1, INT64_MAX - 1) == -1);
	ATF_REQUIRE_EQ(pread(fd, buf, 4, 0), 4);
	ATF_CHECK(memcmp(buf, "data", 4) == 0);
	/* The largest there is needs no memory. */
	RL(ftruncate(fd, INT64_MAX - 2 * (off_t)sysconf(_SC_PAGESIZE)));
	RL(ftruncate(fd, 4));
	ATF_REQUIRE_EQ(pread(fd, buf, 4, 0), 4);
	ATF_CHECK(memcmp(buf, "data", 4) == 0);
	RL(close(fd));
}

ATF_TC(pwrite_append);
ATF_TC_HEAD(pwrite_append, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "with O_APPEND, write appends and pwrite writes where it is "
	    "told (POSIX)");
}
ATF_TC_BODY(pwrite_append, tc)
{
	char buf[3];
	struct stat st;
	int fd;

	RL(fd = memfd_create("append", 0));
	RL(fcntl(fd, F_SETFL, O_APPEND));
	ATF_REQUIRE_EQ(write(fd, "ab", 2), 2);
	ATF_REQUIRE_EQ(pwrite(fd, "X", 1, 0), 1);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, 2);
	ATF_REQUIRE_EQ(pread(fd, buf, 2, 0), 2);
	ATF_CHECK(memcmp(buf, "Xb", 2) == 0);
	ATF_REQUIRE_EQ(write(fd, "c", 1), 1);
	ATF_REQUIRE_EQ(pread(fd, buf, 3, 0), 3);
	ATF_CHECK(memcmp(buf, "Xbc", 3) == 0);
	RL(close(fd));
}

ATF_TC(seek_data_negative);
ATF_TC_HEAD(seek_data_negative, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SEEK_DATA and SEEK_HOLE from before the start find the first "
	    "data and the first hole (POSIX)");
}
ATF_TC_BODY(seek_data_negative, tc)
{
	int fd;

	RL(fd = memfd_create("seek", 0));
	ATF_CHECK_ERRNO(ENXIO, lseek(fd, -5, SEEK_DATA) == -1);
	ATF_CHECK_EQ(lseek(fd, -5, SEEK_HOLE), 0);
	/*
	 * Written bytes are data; whether the untouched rest counts as data
	 * or as a hole is the implementation's choice, so the first hole
	 * lies anywhere from the end of the data to the end of the object.
	 */
	RL(write(fd, "abc", 3));
	RL(ftruncate(fd, 100));
	ATF_CHECK_EQ(lseek(fd, -5, SEEK_DATA), 0);
	off_t hole = lseek(fd, -5, SEEK_HOLE);
	ATF_CHECK_MSG(hole >= 3 && hole <= 100, "SEEK_HOLE from -5: %jd",
	    (intmax_t)hole);
	ATF_CHECK_ERRNO(ENXIO, lseek(fd, 100, SEEK_DATA) == -1);
	RL(close(fd));
}

ATF_TC(times_on_change);
ATF_TC_HEAD(times_on_change, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "timestamps move only when something happens: not for a read "
	    "of 0 bytes, a truncate to the same size or posix_fallocate "
	    "inside the size");
}
ATF_TC_BODY(times_on_change, tc)
{
	struct stat a, b;
	char c;
	int fd;

	RL(fd = memfd_create("times", 0));
	RL(ftruncate(fd, 100));
	RL(fstat(fd, &a));
	(void)usleep(50000);	/* past the clock's tick */
	ATF_REQUIRE_EQ(read(fd, &c, 0), 0);
	RL(ftruncate(fd, 100));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 50), 0);
	RL(fstat(fd, &b));
	ATF_CHECK(timespeccmp(&a.st_atim, &b.st_atim, ==));
	ATF_CHECK(timespeccmp(&a.st_mtim, &b.st_mtim, ==));
	ATF_CHECK(timespeccmp(&a.st_ctim, &b.st_ctim, ==));
	/* A change does move them. */
	RL(ftruncate(fd, 200));
	RL(fstat(fd, &b));
	ATF_CHECK(timespeccmp(&a.st_mtim, &b.st_mtim, <));
	RL(close(fd));
}

ATF_TP_ADD_TCS(tp)
{

	{
		struct stat st;

		if (stat(".", &st) == 0)
			testid = ((unsigned long long)st.st_dev << 40) ^
			    (unsigned long long)st.st_ino;
		else
			testid = (unsigned long long)getpid();
	}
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
	ATF_TP_ADD_TC(tp, sparse);
	ATF_TP_ADD_TC(tp, fault_past_limit);
	ATF_TP_ADD_TC(tp, fallocate_reserves);
	ATF_TP_ADD_TC(tp, limit_parallel);
	ATF_TP_ADD_TC(tp, count_parallel);
	ATF_TP_ADD_TC(tp, swap);
	ATF_TP_ADD_TC(tp, file_size_limit);
	ATF_TP_ADD_TC(tp, fsize_below_size);
	ATF_TP_ADD_TC(tp, failed_write_keeps_size);
	ATF_TP_ADD_TC(tp, max_size);
	ATF_TP_ADD_TC(tp, pwrite_append);
	ATF_TP_ADD_TC(tp, seek_data_negative);
	ATF_TP_ADD_TC(tp, times_on_change);

	return atf_no_error();
}
