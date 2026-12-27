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
 * Init calls (<linux/init.h>): registered by level and module name, run
 * per module by level, undone by module_exit.  This file is module
 * KBUILD_MODNAME (drm_linux_test); linux_initcall_fail_test.c is a
 * second module whose init fails.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/errno.h>
#include <linux/init.h>
#include <linux/module.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

char	initcall_log[16];	/* letters, in call order */
static unsigned initcall_n;

void	initcall_record(char);

extern struct module *const initcall_fail_module;
extern struct module *const initcall_other_file; /* linux_misc_test.c */

void
initcall_record(char c)
{

	if (initcall_n < sizeof(initcall_log) - 1)
		initcall_log[initcall_n++] = c;
	initcall_log[initcall_n] = '\0';
}

/* Registered in an order other than their levels.  */
static int t_module(void) { initcall_record('m'); return 0; }
static int t_core(void) { initcall_record('c'); return 0; }
static int t_subsys(void) { initcall_record('s'); return 0; }
static void t_exit(void) { initcall_record('x'); }

module_init(t_module);
core_initcall(t_core);
subsys_initcall(t_subsys);
module_exit(t_exit);

__link_set_decl(linux_initcalls, const struct linux_initcall);

/* The test library is one link set holding two "modules": pick one.  */
#define	RUN(name)							      \
	linux_initcalls_run(name,					      \
	    (const void *const *)__link_set_start(linux_initcalls),	      \
	    (const void *const *)__link_set_end(linux_initcalls))
#define	EXIT(name)							      \
	linux_exitcalls_run(name,					      \
	    (const void *const *)__link_set_start(linux_initcalls),	      \
	    (const void *const *)__link_set_end(linux_initcalls))

const char *
drm_linux_test_misc_initcalls(void)
{

	initcall_n = 0;
	initcall_log[0] = '\0';

	/* By level, then the exit call.  */
	CHECK(RUN(KBUILD_MODNAME) == 0);
	CHECK(strcmp(initcall_log, "csm") == 0);
	/* Running again does nothing: each runs once.  */
	CHECK(RUN(KBUILD_MODNAME) == 0);
	CHECK(strcmp(initcall_log, "csm") == 0);
	EXIT(KBUILD_MODNAME);
	CHECK(strcmp(initcall_log, "csmx") == 0);

	/*
	 * The other module: its core init succeeds, its module init
	 * fails; the error comes back positive and the failed unit's
	 * exit does not run.  Our entries are not touched.
	 */
	initcall_n = 0;
	initcall_log[0] = '\0';
	CHECK(RUN("drm_linux_test_fail") == EIO);
	CHECK(strcmp(initcall_log, "CF") == 0);

	/* A module knows itself from others.  */
	CHECK(THIS_MODULE != NULL);
	CHECK(initcall_fail_module != NULL);
	CHECK(initcall_fail_module != THIS_MODULE);
	/* ... and is the same in its other files.  */
	CHECK(initcall_other_file == THIS_MODULE);
	return NULL;
}
