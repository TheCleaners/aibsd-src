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
 * libc's 64-bit compare-and-swap for the 486 (i386 only): a restartable
 * atomic sequence that stores with one x87 instruction
 * (common/lib/libc/arch/i386/atomic/atomic_cas_64_up.S).  libc uses it
 * only on processors without cmpxchg8b, so the test calls it itself,
 * linked statically (the function is hidden in libc), after
 * registering the sequence as libc's resolver would.
 */

#include <sys/types.h>
#include <sys/ras.h>
#include <sys/mman.h>

#include <atf-c.h>
#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

typedef uint64_t cas64_t(volatile uint64_t *, uint64_t, uint64_t);
extern cas64_t _atomic_cas_64_up;
RAS_DECL(_atomic_cas_64_up);
cas64_t *_atomic_cas_64_select(void);
cas64_t *_atomic_cas_64_choose(bool);

static void
install(void)
{

	ATF_REQUIRE_MSG(rasctl(RAS_ADDR(_atomic_cas_64_up),
		RAS_SIZE(_atomic_cas_64_up), RAS_INSTALL) == 0,
	    "rasctl: %s", strerror(errno));
}

/* The x87 stack's top: 0 when nothing is left on it. */
static unsigned
x87_top(void)
{
	uint16_t sw;

	__asm volatile("fnstsw %0" : "=m" (sw));
	return (sw >> 11) & 7;
}

ATF_TC(cas);
ATF_TC_HEAD(cas, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The 486 compare-and-swap: results, and the x87 stack balanced");
}
ATF_TC_BODY(cas, tc)
{
	volatile uint64_t v;
	uint64_t r;
	int i;

	install();
	ATF_REQUIRE_EQ(x87_top(), 0);
	for (i = 0; i < 20; i++) {
		v = UINT64_C(0x123456789abcdef0);
		/* Only the high half differs, then only the low half. */
		r = _atomic_cas_64_up(&v, UINT64_C(0x000000009abcdef0), 1);
		ATF_CHECK_EQ(r, UINT64_C(0x123456789abcdef0));
		r = _atomic_cas_64_up(&v, UINT64_C(0x1234567800000000), 1);
		ATF_CHECK_EQ(r, UINT64_C(0x123456789abcdef0));
		ATF_CHECK_EQ(v, UINT64_C(0x123456789abcdef0));
		/* A match stores all 64 bits, exactly. */
		r = _atomic_cas_64_up(&v, UINT64_C(0x123456789abcdef0),
		    UINT64_C(0xfedcba9876543211));
		ATF_CHECK_EQ(r, UINT64_C(0x123456789abcdef0));
		ATF_CHECK_EQ(v, UINT64_C(0xfedcba9876543211));
		r = _atomic_cas_64_up(&v, UINT64_C(0xfedcba9876543211),
		    UINT64_MAX);
		ATF_CHECK_EQ(v, UINT64_MAX);
	}
	ATF_CHECK_EQ(x87_top(), 0);
}

/*
 * Interrupted at its store: the counter's page is made read-only before
 * each call, so the sequence's one store faults.  The handler makes the
 * page writable and changes the counter itself.  The kernel must
 * restart the sequence from its start, which then finds the change and
 * fails, and the caller tries again; resumed at the store, it would
 * write over the handler's change.
 */
#define	STEP		UINT64_C(0x0000000180000001)
#define	START		UINT64_C(0x00000000ffff0000)
#define	ROUNDS		1000

static volatile uint64_t *counter;
static size_t pagesize;
static volatile int nfault;

static void
fault(int sig)
{

	ATF_REQUIRE_EQ(mprotect(__UNVOLATILE(counter), pagesize,
		PROT_READ | PROT_WRITE), 0);
	*counter += STEP;
	nfault++;
}

ATF_TC(restart);
ATF_TC_HEAD(restart, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The 486 compare-and-swap restarts when interrupted at its store");
}
ATF_TC_BODY(restart, tc)
{
	struct sigaction sa = { .sa_handler = fault };
	uint64_t old, prev, n = 0;
	void *page;
	int i;

	install();
	pagesize = (size_t)sysconf(_SC_PAGESIZE);
	page = mmap(NULL, pagesize, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE(page != MAP_FAILED);
	counter = page;
	*counter = START;
	ATF_REQUIRE_EQ(sigaction(SIGSEGV, &sa, NULL), 0);

	for (i = 0; i < ROUNDS; i++) {
		ATF_REQUIRE_EQ(mprotect(page, pagesize, PROT_READ), 0);
		for (old = *counter;
		     (prev = _atomic_cas_64_up(counter, old, old + STEP)) != old;
		     old = prev)
			continue;
		n++;
	}

	ATF_CHECK_EQ(nfault, ROUNDS);
	ATF_CHECK_EQ_MSG(*counter, START + (n + (uint64_t)nfault) * STEP,
	    "counter %#" PRIx64 ", expected %#" PRIx64, *counter,
	    START + (n + (uint64_t)nfault) * STEP);
	ATF_CHECK_EQ(x87_top(), 0);
}

ATF_TC(resolver);
ATF_TC_HEAD(resolver, tc)
{
	atf_tc_set_md_var(tc, "descr", "The resolver, called once per "
	    "relocation, chooses the same function each time; on a 486 the "
	    "second registration of the sequence is not an error");
}
ATF_TC_BODY(resolver, tc)
{
	volatile uint64_t v = 1;
	cas64_t *f;
	int i;

	f = _atomic_cas_64_select();
	for (i = 0; i < 3; i++)
		ATF_CHECK(_atomic_cas_64_select() == f);
	/* The 486 choice, whatever this processor is. */
	for (i = 0; i < 3; i++)
		ATF_CHECK(_atomic_cas_64_choose(false) == _atomic_cas_64_up);
	ATF_CHECK_EQ(rasctl(RAS_ADDR(_atomic_cas_64_up),
		RAS_SIZE(_atomic_cas_64_up), RAS_INSTALL), -1);
	ATF_CHECK_EQ(errno, EEXIST);
	ATF_CHECK_EQ(_atomic_cas_64_up(&v, 1, 2), 1);
	ATF_CHECK_EQ(v, 2);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, cas);
	ATF_TP_ADD_TC(tp, resolver);
	ATF_TP_ADD_TC(tp, restart);
	return atf_no_error();
}
