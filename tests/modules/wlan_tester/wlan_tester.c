/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The 802.11 stack's kernel-side tests (tests/net/net80211/kernspace*)
 * on a kernel proper: with its locks, its soft interrupts and its
 * callouts, which a rump kernel does not have.  A test runs in the
 * thread that writes its name to kern.wlan_tester.run, with the sysctl
 * tree unlocked for as long: the stack creates and destroys sysctl
 * nodes of its own for every vap.
 *
 * The tests hand requests to the interface ioctl as a process does,
 * and the stack fetches what a request points to with copyin(9).  In a
 * rump kernel that is the test's own memory; here it has to be memory
 * of the calling process, so each such block is copied to a few pages
 * mapped into that process for the length of the test.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

#include <uvm/uvm_extern.h>

#include <net80211/ieee80211_var.h>

#include "kat.h"
#include "wtap_tests.h"

MODULE(MODULE_CLASS_MISC, wlan_tester, NULL);

#define	UDATA_SIZE	(4 * PAGE_SIZE)

static const struct {
	const char	*name;
	int		(*fn)(void);
} tests[] = {
	{ "ccmp",	rumptest_net80211_ccmp },
	{ "tkip",	rumptest_net80211_tkip },
	{ "wep",	rumptest_net80211_wep },
	{ "vap_clone",	rumptest_net80211_vap_clone },
	{ "scan_down",	rumptest_net80211_scan_down },
	{ "assoc_open",	rumptest_net80211_assoc_open },
	{ "assoc_ccmp",	rumptest_net80211_assoc_ccmp },
	{ "assoc_tkip",	rumptest_net80211_assoc_tkip },
	{ "assoc_wep",	rumptest_net80211_assoc_wep },
	{ "rawtx",	rumptest_net80211_rawtx },
	{ "regdomain",	rumptest_net80211_regdomain },
	{ "mgt_pending", rumptest_net80211_mgt_pending },
	{ "swbmiss",	rumptest_net80211_swbmiss },
	{ "adhoc",	rumptest_net80211_adhoc },
	{ "roam",	rumptest_net80211_roam },
};

static char result[160];
static struct sysctllog *clog;
static kmutex_t run_lock;
static void *udata_va;		/* in the process that runs the test */
static int udata_error;
static bool dying;

/* Put a block where copyin(9) finds it; NULL (a fault) if that fails. */
static void *
udata(const void *p, size_t len)
{

	KASSERT(mutex_owned(&run_lock));
	if (len > UDATA_SIZE || udata_va == NULL) {
		udata_error = E2BIG;
		return NULL;
	}
	udata_error = copyout(p, udata_va, len);
	return udata_error != 0 ? NULL : udata_va;
}

static int
wlan_tester_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node;
	struct proc *p = l->l_proc;
	char tname[32];
	void *va = NULL;
	size_t i;
	int error, fails;

	tname[0] = '\0';
	node = *rnode;
	node.sysctl_data = tname;
	node.sysctl_size = sizeof(tname);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;

	for (i = 0; i < __arraycount(tests); i++) {
		if (strcmp(tname, tests[i].name) == 0)
			break;
	}
	if (i == __arraycount(tests))
		return ENOENT;

	mutex_enter(&run_lock);
	if (dying) {
		mutex_exit(&run_lock);
		return ENXIO;
	}
	if (ieee80211_abi.ia_com != sizeof(struct ieee80211com) ||
	    ieee80211_abi.ia_vap != sizeof(struct ieee80211vap) ||
	    ieee80211_abi.ia_node != sizeof(struct ieee80211_node)) {
		strlcpy(result, "the kernel's 802.11 stack was configured "
		    "with other options than this module", sizeof(result));
		mutex_exit(&run_lock);
		return ENOEXEC;
	}
	error = uvm_mmap_anon(p, &va, UDATA_SIZE);
	if (error != 0) {
		snprintf(result, sizeof(result), "no user memory: error %d",
		    error);
		mutex_exit(&run_lock);
		return error;
	}
	udata_va = va;
	udata_error = 0;
	net80211_test_udata = udata;

	sysctl_unlock();
	fails = (*tests[i].fn)();
	sysctl_relock();

	net80211_test_udata = NULL;
	udata_va = NULL;
	uvm_unmap(&p->p_vmspace->vm_map, (vaddr_t)va,
	    (vaddr_t)va + UDATA_SIZE);
	if (udata_error != 0)
		snprintf(result, sizeof(result),
		    "%s: request data not copied out: error %d", tname,
		    udata_error);
	else if (fails != 0)
		snprintf(result, sizeof(result),
		    "%s: %d checks failed (see the kernel messages)", tname,
		    fails);
	else
		strlcpy(result, "passed", sizeof(result));
	mutex_exit(&run_lock);

	return (fails != 0 || udata_error != 0) ? EIO : 0;
}

static int
wlan_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));

	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "wlan_tester",
	    SYSCTL_DESCR("802.11 stack tests"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_STRING, "run",
	    SYSCTL_DESCR("name of the test to run"),
	    wlan_tester_run, 0, NULL, 32, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "result",
	    SYSCTL_DESCR("outcome of the last test"),
	    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "debug",
	    SYSCTL_DESCR("debug flags of the vaps the tests create"),
	    NULL, 0, &rumptest_net80211_debug, 0, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	return 0;
fail:
	sysctl_teardown(&clog);
	mutex_destroy(&run_lock);
	return error;
}

static int
wlan_tester_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return wlan_tester_init();
	case MODULE_CMD_FINI:
		/* A test runs without the sysctl tree's lock. */
		if (!mutex_tryenter(&run_lock))
			return EBUSY;
		dying = true;
		mutex_exit(&run_lock);
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
