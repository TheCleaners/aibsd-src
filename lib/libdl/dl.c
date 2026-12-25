/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * dlopen(3) and the functions that go with it are in libc.  On systems
 * where they are, or once were, in a library of their own, programs link
 * with -ldl, and many do that everywhere.  This library lets them: it
 * has nothing in it.
 */

typedef int libdl_is_empty;
