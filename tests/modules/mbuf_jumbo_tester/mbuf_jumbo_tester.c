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
 * Runs the jumbo mbuf cluster tests of tests/rump/kernspace/mbuf_jumbo.c in
 * the kernel: writing a test's name to kern.mbuf_jumbo_tester.run runs
 * it; the write fails when the test does and
 * kern.mbuf_jumbo_tester.result says where.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include "mbuf_jumbo_tests.h"

#include "../h_tester_run.h"

MODULE(MODULE_CLASS_MISC, mbuf_jumbo_tester, NULL);

static char result[160];
static struct sysctllog *clog;
static kmutex_t run_lock;

static int
mbuf_jumbo_tester_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node;
	char tname[32];
	const char *msg;
	int error;

	tname[0] = '\0';
	node = *rnode;
	node.sysctl_data = tname;
	node.sysctl_size = sizeof(tname);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;

	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	msg = mbuf_jumbo_test_run(tname);
	strlcpy(result, msg != NULL ? msg : "passed", sizeof(result));
	mutex_exit(&run_lock);
	tester_end();
	if (msg != NULL)
		printf("mbuf_jumbo_tester: %s: %s\n", tname, msg);
	return msg != NULL ? EIO : 0;
}

static int
mbuf_jumbo_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));

	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "mbuf_jumbo_tester",
	    SYSCTL_DESCR("jumbo mbuf cluster tests"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_STRING, "run",
	    SYSCTL_DESCR("name of the test to run"),
	    mbuf_jumbo_tester_run, 0, NULL, 32, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "result",
	    SYSCTL_DESCR("outcome of the last test"),
	    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	return 0;

fail:
	sysctl_teardown(&clog);
	mutex_destroy(&run_lock);
	return error;
}

static int
mbuf_jumbo_tester_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return mbuf_jumbo_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
