/*-
 * Copyright (c) 2026 The aiBSD contributors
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

/* open(2) with O_PATH: which file it is, without opening it. */

#include <sys/param.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
mkfile(const char *name, const char *text, mode_t mode)
{
	int fd;

	ATF_REQUIRE((fd = open(name, O_CREAT | O_EXCL | O_WRONLY, 0600)) != -1);
	ATF_REQUIRE_EQ(write(fd, text, strlen(text)), (ssize_t)strlen(text));
	ATF_REQUIRE_EQ(fchmod(fd, mode), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
}

ATF_TC(refused);
ATF_TC_HEAD(refused, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "What needs an open file fails with EBADF");
}
ATF_TC_BODY(refused, tc)
{
	char buf[8] = "";
	struct kevent ev;
	struct pollfd pfd;
	struct stat st;
	struct flock fl = { .l_type = F_RDLCK, .l_whence = SEEK_SET };
	int fd, kq, n = 1;

	mkfile("file", "text", 0644);
	ATF_REQUIRE((fd = open("file", O_PATH | O_RDWR)) != -1);

	ATF_CHECK_ERRNO(EBADF, read(fd, buf, sizeof(buf)) == -1);
	ATF_CHECK_ERRNO(EBADF, write(fd, buf, 1) == -1);
	ATF_CHECK_ERRNO(EBADF, pread(fd, buf, sizeof(buf), 0) == -1);
	ATF_CHECK_ERRNO(EBADF, pwrite(fd, buf, 1, 0) == -1);
	ATF_CHECK_ERRNO(EBADF, lseek(fd, 0, SEEK_SET) == -1);
	ATF_CHECK_ERRNO(EBADF, ioctl(fd, FIONREAD, &n) == -1);
	ATF_CHECK_ERRNO(EBADF, ftruncate(fd, 0) == -1);
	ATF_CHECK_ERRNO(EBADF, fchmod(fd, 0600) == -1);
	ATF_CHECK_ERRNO(EBADF, fchown(fd, geteuid(), getegid()) == -1);
	ATF_CHECK_ERRNO(EBADF, fchflags(fd, 0) == -1);
	ATF_CHECK_ERRNO(EBADF, futimens(fd, NULL) == -1);
	ATF_CHECK_ERRNO(EBADF, fsync(fd) == -1);
	ATF_CHECK_ERRNO(EBADF, flock(fd, LOCK_SH) == -1);
	ATF_CHECK_ERRNO(EBADF, fcntl(fd, F_SETLK, &fl) == -1);
	ATF_CHECK_ERRNO(EBADF, fcntl(fd, F_SETFL, O_NONBLOCK) == -1);
	ATF_CHECK_ERRNO(EBADF, posix_fallocate(fd, 0, 1) != 0 &&
	    (errno = posix_fallocate(fd, 0, 1)) != 0);
	ATF_CHECK_ERRNO(EBADF, mmap(NULL, 4, PROT_READ, MAP_SHARED, fd, 0) ==
	    MAP_FAILED);
	ATF_CHECK_ERRNO(EBADF, mmap(NULL, 4, PROT_READ, MAP_PRIVATE, fd, 0) ==
	    MAP_FAILED);

	pfd.fd = fd;
	pfd.events = POLLIN | POLLOUT;
	ATF_CHECK_EQ(poll(&pfd, 1, 0), 1);
	ATF_CHECK_EQ(pfd.revents, POLLNVAL);

	ATF_REQUIRE((kq = kqueue()) != -1);
	EV_SET(&ev, fd, EVFILT_VNODE, EV_ADD, NOTE_DELETE, 0, 0);
	ATF_CHECK_ERRNO(EBADF, kevent(kq, &ev, 1, NULL, 0, NULL) == -1);

	/* and nothing has happened to the file */
	ATF_REQUIRE_EQ(stat("file", &st), 0);
	ATF_CHECK_EQ(st.st_size, 4);
	ATF_CHECK_EQ(st.st_mode & ALLPERMS, 0644);
	ATF_CHECK_EQ(close(fd), 0);
}

