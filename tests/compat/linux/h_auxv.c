/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The auxiliary vector of Linux programs.  The last argument is the path
 * that execve(2) was given: of this program, or of a script that names it
 * as its interpreter.  Exits with the line of the first check that fails,
 * modulo 256.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>

/* From the System V ABI and Linux's getauxval(3). */
#define	AT_NULL		0
#define	AT_PHDR		3
#define	AT_PHENT	4
#define	AT_PHNUM	5
#define	AT_PAGESZ	6
#define	AT_ENTRY	9
#define	AT_PLATFORM	15
#define	AT_HWCAP	16
#define	AT_RANDOM	25
#define	AT_EXECFN	31
#define	NAUX		32

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__ % 256 == 0 ? 255 : __LINE__ % 256);	\
} while (0)

void	_start(void);
void	start(unsigned long *) __used;

/* The kernel leaves argc where the stack pointer points. */
__asm(".globl _start; _start: movq %rsp,%rdi; andq $-16,%rsp; call start");

static int
same(const char *a, const char *b)
{

	while (*a != '\0' && *a == *b)
		a++, b++;
	return *a == *b;
}

void
start(unsigned long *sp)
{
	unsigned long aux[NAUX] = { 0 }, argc = sp[0], *v;
	const char **argv = (const char **)&sp[1];
	const unsigned char *r;
	int i, seen[NAUX] = { 0 }, sum;

	CHECK(argc >= 2);
	for (v = &sp[1 + argc + 1]; *v != 0; v++)
		continue;
	for (v++; v[0] != AT_NULL; v += 2) {
		if (v[0] >= NAUX)
			continue;
		CHECK(!seen[v[0]]);
		seen[v[0]] = 1;
		aux[v[0]] = v[1];
	}

	CHECK(aux[AT_PAGESZ] == 4096);
	CHECK(aux[AT_ENTRY] == (unsigned long)&_start);
	CHECK(aux[AT_PHDR] != 0);
	CHECK(aux[AT_PHENT] == 56);
	CHECK(aux[AT_PHNUM] != 0);
	CHECK(aux[AT_PLATFORM] != 0);
	CHECK(same((const char *)aux[AT_PLATFORM], "x86_64"));

	/* EDX of CPUID 1: every amd64 processor has an FPU and SSE2. */
	CHECK((aux[AT_HWCAP] & (1UL << 0)) != 0);
	CHECK((aux[AT_HWCAP] & (1UL << 26)) != 0);

	CHECK(aux[AT_RANDOM] != 0);
	r = (const unsigned char *)aux[AT_RANDOM];
	for (sum = i = 0; i < 16; i++)
		sum += r[i];
	CHECK(sum != 0);

	CHECK(aux[AT_EXECFN] != 0);
	CHECK(same((const char *)aux[AT_EXECFN], argv[argc - 1]));

	/* What the vector points to lies behind it, each in its own place. */
	CHECK(aux[AT_RANDOM] >= (unsigned long)&v[2]);
	CHECK(aux[AT_EXECFN] >= aux[AT_RANDOM] + 16);
	CHECK(aux[AT_EXECFN] + strlen(argv[argc - 1]) <
	    (unsigned long)argv[0]);
	exit(0);
}
