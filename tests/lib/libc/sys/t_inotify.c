/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 * Copyright (c) 2025 Klara, Inc.
 */

#define	_KMEMUSER	/* struct vnode */
#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/event.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/un.h>
#include <sys/vnode.h>

#include <fs/tmpfs/tmpfs_args.h>
#include <miscfs/nullfs/null.h>

#include <atf-c.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

#define	EVENT_MAX	(sizeof(struct inotify_event) + _IN_NAMESIZE(NAME_MAX))

static int
inotify(int flags)
{
	int ifd;

	RL(ifd = inotify_init1(flags));
	return ifd;
}

static int
pending(int ifd)
{
	int n;

	RL(ioctl(ifd, FIONREAD, &n));
	return n;
}

/*
 * Make sure that no other events are pending, and close the inotify
 * descriptor.
 */
static void
close_inotify(int ifd)
{
	char buf[EVENT_MAX] __aligned(__alignof(struct inotify_event));
	const struct inotify_event *ev = (void *)buf;

	if (pending(ifd) != 0) {
		RL(read(ifd, buf, sizeof(buf)));
		atf_tc_fail("unexpected event: wd %d mask %#x name '%s'",
		    ev->wd, ev->mask, ev->len != 0 ? ev->name : "");
	}
	RL(close(ifd));
}

/*
 * Read one event and check it.  Returns the cookie.
 */
static uint32_t
consume_cookie(int ifd, int wd, uint32_t mask, const char *name)
{
	char buf[EVENT_MAX] __aligned(__alignof(struct inotify_event));
	const struct inotify_event *ev = (void *)buf;
	const size_t size = sizeof(*ev) +
	    _IN_NAMESIZE(name == NULL ? 0 : strlen(name));
	ssize_t n;

	/* If the event is another one it may not fit, so look first. */
	ATF_REQUIRE_MSG(pending(ifd) != 0, "no event, expected %#x '%s'",
	    mask, name == NULL ? "" : name);
	n = read(ifd, buf, size);
	if (n == -1 && errno == EINVAL)
		RL(n = read(ifd, buf, sizeof(buf)));
	ATF_REQUIRE_MSG(n >= (ssize_t)sizeof(*ev), "read: %zd: %s", n,
	    strerror(errno));

	ATF_REQUIRE_MSG(ev->wd == wd && ev->mask == mask &&
	    strcmp(ev->len != 0 ? ev->name : "", name != NULL ? name : "")
	    == 0 && (size_t)n == size && ev->len == size - sizeof(*ev),
	    "expected wd %d mask %#x name '%s' size %zu, "
	    "got wd %d mask %#x name '%s' size %zd",
	    wd, mask, name != NULL ? name : "", size,
	    ev->wd, ev->mask, ev->len != 0 ? ev->name : "", n);
	if ((mask & IN_MOVE) == 0)
		ATF_REQUIRE_EQ(ev->cookie, 0);
	else
		ATF_REQUIRE(ev->cookie != 0);
	return ev->cookie;
}

static void
consume(int ifd, int wd, uint32_t mask, const char *name)
{

	(void)consume_cookie(ifd, wd, mask, name);
}

static void
create(const char *path)
{
	int fd;

	RL(fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0644));
	RL(close(fd));
}

static int
watch(int ifd, const char *path, uint32_t mask)
{
	int wd;

	RL(wd = inotify_add_watch(ifd, path, mask));
	ATF_REQUIRE(wd > 0);
	return wd;
}

static int
watch_new_file(int ifd, const char *path, uint32_t mask)
{

	create(path);
	return watch(ifd, path, mask);
}

static int
watch_new_dir(int ifd, const char *path, uint32_t mask)
{

	RL(mkdir(path, 0755));
	return watch(ifd, path, mask);
}

static void
mount_null(const char *lower, const char *dir)
{
	char path[PATH_MAX];
	struct null_args args;

	RL(mkdir(dir, 0755));
	ATF_REQUIRE(realpath(lower, path) != NULL);
	memset(&args, 0, sizeof(args));
	args.la.target = path;
	if (mount(MOUNT_NULL, dir, 0, &args, sizeof(args)) == -1) {
		if (errno == ENODEV)
			atf_tc_skip("no null file system");
		atf_tc_fail("mount: %s", strerror(errno));
	}
}

static void
mount_tmp(const char *dir)
{
	struct tmpfs_args args;

	RL(mkdir(dir, 0755));
	memset(&args, 0, sizeof(args));
	args.ta_version = TMPFS_ARGS_VERSION;
	args.ta_root_mode = 0755;
	if (mount(MOUNT_TMPFS, dir, 0, &args, sizeof(args)) == -1) {
		if (errno == ENODEV)
			atf_tc_skip("no tmpfs");
		atf_tc_fail("mount: %s", strerror(errno));
	}
}

static int
get_sysctl(const char *name)
{
	size_t size;
	int val;

	size = sizeof(val);
	RL(sysctlbyname(name, &val, &size, NULL, 0));
	return val;
}

static void
set_sysctl(const char *name, int val)
{

	RL(sysctlbyname(name, NULL, NULL, &val, sizeof(val)));
}

/*
 * Remember a variable that is about to change in a file, and set it from
 * there in the cleanup.
 */
static void
save_sysctl(const char *name)
{
	FILE *fp;

	ATF_REQUIRE((fp = fopen("saved", "w")) != NULL);
	fprintf(fp, "%d\n", get_sysctl(name));
	ATF_REQUIRE(fclose(fp) == 0);
}

static void
restore_sysctl(const char *name)
{
	FILE *fp;
	int val;

	if ((fp = fopen("saved", "r")) == NULL)
		return;
	if (fscanf(fp, "%d", &val) == 1 &&
	    sysctlbyname(name, NULL, NULL, &val, sizeof(val)) == -1)
		warn("%s", name);
	fclose(fp);
}

#define	TC_ROOT(name, descr)						\
ATF_TC_WITH_CLEANUP(name);						\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
	atf_tc_set_md_var(tc, "require.user", "root");			\
}

#define	TC(name, descr)							\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
}

/*
 * The calls and their arguments.
 */

