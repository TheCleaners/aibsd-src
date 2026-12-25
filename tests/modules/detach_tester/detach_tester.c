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
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/module.h>
#include <sys/systm.h>

#include <prop/proplib.h>

MODULE(MODULE_CLASS_MISC, detach_tester, NULL);

static int
detach_tester_detach(const char *name)
{
	deviter_t di;
	device_t d;
	int error;

	KERNEL_LOCK(1, NULL);
	for (d = deviter_first_acquire(&di, DEVITER_F_RW);
	     d != NULL;
	     device_release(d), d = deviter_next_acquire(&di)) {
		if (strcmp(device_xname(d), name) == 0)
			break;
	}
	/* This gives up the reference on d. */
	error = d == NULL ? ENXIO : config_detach_release(d, DETACH_FORCE);
	deviter_release(&di);
	KERNEL_UNLOCK_ONE(NULL);

	return error;
}

static int
detach_tester_modcmd(modcmd_t cmd, void *arg)
{
	const char *name;

	switch (cmd) {
	case MODULE_CMD_INIT:
		if (arg == NULL ||
		    !prop_dictionary_get_string(arg, "dev", &name))
			return EINVAL;
		return detach_tester_detach(name);
	case MODULE_CMD_FINI:
		return 0;
	default:
		return ENOTTY;
	}
}
