/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Many threads and processes open and close the same files and
 * directories while others replace, truncate, write, run and remove them.
 */

#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define NTHREADS	8
#define SECS		3

static atomic_bool stop;
static atomic_ulong opens, missing;
static atomic_int bad;		/* errno of the first surprise */

static void
surprise(int error)
{
	int none = 0;

	atomic_compare_exchange_strong(&bad, &none, error == 0 ? -1 : error);
}

static void *
opener(void *arg)
{
	const char *path = arg;
	struct stat st;
	char buf[16];
	ssize_t n;
	int fd;

	while (!atomic_load(&stop)) {
		if ((fd = open(path, O_RDONLY)) == -1) {
			if (errno != ENOENT)
				surprise(errno);
			atomic_fetch_add(&missing, 1);
			continue;
		}
		if (fstat(fd, &st) == -1)
			surprise(errno);
		if (S_ISREG(st.st_mode)) {
			/* Old or new, but one whole file. */
			n = read(fd, buf, sizeof(buf));
			if (n != 0 && (n != 4 || (memcmp(buf, "old\n", 4) != 0
			    && memcmp(buf, "new\n", 4) != 0)))
				surprise(n == -1 ? errno : 0);
		}
		if (close(fd) == -1)
			surprise(errno);
		atomic_fetch_add(&opens, 1);
	}
	return NULL;
}

static void
put(const char *path, const char *text)
{
	int fd;

	RL(fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644));
	ATF_REQUIRE_EQ(write(fd, text, strlen(text)), (ssize_t)strlen(text));
	RL(close(fd));
}

/* Run "change" again and again while the threads open "path". */
static void
against(const char *path, void (*change)(const char *, unsigned))
{
	pthread_t t[NTHREADS];
	time_t end;
	unsigned i, n = 0;

	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_create(&t[i], NULL, opener, __UNCONST(path)));
	for (end = time(NULL) + SECS; time(NULL) < end;)
		change(path, n++);
	atomic_store(&stop, true);
	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_join(t[i], NULL));
	printf("%lu opens, %lu times not there, %u changes\n",
	    atomic_load(&opens), atomic_load(&missing), n);
	ATF_REQUIRE_MSG(atomic_load(&bad) == 0, "surprise: %s",
	    atomic_load(&bad) == -1 ? "wrong contents" :
	    strerror(atomic_load(&bad)));
	ATF_REQUIRE(atomic_load(&opens) > 0);
}

static void
do_replace(const char *path, unsigned n)
{

	put("tmp", (n & 1) != 0 ? "old\n" : "new\n");
	RL(rename("tmp", path));
}

static void
do_remove(const char *path, unsigned n)
{

	RL(unlink(path));
	put(path, "new\n");
}

static void
do_write(const char *path, unsigned n)
{
	int fd;

	RL(fd = open(path, O_RDWR));
	ATF_REQUIRE_EQ(pwrite(fd, "old\n", 4, 0), 4);
	RL(close(fd));
	RL(chmod(path, (n & 1) != 0 ? 0644 : 0600));
}

static void
do_entries(const char *path, unsigned n)
{
	char name[64];

	snprintf(name, sizeof(name), "%s/f%u", path, n % 16);
	put(name, "new\n");
	RL(unlink(name));
}

ATF_TC(replace);
ATF_TC_HEAD(replace, tc)
{
	atf_tc_set_md_var(tc, "descr", "Opens while the file is replaced "
	    "with rename(2) find the old one or the new one");
}
ATF_TC_BODY(replace, tc)
{

	put("file", "old\n");
	against("file", do_replace);
	ATF_CHECK_EQ_MSG(atomic_load(&missing), 0, "%lu opens found none",
	    atomic_load(&missing));
}

ATF_TC(remove);
ATF_TC_HEAD(remove, tc)
{
	atf_tc_set_md_var(tc, "descr", "Opens while the file is removed and "
	    "made anew");
}
ATF_TC_BODY(remove, tc)
{

	put("file", "old\n");
	against("file", do_remove);
}

ATF_TC(write);
ATF_TC_HEAD(write, tc)
{
	atf_tc_set_md_var(tc, "descr", "Opens for reading against opens for "
	    "writing");
}
ATF_TC_BODY(write, tc)
{

	put("file", "old\n");
	against("file", do_write);
}