TC(errors, "Errors of the calls");
ATF_TC_BODY(errors, tc)
{
	int fd, ifd, wd;

	ATF_REQUIRE_ERRNO(EINVAL, inotify_init1(O_APPEND) == -1);
	RL(ifd = inotify_init());
	ATF_REQUIRE_EQ(fcntl(ifd, F_GETFL) & O_NONBLOCK, 0);
	ATF_REQUIRE_EQ(fcntl(ifd, F_GETFD) & FD_CLOEXEC, 0);
	RL(close(ifd));

	ifd = inotify(IN_NONBLOCK | IN_CLOEXEC);
	ATF_REQUIRE(fcntl(ifd, F_GETFL) & O_NONBLOCK);
	ATF_REQUIRE(fcntl(ifd, F_GETFD) & FD_CLOEXEC);

	create("file");
	RL(symlink("file", "link"));
	RL(symlink("nothing", "dangling"));

	ATF_REQUIRE_ERRNO(EBADF, inotify_add_watch(-1, "file", IN_OPEN) == -1);
	RL(fd = open("file", O_RDONLY));
	ATF_REQUIRE_ERRNO(EINVAL, inotify_add_watch(fd, "file", IN_OPEN) == -1);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_rm_watch(fd, 1) == -1);
	RL(close(fd));
	ATF_REQUIRE_ERRNO(EBADF, inotify_rm_watch(fd, 1) == -1);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_add_watch(ifd, "file", 0) == -1);
	ATF_REQUIRE_ERRNO(EINVAL,
	    inotify_add_watch(ifd, "file", IN_ONESHOT) == -1);
	ATF_REQUIRE_ERRNO(EINVAL,
	    inotify_add_watch(ifd, "file", IN_OPEN | 0x1000) == -1);
	ATF_REQUIRE_ERRNO(ENOENT,
	    inotify_add_watch(ifd, "nothing", IN_OPEN) == -1);
	ATF_REQUIRE_ERRNO(ENOENT,
	    inotify_add_watch(ifd, "dangling", IN_OPEN) == -1);
	ATF_REQUIRE_ERRNO(ENOTDIR,
	    inotify_add_watch(ifd, "file", IN_OPEN | IN_ONLYDIR) == -1);
	ATF_REQUIRE_ERRNO(EFAULT,
	    inotify_add_watch(ifd, (void *)-1, IN_OPEN) == -1);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_rm_watch(ifd, 1) == -1);
	ATF_REQUIRE_ERRNO(EBADF, write(ifd, "", 1) == -1);

	/* The link and the file are two things, the file is one. */
	wd = watch(ifd, "file", IN_OPEN);
	ATF_REQUIRE_EQ(watch(ifd, "link", IN_OPEN), wd);
	ATF_REQUIRE(watch(ifd, "link", IN_OPEN | IN_DONT_FOLLOW) != wd);

	/* A number is not used again at once. */
	RL(inotify_rm_watch(ifd, wd));
	consume(ifd, wd, IN_IGNORED, NULL);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_rm_watch(ifd, wd) == -1);
	ATF_REQUIRE(watch(ifd, "file", IN_OPEN) != wd);

	close_inotify(ifd);
}

ATF_TC(permission);
ATF_TC_HEAD(permission, tc)
{
	atf_tc_set_md_var(tc, "descr", "A watch needs read permission");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(permission, tc)
{
	int ifd;

	ifd = inotify(IN_NONBLOCK);
	create("file");
	RL(chmod("file", 0200));
	ATF_REQUIRE_ERRNO(EACCES, inotify_add_watch(ifd, "file", IN_OPEN) == -1);
	RL(chmod("file", 0400));
	watch(ifd, "file", IN_OPEN);
	close_inotify(ifd);
}

TC(mask, "Changing the mask of a watch");
ATF_TC_BODY(mask, tc)
{
	int ifd, wd;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_dir(ifd, "dir", IN_CREATE);

	ATF_REQUIRE_ERRNO(EEXIST, inotify_add_watch(ifd, "dir",
	    IN_DELETE | IN_MASK_CREATE) == -1);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_add_watch(ifd, "dir",
	    IN_DELETE | IN_MASK_ADD | IN_MASK_CREATE) == -1);
	create("dir/a");
	RL(unlink("dir/a"));
	consume(ifd, wd, IN_CREATE, "a");
	ATF_REQUIRE_EQ(pending(ifd), 0);

	/* Add to it. */
	ATF_REQUIRE_EQ(watch(ifd, "dir", IN_DELETE | IN_MASK_ADD), wd);
	create("dir/b");
	RL(unlink("dir/b"));
	consume(ifd, wd, IN_CREATE, "b");
	consume(ifd, wd, IN_DELETE, "b");

	/* Replace it. */
	ATF_REQUIRE_EQ(watch(ifd, "dir", IN_DELETE), wd);
	create("dir/c");
	RL(unlink("dir/c"));
	consume(ifd, wd, IN_DELETE, "c");

	RL(mkdir("new", 0755));
	watch(ifd, "new", IN_DELETE | IN_MASK_CREATE);

	close_inotify(ifd);
}

/*
 * The queue.
 */

TC(coalesce, "Equal events that follow each other are one");
ATF_TC_BODY(coalesce, tc)
{
	int fd[2], ifd, wd;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_dir(ifd, "dir", IN_OPEN | IN_CLOSE);
	RL(fd[0] = open("dir/file", O_RDWR | O_CREAT, 0644));
	RL(fd[1] = open("dir/file", O_RDWR));
	RL(close(fd[0]));
	RL(close(fd[1]));
	RL(fd[0] = open("dir/file", O_RDWR));

	consume(ifd, wd, IN_OPEN, "file");
	consume(ifd, wd, IN_CLOSE_WRITE, "file");
	consume(ifd, wd, IN_OPEN, "file");
	close_inotify(ifd);
	RL(close(fd[0]));
}

TC(small_buffer, "Reads with a small buffer");
ATF_TC_BODY(small_buffer, tc)
{
	char buf[4 * EVENT_MAX] __aligned(__alignof(struct inotify_event));
	const struct inotify_event *ev = (void *)buf;
	const size_t size = sizeof(*ev) + _IN_NAMESIZE(4);
	int ifd, wd;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_dir(ifd, "dir", IN_CREATE | IN_DELETE);

	ATF_REQUIRE_ERRNO(EAGAIN, read(ifd, buf, sizeof(buf)) == -1);
	ATF_REQUIRE_ERRNO(EAGAIN, read(ifd, buf, 0) == -1);

	create("dir/file");
	RL(unlink("dir/file"));
	ATF_REQUIRE_EQ((size_t)pending(ifd), 2 * size);

	/* Too small for the first event: it stays. */
	ATF_REQUIRE_ERRNO(EINVAL, read(ifd, buf, 0) == -1);
	ATF_REQUIRE_ERRNO(EINVAL, read(ifd, buf, sizeof(*ev)) == -1);
	ATF_REQUIRE_ERRNO(EINVAL, read(ifd, buf, size - 1) == -1);
	ATF_REQUIRE_EQ((size_t)pending(ifd), 2 * size);

	/* Room for the first event but not for the second. */
	ATF_REQUIRE_EQ(read(ifd, buf, 2 * size - 1), (ssize_t)size);
	ATF_REQUIRE_EQ(ev->mask, IN_CREATE);
	ATF_REQUIRE_EQ((size_t)pending(ifd), size);

	/* A bad address does not lose the event. */
	ATF_REQUIRE_ERRNO(EFAULT, read(ifd, (void *)-1, size) == -1);
	ATF_REQUIRE_EQ((size_t)pending(ifd), size);
	consume(ifd, wd, IN_DELETE, "file");

	/* Room for more than there is. */
	create("dir/file");
	RL(unlink("dir/file"));
	ATF_REQUIRE_EQ(read(ifd, buf, sizeof(buf)), (ssize_t)(2 * size));

	close_inotify(ifd);
}

static void *
delayed_create(void *arg)
{

	usleep(200000);
	create(arg);
	return NULL;
}