ATF_TC(allowed);
ATF_TC_HEAD(allowed, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "What only asks which file it is works");
}
ATF_TC_BODY(allowed, tc)
{
	char path[MAXPATHLEN];
	struct stat st, fst;
	struct statvfs vfs;
	int fd, fd2;

	mkfile("file", "text", 0644);
	/* O_CREAT, O_TRUNC and O_EXCL mean nothing here. */
	ATF_REQUIRE((fd = open("file", O_PATH | O_CREAT | O_TRUNC | O_EXCL |
	    O_WRONLY | O_CLOEXEC, 0600)) != -1);
	ATF_REQUIRE_EQ(stat("file", &st), 0);
	ATF_REQUIRE_EQ(fstat(fd, &fst), 0);
	ATF_CHECK_EQ(st.st_ino, fst.st_ino);
	ATF_CHECK_EQ(st.st_dev, fst.st_dev);
	ATF_CHECK_EQ(fst.st_size, 4);
	ATF_CHECK_EQ(fstatvfs(fd, &vfs), 0);
	ATF_CHECK(fpathconf(fd, _PC_LINK_MAX) > 0);

	ATF_CHECK_EQ(fcntl(fd, F_GETFL), O_PATH);
	ATF_CHECK_EQ(fcntl(fd, F_GETFD), FD_CLOEXEC);
	ATF_REQUIRE((fd2 = dup(fd)) != -1);
	ATF_CHECK_EQ(fcntl(fd2, F_GETFL), O_PATH);
	ATF_CHECK_EQ(fcntl(fd2, F_GETFD), 0);
	ATF_CHECK_EQ(fcntl(fd2, F_GETPATH, path), 0);
	ATF_CHECK_STREQ(strrchr(path, '/'), "/file");

	/* The descriptor keeps the file. */
	ATF_REQUIRE_EQ(unlink("file"), 0);
	ATF_CHECK_EQ(close(fd), 0);
	ATF_REQUIRE_EQ(fstat(fd2, &fst), 0);
	ATF_CHECK_EQ(st.st_ino, fst.st_ino);
	ATF_CHECK_EQ(fst.st_nlink, 0);
	ATF_CHECK_EQ(close(fd2), 0);

	ATF_CHECK_ERRNO(ENOENT, open("none", O_PATH | O_CREAT, 0600) == -1);
	ATF_CHECK_ERRNO(ENOENT, access("none", F_OK) == -1);
}

ATF_TC(directory);
ATF_TC_HEAD(directory, tc)
{
	atf_tc_set_md_var(tc, "descr", "O_PATH on a directory: *at(), fchdir");
}
ATF_TC_BODY(directory, tc)
{
	char buf[8];
	struct stat st;
	int dfd, fd;

	ATF_REQUIRE_EQ(mkdir("dir", 0755), 0);
	mkfile("dir/file", "text", 0644);

	ATF_CHECK_ERRNO(ENOTDIR,
	    open("dir/file", O_PATH | O_DIRECTORY) == -1);
	ATF_CHECK_ERRNO(EFTYPE, open("dir", O_PATH | O_REGULAR) == -1);
	ATF_REQUIRE((dfd = open("dir", O_PATH | O_DIRECTORY)) != -1);

	ATF_CHECK_ERRNO(EBADF, getdents(dfd, buf, sizeof(buf)) == -1);
	ATF_CHECK_EQ(fstatat(dfd, "file", &st, 0), 0);
	ATF_CHECK_EQ(faccessat(dfd, "file", R_OK, 0), 0);
	ATF_REQUIRE((fd = openat(dfd, "file", O_RDONLY)) != -1);
	ATF_CHECK_EQ(read(fd, buf, sizeof(buf)), 4);
	ATF_CHECK_EQ(close(fd), 0);
	ATF_REQUIRE((fd = openat(dfd, "file", O_PATH)) != -1);
	/* a file is not a directory to start from */
	ATF_CHECK_ERRNO(ENOTDIR, openat(fd, "file", O_RDONLY) == -1);
	ATF_CHECK_ERRNO(ENOTDIR, fchdir(fd) == -1);
	ATF_CHECK_EQ(close(fd), 0);

	ATF_REQUIRE_EQ(fchdir(dfd), 0);
	ATF_CHECK_EQ(access("file", F_OK), 0);

	ATF_CHECK_ERRNO(ENOENT, openat(dfd, "../dir/none",
	    O_PATH) == -1);
	ATF_CHECK(openat(dfd, "../dir/file",
	    O_PATH | O_RESOLVE_BENEATH) == -1);
	ATF_CHECK_EQ(close(dfd), 0);
}

