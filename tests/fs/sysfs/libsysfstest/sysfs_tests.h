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
 * The tests of sysfs.  Each runs inside the rump kernel, and returns
 * NULL or what went wrong.
 */
#define	SYSFS_TESTS(X)							      \
	X(sysfs_test_files, "text, bytes, modes, and that nothing is written") \
	X(sysfs_test_tree, "names, links and listings")			      \
	X(sysfs_test_removed, "open files of removed nodes")		      \
	X(sysfs_test_prune, "removing all that somebody else added")	      \
	X(sysfs_test_race, "no function runs once its node is removed")	      \
	X(sysfs_test_race_broken, "the race test catches a removal that does " \
	    "not wait")

#define	SYSFS_TEST_DECL(_name, _descr)	const char *_name(void);

#ifdef _KERNEL
SYSFS_TESTS(SYSFS_TEST_DECL)
#else
#define	SYSFS_TEST_RUMPDECL(_name, _descr) const char *rumpns_##_name(void);
SYSFS_TESTS(SYSFS_TEST_RUMPDECL)
#endif