TC(wait, "read, poll and kevent wait for an event");
ATF_TC_BODY(wait, tc)
{
	char buf[EVENT_MAX] __aligned(__alignof(struct inotify_event));
	const int size = sizeof(struct inotify_event) + _IN_NAMESIZE(1);
	struct timespec ts = { 0, 0 };
	struct kevent kev;
	struct pollfd pfd;
	pthread_t t;
	int ifd, kq;

	ifd = inotify(0);
	watch_new_dir(ifd, "dir", IN_CREATE);
	pfd.fd = ifd;
	pfd.events = POLLIN | POLLOUT;
	RL(kq = kqueue());
	EV_SET(&kev, ifd, EVFILT_READ, EV_ADD, 0, 0, 0);
	RL(kevent(kq, &kev, 1, NULL, 0, NULL));
	EV_SET(&kev, ifd, EVFILT_WRITE, EV_ADD, 0, 0, 0);
	ATF_REQUIRE_ERRNO(EINVAL, kevent(kq, &kev, 1, NULL, 0, NULL) == -1);

	ATF_REQUIRE_EQ(poll(&pfd, 1, 0), 0);
	ATF_REQUIRE_EQ(kevent(kq, NULL, 0, &kev, 1, &ts), 0);

	RZ(pthread_create(&t, NULL, delayed_create, __UNCONST("dir/a")));
	ATF_REQUIRE_EQ(read(ifd, buf, sizeof(buf)), size);
	RZ(pthread_join(t, NULL));

	RZ(pthread_create(&t, NULL, delayed_create, __UNCONST("dir/b")));
	ATF_REQUIRE_EQ(poll(&pfd, 1, 10000), 1);
	ATF_REQUIRE_EQ(pfd.revents, POLLIN);
	RZ(pthread_join(t, NULL));
	ATF_REQUIRE_EQ(read(ifd, buf, sizeof(buf)), size);
	ATF_REQUIRE_EQ(kevent(kq, NULL, 0, &kev, 1, &ts), 0);

	ts.tv_sec = 10;
	RZ(pthread_create(&t, NULL, delayed_create, __UNCONST("dir/c")));
	ATF_REQUIRE_EQ(kevent(kq, NULL, 0, &kev, 1, &ts), 1);
	ATF_REQUIRE_EQ(kev.ident, (uintptr_t)ifd);
	ATF_REQUIRE_EQ(kev.data, size);
	RZ(pthread_join(t, NULL));
	ATF_REQUIRE_EQ(read(ifd, buf, sizeof(buf)), size);

	RL(close(kq));
	close_inotify(ifd);
}

static void *
sleeping_read(void *arg)
{
	char buf[EVENT_MAX] __aligned(__alignof(struct inotify_event));

	if (read(*(const int *)arg, buf, sizeof(buf)) == -1)
		return (void *)(intptr_t)errno;
	return NULL;
}

TC(close_wait, "A read ends when its descriptor is closed");
ATF_TC_BODY(close_wait, tc)
{
	void *error;
	pthread_t t;
	int ifd[2], wd;

	ifd[0] = inotify(0);
	RL(ifd[1] = dup(ifd[0]));
	wd = watch_new_dir(ifd[0], "dir", IN_CREATE);
	RZ(pthread_create(&t, NULL, sleeping_read, &ifd[0]));
	usleep(200000);
	RL(close(ifd[0]));
	RZ(pthread_join(t, &error));
	ATF_REQUIRE_EQ_MSG((int)(intptr_t)error, EBADF, "%d",
	    (int)(intptr_t)error);

	/* The other descriptor is as good as before. */
	create("dir/file");
	consume(ifd[1], wd, IN_CREATE, "file");
	close_inotify(ifd[1]);
}

/*
 * Two files are opened in turn, so no event equals the one before it.
 */
static void
open_in_turn(int n)
{
	int fd, i;

	for (i = 0; i < n; i++) {
		RL(fd = open(i % 2 == 0 ? "a" : "b", O_RDONLY));
		RL(close(fd));
	}
}

TC(overflow, "A full queue ends with an overflow event");
ATF_TC_BODY(overflow, tc)
{
	const int max = get_sysctl("vfs.inotify.max_queued_events");
	int i, ifd, round, wd[2];

	if (max < 2 || max > 1000000)
		atf_tc_skip("vfs.inotify.max_queued_events is %d", max);

	ifd = inotify(IN_NONBLOCK);
	wd[0] = watch_new_file(ifd, "a", IN_OPEN);
	wd[1] = watch_new_file(ifd, "b", IN_OPEN);

	/* Twice: the overflow event can be used again. */
	for (round = 0; round < 2; round++) {
		open_in_turn(max + 10);
		for (i = 0; i < max; i++)
			consume(ifd, wd[i % 2], IN_OPEN, NULL);
		consume(ifd, -1, IN_Q_OVERFLOW, NULL);
		ATF_REQUIRE_EQ(pending(ifd), 0);
	}

	/* It is there once, however often events are lost and read. */
	open_in_turn(max + 10);
	consume(ifd, wd[0], IN_OPEN, NULL);
	consume(ifd, wd[1], IN_OPEN, NULL);
	consume(ifd, wd[0], IN_OPEN, NULL);
	open_in_turn(10);
	for (i = 3; i < max; i++)
		consume(ifd, wd[i % 2], IN_OPEN, NULL);
	consume(ifd, -1, IN_Q_OVERFLOW, NULL);
	/* There was room for two events after it. */
	consume(ifd, wd[0], IN_OPEN, NULL);
	consume(ifd, wd[1], IN_OPEN, NULL);

	close_inotify(ifd);
}

/*
 * Each event.
 */

TC(event_access, "IN_ACCESS");
ATF_TC_BODY(event_access, tc)
{
	char buf[16];
	DIR *dir;
	int fd, ifd, wd, wdd;

	ifd = inotify(IN_NONBLOCK);
	wdd = watch_new_dir(ifd, "dir", IN_ACCESS);
	wd = watch_new_file(ifd, "dir/file", IN_ACCESS);

	RL(fd = open("dir/file", O_RDWR));
	ATF_REQUIRE_EQ(write(fd, "test", 4), 4);
	ATF_REQUIRE_EQ(pread(fd, buf, sizeof(buf), 4), 0);
	ATF_REQUIRE_EQ(pending(ifd), 0);
	ATF_REQUIRE_EQ(pread(fd, buf, sizeof(buf), 0), 4);
	consume(ifd, wdd, IN_ACCESS, "file");
	consume(ifd, wd, IN_ACCESS, NULL);
	RL(close(fd));

	RL(mkdir("dir/sub", 0755));
	ATF_REQUIRE((dir = opendir("dir/sub")) != NULL);
	ATF_REQUIRE(readdir(dir) != NULL);
	RL(closedir(dir));
	consume(ifd, wdd, IN_ACCESS | IN_ISDIR, "sub");

	ATF_REQUIRE((dir = opendir("dir")) != NULL);
	ATF_REQUIRE(readdir(dir) != NULL);
	RL(closedir(dir));
	consume(ifd, wdd, IN_ACCESS | IN_ISDIR, NULL);

	close_inotify(ifd);
}

TC(event_attrib, "IN_ATTRIB");
ATF_TC_BODY(event_attrib, tc)
{
	int fd, ifd, wd, wdd;

	ifd = inotify(IN_NONBLOCK);
	wdd = watch_new_dir(ifd, "dir", IN_ATTRIB);
	wd = watch_new_file(ifd, "dir/file", IN_ATTRIB | IN_DELETE_SELF);

	RL(fd = open("dir/file", O_RDWR));
	RL(fchmod(fd, 0600));
	consume(ifd, wdd, IN_ATTRIB, "file");
	consume(ifd, wd, IN_ATTRIB, NULL);
	RL(chown("dir/file", getuid(), getgid()));
	consume(ifd, wdd, IN_ATTRIB, "file");
	consume(ifd, wd, IN_ATTRIB, NULL);
	RL(futimes(fd, NULL));
	consume(ifd, wdd, IN_ATTRIB, "file");
	consume(ifd, wd, IN_ATTRIB, NULL);
	RL(close(fd));

	/* The link count changes, but the file is not gone. */
	RL(link("dir/file", "other"));
	consume(ifd, wd, IN_ATTRIB, NULL);
	RL(unlink("dir/file"));
	consume(ifd, wd, IN_ATTRIB, NULL);
	RL(unlink("other"));
	consume(ifd, wd, IN_ATTRIB, NULL);
	consume(ifd, wd, IN_DELETE_SELF, NULL);
	consume(ifd, wd, IN_IGNORED, NULL);

	RL(chmod("dir", 0700));
	consume(ifd, wdd, IN_ATTRIB | IN_ISDIR, NULL);

	close_inotify(ifd);
}

