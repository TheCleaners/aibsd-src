/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The calls that programs for other systems use to find out which CPUs they
 * have and to choose some, with sets of a fixed size.
 */

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD$");
#endif /* LIBC_SCCS and not lint */

#include "namespace.h"

#include <sys/param.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <lwp.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/*
 * "id" is a thread, or 0 for the calling one.
 *
 * malloc(3) calls this before it works, by a name that a program that has
 * its own sched_getaffinity() doesn't replace.
 */
__weak_alias(sched_getaffinity,__libc_getaffinity)
int __libc_getaffinity(pid_t, size_t, cpu_set_t *);

int
__libc_getaffinity(pid_t id, size_t size, cpu_set_t *set)
{
	uint8_t buf[1024];		/* 8192 CPUs */
	const int mib[] = { CTL_KERN, KERN_LWP_CPUS, id };
	size_t len, n = sizeof(buf);

	if (sysctl(mib, __arraycount(mib), buf, &n, NULL, 0) == -1) {
		if (errno == ENOENT)
			errno = ENOSYS;
		return -1;
	}

	/* No CPU may be left out silently. */
	for (len = size; len < n; len++) {
		if (buf[len] != 0) {
			errno = EINVAL;
			return -1;
		}
	}
	memset(set, 0, size);
	memcpy(set, buf, MIN(n, size));
	return 0;
}

int
sched_setaffinity(pid_t id, size_t size, const cpu_set_t *set)
{

	/* For the system call it would mean all CPUs. */
	if (__cpu_set_count(size, set) == 0) {
		errno = EINVAL;
		return -1;
	}
	if (id == 0)
		return _sched_setaffinity(0, _lwp_self(), size, set);
	return _sched_setaffinity(-1, id, size, set);
}

/*
 * For CPU_COUNT(3), CPU_ALLOC(3) and CPU_FREE(3).
 */
int
__cpu_set_count(size_t size, const cpu_set_t *set)
{
	const uint32_t *bits = (const void *)set;
	size_t i;
	int n = 0;

	for (i = 0; i < size / sizeof(bits[0]); i++)
		n += popcount32(bits[i]);
	return n;
}

cpu_set_t *
__cpu_set_alloc(size_t size)
{

	return calloc(1, size);
}

void
__cpu_set_free(cpu_set_t *set)
{

	free(set);
}
