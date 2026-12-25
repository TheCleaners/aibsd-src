/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The functions the compilers call for atomic objects that they do not
 * handle inline are in libc.  Where GCC's own library has them, programs
 * link with -latomic, and many do that everywhere.  This library lets
 * them: it has nothing in it.
 */

typedef int libatomic_is_empty;