ATF_TC(directory);
ATF_TC_HEAD(directory, tc)
{
	atf_tc_set_md_var(tc, "descr", "Opens of a directory while entries "
	    "come and go");
}
ATF_TC_BODY(directory, tc)
{

	RL(mkdir("dir", 0755));
	against("dir", do_entries);
}

ATF_TC(space);
ATF_TC_HEAD(space, tc)
{
	atf_tc_set_md_var(tc, "descr", "A removed file gives its space back "
	    "when the last of many threads closes it");
}
static pthread_barrier_t gate;
static void *
close_at_once(void *arg)
{
	int fd = *(int *)arg;

	(void)pthread_barrier_wait(&gate);
	if (close(fd) == -1)
		surprise(errno);
	return NULL;
}
ATF_TC_BODY(space, tc)
{
	const size_t size = 4 * 1024 * 1024;
	pthread_t t[NTHREADS];
	int fds[NTHREADS];
	struct statvfs before, after;
	unsigned round, i, tries;
	char *buf;
	int fd;

	REQUIRE_LIBC(buf = malloc(size), NULL);
	memset(buf, 'x', size);
	RZ(pthread_barrier_init(&gate, NULL, NTHREADS));
	sync();
	RL(statvfs(".", &before));
	for (round = 0; round < 20; round++) {
		RL(fd = open("big", O_WRONLY | O_CREAT | O_EXCL, 0644));
		ATF_REQUIRE_EQ(write(fd, buf, size), (ssize_t)size);
		RL(close(fd));
		for (i = 0; i < NTHREADS; i++)
			RL(fds[i] = open("big", O_RDONLY));
		RL(unlink("big"));
		for (i = 0; i < NTHREADS; i++)
			RZ(pthread_create(&t[i], NULL, close_at_once,
			    &fds[i]));
		for (i = 0; i < NTHREADS; i++)
			RZ(pthread_join(t[i], NULL));
	}
	ATF_REQUIRE_EQ(atomic_load(&bad), 0);

	/* 80 MB went through; less than half of that may be missing. */
	for (tries = 0; tries < 50; tries++) {
		RL(statvfs(".", &after));
		if (after.f_bfree * after.f_frsize + 40 * 1024 * 1024 >=
		    before.f_bfree * before.f_frsize)
			return;
		usleep(200000);
	}
	atf_tc_fail("the space of the removed files did not come back");
}

ATF_TC(text);
ATF_TC_HEAD(text, tc)
{
	atf_tc_set_md_var(tc, "descr", "A program that runs cannot be opened "
	    "for writing, however often it is opened for reading");
}
ATF_TC_BODY(text, tc)
{
	const char *argv[] = { "./prog", "600", NULL };
	pthread_t t[NTHREADS];
	unsigned i, round;
	pid_t pid;
	int fd, status, p[2];
	char c;

	RL(system("cp /bin/sleep prog"));
	/* The first bytes are not what opener() wants: only open here. */
	RL(mkdir("d", 0755));
	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_create(&t[i], NULL, opener, __UNCONST("d")));
	for (round = 0; round < 3; round++) {
		/* The write end closes when the program has started. */
		RL(pipe2(p, O_CLOEXEC));
		RL(pid = fork());
		if (pid == 0) {
			execv(argv[0], __UNCONST(argv));
			_exit(127);
		}
		RL(close(p[1]));
		ATF_REQUIRE_EQ(read(p[0], &c, 1), 0);
		RL(close(p[0]));
		for (i = 0; i < 1000; i++) {
			RL(fd = open("prog", O_RDONLY));
			RL(close(fd));
			ATF_REQUIRE_ERRNO(ETXTBSY,
			    open("prog", O_WRONLY) == -1);
		}
		RL(kill(pid, SIGKILL));
		RL(waitpid(pid, &status, 0));
		ATF_REQUIRE_EQ(status, SIGKILL);
		RL(fd = open("prog", O_WRONLY));
		RL(close(fd));
	}
	atomic_store(&stop, true);
	for (i = 0; i < NTHREADS; i++)
		RZ(pthread_join(t[i], NULL));
	ATF_REQUIRE_EQ(atomic_load(&bad), 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, replace);
	ATF_TP_ADD_TC(tp, remove);
	ATF_TP_ADD_TC(tp, write);
	ATF_TP_ADD_TC(tp, directory);
	ATF_TP_ADD_TC(tp, space);
	ATF_TP_ADD_TC(tp, text);

	return atf_no_error();
}