ATF_TC(link);
ATF_TC_HEAD(link, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_PATH with O_NOFOLLOW gives the symbolic link itself");
}
ATF_TC_BODY(link, tc)
{
	char buf[16];
	struct stat st;
	int fd;

	mkfile("file", "text", 0644);
	ATF_REQUIRE_EQ(symlink("file", "link"), 0);
	ATF_REQUIRE_EQ(symlink("none", "dangling"), 0);

	ATF_CHECK_ERRNO(ELOOP, open("link", O_RDONLY | O_NOFOLLOW) == -1);
	ATF_REQUIRE((fd = open("link", O_PATH | O_NOFOLLOW)) != -1);
	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	ATF_CHECK(S_ISLNK(st.st_mode));
	memset(buf, 0, sizeof(buf));
	ATF_CHECK_EQ(readlinkat(fd, "", buf, sizeof(buf) - 1), 4);
	ATF_CHECK_STREQ(buf, "file");
	ATF_CHECK_EQ(close(fd), 0);

	ATF_REQUIRE((fd = open("link", O_PATH)) != -1);
	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	ATF_CHECK(S_ISREG(st.st_mode));
	ATF_CHECK_ERRNO(ENOENT,
	    readlinkat(fd, "", buf, sizeof(buf)) == -1);
	ATF_CHECK_EQ(close(fd), 0);

	ATF_CHECK_ERRNO(ENOENT, open("dangling", O_PATH) == -1);
	ATF_REQUIRE((fd = open("dangling", O_PATH | O_NOFOLLOW)) != -1);
	ATF_CHECK_EQ(close(fd), 0);
	ATF_CHECK_ERRNO(EBADF, readlinkat(fd, "", buf, sizeof(buf)) == -1);
	ATF_CHECK_ERRNO(ENOENT,
	    readlinkat(AT_FDCWD, "", buf, sizeof(buf)) == -1);
}

ATF_TC(special);
ATF_TC_HEAD(special, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_PATH does not wait for a FIFO and takes a socket");
	atf_tc_set_md_var(tc, "timeout", "10");
}
ATF_TC_BODY(special, tc)
{
	struct sockaddr_storage ss;
	struct sockaddr *sa = (struct sockaddr *)&ss;
	struct stat st;
	int fd, s;

	ATF_REQUIRE_EQ(mkfifo("fifo", 0600), 0);
	ATF_REQUIRE((fd = open("fifo", O_PATH)) != -1);
	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	ATF_CHECK(S_ISFIFO(st.st_mode));
	/* it is no reader: a writer that does not wait finds nobody */
	ATF_CHECK_ERRNO(ENXIO, open("fifo", O_WRONLY | O_NONBLOCK) == -1);
	ATF_CHECK_EQ(close(fd), 0);

	memset(&ss, 0, sizeof(ss));
	sa->sa_family = AF_LOCAL;
	strcpy(sa->sa_data, "sock");
	ATF_REQUIRE((s = socket(AF_LOCAL, SOCK_STREAM, 0)) != -1);
	ATF_REQUIRE_EQ(bind(s, sa, (socklen_t)(offsetof(struct sockaddr,
	    sa_data) + sizeof("sock"))), 0);
	ATF_CHECK_ERRNO(EOPNOTSUPP, open("sock", O_RDONLY) == -1);
	ATF_REQUIRE((fd = open("sock", O_PATH)) != -1);
	ATF_REQUIRE_EQ(fstat(fd, &st), 0);
	ATF_CHECK(S_ISSOCK(st.st_mode));
	ATF_CHECK_EQ(close(fd), 0);
}