TC(event_modify, "IN_MODIFY");
ATF_TC_BODY(event_modify, tc)
{
	int fd, ifd, wd, wdd;

	ifd = inotify(IN_NONBLOCK);
	wdd = watch_new_dir(ifd, "dir", IN_MODIFY);

	/* A file that is still open since it was created. */
	RL(fd = open("dir/file", O_RDWR | O_CREAT, 0644));
	ATF_REQUIRE_EQ(write(fd, "test", 4), 4);
	consume(ifd, wdd, IN_MODIFY, "file");

	wd = watch(ifd, "dir/file", IN_MODIFY | IN_ATTRIB);
	ATF_REQUIRE_EQ(write(fd, "test", 4), 4);
	consume(ifd, wdd, IN_MODIFY, "file");
	consume(ifd, wd, IN_MODIFY, NULL);
	RL(ftruncate(fd, 2));
	consume(ifd, wdd, IN_MODIFY, "file");
	consume(ifd, wd, IN_MODIFY, NULL);
	ATF_REQUIRE_EQ(write(fd, "", 0), 0);
	RL(close(fd));

	close_inotify(ifd);
}

TC(event_open_close, "IN_OPEN, IN_CLOSE_WRITE, IN_CLOSE_NOWRITE");
ATF_TC_BODY(event_open_close, tc)
{
	int fd, ifd, wd, wdd;

	ifd = inotify(IN_NONBLOCK);
	wdd = watch_new_dir(ifd, "dir", IN_OPEN | IN_CLOSE);
	create("dir/file");
	consume(ifd, wdd, IN_OPEN, "file");
	consume(ifd, wdd, IN_CLOSE_WRITE, "file");

	wd = watch(ifd, "dir/file", IN_OPEN | IN_CLOSE);
	RL(fd = open("dir/file", O_RDONLY));
	consume(ifd, wdd, IN_OPEN, "file");
	consume(ifd, wd, IN_OPEN, NULL);
	RL(close(fd));
	consume(ifd, wdd, IN_CLOSE_NOWRITE, "file");
	consume(ifd, wd, IN_CLOSE_NOWRITE, NULL);

	RL(fd = open("dir/file", O_WRONLY));
	RL(close(fd));
	consume(ifd, wdd, IN_OPEN, "file");
	consume(ifd, wd, IN_OPEN, NULL);
	consume(ifd, wdd, IN_CLOSE_WRITE, "file");
	consume(ifd, wd, IN_CLOSE_WRITE, NULL);

	RL(fd = open("dir", O_RDONLY | O_DIRECTORY));
	RL(close(fd));
	consume(ifd, wdd, IN_OPEN | IN_ISDIR, NULL);
	consume(ifd, wdd, IN_CLOSE_NOWRITE | IN_ISDIR, NULL);

	RL(mkfifo("dir/fifo", 0644));
	RL(fd = open("dir/fifo", O_RDWR));
	RL(close(fd));
	consume(ifd, wdd, IN_OPEN, "fifo");
	consume(ifd, wdd, IN_CLOSE_WRITE, "fifo");

	close_inotify(ifd);
}

TC(event_create, "IN_CREATE");
ATF_TC_BODY(event_create, tc)
{
	struct sockaddr_un sun;
	int ifd, s, wd;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_dir(ifd, "dir", IN_CREATE);

	create("dir/file");
	consume(ifd, wd, IN_CREATE, "file");
	RL(link("dir/file", "dir/link"));
	consume(ifd, wd, IN_CREATE, "link");
	RL(mkdir("dir/sub", 0755));
	consume(ifd, wd, IN_CREATE | IN_ISDIR, "sub");
	RL(symlink("file", "dir/symlink"));
	consume(ifd, wd, IN_CREATE, "symlink");
	RL(mkfifo("dir/fifo", 0644));
	consume(ifd, wd, IN_CREATE, "fifo");

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_LOCAL;
	strlcpy(sun.sun_path, "dir/socket", sizeof(sun.sun_path));
	RL(s = socket(PF_LOCAL, SOCK_STREAM, 0));
	RL(bind(s, (struct sockaddr *)&sun, SUN_LEN(&sun)));
	RL(close(s));
	consume(ifd, wd, IN_CREATE, "socket");

	/* What fails makes no event. */
	ATF_REQUIRE_ERRNO(EEXIST, mkdir("dir/sub", 0755) == -1);

	close_inotify(ifd);
}

TC(event_delete, "IN_DELETE, IN_DELETE_SELF");
ATF_TC_BODY(event_delete, tc)
{
	int fd, ifd, wd, wdd;

	ifd = inotify(IN_NONBLOCK);
	wdd = watch_new_dir(ifd, "dir", IN_DELETE | IN_DELETE_SELF);

	/* The name is gone at once, even if the file is open. */
	RL(fd = open("dir/file", O_RDWR | O_CREAT, 0644));
	wd = watch(ifd, "dir/file", IN_DELETE_SELF | IN_MODIFY);
	RL(unlink("dir/file"));
	consume(ifd, wdd, IN_DELETE, "file");
	consume(ifd, wd, IN_DELETE_SELF, NULL);
	consume(ifd, wd, IN_IGNORED, NULL);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_rm_watch(ifd, wd) == -1);
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	RL(close(fd));

	/* The end of a watch is reported whatever the mask is. */
	wd = watch_new_file(ifd, "dir/file", IN_OPEN);
	RL(unlink("dir/file"));
	consume(ifd, wdd, IN_DELETE, "file");
	consume(ifd, wd, IN_IGNORED, NULL);

	RL(mkdir("dir/sub", 0755));
	ATF_REQUIRE_ERRNO(ENOTEMPTY, rmdir("dir") == -1);
	RL(rmdir("dir/sub"));
	consume(ifd, wdd, IN_DELETE | IN_ISDIR, "sub");
	RL(rmdir("dir"));
	consume(ifd, wdd, IN_DELETE_SELF, NULL);
	consume(ifd, wdd, IN_IGNORED, NULL);

	close_inotify(ifd);
}

