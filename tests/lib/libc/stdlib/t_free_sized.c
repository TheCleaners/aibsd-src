/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 free_sized and free_aligned_sized with libc's own allocator:
 * every way of getting the size (malloc, calloc's product, realloc,
 * aligned_alloc), NULL, and no leak over many rounds.  Also built
 * statically (t_free_sized_static): there fork() reaches the
 * allocator's fork hooks only if linking malloc brought them along.
 */

#include <atf-c.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

/* libc's allocator hooks that fork() calls; weak, as fork() has them */
void	_malloc_prefork(void) __attribute__((__weak__));
void	_malloc_postfork(void) __attribute__((__weak__));
void	_malloc_postfork_child(void) __attribute__((__weak__));

static const size_t sizes[] = {
	1, 7, 8, 16, 100, 1000, 4095, 4096, 4097, 14336, 65536, 100000,
	1 << 20, 3 << 20,
};

ATF_TC_WITHOUT_HEAD(sized_malloc);
ATF_TC_BODY(sized_malloc, tc)
{
	for (size_t i = 0; i < __arraycount(sizes); i++) {
		char *p = malloc(sizes[i]);

		ATF_REQUIRE(p != NULL);
		memset(p, 0xa5, sizes[i]);
		free_sized(p, sizes[i]);
	}
}

ATF_TC_WITHOUT_HEAD(sized_calloc_realloc);
ATF_TC_BODY(sized_calloc_realloc, tc)
{
	for (size_t i = 0; i < __arraycount(sizes); i++) {
		char *p = calloc(3, sizes[i]);

		ATF_REQUIRE(p != NULL);
		free_sized(p, 3 * sizes[i]);

		p = malloc(sizes[i]);
		ATF_REQUIRE(p != NULL);
		p = realloc(p, 2 * sizes[i] + 1);
		ATF_REQUIRE(p != NULL);
		free_sized(p, 2 * sizes[i] + 1);
	}
}

ATF_TC_WITHOUT_HEAD(aligned_sized);
ATF_TC_BODY(aligned_sized, tc)
{
	static const size_t aligns[] = { 8, 16, 64, 4096, 65536 };

	for (size_t a = 0; a < __arraycount(aligns); a++) {
		for (size_t i = 0; i < __arraycount(sizes); i++) {
			size_t n = (sizes[i] + aligns[a] - 1) / aligns[a] *
			    aligns[a];
			char *p = aligned_alloc(aligns[a], n);

			ATF_REQUIRE(p != NULL);
			ATF_CHECK_EQ((uintptr_t)p % aligns[a], 0);
			memset(p, 0x5a, n);
			free_aligned_sized(p, aligns[a], n);
		}
	}
}

ATF_TC_WITHOUT_HEAD(null);
ATF_TC_BODY(null, tc)
{
	free_sized(NULL, 0);
	free_sized(NULL, 100);
	free_aligned_sized(NULL, 64, 0);
	free_aligned_sized(NULL, 64, 128);
}

ATF_TC_WITHOUT_HEAD(no_leak);
ATF_TC_BODY(no_leak, tc)
{
	struct rusage before, after;

	/* warm up, then 2 GB of churn must not grow the process */
	for (int i = 0; i < 1000; i++)
		free_sized(malloc(65536), 65536);
	ATF_REQUIRE(getrusage(RUSAGE_SELF, &before) == 0);
	for (int i = 0; i < 32768; i++) {
		free_sized(malloc(65536), 65536);
		free_aligned_sized(aligned_alloc(4096, 4096), 4096, 4096);
	}
	ATF_REQUIRE(getrusage(RUSAGE_SELF, &after) == 0);
	ATF_CHECK_MSG(after.ru_maxrss - before.ru_maxrss < 16 * 1024,
	    "max RSS grew by %ld KB", after.ru_maxrss - before.ru_maxrss);
}

ATF_TC_WITHOUT_HEAD(fork_hooks);
ATF_TC_BODY(fork_hooks, tc)
{
	pid_t pid;
	int status;

	ATF_CHECK(_malloc_prefork != NULL);
	ATF_CHECK(_malloc_postfork != NULL);
	ATF_CHECK(_malloc_postfork_child != NULL);

	free_sized(malloc(100), 100);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		free_sized(malloc(200), 200);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, sized_malloc);
	ATF_TP_ADD_TC(tp, sized_calloc_realloc);
	ATF_TP_ADD_TC(tp, aligned_sized);
	ATF_TP_ADD_TC(tp, null);
	ATF_TP_ADD_TC(tp, no_leak);
	ATF_TP_ADD_TC(tp, fork_hooks);

	return atf_no_error();
}
