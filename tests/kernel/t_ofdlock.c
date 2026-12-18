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
 * Locks owned by an open file description (F_OFD_GETLK, F_OFD_SETLK,
 * F_OFD_SETLKW; POSIX.1-2024 fcntl(2)).
 */

#include <sys/file.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

#define	FILENAME	"lockfile"

static int
ofd_lock(int fd, int cmd, short type, off_t start, off_t len)
{
	struct flock fl;

	memset(&fl, 0, sizeof(fl));
	fl.l_type = type;
	fl.l_whence = SEEK_SET;
	fl.l_start = start;
	fl.l_len = len;
	return fcntl(fd, cmd, &fl);
}

static int
openfile(void)
{
	int fd;

	RL(fd = open(FILENAME, O_RDWR | O_CREAT, 0644));
	return fd;
}

/* Is [start, start+len) write-lockable through fd's description? */
static bool
free_for(int fd, off_t start, off_t len)
{
	int rv;

	rv = ofd_lock(fd, F_OFD_SETLK, F_WRLCK, start, len);
	if (rv == 0) {
		RL(ofd_lock(fd, F_OFD_SETLK, F_UNLCK, start, len));
		return true;
	}
	ATF_REQUIRE_MSG(errno == EAGAIN, "F_OFD_SETLK: %s", strerror(errno));
	return false;
}

ATF_TC(owner_is_description);
ATF_TC_HEAD(owner_is_description, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Two opens in one process are different lock owners");
}
ATF_TC_BODY(owner_is_description, tc)
{
	int fd1, fd2;

	fd1 = openfile();
	fd2 = openfile();
	RL(ofd_lock(fd1, F_OFD_SETLK, F_WRLCK, 0, 10));
	ATF_CHECK(!free_for(fd2, 0, 10));
	ATF_CHECK(!free_for(fd2, 5, 1));
	ATF_CHECK(free_for(fd2, 10, 10));
	/* the process's own record lock conflicts as well */
	ATF_CHECK_ERRNO(EAGAIN, ofd_lock(fd2, F_SETLK, F_WRLCK, 0, 10) == -1);
	/* read locks share */
	RL(ofd_lock(fd1, F_OFD_SETLK, F_RDLCK, 0, 10));
	RL(ofd_lock(fd2, F_OFD_SETLK, F_RDLCK, 0, 10));
}

ATF_TC(dup_and_close);
ATF_TC_HEAD(dup_and_close, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Duplicates share the lock; only the last close releases it");
}
ATF_TC_BODY(dup_and_close, tc)
{
	int fd1, fd2, fd3, other;

	fd1 = openfile();
	other = openfile();
	RL(fd2 = dup(fd1));
	RL(ofd_lock(fd1, F_OFD_SETLK, F_WRLCK, 0, 0));
	/* same owner through the duplicate */
	RL(ofd_lock(fd2, F_OFD_SETLK, F_WRLCK, 0, 0));
	RL(close(fd2));
	ATF_CHECK(!free_for(other, 0, 1));
	/* closing an unrelated descriptor of the file keeps it too */
	fd3 = openfile();
	RL(close(fd3));
	ATF_CHECK(!free_for(other, 0, 1));
	/* a stray flock(2) unlock does not detach the OFD lock */
	RL(flock(fd1, LOCK_UN));
	ATF_CHECK(!free_for(other, 0, 1));
	RL(close(fd1));
	ATF_CHECK(free_for(other, 0, 0));
}

ATF_TC(fork_shares);
ATF_TC_HEAD(fork_shares, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A child shares the description and so the lock");
}
ATF_TC_BODY(fork_shares, tc)
{
	int fd, other, status;
	pid_t pid;

	fd = openfile();
	other = openfile();
	RL(ofd_lock(fd, F_OFD_SETLK, F_WRLCK, 0, 0));
	RL(pid = fork());
	if (pid == 0) {
		/* same owner: relocking and unlocking a part works */
		if (ofd_lock(fd, F_OFD_SETLK, F_WRLCK, 0, 0) == -1)
			_exit(1);
		if (ofd_lock(fd, F_OFD_SETLK, F_UNLCK, 100, 10) == -1)
			_exit(2);
		/* exit closes the child's descriptor, not the lock */
		_exit(0);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "child status %#x", status);
	ATF_CHECK(!free_for(other, 0, 100));
	ATF_CHECK(free_for(other, 100, 10));
	ATF_CHECK(!free_for(other, 110, 1));
}

