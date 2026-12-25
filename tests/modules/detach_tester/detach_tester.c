/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Loading this module detaches the device named by the property "dev"
 * by force, as if it had been unplugged: also when it is open, which
 * drvctl(8) can't do.
 *
 * With the property "threads" set to a number above one, so many threads
 * find the device first, and then all detach it at a time, as if it had
 * been unplugged while others detach it.  This works for a device whose
 * driver detaches it.  All of them have to come back, and to be told
 * that the device is gone.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/condvar.h>
#include <sys/device.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/systm.h>

#include <prop/proplib.h>

MODULE(MODULE_CLASS_MISC, detach_tester, NULL);

#define	MAXTHREADS	8

static struct {
	kmutex_t	lock;
	kcondvar_t	cv;
	const char	*name;
	unsigned	waiting;	/* threads that have yet to look */
	int		error;
} tester;

static void
detach_tester_detach(void)
{
	deviter_t di;
	device_t d;
	int error;

	KERNEL_LOCK(1, NULL);
	for (d = deviter_first_acquire(&di, 0);
	     d != NULL;
	     device_release(d), d = deviter_next_acquire(&di)) {
		if (strcmp(device_xname(d), tester.name) == 0)
			break;
	}
	/* The reference on d keeps it. */
	deviter_release(&di);

	/* Go on when all threads have looked. */
	mutex_enter(&tester.lock);
	if (--tester.waiting == 0)
		cv_broadcast(&tester.cv);
	while (tester.waiting != 0)
		cv_wait(&tester.cv, &tester.lock);
	mutex_exit(&tester.lock);

	/* This gives up the reference. */
	error = d == NULL ? ENXIO : config_detach_release(d, DETACH_FORCE);
	KERNEL_UNLOCK_ONE(NULL);

	mutex_enter(&tester.lock);
	if (tester.error == 0)
		tester.error = error;
	mutex_exit(&tester.lock);
}

static void
detach_tester_thread(void *cookie)
{

	detach_tester_detach();
	kthread_exit(0);
}

static int
detach_tester_run(const char *name, unsigned nthreads)
{
	lwp_t *l[MAXTHREADS];
	unsigned i;
	int error;

	mutex_init(&tester.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&tester.cv, "dettest");
	tester.name = name;
	tester.waiting = nthreads;
	tester.error = 0;

	/* This thread is one of them. */
	for (i = 1; i < nthreads; i++) {
		error = kthread_create(PRI_NONE, KTHREAD_MUSTJOIN, NULL,
		    detach_tester_thread, NULL, &l[i], "dettest%u", i);
		if (error) {
			/* Do it with fewer, and say so. */
			mutex_enter(&tester.lock);
			tester.waiting -= nthreads - i;
			tester.error = error;
			mutex_exit(&tester.lock);
			nthreads = i;
		}
	}
	detach_tester_detach();
	for (i = 1; i < nthreads; i++)
		kthread_join(l[i]);

	cv_destroy(&tester.cv);
	mutex_destroy(&tester.lock);
	return tester.error;
}

static int
detach_tester_modcmd(modcmd_t cmd, void *arg)
{
	const char *name;
	uint64_t nthreads;

	switch (cmd) {
	case MODULE_CMD_INIT:
		if (arg == NULL ||
		    !prop_dictionary_get_string(arg, "dev", &name))
			return EINVAL;
		if (!prop_dictionary_get_uint64(arg, "threads", &nthreads))
			nthreads = 1;
		if (nthreads < 1 || nthreads > MAXTHREADS)
			return EINVAL;
		return detach_tester_run(name, nthreads);
	case MODULE_CMD_FINI:
		return 0;
	default:
		return ENOTTY;
	}
}
