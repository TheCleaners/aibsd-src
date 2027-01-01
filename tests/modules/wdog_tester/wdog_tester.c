/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * A watchdog that exists only to watch how it is tickled.  Its tickle
 * sleeps, so it sets SMW_THREAD_TICKLE: a tickle from an interrupt, or
 * from the console output of kern.wdog_tester.print with a spin lock
 * held, is counted in kern.wdog_tester.bad.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/wdog.h>

#include <dev/sysmon/sysmonvar.h>

MODULE(MODULE_CLASS_MISC, wdog_tester, "sysmon_wdog");

static struct sysmon_wdog fakewdog;
static kmutex_t print_lock;
static struct sysctllog *clog;
static struct lwp *volatile printer;
static volatile u_int ticks, bad;

static int
fakewdog_setmode(struct sysmon_wdog *smw)
{

	if (smw->smw_period == WDOG_PERIOD_DEFAULT)
		smw->smw_period = 2;
	return 0;
}

static int
fakewdog_tickle(struct sysmon_wdog *smw)
{

	if (cpu_intr_p() || cpu_softintr_p() || printer == curlwp) {
		atomic_inc_uint(&bad);
		return 0;
	}
	/* As a tickle over a slow bus does. */
	kpause("wdogtest", false, 1, NULL);
	atomic_inc_uint(&ticks);
	return 0;
}

static int
wdog_tester_print(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int error, val = 0;

	node.sysctl_data = &val;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error != 0 || newp == NULL)
		return error;

	mutex_spin_enter(&print_lock);
	printer = curlwp;
	printf("wdog_tester: a line with a spin lock held\n");
	printer = NULL;
	mutex_spin_exit(&print_lock);
	return 0;
}

static int
wdog_tester_sysctl(void)
{
	const struct sysctlnode *rnode;
	int error;

	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "wdog_tester", NULL, NULL, 0, NULL, 0,
	    CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL, 0, CTLTYPE_INT,
		    "ticks", SYSCTL_DESCR("tickles from a thread"), NULL, 0,
		    __UNVOLATILE(&ticks), 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL, 0, CTLTYPE_INT,
		    "bad", SYSCTL_DESCR("tickles that may not sleep"), NULL, 0,
		    __UNVOLATILE(&bad), 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_READWRITE, CTLTYPE_INT, "print",
		    SYSCTL_DESCR("print with a spin lock held"),
		    wdog_tester_print, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	return error;
}

static int
wdog_tester_modcmd(modcmd_t cmd, void *arg)
{
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&print_lock, MUTEX_DEFAULT, IPL_HIGH);
		fakewdog.smw_name = "fakewdog0";
		fakewdog.smw_setmode = fakewdog_setmode;
		fakewdog.smw_tickle = fakewdog_tickle;
		fakewdog.smw_flags = SMW_THREAD_TICKLE;
		fakewdog.smw_period = 2;
		error = sysmon_wdog_register(&fakewdog);
		if (error != 0)
			goto fail;
		error = wdog_tester_sysctl();
		if (error != 0) {
			sysctl_teardown(&clog);
			(void)sysmon_wdog_unregister(&fakewdog);
			goto fail;
		}
		return 0;
	case MODULE_CMD_FINI:
		if ((fakewdog.smw_mode & WDOG_MODE_MASK) !=
		    WDOG_MODE_DISARMED)
			return EBUSY;
		error = sysmon_wdog_unregister(&fakewdog);
		if (error != 0)
			return error;
		sysctl_teardown(&clog);
		mutex_destroy(&print_lock);
		return 0;
	default:
		return ENOTTY;
	}
fail:
	mutex_destroy(&print_lock);
	return error;
}
