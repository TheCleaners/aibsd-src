/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Lookups of a path while its names, permissions, working directory and
 * mounts change.  What a lookup says must have been so at one moment between
 * its start and its end.
 *
 * One thread changes something and counts phases: odd while it does, even
 * when it is done.  A lookup that finds the same even phase before and after
 * has to give the answer of that phase.
 */

#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <fs/tmpfs/tmpfs_args.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define NTHREADS	6
#define SECS		3
#define DEEP		"a/b/c/f"

struct answer {
	int	error;		/* 0 or errno */
	off_t	size;		/* if 0 */
};

static atomic_uint phase;
static atomic_bool stop;
static atomic_ulong checked[2], wrong;
static struct answer expected[2];	/* phase % 4 == 0, == 2 */
static const char *path;
static char first_wrong[128];

static struct answer
look(const char *p)
{
	struct answer a = { 0, 0 };
	struct stat st;

	if (stat(p, &st) == -1)
		a.error = errno;
	else
		a.size = st.st_size;
	return a;
}

static void *
looker(void *arg __unused)
{
	struct answer a;
	const struct answer *e;
	unsigned p;

	while (!atomic_load(&stop)) {
		p = atomic_load(&phase);
		if ((p & 1) != 0)
			continue;
		a = look(path);
		if (atomic_load(&phase) != p)
			continue;
		e = &expected[(p / 2) % 2];
		if (a.error != e->error || (a.error == 0 &&
			a.size != e->size)) {
			if (atomic_fetch_add(&wrong, 1) == 0)
				snprintf(first_wrong, sizeof(first_wrong),
				    "phase %u: error %d size %jd, "
				    "not error %d size %jd", p, a.error,
				    (intmax_t)a.size, e->error,
				    (intmax_t)e->size);
		}
		atomic_fetch_add(&checked[(p / 2) % 2], 1);
	}
	return NULL;
}

static void
put(const char *name, size_t size)
{
	char buf[128];
	int fd;

	memset(buf, 'x', sizeof(buf));
	ATF_REQUIRE(size <= sizeof(buf));
	RL(fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644));
	ATF_REQUIRE_EQ(write(fd, buf, size), (ssize_t)size);
	RL(close(fd));
}

static void
tree(void)
{

	RL(mkdir("a", 0755));
	RL(mkdir("a/b", 0755));
	RL(mkdir("a/b/c", 0755));
	put(DEEP, 5);
}

/* Shorter than any sleep: let the others look at what there is now. */
static void
moment(unsigned us)
{
	struct timespec now, end;

	RL(clock_gettime(CLOCK_MONOTONIC, &end));
	end.tv_nsec += us * 1000;
	if (end.tv_nsec >= 1000000000) {
		end.tv_nsec -= 1000000000;
		end.tv_sec++;
	}
	do {
		RL(clock_gettime(CLOCK_MONOTONIC, &now));
	} while (timespeccmp(&now, &end, <));
}

/* Whether a run that began at start has looked enough, or too long. */
static bool
enough(time_t start)
{
	time_t now = time(NULL);

	if (now < start + SECS)
		return false;
	return (atomic_load(&checked[0]) > 0 &&
	    atomic_load(&checked[1]) > 0) || now >= start + 20 * SECS;
}

/* Go to and fro between the two states while threads look. */
static void
against(const char *p, void (*change)(int))
{
	pthread_t t[NTHREADS];
	struct answer a;
	time_t start;
	unsigned i, n = 0;

	path = p;
	/* Alone first: the answers are what the test thinks. */
	for (i = 0; i < 4; i++) {
		a = look(path);
		ATF_REQUIRE_EQ_MSG(a.error, expected[i % 2].error,
		    "state %u: %s", i % 2, strerror(a.error));
		change((i + 1) % 2);
	}

	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_create(&t[i], NULL, looker, NULL));
	for (start = time(NULL); !enough(start); n++) {
		atomic_fetch_add(&phase, 1);
		change((n + 1) % 2);
		atomic_fetch_add(&phase, 1);
		/* On a slow machine a look takes longer than that. */
		moment(time(NULL) < start + SECS ? n % 16 : 10000);
	}
	atomic_store(&stop, true);
	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_join(t[i], NULL));
	printf("%u changes, %lu and %lu lookups in one phase, %lu wrong\n", n,
	    atomic_load(&checked[0]), atomic_load(&checked[1]),
	    atomic_load(&wrong));
	ATF_REQUIRE_MSG(atomic_load(&wrong) == 0, "%lu wrong, the first: %s",
	    atomic_load(&wrong), first_wrong);
	ATF_REQUIRE(atomic_load(&checked[0]) > 0);
	ATF_REQUIRE(atomic_load(&checked[1]) > 0);
}

static void
change_name(int state)
{

	if (state == 1)
		RL(unlink(DEEP));
	else
		put(DEEP, 5);
}

