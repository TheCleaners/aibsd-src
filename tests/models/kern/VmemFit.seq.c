/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Where in a free segment an allocation with restrictions goes
 * (vmem_fit in sys/kern/subr_vmem.c, copied here), for every segment,
 * size, alignment, phase, boundary not to cross and range a caller of
 * vmem_xalloc() may give, with addresses of 16 bits.  All of the
 * arithmetic is modulo the size of the address space, so 16 bits have
 * every case that 64 have, the segments at its two ends included.
 *
 * If a place is found, it
 *   in_segment	begins in the segment;
 *   above_min	is not below minaddr;
 *   within_end	ends in the segment and not above maxaddr;
 *   aligned	is at the phase asked for from a multiple of the alignment;
 *   no_cross	does not cross a multiple of nocross.
 * If none is found,
 *   complete	there is none.
 *
 * Each property has a variant that breaks it:
 * Variant NO_BARRIER breaks: in_segment
 *	an address that the rounding took past the end of the address
 *	space, and so to a small one below the segment, is moved up by
 *	one alignment instead of being refused.
 * Variant NO_MIN breaks: above_min
 *	the rounding starts from the segment, not from minaddr.
 * Variant NO_END breaks: within_end
 *	the size is not compared with what is left after the rounding.
 * Variant NO_PHASE breaks: aligned
 *	the phase is not added after the rounding.
 * Variant NO_CROSS breaks: no_cross
 *	an address whose allocation would cross is left as it is.
 * Variant NO_PHASE_SUB breaks: complete
 *	the phase is not taken off before the rounding.
 */

typedef unsigned short addr_t;

addr_t	nondet_addr(void);

/* As in subr_vmem.c, but for integers narrower than an int. */
#define	ALIGNUP(addr, align)						      \
	((addr_t)-(addr_t)((addr_t)-(addr_t)(addr) & (addr_t)-(addr_t)(align)))
#define	CROSS_P(a, b, boundary)						      \
	((addr_t)(((a) ^ (b)) & (addr_t)-(addr_t)(boundary)) != 0)

static int
fit(addr_t bt_start, addr_t bt_end, addr_t size, addr_t align, addr_t phase,
    addr_t nocross, addr_t minaddr, addr_t maxaddr, addr_t *addrp)
{
	addr_t start, end, from;

	start = bt_start;
#ifndef NO_MIN
	if (start < minaddr)
		start = minaddr;
#endif
	end = bt_end;
	if (end > maxaddr)
		end = maxaddr;
	if (start > end)
		return 1;

	from = start;
#if defined(NO_PHASE)
	start = ALIGNUP(start - phase, align);
#elif defined(NO_PHASE_SUB)
	start = ALIGNUP(start, align) + phase;
#else
	start = ALIGNUP(start - phase, align) + phase;
#endif
#ifdef NO_BARRIER
	if (start < bt_start)
		start += align;
#else
	if (start < from)
		return 1;
#endif
#ifndef NO_CROSS
	if (CROSS_P(start, (addr_t)(start + size - 1), nocross)) {
		from = start;
		start = ALIGNUP(start - phase, nocross) + phase;
#ifndef NO_BARRIER
		if (start < from)
			return 1;
#endif
	}
#endif
#ifdef NO_END
	if (start <= end) {
#else
	if (start <= end && (addr_t)(end - start) >= (addr_t)(size - 1)) {
#endif
		*addrp = start;
		return 0;
	}
	return 1;
}

int
main(void)
{
	addr_t bt_start = nondet_addr(), bt_end = nondet_addr();
	addr_t size = nondet_addr(), align = nondet_addr();
	addr_t phase = nondet_addr(), nocross = nondet_addr();
	addr_t minaddr = nondet_addr(), maxaddr = nondet_addr();
	addr_t start = 0, end, x = nondet_addr(), xend;

	/* A segment, and a size it is large enough for. */
	__CPROVER_assume(bt_start <= bt_end);
	__CPROVER_assume(size > 0);
	__CPROVER_assume((addr_t)(bt_end - bt_start) >= (addr_t)(size - 1));

	/* What vmem_xalloc() asserts of its arguments. */
	__CPROVER_assume(align > 0 && (align & (align - 1)) == 0);
	__CPROVER_assume(phase < align);
	__CPROVER_assume((nocross & (nocross - 1)) == 0);
	__CPROVER_assume(nocross == 0 || (nocross >= size && align < nocross));
	__CPROVER_assume(!CROSS_P(phase, (addr_t)(phase + size - 1), nocross));
	__CPROVER_assume(minaddr <= maxaddr);

	xend = x + size - 1;
	if (fit(bt_start, bt_end, size, align, phase, nocross,
	    minaddr, maxaddr, &start) == 0) {
		end = start + size - 1;
		__CPROVER_assert(start >= bt_start, "in_segment");
		__CPROVER_assert(start >= minaddr, "above_min");
		__CPROVER_assert(end >= start && end <= bt_end &&
		    end <= maxaddr, "within_end");
		__CPROVER_assert((start & (align - 1)) == phase, "aligned");
		__CPROVER_assert(!CROSS_P(start, end, nocross), "no_cross");
	} else {
		__CPROVER_assert(!(x >= bt_start && x >= minaddr &&
		    xend >= x && xend <= bt_end && xend <= maxaddr &&
		    (x & (align - 1)) == phase &&
		    !CROSS_P(x, xend, nocross)), "complete");
	}
	return 0;
}