ATF_TC(permission);
ATF_TC_HEAD(permission, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_PATH needs no permission on the file and gives none");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(permission, tc)
{
	char *const argv[] = { __UNCONST("file"), NULL };
	char *const envp[] = { NULL };
	struct stat st;
	int fd, dfd;

	mkfile("file", "text", 0);
	ATF_REQUIRE_EQ(mkdir("dir", 0755), 0);
	mkfile("dir/file", "text", 0644);

	ATF_CHECK_ERRNO(EACCES, open("file", O_RDONLY) == -1);
	ATF_REQUIRE((fd = open("file", O_PATH)) != -1);
	ATF_CHECK_EQ(fstat(fd, &st), 0);
	ATF_CHECK_ERRNO(EACCES, fexecve(fd, argv, envp) == -1);
	ATF_CHECK_EQ(close(fd), 0);

	/* The directory is checked when it is used, unlike with O_SEARCH. */
	ATF_REQUIRE((dfd = open("dir", O_PATH)) != -1);
	ATF_CHECK_EQ(fstatat(dfd, "file", &st, 0), 0);
	ATF_REQUIRE_EQ(chmod("dir", 0), 0);
	ATF_CHECK_ERRNO(EACCES, fstatat(dfd, "file", &st, 0) == -1);
	ATF_CHECK_ERRNO(EACCES, fchdir(dfd) == -1);
	ATF_CHECK_ERRNO(EACCES, open("dir/file", O_PATH) == -1);
	ATF_CHECK_EQ(close(dfd), 0);
	ATF_REQUIRE_EQ(chmod("dir", 0755), 0);
}

ATF_TC(exec);
ATF_TC_HEAD(exec, tc)
{
	atf_tc_set_md_var(tc, "descr", "fexecve of an O_PATH descriptor");
}
ATF_TC_BODY(exec, tc)
{
	/* The shell reads a script through /dev/fd. */
	static const struct {
		const char *name;
		int flags;
		int status;
	} prog[] = {
		{ "/bin/echo", O_CLOEXEC, 0 },
		{ "script", 0, 7 },
	};
	char *const argv[] = { __UNCONST("prog"), NULL };
	char *const envp[] = { NULL };
	int fd, status;
	pid_t pid;

	mkfile("script", "#!/bin/sh\nexit 7\n", 0755);
	for (size_t i = 0; i < __arraycount(prog); i++) {
		ATF_REQUIRE((fd = open(prog[i].name,
		    O_PATH | prog[i].flags)) != -1);
		ATF_REQUIRE((pid = fork()) != -1);
		if (pid == 0) {
			(void)fexecve(fd, argv, envp);
			_exit(errno == 0 ? 255 : errno);
		}
		ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
		ATF_CHECK(WIFEXITED(status));
		ATF_CHECK_EQ_MSG(WEXITSTATUS(status), prog[i].status,
		    "%s: status %d", prog[i].name, WEXITSTATUS(status));
		ATF_REQUIRE_EQ(close(fd), 0);
	}
}

static int
passfd(int s, int fd)
{
	char c = 0, ctl[CMSG_SPACE(sizeof(int))];
	struct iovec iov = { .iov_base = &c, .iov_len = 1 };
	struct msghdr msg = { .msg_iov = &iov, .msg_iovlen = 1,
	    .msg_control = ctl, .msg_controllen = sizeof(ctl) };
	struct cmsghdr *cm;

	memset(ctl, 0, sizeof(ctl));
	cm = CMSG_FIRSTHDR(&msg);
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	memcpy(CMSG_DATA(cm), &fd, sizeof(fd));
	return sendmsg(s, &msg, 0) == 1 ? 0 : -1;
}

static int
takefd(int s)
{
	char c, ctl[CMSG_SPACE(sizeof(int))];
	struct iovec iov = { .iov_base = &c, .iov_len = 1 };
	struct msghdr msg = { .msg_iov = &iov, .msg_iovlen = 1,
	    .msg_control = ctl, .msg_controllen = sizeof(ctl) };
	struct cmsghdr *cm;
	int fd;

	if (recvmsg(s, &msg, 0) == -1)
		return -1;
	if ((cm = CMSG_FIRSTHDR(&msg)) == NULL ||
	    cm->cmsg_type != SCM_RIGHTS) {
		errno = ENOMSG;
		return -1;
	}
	memcpy(&fd, CMSG_DATA(cm), sizeof(fd));
	return fd;
}

ATF_TC(pass);
ATF_TC_HEAD(pass, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An O_PATH descriptor can be passed over a socket");
}
ATF_TC_BODY(pass, tc)
{
	struct stat st, fst;
	int fd, got, sv[2];

	mkfile("file", "text", 0644);
	ATF_REQUIRE_EQ(stat("file", &st), 0);
	ATF_REQUIRE_EQ(socketpair(AF_LOCAL, SOCK_STREAM, 0, sv), 0);
	ATF_REQUIRE((fd = open("file", O_PATH)) != -1);
	ATF_REQUIRE_EQ(passfd(sv[0], fd), 0);
	ATF_REQUIRE_EQ(close(fd), 0);
	ATF_REQUIRE((got = takefd(sv[1])) != -1);
	ATF_REQUIRE_EQ(fstat(got, &fst), 0);
	ATF_CHECK_EQ(st.st_ino, fst.st_ino);
	ATF_CHECK_EQ(fcntl(got, F_GETFL), O_PATH);
}

ATF_TC(pass_chroot);
ATF_TC_HEAD(pass_chroot, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A directory outside the root directory cannot be received, "
	    "with O_PATH or without");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(pass_chroot, tc)
{
	static const int flags[] = { O_RDONLY, O_PATH };
	int dfd, sv[2], status;
	pid_t pid;

	ATF_REQUIRE_EQ(mkdir("root", 0755), 0);
	ATF_REQUIRE_EQ(mkdir("outside", 0755), 0);
	for (size_t i = 0; i < __arraycount(flags); i++) {
		ATF_REQUIRE_EQ(socketpair(AF_LOCAL, SOCK_STREAM, 0, sv), 0);
		ATF_REQUIRE((dfd = open("outside",
		    flags[i] | O_DIRECTORY)) != -1);
		ATF_REQUIRE((pid = fork()) != -1);
		if (pid == 0) {
			(void)close(dfd);
			if (chroot("root") == -1 || chdir("/") == -1)
				_exit(1);
			_exit(takefd(sv[1]) == -1 && errno == EPERM ? 0 : 2);
		}
		ATF_REQUIRE_EQ(passfd(sv[0], dfd), 0);
		ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "flags %#x: status %#x", flags[i], status);
		(void)close(dfd);
		(void)close(sv[0]);
		(void)close(sv[1]);
	}
}