ATF_TC(name);
ATF_TC_HEAD(name, tc)
{
	atf_tc_set_md_var(tc, "descr", "The file is removed and made again");
}
ATF_TC_BODY(name, tc)
{

	tree();
	expected[0] = (struct answer){ 0, 5 };
	expected[1] = (struct answer){ ENOENT, 0 };
	against(DEEP, change_name);
}

static void
change_directory(int state)
{

	if (state == 1) {
		RL(rename("a/b", "a/old"));
		RL(rename("a/new", "a/b"));
	} else {
		RL(rename("a/b", "a/new"));
		RL(rename("a/old", "a/b"));
	}
}

ATF_TC(directory);
ATF_TC_HEAD(directory, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A directory in the path is replaced by another one");
}
ATF_TC_BODY(directory, tc)
{

	tree();
	RL(mkdir("a/new", 0755));
	RL(mkdir("a/new/c", 0755));
	put("a/new/c/f", 9);
	expected[0] = (struct answer){ 0, 5 };
	expected[1] = (struct answer){ 0, 9 };
	against(DEEP, change_directory);
}

static void
change_mode(int state)
{

	RL(chmod("a/b", state == 1 ? 0600 : 0700));
}

ATF_TC(permission);
ATF_TC_HEAD(permission, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Search permission of a directory comes and goes");
	atf_tc_set_md_var(tc, "require.user", "unprivileged");
}
ATF_TC_BODY(permission, tc)
{

	tree();
	expected[0] = (struct answer){ 0, 5 };
	expected[1] = (struct answer){ EACCES, 0 };
	against(DEEP, change_mode);
	RL(chmod("a/b", 0700));
}

static int cwds[2];

static void
change_cwd(int state)
{

	RL(fchdir(cwds[state]));
}

ATF_TC(cwd);
ATF_TC_HEAD(cwd, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Another thread changes the working directory");
}
ATF_TC_BODY(cwd, tc)
{

	RL(mkdir("one", 0755));
	RL(mkdir("two", 0755));
	RL(cwds[0] = open("one", O_RDONLY | O_DIRECTORY));
	RL(cwds[1] = open("two", O_RDONLY | O_DIRECTORY));
	RL(fchdir(cwds[0]));
	put("f", 1);
	RL(fchdir(cwds[1]));
	put("f", 2);
	RL(fchdir(cwds[0]));
	expected[0] = (struct answer){ 0, 1 };
	expected[1] = (struct answer){ 0, 2 };
	against("./f", change_cwd);
}

static void
change_root(int state)
{

	RL(fchroot(cwds[state]));
}

ATF_TC(root);
ATF_TC_HEAD(root, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Another thread changes the root directory");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(root, tc)
{
	int oroot, ocwd;

	RL(oroot = open("/", O_RDONLY | O_DIRECTORY));
	RL(ocwd = open(".", O_RDONLY | O_DIRECTORY));
	RL(mkdir("one", 0755));
	RL(mkdir("two", 0755));
	put("one/f", 1);
	put("two/f", 2);
	RL(cwds[0] = open("one", O_RDONLY | O_DIRECTORY));
	RL(cwds[1] = open("two", O_RDONLY | O_DIRECTORY));
	RL(fchroot(cwds[0]));
	expected[0] = (struct answer){ 0, 1 };
	expected[1] = (struct answer){ 0, 2 };
	against("/f", change_root);
	RL(fchroot(oroot));
	RL(fchdir(ocwd));
}

static void
change_mount(int state)
{
	struct tmpfs_args args;

	if (state == 1) {
		memset(&args, 0, sizeof(args));
		args.ta_version = TMPFS_ARGS_VERSION;
		args.ta_root_mode = 0755;
		RL(mount(MOUNT_TMPFS, "a/b", 0, &args, sizeof(args)));
		RL(mkdir("a/b/c", 0755));
		put(DEEP, 7);
	} else {
		RL(unmount("a/b", MNT_FORCE));
	}
}

ATF_TC_WITH_CLEANUP(mounted);
ATF_TC_HEAD(mounted, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A file system is mounted on a directory in the path");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(mounted, tc)
{

	tree();
	expected[0] = (struct answer){ 0, 5 };
	expected[1] = (struct answer){ 0, 7 };
	against(DEEP, change_mount);
}
ATF_TC_CLEANUP(mounted, tc)
{

	(void)unmount("a/b", MNT_FORCE);
}

#define NFILES	64

static void *
churn_looker(void *arg)
{
	unsigned i = (unsigned)(uintptr_t)arg;
	struct answer a;
	char name[64];

	while (!atomic_load(&stop)) {
		i = i * 5 + 1;
		snprintf(name, sizeof(name), "d%u/./f%u", i % 4, i % NFILES);
		a = look(name);
		if (a.error == 0 && a.size != (off_t)(i % NFILES) + 1)
			atomic_fetch_add(&wrong, 1);
		else if (a.error != 0 && a.error != ENOENT)
			atomic_fetch_add(&wrong, 1);
		else
			atomic_fetch_add(&checked[a.error != 0], 1);
	}
	return NULL;
}

ATF_TC(reuse);
ATF_TC_HEAD(reuse, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Files come and go: a name never leads to another's file");
}
ATF_TC_BODY(reuse, tc)
{
	pthread_t t[NTHREADS];
	char name[64], tmp[64];
	unsigned i, d, n = 0;
	time_t start;

	for (d = 0; d < 4; d++) {
		snprintf(name, sizeof(name), "d%u", d);
		RL(mkdir(name, 0755));
	}
	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_create(&t[i], NULL, churn_looker,
		    (void *)(uintptr_t)(i + 1)));
	for (start = time(NULL); !enough(start); n++) {
		d = n % 4;
		i = (n / 4) % NFILES;
		/* Whole when it gets its name. */
		snprintf(tmp, sizeof(tmp), "d%u/tmp", d);
		snprintf(name, sizeof(name), "d%u/f%u", d, i);
		put(tmp, i + 1);
		RL(rename(tmp, name));
		snprintf(name, sizeof(name), "d%u/f%u", d,
		    (i + NFILES / 2) % NFILES);
		if (unlink(name) == -1)
			ATF_REQUIRE_EQ(errno, ENOENT);
	}
	atomic_store(&stop, true);
	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_join(t[i], NULL));
	printf("%u files, %lu found, %lu not there, %lu wrong\n", n,
	    atomic_load(&checked[0]), atomic_load(&checked[1]),
	    atomic_load(&wrong));
	ATF_REQUIRE_EQ(atomic_load(&wrong), 0);
	ATF_REQUIRE(atomic_load(&checked[0]) > 0);
	ATF_REQUIRE(atomic_load(&checked[1]) > 0);
}

