/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Userland's 64-bit atomic operations on i386, part two: the resolver
 * that picks the compare-and-swap (atomic_cas_64_up.S), and the
 * helpers compilers call for 8-byte atomics when they target the 486
 * (__atomic_load_8 and the others the common sources do not give).
 * The common *_64_cas.c files build the rest on atomic_cas_64.
 */

#include "../../../atomic/atomic_op_namespace.h"

#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/ras.h>
#include <sys/syscall.h>

#include <machine/specialreg.h>

#include <errno.h>
#include <stdbool.h>

typedef uint64_t cas64_t(volatile uint64_t *, uint64_t, uint64_t);

cas64_t _atomic_cas_cx8;			/* atomic.S */
cas64_t _atomic_cas_64_up __attribute__((__visibility__("hidden")));
RAS_DECL(_atomic_cas_64_up);

cas64_t *_atomic_cas_64_select(void)
    __attribute__((__visibility__("hidden")));
cas64_t *_atomic_cas_64_choose(bool)
    __attribute__((__visibility__("hidden")));

#define	PSL_ID	0x00200000	/* EFLAGS.ID: settable iff CPUID works */

/*
 * Whether the processor has cmpxchg8b.  The resolver runs while the
 * library is being relocated: nothing here may need a relocation, the
 * thread's storage or errno, hence the instructions and the system
 * call done by hand.
 */
static bool
has_cx8(void)
{
	uint32_t flags, saved, eax, ebx, ecx, edx;

	/* Early 486s have no CPUID: they cannot toggle EFLAGS.ID. */
	__asm volatile(
	    "pushfl\n\t"
	    "popl	%0\n\t"
	    "movl	%0, %1\n\t"
	    "xorl	%2, %0\n\t"
	    "pushl	%0\n\t"
	    "popfl\n\t"
	    "pushfl\n\t"
	    "popl	%0\n\t"
	    "pushl	%1\n\t"
	    "popfl"
	    : "=&r" (flags), "=&r" (saved)
	    : "i" (PSL_ID)
	    : "cc");
	if (((flags ^ saved) & PSL_ID) == 0)
		return false;

	__asm volatile("cpuid"
	    : "=a" (eax), "=b" (ebx), "=c" (ecx), "=d" (edx)
	    : "0" (0));
	if (eax < 1)
		return false;
	__asm volatile("cpuid"
	    : "=a" (eax), "=b" (ebx), "=c" (ecx), "=d" (edx)
	    : "0" (1));
	return (edx & CPUID_CX8) != 0;
}

/*
 * rasctl(addr, len, RAS_INSTALL), without the libc stub (and errno):
 * 0 or the error number.
 */
static int
ras_install(void *addr, size_t len)
{
	uint32_t eax = SYS_rasctl;
	uint8_t failed;

	__asm volatile(
	    "pushl	%[op]\n\t"
	    "pushl	%[len]\n\t"
	    "pushl	%[addr]\n\t"
	    "pushl	$0\n\t"			/* the stub's return address */
	    "int	$0x80\n\t"
	    "setc	%[failed]\n\t"
	    "addl	$16, %%esp"
	    : "+a" (eax), [failed] "=q" (failed)
	    : [addr] "r" (addr), [len] "r" (len), [op] "i" (RAS_INSTALL)
	    : "ecx", "edx", "cc", "memory");
	return failed ? (int)eax : 0;
}

/*
 * The dynamic linker calls the resolver for each relocation that names
 * the function (the static startup code for each IRELATIVE one), not
 * once: it remembers its choice, and the sequence, registered the first
 * time, is found registered (EEXIST) by a call that races with that.
 */
static cas64_t *chosen;

