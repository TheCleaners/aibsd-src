/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The time of the last access, with many reads in a short time.
 */

#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

/* A read may leave an access time alone that is this new. */
static const struct timespec slack = { .tv_sec = 0, .tv_nsec = 50000000 };

static int
make(void)
{
	struct statvfs sv;
	int fd;

	RL(fd = open("file", O_RDWR | O_CREAT, 0644));
	RL(fstatvfs(fd, &sv));
	if ((sv.f_flag & (ST_NOATIME | ST_RELATIME)) != 0)
		atf_tc_skip("the file system does not keep access times");
	ATF_REQUIRE_EQ(write(fd, "x", 1), 1);
	return fd;
}

static void
get(int fd)
{
	char c;

	ATF_REQUIRE_EQ(pread(fd, &c, 1, 0), 1);
}

/* The access time is now, but for the slack. */
static void
check_now(int fd, const struct timespec *before)
{
	struct timespec now, low;
	struct stat st;

	RL(fstat(fd, &st));
	RL(clock_gettime(CLOCK_REALTIME, &now));
	timespecsub(before, &slack, &low);
	ATF_CHECK_MSG(timespeccmp(&st.st_atim, &low, >=),
	    "access time %jd.%09ld, read after %jd.%09ld",
	    (intmax_t)st.st_atim.tv_sec, st.st_atim.tv_nsec,
	    (intmax_t)before->tv_sec, before->tv_nsec);
	ATF_CHECK_MSG(timespeccmp(&st.st_atim, &now, <=),
	    "access time in the future");
}

ATF_TC(advances);
ATF_TC_HEAD(advances, tc)
{
	atf_tc_set_md_var(tc, "descr", "The access time follows the reads");
}
ATF_TC_BODY(advances, tc)
{
	struct timespec t;
	unsigned i, j;
	int fd;

	fd = make();
	for (i = 0; i < 20; i++) {
		RL(clock_gettime(CLOCK_REALTIME, &t));
		for (j = 0; j <= i * 100; j++)
			get(fd);
		check_now(fd, &t);
		usleep(7000 * i);
	}
	RL(close(fd));
}

ATF_TC(after_write);
ATF_TC_HEAD(after_write, tc)
{
	atf_tc_set_md_var(tc, "descr", "A read after a write gives an access "
	    "time that is not before the modification time");
}
ATF_TC_BODY(after_write, tc)
{
	struct stat st;
	unsigned i;
	int fd;

	fd = make();
	for (i = 0; i < 20000; i++) {
		get(fd);
		ATF_REQUIRE_EQ(pwrite(fd, "y", 1, 0), 1);
		get(fd);
		RL(fstat(fd, &st));
		ATF_REQUIRE_MSG(timespeccmp(&st.st_atim, &st.st_mtim, >=),
		    "round %u: accessed %jd.%09ld, modified %jd.%09ld", i,
		    (intmax_t)st.st_atim.tv_sec, st.st_atim.tv_nsec,
		    (intmax_t)st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
	}
	RL(close(fd));
}

ATF_TC(set);
ATF_TC_HEAD(set, tc)
{
	atf_tc_set_md_var(tc, "descr", "A read replaces an access time that "
	    "was set, in the past or in the future");
}
ATF_TC_BODY(set, tc)
{
	static const time_t off[] = { -86400, -1, 1, 86400 };
	struct timespec t, ts[2];
	struct stat st;
	unsigned i;
	int fd;

	fd = make();
	for (i = 0; i < __arraycount(off); i++) {
		get(fd);
		RL(clock_gettime(CLOCK_REALTIME, &t));
		ts[0] = t;
		ts[0].tv_sec += off[i];
		ts[1].tv_sec = 0;
		ts[1].tv_nsec = UTIME_OMIT;
		RL(futimens(fd, ts));
		RL(fstat(fd, &st));
		ATF_CHECK_EQ(st.st_atim.tv_sec, ts[0].tv_sec);
		get(fd);
		check_now(fd, &t);
	}
	RL(close(fd));
}

static atomic_bool stop;

static void *
reader(void *arg)
{
	const int fd = *(int *)arg;
	char c;

	while (!atomic_load(&stop))
		if (pread(fd, &c, 1, 0) != 1)
			return arg;
	return NULL;
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr", "The access time with many readers is "
	    "never old, in the future or half of two times");
}
ATF_TC_BODY(threads, tc)
{
	struct timespec t, end;
	pthread_t p[8];
	void *res;
	unsigned i;
	int fd;

	fd = make();
	for (i = 0; i < __arraycount(p); i++)
		RZ(pthread_create(&p[i], NULL, reader, &fd));
	RL(clock_gettime(CLOCK_REALTIME, &end));
	end.tv_sec += 3;		/* some seconds pass meanwhile */
	do {
		RL(clock_gettime(CLOCK_REALTIME, &t));
		get(fd);
		check_now(fd, &t);
	} while (timespeccmp(&t, &end, <));
	atomic_store(&stop, true);
	for (i = 0; i < __arraycount(p); i++) {
		RZ(pthread_join(p[i], &res));
		ATF_CHECK(res == NULL);
	}
	RL(close(fd));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, advances);
	ATF_TP_ADD_TC(tp, after_write);
	ATF_TP_ADD_TC(tp, set);
	ATF_TP_ADD_TC(tp, threads);

	return atf_no_error();
}