ATF_TC(forms);
ATF_TC_HEAD(forms, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Slashes, dots, links and long names, cached or not");
}
ATF_TC_BODY(forms, tc)
{
	static const struct {
		const char *path;
		int error;
		off_t size;	/* -1: a directory */
	} t[] = {
		{ "a/b/c/f", 0, 5 },
		{ "a//b/./c///f", 0, 5 },
		{ "./a/b/c/f", 0, 5 },
		{ "a/b/../b/c/f", 0, 5 },
		{ "a/b/c/f/", ENOTDIR, 0 },
		{ "a/b/c/f/x", ENOTDIR, 0 },
		{ "a/b/c/f/.", ENOTDIR, 0 },
		{ "a/b/c", 0, -1 },
		{ "a/b/c/", 0, -1 },
		{ "a/b/c/.", 0, -1 },
		{ ".", 0, -1 },
		{ "./", 0, -1 },
		{ "", ENOENT, 0 },
		{ "a/b/c/none", ENOENT, 0 },
		{ "a/b/c/none/", ENOENT, 0 },
		{ "a/none/c/f", ENOENT, 0 },
		{ "a/link", 0, 5 },
		{ "a/link/", ENOTDIR, 0 },
		{ "a/dlink/f", 0, 5 },
		{ "a/dlink/", 0, -1 },
		{ "a/dangling", ENOENT, 0 },
		{ "a/this-name-has-exactly-38-bytes-in-it-k", 0, 3 },
		{ "a/this-name-is-longer-than-what-is-stored-in-the-entry-"
		  "itself", 0, 4 },
	};
	struct stat st;
	unsigned i, round;
	int error;

	tree();
	RL(symlink("b/c/f", "a/link"));
	RL(symlink("b/c", "a/dlink"));
	RL(symlink("nowhere", "a/dangling"));
	put("a/this-name-has-exactly-38-bytes-in-it-k", 3);
	put("a/this-name-is-longer-than-what-is-stored-in-the-entry-itself",
	    4);
	for (round = 0; round < 3; round++) {
		for (i = 0; i < __arraycount(t); i++) {
			error = stat(t[i].path, &st) == -1 ? errno : 0;
			ATF_CHECK_EQ_MSG(error, t[i].error,
			    "round %u: \"%s\": %d (%s)", round, t[i].path,
			    error, strerror(error));
			if (error != 0 || t[i].error != 0)
				continue;
			if (t[i].size == -1)
				ATF_CHECK_MSG(S_ISDIR(st.st_mode),
				    "\"%s\"", t[i].path);
			else
				ATF_CHECK_EQ_MSG(st.st_size, t[i].size,
				    "\"%s\"", t[i].path);
		}
		RL(lstat("a/link", &st));
		ATF_CHECK(S_ISLNK(st.st_mode));
		RL(lstat("a/dlink/", &st));
		ATF_CHECK(S_ISDIR(st.st_mode));
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, name);
	ATF_TP_ADD_TC(tp, directory);
	ATF_TP_ADD_TC(tp, permission);
	ATF_TP_ADD_TC(tp, cwd);
	ATF_TP_ADD_TC(tp, root);
	ATF_TP_ADD_TC(tp, mounted);
	ATF_TP_ADD_TC(tp, reuse);
	ATF_TP_ADD_TC(tp, forms);

	return atf_no_error();
}
