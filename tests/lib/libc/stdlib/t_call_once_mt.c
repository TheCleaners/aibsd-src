/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * libc's call_once must serialize like pthread_once once libpthread is
 * loaded: threads racing on one flag run the function exactly once and
 * none returns before it has finished.  libpthread has its own
 * call_once, which a program linked with it would bind to, so libc's
 * is looked up in libc itself.
 */

#include <sys/param.h>

#include <atf-c.h>
#include <dlfcn.h>
#include <limits.h>
#include <link.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>
#include <unistd.h>

#define	NTHREADS	8

static void (*libc_call_once)(once_flag *, void (*)(void));
static once_flag flag = ONCE_FLAG_INIT;
static pthread_barrier_t barrier;
static atomic_int runs, done, early;

static char libc_path[PATH_MAX];

/* The loaded libc.so.N, whatever links the program. */
static int
find_libc(struct dl_phdr_info *info, size_t size __unused, void *arg __unused)
{
	const char *base = strrchr(info->dlpi_name, '/');

	base = base != NULL ? base + 1 : info->dlpi_name;
	if (strncmp(base, "libc.so.", 8) != 0)
		return 0;
	strlcpy(libc_path, info->dlpi_name, sizeof(libc_path));
	return 1;
}

static void
slow_init(void)
{
	atomic_fetch_add(&runs, 1);
	usleep(100000);
	atomic_store(&done, 1);
}

static void *
racer(void *arg __unused)
{
	(void)pthread_barrier_wait(&barrier);
	(*libc_call_once)(&flag, slow_init);
	if (!atomic_load(&done))
		atomic_fetch_add(&early, 1);
	return NULL;
}

ATF_TC_WITHOUT_HEAD(libc_serializes);
ATF_TC_BODY(libc_serializes, tc)
{
	pthread_t t[NTHREADS];
	void *libc;

	ATF_REQUIRE(dl_iterate_phdr(find_libc, NULL) == 1);
	libc = dlopen(libc_path, RTLD_LAZY | RTLD_NOLOAD);
	ATF_REQUIRE_MSG(libc != NULL, "%s: %s", libc_path, dlerror());
	libc_call_once = (void (*)(once_flag *, void (*)(void)))
	    dlsym(libc, "call_once");
	ATF_REQUIRE_MSG(libc_call_once != NULL, "%s", dlerror());

	ATF_REQUIRE(pthread_barrier_init(&barrier, NULL, NTHREADS) == 0);
	for (size_t i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_create(&t[i], NULL, racer, NULL) == 0);
	for (size_t i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_join(t[i], NULL) == 0);

	ATF_CHECK_EQ(atomic_load(&runs), 1);
	ATF_CHECK_EQ(atomic_load(&early), 0);
}

/*
 * <stdlib.h> (first) and <threads.h> declare one once_flag type, the
 * one pthread_once takes.
 */
ATF_TC_WITHOUT_HEAD(same_type);
ATF_TC_BODY(same_type, tc)
{
	pthread_once_t *p = &flag;

	ATF_CHECK(_Generic(&flag, pthread_once_t *: 1, default: 0));
	ATF_CHECK(p == &flag);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, libc_serializes);
	ATF_TP_ADD_TC(tp, same_type);

	return atf_no_error();
}
