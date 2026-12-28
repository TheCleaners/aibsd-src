/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* Has a reference to a function of glibc that isn't there. */

#include "h_linux.h"

L(int, no_such_function_of_glibc, (int));

int
call_missing(int x)
{

	return l_no_such_function_of_glibc(x);
}

int
get_errno(void)
{

	return l_errno;
}
