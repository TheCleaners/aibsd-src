/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* A glibc to link libh_missing.so with: it has one function more. */

#define	STUB(name)							\
	__asm__(".globl s_" #name "\n\t"				\
		".type s_" #name ",@function\n"				\
		"s_" #name ":\n\tud2\n\t"				\
		".symver s_" #name "," #name "@GLIBC_2.2.5")

STUB(__errno_location);
STUB(no_such_function_of_glibc);
