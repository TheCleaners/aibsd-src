/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The limit of a tmpfs when many CPUs use it.  Each of them has some bytes
 * in hand, and those must be there for the others as well.
 */

#include <sys/param.h>
#include <sys/mount.h>
#include <sys/statvfs.h>

#include <fs/tmpfs/tmpfs_args.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define	RL(x)	ATF_REQUIRE_MSG((x) != -1, "%s: %s", #x, strerror(errno))
#define	RZ(x)	do							      \
{									      \
	int _error = (x);						      \
	ATF_REQUIRE_MSG(_error == 0, "%s: %s", #x, strerror(_error));	      \
} while (0)

#define	ROUNDS	3000

static int dirfd = -1;

/* As many files as there's room for.  Returns how many. */
static int
fill(void)
{
	char name[32];
	int fd, n;

	for (n = 0;; n++) {
		snprintf(name, sizeof(name), "f%d", n);
		fd = openat(dirfd, name, O_CREAT | O_RDWR, 0600);
		if (fd == -1)
			break;
		RL(close(fd));
	}
	ATF_CHECK_MSG(errno == ENOSPC, "%s", strerror(errno));
	return n;
}

static void
empty(int n)
{
	char name[32];

	while (n-- > 0) {
		snprintf(name, sizeof(name), "f%d", n);
		RL(unlinkat(dirfd, name, 0));
	}
}

/* Make and remove files on one CPU, so that it has some bytes in the end. */
static void *
churn(void *arg)
{
	const int id = *(const int *)arg;
	char name[32];
	cpuset_t *set;
	int fd, i;

	ATF_REQUIRE((set = cpuset_create()) != NULL);
	cpuset_zero(set);
	RL(cpuset_set((cpuid_t)id, set));
	/* May be refused: then it runs where it runs. */
	(void)pthread_setaffinity_np(pthread_self(), cpuset_size(set), set);
	cpuset_destroy(set);

	snprintf(name, sizeof(name), "c%d", id);
	for (i = 0; i < ROUNDS; i++) {
		RL(fd = openat(dirfd, name, O_CREAT | O_RDWR, 0600));
		RL(close(fd));
		RL(unlinkat(dirfd, name, 0));
	}
	return NULL;
}

ATF_TC_WITH_CLEANUP(cpus);
ATF_TC_HEAD(cpus, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "All of the limit is there after files on all CPUs");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(cpus, tc)
{
	struct tmpfs_args args;
	struct statvfs before, after;
	pthread_t t[64];
	int id[__arraycount(t)], first, i, n, round;

	RL(n = (int)sysconf(_SC_NPROCESSORS_ONLN));
	n = MIN(n, (int)__arraycount(t));

	memset(&args, 0, sizeof(args));
	args.ta_version = TMPFS_ARGS_VERSION;
	args.ta_root_mode = 0755;
	/* Enough for the CPUs to get something in hand. */
	args.ta_size_max = 1024 * 1024 + n * 256 * 1024;
	args.ta_nodes_max = 1000000;
	RL(mkdir("mnt", 0755));
	RL(mount(MOUNT_TMPFS, "mnt", 0, &args, sizeof(args)));
	RL(dirfd = open("mnt", O_RDONLY | O_DIRECTORY));

	first = fill();
	printf("%d files on %d CPUs\n", first, n);
	ATF_CHECK(first > 1000);
	empty(first);
	RL(statvfs("mnt", &before));

	for (round = 0; round < 3; round++) {
		for (i = 0; i < n; i++) {
			id[i] = i;
			RZ(pthread_create(&t[i], NULL, churn, &id[i]));
		}
		for (i = 0; i < n; i++)
			RZ(pthread_join(t[i], NULL));
		/* Not statvfs() before this: it settles the accounts. */
		i = fill();
		ATF_CHECK_MSG(i == first, "%d files, %d at first", i, first);
		empty(i);
		RL(statvfs("mnt", &after));
		ATF_CHECK_MSG(after.f_bfree == before.f_bfree &&
		    after.f_blocks == before.f_blocks,
		    "%ju of %ju blocks free, %ju of %ju before",
		    (uintmax_t)after.f_bfree, (uintmax_t)after.f_blocks,
		    (uintmax_t)before.f_bfree, (uintmax_t)before.f_blocks);
	}
	RL(close(dirfd));
	RL(unmount("mnt", 0));
}
ATF_TC_CLEANUP(cpus, tc)
{

	(void)unmount("mnt", MNT_FORCE);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, cpus);

	return atf_no_error();
}