TC(event_move, "Renames within and between directories");
ATF_TC_BODY(event_move, tc)
{
	uint32_t c1, c2, c3;
	int fd, ifd, wd1, wd2, wdf, wdt;

	ifd = inotify(IN_NONBLOCK);
	wd1 = watch_new_dir(ifd, "one", IN_MOVE | IN_MOVE_SELF | IN_MODIFY);
	wd2 = watch_new_dir(ifd, "two", IN_MOVE | IN_MOVE_SELF | IN_MODIFY);
	wdf = watch_new_file(ifd, "one/file", IN_MOVE_SELF | IN_ATTRIB);

	/* Within a directory. */
	RL(rename("one/file", "one/name"));
	c1 = consume_cookie(ifd, wd1, IN_MOVED_FROM, "file");
	c2 = consume_cookie(ifd, wd1, IN_MOVED_TO, "name");
	ATF_REQUIRE_EQ(c1, c2);
	consume(ifd, wdf, IN_MOVE_SELF, NULL);

	/* Between directories. */
	RL(rename("one/name", "two/other"));
	c2 = consume_cookie(ifd, wd1, IN_MOVED_FROM, "name");
	c3 = consume_cookie(ifd, wd2, IN_MOVED_TO, "other");
	ATF_REQUIRE_EQ(c2, c3);
	ATF_REQUIRE(c1 != c2);
	consume(ifd, wdf, IN_MOVE_SELF, NULL);

	/* The file is known by its new name. */
	RL(fd = open("one/open", O_RDWR | O_CREAT, 0644));
	RL(rename("one/open", "two/open"));
	consume_cookie(ifd, wd1, IN_MOVED_FROM, "open");
	consume_cookie(ifd, wd2, IN_MOVED_TO, "open");
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	consume(ifd, wd2, IN_MODIFY, "open");

	/* Out of all watched directories, and back. */
	RL(rename("two/open", "open"));
	consume_cookie(ifd, wd2, IN_MOVED_FROM, "open");
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	RL(rename("open", "one/open"));
	consume_cookie(ifd, wd1, IN_MOVED_TO, "open");
	RL(close(fd));

	/* Over a watched file. */
	wdt = watch_new_file(ifd, "one/target",
	    IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF);
	RL(rename("two/other", "one/target"));
	consume_cookie(ifd, wd2, IN_MOVED_FROM, "other");
	consume_cookie(ifd, wd1, IN_MOVED_TO, "target");
	consume(ifd, wdf, IN_MOVE_SELF, NULL);
	consume(ifd, wdt, IN_ATTRIB, NULL);
	consume(ifd, wdt, IN_DELETE_SELF, NULL);
	consume(ifd, wdt, IN_IGNORED, NULL);

	/* A directory that is watched. */
	RL(rename("one", "two/one"));
	consume_cookie(ifd, wd2, IN_MOVED_TO | IN_ISDIR, "one");
	consume(ifd, wd1, IN_MOVE_SELF, NULL);
	create("two/one/new");
	RL(rename("two/one/new", "two/one/newer"));
	c1 = consume_cookie(ifd, wd1, IN_MOVED_FROM, "new");
	c2 = consume_cookie(ifd, wd1, IN_MOVED_TO, "newer");
	ATF_REQUIRE_EQ(c1, c2);

	/* What fails makes no event. */
	RL(mkdir("two/sub", 0755));
	ATF_REQUIRE_ERRNO(EISDIR, rename("two/one/newer", "two/sub") == -1);

	close_inotify(ifd);
}

TC(event_dev, "What is read from devices is not told");
ATF_TC_BODY(event_dev, tc)
{
	char buf[1] = { 0 };
	int fd, ifd, wd1, wd2;

	ifd = inotify(IN_NONBLOCK);
	wd1 = watch(ifd, "/dev/null", IN_ACCESS | IN_MODIFY | IN_OPEN);
	wd2 = watch(ifd, "/dev/zero", IN_ACCESS | IN_MODIFY | IN_OPEN);

	RL(fd = open("/dev/null", O_WRONLY));
	ATF_REQUIRE_EQ(write(fd, buf, sizeof(buf)), (ssize_t)sizeof(buf));
	RL(close(fd));
	RL(fd = open("/dev/zero", O_RDONLY));
	ATF_REQUIRE_EQ(read(fd, buf, sizeof(buf)), (ssize_t)sizeof(buf));
	RL(close(fd));

	/* Others may use these devices, too, so look at all events. */
	while (pending(ifd) != 0) {
		struct inotify_event ev;

		ATF_REQUIRE_EQ(read(ifd, &ev, sizeof(ev)),
		    (ssize_t)sizeof(ev));
		ATF_REQUIRE(ev.wd == wd1 || ev.wd == wd2);
		ATF_REQUIRE_EQ(ev.mask, IN_OPEN);
	}
	RL(close(ifd));
}

TC(oneshot, "IN_ONESHOT");
ATF_TC_BODY(oneshot, tc)
{
	int fd, ifd, wd;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_file(ifd, "file", IN_OPEN | IN_ONESHOT);
	RL(chmod("file", 0600));
	RL(fd = open("file", O_RDONLY));
	RL(close(fd));
	RL(fd = open("file", O_RDONLY));
	RL(close(fd));
	consume(ifd, wd, IN_OPEN, NULL);
	consume(ifd, wd, IN_IGNORED, NULL);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_rm_watch(ifd, wd) == -1);
	close_inotify(ifd);
}

/*
 * The names in the name cache.
 */

TC(name_kept, "An open file keeps its name if an operation on it fails");
ATF_TC_BODY(name_kept, tc)
{
	int fd, ifd, wd;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_dir(ifd, "dir", IN_MODIFY);
	RL(fd = open("dir/file", O_RDWR | O_CREAT, 0644));
	RL(mkdir("dir/sub", 0755));

	ATF_REQUIRE_ERRNO(ENOTDIR, rmdir("dir/file") == -1);
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	consume(ifd, wd, IN_MODIFY, "file");

	ATF_REQUIRE_ERRNO(EISDIR, rename("dir/file", "dir/sub") == -1);
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	consume(ifd, wd, IN_MODIFY, "file");

	/* But not a name that was removed. */
	RL(link("dir/file", "dir/link"));
	RL(unlink("dir/file"));
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	consume(ifd, wd, IN_MODIFY, "link");
	ATF_REQUIRE_ERRNO(ENOENT, access("dir/file", F_OK) == -1);

	RL(close(fd));
	close_inotify(ifd);
}

ATF_TC(name_cache);
ATF_TC_HEAD(name_cache, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An open file keeps its name when many others are looked up");
	atf_tc_set_md_var(tc, "timeout", "600");
}
ATF_TC_BODY(name_cache, tc)
{
	const int n = 2 * get_sysctl("kern.maxvnodes") + 10000;
	char name[32];
	struct stat st;
	int dfd, fd, i, ifd, wd;

	ifd = inotify(IN_NONBLOCK);
	RL(mkdir("dir", 0755));
	RL(fd = open("dir/file", O_RDWR | O_CREAT, 0644));
	wd = watch(ifd, "dir", IN_MODIFY);

	/* More names than the cache holds. */
	RL(mkdir("other", 0755));
	RL(dfd = open("other", O_RDONLY | O_DIRECTORY));
	for (i = 0; i < n; i++) {
		snprintf(name, sizeof(name), "%d", i);
		ATF_REQUIRE_ERRNO(ENOENT, fstatat(dfd, name, &st, 0) == -1);
	}
	RL(close(dfd));

	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	consume(ifd, wd, IN_MODIFY, "file");
	RL(close(fd));
	close_inotify(ifd);
}

/*
 * Mounted file systems.
 */

static void
unmount_all(void)
{

	/* Again, if a test failed with a descriptor open. */
	if (unmount("mnt", 0) == -1 && errno != EINVAL && errno != ENOENT)
		(void)unmount("mnt", MNT_FORCE);
}

/*
 * About as many vnodes as the kernel has.
 */