ATF_TC(procfs);
ATF_TC_HEAD(procfs, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An O_PATH descriptor is no way around the file's permissions");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(procfs, tc)
{
	static const char *const dirs[] = { "/proc/self/fd", "/dev/fd" };
	char path[64];
	int fd, fd2, tried = 0;

	mkfile("file", "text", 0400);
	ATF_REQUIRE((fd = open("file", O_PATH)) != -1);
	ATF_REQUIRE_EQ(chmod("file", 0), 0);
	for (size_t i = 0; i < __arraycount(dirs); i++) {
		snprintf(path, sizeof(path), "%s/%d", dirs[i], fd);
		fd2 = open(path, O_RDWR);
		if (fd2 == -1) {
			if (access(dirs[i], F_OK) == 0)
				tried++;
			continue;
		}
		tried++;
		/* /dev/fd: the same descriptor again, still not open */
		ATF_CHECK_EQ_MSG(fcntl(fd2, F_GETFL), O_PATH, "%s", path);
		ATF_CHECK_ERRNO(EBADF, read(fd2, path, 1) == -1);
		(void)close(fd2);
	}
	if (tried == 0)
		atf_tc_skip("neither /proc nor /dev/fd");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, refused);
	ATF_TP_ADD_TC(tp, allowed);
	ATF_TP_ADD_TC(tp, directory);
	ATF_TP_ADD_TC(tp, link);
	ATF_TP_ADD_TC(tp, special);
	ATF_TP_ADD_TC(tp, permission);
	ATF_TP_ADD_TC(tp, exec);
	ATF_TP_ADD_TC(tp, pass);
	ATF_TP_ADD_TC(tp, pass_chroot);
	ATF_TP_ADD_TC(tp, procfs);

	return atf_no_error();
}
