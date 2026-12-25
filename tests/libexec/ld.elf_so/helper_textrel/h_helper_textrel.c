/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A pointer in the constants: the dynamic linker must relocate it, in a
 * segment that is not writable.  Compiled as position-independent code,
 * C would put it elsewhere.
 */

#include <sys/cdefs.h>

int	textrel_get(void);

__dso_hidden int textrel_value = 42;

__asm(".section .rodata.textrel,\"a\"\n"
    "	.balign	8\n"
    "	.globl	textrel_pointer\n"
    "	.hidden	textrel_pointer\n"
    "textrel_pointer:\n"
    "	.dc.a	textrel_value\n"
    "	.previous");

extern int *const textrel_pointer __dso_hidden;

int
textrel_get(void)
{

	return *textrel_pointer;
}