static size_t
count_vnodes(void)
{
	size_t len = 0;

	RL(sysctlbyname("kern.vnode", NULL, &len, NULL, 0));
	return len / (sizeof(struct vnode *) + sizeof(struct vnode));
}

TC(replaced_freed, "A watched file that is replaced gives up its vnode");
ATF_TC_BODY(replaced_freed, tc)
{
	enum { FILES = 2000 };
	size_t before, after;
	int ifd;

	ifd = inotify(IN_NONBLOCK);
	create("file");
	before = count_vnodes();
	for (int i = 0; i < FILES; i++) {
		(void)watch(ifd, "file", IN_DELETE_SELF);
		create("new");
		RL(rename("new", "file"));
	}
	RL(close(ifd));

	/* Some are freed a little later, by a kernel thread. */
	for (int tries = 0; (after = count_vnodes()) > before + FILES / 2;
	    tries++) {
		if (tries == 50) {
			atf_tc_fail("%zu vnodes, before %zu", after, before);
		}
		usleep(100000);
	}
}

TC_ROOT(null_events, "Events pass a null mount in both directions");
ATF_TC_BODY(null_events, tc)
{
	int fd, ifd, wd;

	RL(mkdir("low", 0755));
	mount_null("low", "mnt");
	ifd = inotify(IN_NONBLOCK);

	/* A watch above, events below. */
	wd = watch(ifd, "mnt", IN_CREATE | IN_OPEN | IN_DELETE | IN_MODIFY);
	RL(fd = open("low/file", O_RDWR | O_CREAT, 0644));
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	RL(close(fd));
	RL(unlink("low/file"));
	consume(ifd, wd, IN_CREATE, "file");
	consume(ifd, wd, IN_OPEN, "file");
	consume(ifd, wd, IN_MODIFY, "file");
	consume(ifd, wd, IN_DELETE, "file");

	/* And events above: each is reported once. */
	RL(fd = open("mnt/file", O_RDWR | O_CREAT, 0644));
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	RL(close(fd));
	RL(unlink("mnt/file"));
	consume(ifd, wd, IN_CREATE, "file");
	consume(ifd, wd, IN_OPEN, "file");
	consume(ifd, wd, IN_MODIFY, "file");
	consume(ifd, wd, IN_DELETE, "file");
	RL(inotify_rm_watch(ifd, wd));
	consume(ifd, wd, IN_IGNORED, NULL);

	/* A watch below, events above. */
	wd = watch(ifd, "low", IN_CREATE | IN_MOVE);
	create("mnt/file");
	RL(rename("mnt/file", "mnt/name"));
	consume(ifd, wd, IN_CREATE, "file");
	ATF_REQUIRE_EQ(consume_cookie(ifd, wd, IN_MOVED_FROM, "file"),
	    consume_cookie(ifd, wd, IN_MOVED_TO, "name"));

	close_inotify(ifd);
}
ATF_TC_CLEANUP(null_events, tc)
{

	unmount_all();
}

TC_ROOT(null_delete, "A file watched in a null mount is removed");
ATF_TC_BODY(null_delete, tc)
{
	int ifd, wd;

	RL(mkdir("low", 0755));
	mount_null("low", "mnt");
	ifd = inotify(IN_NONBLOCK);

	/* Below. */
	create("low/file");
	wd = watch(ifd, "mnt/file", IN_DELETE_SELF);
	RL(unlink("low/file"));
	consume(ifd, wd, IN_DELETE_SELF, NULL);
	consume(ifd, wd, IN_IGNORED, NULL);

	/* Above. */
	create("low/file");
	wd = watch(ifd, "mnt/file", IN_DELETE_SELF);
	RL(unlink("mnt/file"));
	consume(ifd, wd, IN_DELETE_SELF, NULL);
	consume(ifd, wd, IN_IGNORED, NULL);

	/* Above, by a rename. */
	create("low/file");
	create("low/file2");
	wd = watch(ifd, "mnt/file", IN_DELETE_SELF);
	RL(rename("mnt/file2", "mnt/file"));
	consume(ifd, wd, IN_DELETE_SELF, NULL);
	consume(ifd, wd, IN_IGNORED, NULL);

	close_inotify(ifd);
	RL(unmount("mnt", 0));
}
ATF_TC_CLEANUP(null_delete, tc)
{

	unmount_all();
}

/*
 * Two watches end, in any order.
 */
static void
consume_unmount(int ifd, int wd1, int wd2)
{
	char buf[EVENT_MAX] __aligned(__alignof(struct inotify_event));
	const struct inotify_event *ev = (void *)buf;
	uint32_t seen[2] = { 0, 0 };
	int i, w;

	for (i = 0; i < 4; i++) {
		ATF_REQUIRE_EQ(read(ifd, buf, sizeof(*ev)),
		    (ssize_t)sizeof(*ev));
		ATF_REQUIRE(ev->wd == wd1 || ev->wd == wd2);
		w = ev->wd == wd2;
		ATF_REQUIRE_EQ_MSG(ev->mask,
		    seen[w] == 0 ? IN_UNMOUNT : IN_IGNORED,
		    "wd %d mask %#x after %#x", ev->wd, ev->mask, seen[w]);
		seen[w] |= ev->mask;
	}
	ATF_REQUIRE_EQ(seen[0], IN_UNMOUNT | IN_IGNORED);
	ATF_REQUIRE_EQ(seen[1], IN_UNMOUNT | IN_IGNORED);
	ATF_REQUIRE_ERRNO(EINVAL, inotify_rm_watch(ifd, wd1) == -1);
}

TC_ROOT(unmount, "Watches do not keep a file system mounted");
ATF_TC_BODY(unmount, tc)
{
	int fd, ifd, wd1, wd2;

	mount_tmp("mnt");
	ifd = inotify(IN_NONBLOCK);
	wd1 = watch(ifd, "mnt", IN_MODIFY);
	wd2 = watch_new_file(ifd, "mnt/file", IN_OPEN);

	/* An open file does, and then the watches stay. */
	RL(fd = open("mnt/file", O_RDWR));
	consume(ifd, wd2, IN_OPEN, NULL);
	ATF_REQUIRE_ERRNO(EBUSY, unmount("mnt", 0) == -1);
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	consume(ifd, wd1, IN_MODIFY, "file");
	RL(close(fd));

	RL(unmount("mnt", 0));
	consume_unmount(ifd, wd1, wd2);
	close_inotify(ifd);
}
ATF_TC_CLEANUP(unmount, tc)
{

	unmount_all();
}

TC_ROOT(unmount_force, "Forced unmount of a watched file system in use");
ATF_TC_BODY(unmount_force, tc)
{
	int fd, ifd, wd1, wd2;

	mount_tmp("mnt");
	ifd = inotify(IN_NONBLOCK);
	wd1 = watch(ifd, "mnt", IN_ALL_EVENTS);
	wd2 = watch_new_file(ifd, "mnt/file", IN_MODIFY | IN_CLOSE);
	consume(ifd, wd1, IN_CREATE, "file");
	consume(ifd, wd1, IN_OPEN, "file");
	consume(ifd, wd1, IN_CLOSE_WRITE, "file");
	RL(fd = open("mnt/file", O_RDWR));
	consume(ifd, wd1, IN_OPEN, "file");

	RL(unmount("mnt", MNT_FORCE));
	consume_unmount(ifd, wd1, wd2);
	ATF_REQUIRE(write(fd, "x", 1) == -1);
	RL(close(fd));
	close_inotify(ifd);
}
ATF_TC_CLEANUP(unmount_force, tc)
{

	unmount_all();
}

