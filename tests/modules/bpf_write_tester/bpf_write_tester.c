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
 * The kernel side of the test of bpf_set_write() as a module (see
 * tests/rump/kernspace/bpf_write.c).  Writing an interface's name to
 * kern.bpf_write_tester.setup gives that interface the link type of
 * the test, with a write function; count, len and sum say what the
 * function got.  The link type goes with the interface, so the
 * interface has to be destroyed before the module is unloaded.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/lwp.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include <net/if.h>

#include "bpf_write_tests.h"

MODULE(MODULE_CLASS_MISC, bpf_write_tester, "bpf");

static struct sysctllog *clog;
static kmutex_t setup_lock;
static char ifname[IFNAMSIZ];		/* where the link type is */

static int
bpf_write_tester_setup(SYSCTLFN_ARGS)
{
	struct sysctlnode node;
	char ifn[IFNAMSIZ];
	const char *msg;
	int error;

	ifn[0] = '\0';
	node = *rnode;
	node.sysctl_data = ifn;
	node.sysctl_size = sizeof(ifn);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;

	mutex_enter(&setup_lock);
	if (ifname[0] != '\0') {
		mutex_exit(&setup_lock);
		return EBUSY;
	}
	msg = bpf_write_test_setup(ifn);
	if (msg == NULL)
		strlcpy(ifname, ifn, sizeof(ifname));
	mutex_exit(&setup_lock);
	if (msg != NULL)
		printf("bpf_write_tester: %s\n", msg);
	return msg != NULL ? EIO : 0;
}

static int
bpf_write_tester_result(SYSCTLFN_ARGS)
{
	struct sysctlnode node;
	struct bpf_write_result res;
	int val;

	bpf_write_test_result(&res);
	switch (rnode->sysctl_name[0]) {
	case 'c':
		val = res.count;
		break;
	case 'l':
		val = res.len;
		break;
	default:
		val = res.sum;
		break;
	}
	node = *rnode;
	node.sysctl_data = &val;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
bpf_write_tester_init(void)
{
	static const char *names[] = { "count", "len", "sum" };
	const struct sysctlnode *rnode;
	u_int i;
	int error;

	mutex_init(&setup_lock, MUTEX_DEFAULT, IPL_NONE);
	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "bpf_write_tester",
	    SYSCTL_DESCR("bpf write function test"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_STRING, "setup",
	    SYSCTL_DESCR("interface to give the test's link type"),
	    bpf_write_tester_setup, 0, NULL, IFNAMSIZ, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	for (i = 0; i < __arraycount(names); i++) {
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_INT, names[i],
		    SYSCTL_DESCR("what the write function got"),
		    bpf_write_tester_result, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error)
			goto fail;
	}
	return 0;

fail:
	sysctl_teardown(&clog);
	mutex_destroy(&setup_lock);
	return error;
}

/* The write function is in this module: not while its interface lives. */
static int
bpf_write_tester_fini(void)
{
	struct psref psref;
	struct ifnet *ifp;
	int bound;

	if (ifname[0] != '\0') {
		bound = curlwp_bind();
		ifp = if_get(ifname, &psref);
		if (ifp != NULL)
			if_put(ifp, &psref);
		curlwp_bindx(bound);
		if (ifp != NULL)
			return EBUSY;
	}
	sysctl_teardown(&clog);
	mutex_destroy(&setup_lock);
	return 0;
}

static int
bpf_write_tester_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return bpf_write_tester_init();
	case MODULE_CMD_FINI:
		return bpf_write_tester_fini();
	default:
		return ENOTTY;
	}
}
