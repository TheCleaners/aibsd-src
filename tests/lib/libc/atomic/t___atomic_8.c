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
 * The compilers' 8-byte atomic builtins.  Where the processor has no
 * 8-byte atomic instruction the compiler targets (i386, for the 486),
 * they are calls to libc's __atomic_*_8 helpers.
 */

#include <atf-c.h>
#include <stdbool.h>
#include <stdint.h>

static volatile uint64_t v;

#define	A	UINT64_C(0x123456789abcdef0)
#define	B	UINT64_C(0x0f0f0f0ff0f0f0f0)

ATF_TC(load_store);
ATF_TC_HEAD(load_store, tc)
{
	atf_tc_set_md_var(tc, "descr", "__atomic_load_n, __atomic_store_n, "
	    "__atomic_exchange_n on 64 bits");
}
ATF_TC_BODY(load_store, tc)
{

	__atomic_store_n(&v, A, __ATOMIC_SEQ_CST);
	ATF_CHECK_EQ(__atomic_load_n(&v, __ATOMIC_SEQ_CST), A);
	ATF_CHECK_EQ(__atomic_exchange_n(&v, B, __ATOMIC_SEQ_CST), A);
	ATF_CHECK_EQ(__atomic_load_n(&v, __ATOMIC_ACQUIRE), B);
}

ATF_TC(compare_exchange);
ATF_TC_HEAD(compare_exchange, tc)
{
	atf_tc_set_md_var(tc, "descr", "__atomic_compare_exchange_n on 64 bits");
}
ATF_TC_BODY(compare_exchange, tc)
{
	uint64_t expected;

	v = A;
	expected = B;
	ATF_CHECK(!__atomic_compare_exchange_n(&v, &expected, 1, false,
		__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	ATF_CHECK_EQ(expected, A);
	ATF_CHECK_EQ(v, A);
	ATF_CHECK(__atomic_compare_exchange_n(&v, &expected, B, true,
		__ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
	ATF_CHECK_EQ(v, B);
}

#define	OP(fetch_op, op_fetch, expr)					\
	v = A;								\
	ATF_CHECK_EQ(fetch_op(&v, B, __ATOMIC_SEQ_CST), A);		\
	ATF_CHECK_EQ(v, (uint64_t)(expr));				\
	v = A;								\
	ATF_CHECK_EQ(op_fetch(&v, B, __ATOMIC_SEQ_CST), (uint64_t)(expr));\
	ATF_CHECK_EQ(v, (uint64_t)(expr))

ATF_TC(arith);
ATF_TC_HEAD(arith, tc)
{
	atf_tc_set_md_var(tc, "descr", "__atomic_fetch_<op> and "
	    "__atomic_<op>_fetch on 64 bits");
}
ATF_TC_BODY(arith, tc)
{

	OP(__atomic_fetch_add, __atomic_add_fetch, A + B);
	OP(__atomic_fetch_sub, __atomic_sub_fetch, A - B);
	OP(__atomic_fetch_and, __atomic_and_fetch, A & B);
	OP(__atomic_fetch_or, __atomic_or_fetch, A | B);
	OP(__atomic_fetch_xor, __atomic_xor_fetch, A ^ B);
	OP(__atomic_fetch_nand, __atomic_nand_fetch, ~(A & B));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, load_store);
	ATF_TP_ADD_TC(tp, compare_exchange);
	ATF_TP_ADD_TC(tp, arith);
	return atf_no_error();
}
