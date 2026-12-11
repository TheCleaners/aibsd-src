/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* A second source file's entry in the tester's own link set. */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>

const int linkset_tester_c = 4;

__link_set_add_rodata(linkset_tester_own, linkset_tester_c);
