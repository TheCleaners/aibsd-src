/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <string.h>
#include <strings.h>

#undef bcopy

void
bcopy(const void *src, void *dst, size_t n)
{

	memmove(dst, src, n);
}
