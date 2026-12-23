/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel side of t_modmap: what module_map, the VA modules are loaded
 * into, promises.
 *
 * 1. A stale access to module memory that has been freed (an unloaded
 *    module's) faults and maps nothing.  A window inside the VA that
 *    kernel_map reserves for the kernel image meets that entry when a
 *    fault is resolved against kernel_map; the entry has neither object
 *    nor amap, so the fault fails as it must.  This keeps it so.
 * 2. All of module_map lies within direct-call reach of kernel text, so
 *    no load depends on where in the map it lands.
 *
 * Writing a test number to kern.modmap_test.run runs that test; its
 * outcome, "ok" or what went wrong, is in kern.modmap_test.result.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>

#include "../h_tester_run.h"

static char result[512];

static int
stale_access(void)
{
	vaddr_t va;
	uint64_t word = 0;
	paddr_t pa;
	int error;

	va = uvm_km_alloc(module_map, PAGE_SIZE, 0, UVM_KMF_WIRED);
	if (va == 0) {
		strlcpy(result, "skip: no module_map memory", sizeof(result));
		return 0;
	}
	*(volatile uint64_t *)va = 0x5a5a5a5a5a5a5a5aULL;
	uvm_km_free(module_map, va, PAGE_SIZE, UVM_KMF_WIRED);

	error = kcopy((void *)va, &word, sizeof(word));
	const bool mapped = pmap_extract(pmap_kernel(), va, &pa);
	if (error == EFAULT && !mapped) {
		strlcpy(result, "ok", sizeof(result));
	} else {
		snprintf(result, sizeof(result),
		    "reading freed module memory at %#" PRIxVADDR
		    " returned %d (read %#" PRIx64 "), not EFAULT; "
		    "the address is %s afterwards", va, error, word,
		    mapped ? "mapped" : "not mapped");
		if (mapped) {
			/*
			 * Take a page the fault put in the kernel object
			 * away again before a module is loaded over it.
			 */
			uvm_km_pgremove(va, va + PAGE_SIZE);
		}
	}
	return 0;
}

static int
window_reach(void)
{
	vsize_t reach;

#if defined(__aarch64__)
	reach = 128UL * 1024 * 1024;		/* bl, b: +-128 MiB */
#elif defined(__riscv) && defined(_LP64)
	reach = 2UL * 1024 * 1024 * 1024;	/* auipc+jalr: +-2 GiB */
#elif defined(__x86_64__)
	reach = 2UL * 1024 * 1024 * 1024;	/* call rel32: +-2 GiB */
#else
	reach = 0;
#endif
	if (reach == 0) {
		strlcpy(result, "skip: no call reach known for this port",
		    sizeof(result));
		return 0;
	}

	/* Kernel text: a function in it, and the module window's ends. */
	const vaddr_t text = (vaddr_t)kcopy;
	const vaddr_t lo = vm_map_min(module_map);
	const vaddr_t hi = vm_map_max(module_map);
	const vsize_t far = MAX(text > lo ? text - lo : lo - text,
	    text > hi ? text - hi : hi - text);

	if (far < reach)
		strlcpy(result, "ok", sizeof(result));
	else
		snprintf(result, sizeof(result),
		    "module_map %#" PRIxVADDR "-%#" PRIxVADDR " reaches %#"
		    PRIxVSIZE " from kernel text at %#" PRIxVADDR
		    ", beyond the %#" PRIxVSIZE " a call reaches%s",
		    lo, hi, far, text, reach,
		    module_map == kernel_map ? " (it is kernel_map)" : "");
	return 0;
}

static int
run_test(int n)
{

	switch (n) {
	case 1:
		return stale_access();
	case 2:
		return window_reach();
	default:
		return EINVAL;
	}
}

static kmutex_t run_lock;

static int
sysctl_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int n = 0, error;

	node.sysctl_data = &n;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	error = run_test(n);
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static struct sysctllog *clog;

static int
modmap_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));
	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "modmap_test",
	    SYSCTL_DESCR("The VA modules are loaded into"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "run",
		    SYSCTL_DESCR("Run test number"),
		    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
		    SYSCTL_DESCR("Outcome of the last test"),
		    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error) {
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
	}
	return error;
}

MODULE(MODULE_CLASS_MISC, modmap_tester, NULL);

static int
modmap_tester_modcmd(modcmd_t cmd, void *arg __unused)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return modmap_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
