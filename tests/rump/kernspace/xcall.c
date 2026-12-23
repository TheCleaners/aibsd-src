/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/mutex.h>
#include <sys/xcall.h>

#include "kernspace.h"

static kmutex_t mtx;
static unsigned nlow, nhigh;

static void
low(void *a, void *b)
{

	mutex_enter(&mtx);
	nlow++;
	mutex_exit(&mtx);
}

static void
high(void *a, void *b)
{

	atomic_inc_uint(&nhigh);
}

/*
 * A low priority cross-call waits for a lock.  Its holder can still make
 * high priority ones: those do not go through the same threads.
 */
void
rumptest_xcall_highpri(void)
{
	static const int ipl[] = { IPL_SOFTCLOCK, IPL_SOFTBIO, IPL_SOFTNET,
	    IPL_SOFTSERIAL };
	uint64_t where;
	unsigned i, n;

	mutex_init(&mtx, MUTEX_DEFAULT, IPL_NONE);

	mutex_enter(&mtx);
	where = xc_broadcast(0, low, NULL, NULL);
	n = nlow;

	for (i = 0; i < __arraycount(ipl); i++) {
		nhigh = 0;
		xc_wait(xc_broadcast(XC_HIGHPRI_IPL(ipl[i]), high, NULL,
		    NULL));
		if (nhigh != ncpu)
			panic("ipl %d: %u calls on %d CPUs", ipl[i], nhigh,
			    ncpu);
		nhigh = 0;
		xc_wait(xc_unicast(XC_HIGHPRI_IPL(ipl[i]), high, NULL, NULL,
		    cpu_lookup(ncpu - 1)));
		if (nhigh != 1)
			panic("ipl %d: %u calls for one CPU", ipl[i], nhigh);
	}

	if (nlow != n)
		panic("low priority call without the lock");
	mutex_exit(&mtx);
	xc_wait(where);
	if (nlow != n + ncpu)
		panic("%u low priority calls on %d CPUs", nlow - n, ncpu);

	mutex_destroy(&mtx);
}
