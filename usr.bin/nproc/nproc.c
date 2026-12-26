/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nproc: print how many CPUs this program may run on.
 */

#include <sys/cdefs.h>
#ifndef lint
__RCSID("$NetBSD$");
#endif /* not lint */

#include <err.h>
#include <getopt.h>
#include <limits.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static __dead void
usage(void)
{

	(void)fprintf(stderr, "usage: %s [--all] [--ignore=count]\n",
	    getprogname());
	exit(EXIT_FAILURE);
}

int
main(int argc, char *argv[])
{
	static const struct option options[] = {
		{ "all",	no_argument,		NULL,	'a' },
		{ "ignore",	required_argument,	NULL,	'i' },
		{ NULL,		0,			NULL,	0 },
	};
	const size_t size = CPU_ALLOC_SIZE(8192);
	long long ignore = 0;
	bool all = false;
	cpu_set_t *set;
	long n;
	int ch;

	setprogname(argv[0]);
	while ((ch = getopt_long(argc, argv, "", options, NULL)) != -1) {
		switch (ch) {
		case 'a':
			all = true;
			break;
		case 'i':
			ignore = strsuftoll("count", optarg, 0, LONG_MAX);
			break;
		default:
			usage();
		}
	}
	if (argc != optind)
		usage();

	if (all) {
		if ((n = sysconf(_SC_NPROCESSORS_CONF)) == -1)
			err(EXIT_FAILURE, "sysconf");
	} else {
		if ((set = CPU_ALLOC(8192)) == NULL)
			err(EXIT_FAILURE, NULL);
		if (sched_getaffinity(0, size, set) == -1)
			err(EXIT_FAILURE, "sched_getaffinity");
		n = CPU_COUNT_S(size, set);
		CPU_FREE(set);
	}

	/* There always is one to run on. */
	(void)printf("%ld\n", n > ignore ? (long)(n - ignore) : 1);
	if (fflush(stdout) == EOF || ferror(stdout))
		err(EXIT_FAILURE, "stdout");
	return EXIT_SUCCESS;
}
