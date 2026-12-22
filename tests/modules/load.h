/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _TESTS_MODULES_LOAD_H_
#define	_TESTS_MODULES_LOAD_H_

#include <sys/module.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

/*
 * Loads the module of a test, unless it is loaded.  Where the kernel
 * takes no modules (securelevel, no MODULAR) the test is skipped; a
 * module that is refused for another reason is a failure, or its tests
 * would never run and nobody would notice.
 */
static inline void
load_tester(const char *path)
{
	modctl_load_t params = {
		.ml_filename = path,
		.ml_flags = MODCTL_NO_PROP,
	};

	if (modctl(MODCTL_LOAD, &params) == 0 || errno == EEXIST)
		return;
	if (errno == EPERM || errno == ENOSYS)
		atf_tc_skip("loading %s: %s", path, strerror(errno));
	atf_tc_fail("loading %s: %s", path, strerror(errno));
}

#endif /* _TESTS_MODULES_LOAD_H_ */