cas64_t *
_atomic_cas_64_choose(bool cx8)
{
	int error;

	if (cx8)
		return _atomic_cas_cx8;
	/*
	 * A 486.  Without the restartable sequence the operation would
	 * not be atomic: stop rather than run on that.
	 */
	error = ras_install(RAS_ADDR(_atomic_cas_64_up),
	    RAS_SIZE(_atomic_cas_64_up));
	if (error != 0 && error != EEXIST)
		__builtin_trap();
	return _atomic_cas_64_up;
}

cas64_t *
_atomic_cas_64_select(void)
{

	if (chosen == NULL)
		chosen = _atomic_cas_64_choose(has_cx8());
	return chosen;
}

/*
 * The compilers' 8-byte helpers.  A load is a compare-and-swap that
 * stores what it finds (a 32-bit processor has no other 8-byte load
 * that every one of them can do at once), so it needs writable memory,
 * as GCC's libatomic needs on i386.  The memory model arguments are
 * met by the locked instruction, a full barrier (and on a 486, a
 * uniprocessor, by the sequence itself).
 */

uint64_t __atomic_load_8(const volatile void *, int);
void __atomic_store_8(volatile void *, uint64_t, int);
void _sync_lock_release_64(volatile void *);
/*
 * As GCC declares it (and as the common sources define the smaller
 * ones): the calls pass no `weak', but the arguments used come first.
 */
bool __atomic_compare_exchange_8(volatile void *, void *, uint64_t, bool,
    int, int);

uint64_t
__atomic_load_8(const volatile void *ptr, int memmodel __unused)
{

	return atomic_cas_64((volatile uint64_t *)(uintptr_t)ptr, 0, 0);
}

void
__atomic_store_8(volatile void *ptr, uint64_t val, int memmodel __unused)
{
	volatile uint64_t *p = ptr;
	uint64_t old, prev;

	for (old = *p; (prev = atomic_cas_64(p, old, val)) != old; old = prev)
		continue;
}

/* GCC calls this for an 8-byte __sync_lock_release(). */
void
_sync_lock_release_64(volatile void *ptr)
{

	__atomic_store_8(ptr, 0, __ATOMIC_RELEASE);
}
__strong_alias(__sync_lock_release_8,_sync_lock_release_64)

bool
__atomic_compare_exchange_8(volatile void *ptr, void *expected,
    uint64_t desired, bool weak __unused, int success __unused,
    int failure __unused)
{
	uint64_t * const ep = expected;
	const uint64_t old = *ep;
	const uint64_t prev = atomic_cas_64(ptr, old, desired);

	if (prev == old)
		return true;
	*ep = prev;
	return false;
}

/*
 * __atomic_fetch_nand_8 and the __atomic_<op>_fetch_8 forms, which
 * return the new value (GCC calls these; the others, with the
 * __sync_ names, are in the common sources).
 */
#define	ATOMIC_OP_8(name, newval)					\
uint64_t __atomic_##name##_8(volatile void *, uint64_t, int);		\
uint64_t								\
__atomic_##name##_8(volatile void *ptr, uint64_t v,			\
    int memmodel __unused)						\
{									\
	volatile uint64_t *p = ptr;					\
	uint64_t old, new, prev;					\
									\
	for (old = *p;; old = prev) {					\
		new = (newval);						\
		if ((prev = atomic_cas_64(p, old, new)) == old)		\
			return __ATOMIC_OP_RESULT;			\
	}								\
}

#define	__ATOMIC_OP_RESULT	old
ATOMIC_OP_8(fetch_nand, ~(old & v))
#undef	__ATOMIC_OP_RESULT
#define	__ATOMIC_OP_RESULT	new
ATOMIC_OP_8(add_fetch, old + v)
ATOMIC_OP_8(sub_fetch, old - v)
ATOMIC_OP_8(and_fetch, old & v)
ATOMIC_OP_8(or_fetch, old | v)
ATOMIC_OP_8(xor_fetch, old ^ v)
ATOMIC_OP_8(nand_fetch, ~(old & v))
#undef	__ATOMIC_OP_RESULT
