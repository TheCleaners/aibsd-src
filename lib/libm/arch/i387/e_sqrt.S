/*
 * Written by J.T. Conklin <jtc@NetBSD.org>.
 * Public domain.
 */

#include <machine/asm.h>

RCSID("$NetBSD: e_sqrt.S,v 1.6 2003/07/26 19:25:00 salo Exp $")

/*
 * The x87 rounds to the precision its control word selects, 64 bits
 * by default (__INITIAL_NPXCW__); rounding that again to a double is a
 * second rounding, which can be off by one ulp.  So the square root is
 * taken at 53 bits, where it is correctly rounded: its result is never
 * subnormal, the extended exponent range does not matter.
 */
ENTRY(__ieee754_sqrt)
#ifdef __i386__
	subl	$4,%esp
	fnstcw	(%esp)
	movzwl	(%esp),%eax
	andl	$0xfcff,%eax		/* precision control: */
	orl	$0x0200,%eax		/* 53 bits */
	movw	%ax,2(%esp)
	fldcw	2(%esp)
	fldl	8(%esp)
	fsqrt
	fldcw	(%esp)
	addl	$4,%esp
#else
	sqrtsd	%xmm0,%xmm0
#endif
	ret
