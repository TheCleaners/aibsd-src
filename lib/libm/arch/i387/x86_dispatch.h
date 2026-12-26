/*	$NetBSD$	*/

#ifndef _LIBM_X86_DISPATCH_H_
#define _LIBM_X86_DISPATCH_H_

/*
 * What libm's indirect-function resolvers on x86 (i386 and x86_64) test,
 * and the check that the dynamic linker binds pointers to indirect
 * functions correctly.  The resolvers run while the library is
 * relocated (or, in a static program, from the startup code): these use
 * no relocated data and call nothing but CPUID and XGETBV.
 */

#include <sys/cdefs.h>
#include <stdbool.h>

#ifdef __i386__
/* The 486 may lack CPUID: it has it when EFLAGS.ID can be toggled. */
static bool
cm_have_cpuid(void)
{
	unsigned a, b;

	__asm volatile(
	    "pushfl\n\t"
	    "pushfl\n\t"
	    "popl %0\n\t"
	    "movl %0, %1\n\t"
	    "xorl $0x200000, %0\n\t"
	    "pushl %0\n\t"
	    "popfl\n\t"
	    "pushfl\n\t"
	    "popl %0\n\t"
	    "popfl"
	    : "=&r"(a), "=&r"(b));
	return ((a ^ b) & 0x200000) != 0;
}
#endif

static void
cm_cpuid(unsigned leaf, unsigned sub, unsigned r[4])
{

	__asm volatile("cpuid"
	    : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3])
	    : "a"(leaf), "c"(sub));
}

/* Everything -march=x86-64-v3 may use, and the OS saving YMM state. */
static bool __unused
cm_have_v3(void)
{
	unsigned r[4], lo, hi, maxleaf;

#ifdef __i386__
	if (!cm_have_cpuid())
		return false;
#endif
	cm_cpuid(0, 0, r);
	maxleaf = r[0];
	if (maxleaf < 7)
		return false;

	cm_cpuid(1, 0, r);
	if ((r[2] & (1U << 12)) == 0 ||		/* FMA */
	    (r[2] & (1U << 22)) == 0 ||		/* MOVBE */
	    (r[2] & (1U << 27)) == 0 ||		/* OSXSAVE */
	    (r[2] & (1U << 28)) == 0 ||		/* AVX */
	    (r[2] & (1U << 29)) == 0)		/* F16C */
		return false;
	__asm volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
	if ((lo & 0x6) != 0x6)			/* XMM and YMM state */
		return false;

	cm_cpuid(7, 0, r);
	if ((r[1] & (1U << 3)) == 0 ||		/* BMI1 */
	    (r[1] & (1U << 5)) == 0 ||		/* AVX2 */
	    (r[1] & (1U << 8)) == 0)		/* BMI2 */
		return false;

	cm_cpuid(0x80000000, 0, r);
	if (r[0] < 0x80000001)
		return false;
	cm_cpuid(0x80000001, 0, r);
	if ((r[2] & (1U << 5)) == 0)		/* LZCNT */
		return false;
	return true;
}



/* Fused multiply-add (VEX-encoded, so the OS must save the YMM state). */
static bool __unused
cm_have_fma(void)
{
	unsigned r[4], lo, hi;

#ifdef __i386__
	if (!cm_have_cpuid())
		return false;
#endif
	cm_cpuid(0, 0, r);
	if (r[0] < 1)
		return false;
	cm_cpuid(1, 0, r);
	if ((r[2] & (1U << 12)) == 0 ||		/* FMA */
	    (r[2] & (1U << 27)) == 0 ||		/* OSXSAVE */
	    (r[2] & (1U << 28)) == 0)		/* AVX */
		return false;
	__asm volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
	return (lo & 0x6) == 0x6;		/* XMM and YMM state */
}

#ifdef __i386__
/* SSE2, and FXSR, which the kernel needs to save the XMM state. */
static bool __unused
cm_have_sse2(void)
{
	unsigned r[4];

	if (!cm_have_cpuid())
		return false;
	cm_cpuid(0, 0, r);
	if (r[0] < 1)
		return false;
	cm_cpuid(1, 0, r);
	return (r[3] & (1U << 26)) != 0 && (r[3] & (1U << 24)) != 0;
}
#endif

#if defined(__PIC__) && !defined(__PIE__) && !defined(CM_NO_RTLD_CHECK)
/* The shared library. */
/*
 * Programs may take these functions' addresses.  An ld.elf_so that
 * lacks __rtld_ifunc_symref hands them the resolvers instead, and the
 * results would be garbage: stop the program before it runs, as the
 * dynamic linker stops one that needs a symbol it cannot find.  The
 * reference is weak, since the static linker checks a library's
 * undefined symbols against the libraries in the link, and ld.elf_so
 * never is one.  Static programs bind their own IRELATIVE relocations
 * and need none of this.
 */
#include <unistd.h>

extern const int __rtld_ifunc_symref __attribute__((__weak__));

static void __attribute__((__constructor__, __used__))
cm_check_rtld(void)
{
	static const char msg[] = "libm.so: the dynamic linker "
	    "/libexec/ld.elf_so is too old for this libm (no "
	    "__rtld_ifunc_symref); install the matching ld.elf_so\n";

	if (&__rtld_ifunc_symref == NULL) {
		(void)write(STDERR_FILENO, msg, sizeof(msg) - 1);
		_exit(127);
	}
}
#endif

#endif /* _LIBM_X86_DISPATCH_H_ */
