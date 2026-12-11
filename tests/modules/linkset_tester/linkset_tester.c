/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel side of tests/modules/t_linkset: link sets in a module that is
 * linked without a linker script, so that the module loader has to give
 * it the bounds of its sets.  kern.linkset_test.result reads the
 * outcome ("ok" or what failed).
 *
 * Three sets:
 * - linkset_tester_own: only this module has it, with entries from two
 *   source files, read-only and writable ones;
 * - modules: the module has it (its own modinfo, as every module) and
 *   so does the kernel; the module must see its own, of one entry;
 * - evcnts: the module has none and gets the kernel's.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/evcnt.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

MODULE(MODULE_CLASS_MISC, linkset_tester, NULL);

static struct sysctllog *clog;
static char result[128] = "not run";

const int linkset_tester_a = 1;
int linkset_tester_b = 2;

__link_set_add_rodata(linkset_tester_own, linkset_tester_a);
__link_set_add_data(linkset_tester_own, linkset_tester_b);

__link_set_decl(linkset_tester_own, const int);
__link_set_decl(modules, modinfo_t);
__link_set_decl(evcnts, struct evcnt);

static void
linkset_tester_run(void)
{
	const int * const *ip;
	modinfo_t * const *mp;
	struct evcnt * const *ep;
	int n, nameless, sum;

	n = sum = 0;
	__link_set_foreach(ip, linkset_tester_own) {
		n++;
		sum += **ip;
	}
	if (n != 3 || sum != 1 + 2 + 4) {
		snprintf(result, sizeof(result),
		    "own set: %d entries, sum %d (want 3, 7)", n, sum);
		return;
	}

	n = 0;
	__link_set_foreach(mp, modules) {
		n++;
		if (strcmp((*mp)->mi_name, "linkset_tester") != 0) {
			snprintf(result, sizeof(result),
			    "modules set: entry of `%s'", (*mp)->mi_name);
			return;
		}
	}
	if (n != 1) {
		snprintf(result, sizeof(result),
		    "modules set: %d entries (want 1, the module's)", n);
		return;
	}

	/*
	 * The kernel's set: named event counters, and the one nameless
	 * placeholder subr_evcnt.c keeps in it so that it is never empty.
	 */
	n = nameless = 0;
	__link_set_foreach(ep, evcnts) {
		if ((*ep)->ev_name == NULL)
			nameless++;
		else
			n++;
	}
	if (n == 0 || nameless > 1) {
		snprintf(result, sizeof(result),
		    "evcnts set: %d named, %d nameless entries "
		    "(want the kernel's)", n, nameless);
		return;
	}

	strlcpy(result, "ok", sizeof(result));
}

static int
linkset_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		linkset_tester_run();
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "linkset_test", NULL,
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READONLY,
			    CTLTYPE_STRING, "result", NULL, NULL, 0, result,
			    sizeof(result), CTL_CREATE, CTL_EOL);
		if (error)
			sysctl_teardown(&clog);
		return error;
	case MODULE_CMD_FINI:
		sysctl_teardown(&clog);
		return 0;
	default:
		return ENOTTY;
	}
}
