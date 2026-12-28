/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What a library compiled on Linux/x86_64 has from glibc's headers: only
 * types of the compiler, numbers, and references to names with a version.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;

#define	NULL	((void *)0)

/* A function of glibc, which is called l_name here. */
#define	L(type, name, args)						\
	extern type l_##name args;					\
	__asm__(".symver l_" #name "," #name "@GLIBC_2.2.5")
/* And a variable. */
#define	LV(type, name)							\
	extern type l_##name;						\
	__asm__(".symver l_" #name "," #name "@GLIBC_2.2.5")

/* What the compiler calls itself. */
__asm__(".symver memcpy,memcpy@GLIBC_2.2.5");
__asm__(".symver memset,memset@GLIBC_2.2.5");
__asm__(".symver __tls_get_addr,__tls_get_addr@GLIBC_2.2.5");

L(int *, __errno_location, (void));
#define	l_errno	(*l___errno_location())
