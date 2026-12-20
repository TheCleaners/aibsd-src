/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pthread_setname_np links without libpthread: libc has the stub.
 * From EmberBSD (0fac2216).
 */
#include <pthread.h>

int
main(void)
{

	return pthread_setname_np(pthread_self(), "test", NULL);
}