ATF_TC(getlk);
ATF_TC_HEAD(getlk, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "F_OFD_GETLK and F_GETLK report an OFD lock with l_pid -1");
}
ATF_TC_BODY(getlk, tc)
{
	struct flock fl;
	int fd1, fd2, cmd, i;

	fd1 = openfile();
	fd2 = openfile();
	RL(ofd_lock(fd1, F_OFD_SETLK, F_WRLCK, 20, 5));
	for (i = 0; i < 2; i++) {
		cmd = i == 0 ? F_OFD_GETLK : F_GETLK;
		memset(&fl, 0, sizeof(fl));
		fl.l_type = F_RDLCK;
		fl.l_whence = SEEK_SET;
		fl.l_start = 0;
		fl.l_len = 0;
		RL(fcntl(fd2, cmd, &fl));
		ATF_CHECK_EQ_MSG(fl.l_type, F_WRLCK, "cmd %d", cmd);
		ATF_CHECK_EQ_MSG(fl.l_start, 20, "cmd %d", cmd);
		ATF_CHECK_EQ_MSG(fl.l_len, 5, "cmd %d", cmd);
		ATF_CHECK_EQ_MSG(fl.l_pid, -1, "cmd %d", cmd);
	}
	/* the owner itself sees no conflict */
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	RL(fcntl(fd1, F_OFD_GETLK, &fl));
	ATF_CHECK_EQ(fl.l_type, F_UNLCK);
}

static int waitfd;
static volatile bool waited;

static void *
waiter(void *cookie)
{

	RL(ofd_lock(waitfd, F_OFD_SETLKW, F_WRLCK, 0, 0));
	waited = true;
	return NULL;
}

ATF_TC(setlkw_waits);
ATF_TC_HEAD(setlkw_waits, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "F_OFD_SETLKW waits for another description in the same process");
}
ATF_TC_BODY(setlkw_waits, tc)
{
	pthread_t t;
	int fd;

	fd = openfile();
	waitfd = openfile();
	RL(ofd_lock(fd, F_OFD_SETLK, F_WRLCK, 0, 0));
	RZ(pthread_create(&t, NULL, waiter, NULL));
	usleep(200000);
	ATF_CHECK(!waited);
	RL(close(fd));
	alarm(5);
	RZ(pthread_join(t, NULL));
	ATF_CHECK(waited);
}

ATF_TC(bad_args);
ATF_TC_HEAD(bad_args, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "OFD locks check the access mode, the lock type and l_pid");
}
ATF_TC_BODY(bad_args, tc)
{
	int rfd, wfd;

	(void)close(openfile());
	RL(rfd = open(FILENAME, O_RDONLY));
	RL(wfd = open(FILENAME, O_WRONLY));
	ATF_CHECK_ERRNO(EBADF,
	    ofd_lock(rfd, F_OFD_SETLK, F_WRLCK, 0, 0) == -1);
	ATF_CHECK_ERRNO(EBADF,
	    ofd_lock(wfd, F_OFD_SETLK, F_RDLCK, 0, 0) == -1);
	ATF_CHECK_ERRNO(EINVAL, ofd_lock(rfd, F_OFD_SETLK, 42, 0, 0) == -1);
	ATF_CHECK_ERRNO(EINVAL, ofd_lock(rfd, F_OFD_GETLK, 42, 0, 0) == -1);
	/* l_pid is zero on input for OFD locks */
	{
		struct flock fl;

		memset(&fl, 0, sizeof(fl));
		fl.l_type = F_RDLCK;
		fl.l_whence = SEEK_SET;
		fl.l_pid = getpid();
		ATF_CHECK_ERRNO(EINVAL, fcntl(rfd, F_OFD_SETLK, &fl) == -1);
		ATF_CHECK_ERRNO(EINVAL, fcntl(rfd, F_OFD_GETLK, &fl) == -1);
		/* ignored for process-owned locks */
		RL(fcntl(rfd, F_SETLK, &fl));
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, owner_is_description);
	ATF_TP_ADD_TC(tp, dup_and_close);
	ATF_TP_ADD_TC(tp, fork_shares);
	ATF_TP_ADD_TC(tp, getlk);
	ATF_TP_ADD_TC(tp, setlkw_waits);
	ATF_TP_ADD_TC(tp, bad_args);
	return atf_no_error();
}
