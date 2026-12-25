/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <stddef.h>
#include <stdint.h>

void	dokmemstat(int);
uint64_t kmemstat_cached(const char *, size_t, uint64_t);