TC_ROOT(unmount_null, "Unmount of a watched null mount");
ATF_TC_BODY(unmount_null, tc)
{
	int ifd, wd1, wd2, wd3;

	RL(mkdir("low", 0755));
	create("low/file");
	mount_null("low", "mnt");
	ifd = inotify(IN_NONBLOCK);
	wd1 = watch(ifd, "mnt", IN_CREATE);
	wd2 = watch(ifd, "mnt/file", IN_CREATE);
	RL(unmount("mnt", 0));
	consume_unmount(ifd, wd1, wd2);

	/* The directory below can be watched as before. */
	wd3 = watch(ifd, "low", IN_CREATE);
	create("low/new");
	consume(ifd, wd3, IN_CREATE, "new");
	close_inotify(ifd);
}
ATF_TC_CLEANUP(unmount_null, tc)
{

	unmount_all();
}

/*
 * Limits.
 */

TC_ROOT(limit_instances, "vfs.inotify.max_user_instances");
ATF_TC_BODY(limit_instances, tc)
{
	int i, ifd[4];

	save_sysctl("vfs.inotify.max_user_instances");
	set_sysctl("vfs.inotify.max_user_instances", 3);
	for (i = 0; i < 4; i++) {
		if ((ifd[i] = inotify_init()) == -1)
			break;
	}
	ATF_REQUIRE_MSG(i < 4, "no limit");
	ATF_REQUIRE_EQ(errno, EMFILE);
	while (i-- > 0)
		RL(close(ifd[i]));

	/* What is closed does not count. */
	set_sysctl("vfs.inotify.max_user_instances", 1000);
	for (i = 0; i < 2000; i++)
		RL(close(inotify(0)));
}
ATF_TC_CLEANUP(limit_instances, tc)
{

	restore_sysctl("vfs.inotify.max_user_instances");
}

static void
limit_watches_common(const char *limit)
{
	const int used = get_sysctl("vfs.inotify.watches");
	char name[32];
	int i, ifd, n;

	save_sysctl(limit);
	RL(mkdir("dir", 0755));
	for (i = 0; i < 20; i++) {
		snprintf(name, sizeof(name), "dir/%d", i);
		create(name);
	}
	ifd = inotify(IN_NONBLOCK);

	set_sysctl(limit, used + 10);
	for (n = 0; n < 20; n++) {
		snprintf(name, sizeof(name), "dir/%d", n);
		if (inotify_add_watch(ifd, name, IN_OPEN) == -1)
			break;
	}
	ATF_REQUIRE_MSG(n > 0 && n < 20, "%d watches", n);
	ATF_REQUIRE_EQ(errno, ENOSPC);

	/* To change a watch takes no new one. */
	watch(ifd, "dir/0", IN_CLOSE);

	/* One goes, one comes. */
	RL(unlink("dir/0"));
	consume(ifd, 1, IN_IGNORED, NULL);
	watch(ifd, name, IN_OPEN);
	ATF_REQUIRE_ERRNO(ENOSPC,
	    inotify_add_watch(ifd, "dir", IN_OPEN) == -1);
	ATF_REQUIRE(get_sysctl("vfs.inotify.watches") >= n);

	close_inotify(ifd);

	/* The last close gives all of them back. */
	ifd = inotify(IN_NONBLOCK);
	for (i = 1; i <= n; i++) {
		snprintf(name, sizeof(name), "dir/%d", i);
		watch(ifd, name, IN_OPEN);
	}
	close_inotify(ifd);
}

TC_ROOT(limit_user_watches, "vfs.inotify.max_user_watches");
ATF_TC_BODY(limit_user_watches, tc)
{

	limit_watches_common("vfs.inotify.max_user_watches");
}
ATF_TC_CLEANUP(limit_user_watches, tc)
{

	restore_sysctl("vfs.inotify.max_user_watches");
}

TC_ROOT(limit_watches, "vfs.inotify.max_watches");
ATF_TC_BODY(limit_watches, tc)
{

	limit_watches_common("vfs.inotify.max_watches");
}
ATF_TC_CLEANUP(limit_watches, tc)
{

	restore_sysctl("vfs.inotify.max_watches");
}

/*
 * Several threads.
 */

static volatile bool stop;

static void *
busy_opens(void *arg)
{
	int fd;

	while (!stop) {
		if ((fd = open(arg, O_RDONLY)) != -1)
			close(fd);
	}
	return NULL;
}

TC(race_close, "Close while events arrive");
ATF_TC_BODY(race_close, tc)
{
	const int watches = get_sysctl("vfs.inotify.watches");
	pthread_t t[4];
	int i, ifd, n, tries;

	RL(mkdir("dir", 0755));
	create("dir/file");
	stop = false;
	for (i = 0; i < 4; i++) {
		RZ(pthread_create(&t[i], NULL, busy_opens,
		    __UNCONST("dir/file")));
	}
	for (i = n = 0; i < 20000; i++) {
		ifd = inotify(IN_NONBLOCK);
		watch(ifd, "dir", IN_OPEN | IN_CLOSE);
		watch(ifd, "dir/file", IN_OPEN | IN_CLOSE |
		    (i % 2 == 0 ? IN_ONESHOT : 0));
		if (i % 4 == 0)
			sched_yield();
		if (pending(ifd) != 0)
			n++;
		RL(close(ifd));
	}
	stop = true;
	for (i = 0; i < 4; i++)
		RZ(pthread_join(t[i], NULL));
	ATF_REQUIRE_MSG(n > 0, "no events arrived");

	/* No watch is left; other programs may have some, that change. */
	for (tries = 0; get_sysctl("vfs.inotify.watches") > watches; tries++) {
		ATF_REQUIRE_MSG(tries < 50, "%d watches, before %d",
		    get_sysctl("vfs.inotify.watches"), watches);
		usleep(100000);
	}
}

TC(race_oneshot, "rm_watch against the event that uses the watch up");
ATF_TC_BODY(race_oneshot, tc)
{
	struct inotify_event ev;
	int i, ifd, ignored, opened, removed, used, wd;
	pthread_t t[2];

	ifd = inotify(IN_NONBLOCK);
	create("file");
	stop = false;
	for (i = 0; i < 2; i++) {
		RZ(pthread_create(&t[i], NULL, busy_opens,
		    __UNCONST("file")));
	}
	removed = used = 0;
	for (i = 0; i < 50000; i++) {
		wd = watch(ifd, "file", IN_OPEN | IN_ONESHOT);
		if (i % 2 == 0)
			sched_yield();
		if (inotify_rm_watch(ifd, wd) == 0) {
			removed++;
		} else {
			ATF_REQUIRE_EQ(errno, EINVAL);
			used++;
		}

		/* However it ended, it ended once. */
		opened = ignored = 0;
		while (read(ifd, &ev, sizeof(ev)) != -1) {
			ATF_REQUIRE_EQ(ev.wd, wd);
			ATF_REQUIRE_EQ(ignored, 0);
			if (ev.mask == IN_OPEN)
				opened++;
			else if (ev.mask == IN_IGNORED)
				ignored++;
			else
				atf_tc_fail("mask %#x", ev.mask);
		}
		ATF_REQUIRE_EQ(errno, EAGAIN);
		ATF_REQUIRE_EQ(ignored, 1);
		ATF_REQUIRE(opened <= 1);
	}
	stop = true;
	for (i = 0; i < 2; i++)
		RZ(pthread_join(t[i], NULL));
	printf("%d removed, %d used up\n", removed, used);
	close_inotify(ifd);
}

