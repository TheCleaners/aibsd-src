/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * For test modules that run a test when a sysctl(9) node is written.
 *
 * The handler of a node is called with the lock of the whole sysctl tree
 * held.  Nearly every program takes that lock when it starts, so a test of
 * a few seconds would hold up the machine.  Release it for the test:
 *
 *	if (!tester_begin())
 *		return ENXIO;
 *	... run the test ...
 *	tester_end();
 *
 * Without the lock nothing keeps the module from being unloaded meanwhile.
 * MODULE_CMD_FINI calls tester_close() before anything else; it waits for
 * the tests that run and lets no other start.  If the module then refuses
 * to go, it calls tester_reopen().
 */

#ifndef _TESTS_MODULES_H_TESTER_RUN_H_
#define	_TESTS_MODULES_H_TESTER_RUN_H_

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

/* Changed with the lock of the sysctl tree held, maybe as a reader. */
static volatile u_int tester_running;
static bool tester_closed;

static inline bool
tester_begin(void)
{

	if (tester_closed)
		return false;
	atomic_inc_uint(&tester_running);
	sysctl_unlock();
	return true;
}

static inline void
tester_end(void)
{

	/*
	 * The handler returns with the lock held: who sees the count drop
	 * with the lock held as a writer knows that nobody is in there.
	 */
	sysctl_relock();
	atomic_dec_uint(&tester_running);
}

static inline void
tester_close(void)
{

	sysctl_lock(true);
	tester_closed = true;
	while (tester_running != 0) {
		sysctl_unlock();
		kpause("testerun", false, mstohz(20), NULL);
		sysctl_lock(true);
	}
	sysctl_unlock();
}

/* When the module stays after all. */
static inline void
tester_reopen(void)
{

	sysctl_lock(true);
	tester_closed = false;
	sysctl_unlock();
}

#endif	/* _TESTS_MODULES_H_TESTER_RUN_H_ */