#define	NTHREADS	4
#define	NROUNDS		5000

static void *
busy_names(void *arg)
{
	const int id = (int)(intptr_t)arg;
	char name[2][32];
	int fd, i;

	snprintf(name[0], sizeof(name[0]), "dir/a%d", id);
	snprintf(name[1], sizeof(name[1]), "dir/b%d", id);
	for (i = 0; i < NROUNDS; i++) {
		if ((fd = open(name[0], O_RDWR | O_CREAT | O_EXCL, 0644)) == -1)
			err(EXIT_FAILURE, "open");
		if (rename(name[0], name[1]) == -1)
			err(EXIT_FAILURE, "rename");
		if (write(fd, "x", 1) != 1)
			err(EXIT_FAILURE, "write");
		if (unlink(name[1]) == -1)
			err(EXIT_FAILURE, "unlink");
		close(fd);
	}
	return NULL;
}

ATF_TC(parallel);
ATF_TC_HEAD(parallel, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Create, rename, write and unlink in parallel");
	atf_tc_set_md_var(tc, "timeout", "600");
}
ATF_TC_BODY(parallel, tc)
{
	/* What has to happen to each file, in this order. */
	static const struct {
		uint32_t	mask;
		char		name;
	} steps[] = {
		{ IN_CREATE,		'a' },
		{ IN_MOVED_FROM,	'a' },
		{ IN_MOVED_TO,		'b' },
		{ IN_MODIFY,		'b' },
		{ IN_DELETE,		'b' },
	};
	char buf[64 * EVENT_MAX] __aligned(__alignof(struct inotify_event));
	const struct inotify_event *ev;
	size_t step[NTHREADS];
	uint32_t cookie[NTHREADS];
	pthread_t t[NTHREADS];
	bool overflow = false;
	int id, ifd, left, total, wd;
	struct pollfd pfd;
	ssize_t n;
	char *p;

	ifd = inotify(IN_NONBLOCK);
	wd = watch_new_dir(ifd, "dir",
	    IN_CREATE | IN_MOVE | IN_MODIFY | IN_DELETE);
	for (id = 0; id < NTHREADS; id++) {
		step[id] = 0;
		cookie[id] = 0;
		RZ(pthread_create(&t[id], NULL, busy_names,
		    (void *)(intptr_t)id));
	}

	left = total = NTHREADS * NROUNDS * (int)__arraycount(steps);
	pfd.fd = ifd;
	pfd.events = POLLIN;
	while (left > 0 && !overflow) {
		ATF_REQUIRE_MSG(poll(&pfd, 1, 60000) == 1,
		    "%d of %d events missing", left, total);
		RL(n = read(ifd, buf, sizeof(buf)));
		for (p = buf; p < buf + n; p += sizeof(*ev) + ev->len) {
			ev = (void *)p;
			if (ev->mask == IN_Q_OVERFLOW) {
				/* We were too slow; it is no error. */
				overflow = true;
				break;
			}
			ATF_REQUIRE_EQ(ev->wd, wd);
			id = ev->name[1] - '0';
			ATF_REQUIRE(id >= 0 && id < NTHREADS);
			ATF_REQUIRE_MSG(ev->mask == steps[step[id]].mask &&
			    ev->name[0] == steps[step[id]].name,
			    "file %d step %zu: mask %#x name '%s'",
			    id, step[id], ev->mask, ev->name);
			if (ev->mask == IN_MOVED_FROM)
				cookie[id] = ev->cookie;
			else if (ev->mask == IN_MOVED_TO)
				ATF_REQUIRE_EQ(cookie[id], ev->cookie);
			step[id] = (step[id] + 1) % __arraycount(steps);
			left--;
		}
	}
	for (id = 0; id < NTHREADS; id++)
		RZ(pthread_join(t[id], NULL));
	if (overflow)
		atf_tc_skip("events lost after %d of %d", total - left, total);
	close_inotify(ifd);
}

TC_ROOT(race_unmount, "Unmount against close and rm_watch");
ATF_TC_BODY(race_unmount, tc)
{
	const int watches = get_sysctl("vfs.inotify.watches");
	int i, ifd, tries, wd;
	pthread_t t;

	mount_tmp("mnt");
	RL(unmount("mnt", 0));
	for (i = 0; i < 500; i++) {
		RL(rmdir("mnt"));
		mount_tmp("mnt");
		ifd = inotify(IN_NONBLOCK);
		create("mnt/file");
		wd = watch(ifd, "mnt", IN_ALL_EVENTS);
		watch(ifd, "mnt/file", IN_ALL_EVENTS);
		stop = false;
		RZ(pthread_create(&t, NULL, busy_opens,
		    __UNCONST("mnt/file")));
		sched_yield();
		RL(unmount("mnt", MNT_FORCE));
		(void)inotify_rm_watch(ifd, wd);
		RL(close(ifd));
		stop = true;
		RZ(pthread_join(t, NULL));
	}
	for (tries = 0; get_sysctl("vfs.inotify.watches") > watches; tries++) {
		ATF_REQUIRE_MSG(tries < 50, "%d watches, before %d",
		    get_sysctl("vfs.inotify.watches"), watches);
		usleep(100000);
	}
}
ATF_TC_CLEANUP(race_unmount, tc)
{

	unmount_all();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, errors);
	ATF_TP_ADD_TC(tp, permission);
	ATF_TP_ADD_TC(tp, mask);
	ATF_TP_ADD_TC(tp, coalesce);
	ATF_TP_ADD_TC(tp, small_buffer);
	ATF_TP_ADD_TC(tp, wait);
	ATF_TP_ADD_TC(tp, close_wait);
	ATF_TP_ADD_TC(tp, overflow);
	ATF_TP_ADD_TC(tp, event_access);
	ATF_TP_ADD_TC(tp, event_attrib);
	ATF_TP_ADD_TC(tp, event_modify);
	ATF_TP_ADD_TC(tp, event_open_close);
	ATF_TP_ADD_TC(tp, event_create);
	ATF_TP_ADD_TC(tp, event_delete);
	ATF_TP_ADD_TC(tp, event_move);
	ATF_TP_ADD_TC(tp, event_dev);
	ATF_TP_ADD_TC(tp, oneshot);
	ATF_TP_ADD_TC(tp, name_kept);
	ATF_TP_ADD_TC(tp, name_cache);
	ATF_TP_ADD_TC(tp, replaced_freed);
	ATF_TP_ADD_TC(tp, null_events);
	ATF_TP_ADD_TC(tp, null_delete);
	ATF_TP_ADD_TC(tp, unmount);
	ATF_TP_ADD_TC(tp, unmount_force);
	ATF_TP_ADD_TC(tp, unmount_null);
	ATF_TP_ADD_TC(tp, limit_instances);
	ATF_TP_ADD_TC(tp, limit_user_watches);
	ATF_TP_ADD_TC(tp, limit_watches);
	ATF_TP_ADD_TC(tp, race_close);
	ATF_TP_ADD_TC(tp, race_oneshot);
	ATF_TP_ADD_TC(tp, parallel);
	ATF_TP_ADD_TC(tp, race_unmount);

	return atf_no_error();
}
