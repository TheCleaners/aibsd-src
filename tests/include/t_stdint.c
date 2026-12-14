/* $NetBSD: t_stdint.c,v 1.1 2010/07/17 19:26:27 jmmv Exp $ */

/*
 * Copyright (c) 2008, 2010 The NetBSD Foundation, Inc.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__COPYRIGHT("@(#) Copyright (c) 2008, 2010\
 The NetBSD Foundation, inc. All rights reserved.");
__RCSID("$NetBSD: t_stdint.c,v 1.1 2010/07/17 19:26:27 jmmv Exp $");

#include <inttypes.h>
#include <stdint.h>
#include <string.h>

#include <atf-c.h>

ATF_TC_WITHOUT_HEAD(int8);
ATF_TC_BODY(int8, tc)
{
	ATF_CHECK(INT8_MIN < UINT8_MAX);
}

ATF_TC_WITHOUT_HEAD(int16);
ATF_TC_BODY(int16, tc)
{
	ATF_CHECK(INT16_MIN < UINT16_MAX);
}

/*
 * NetBSD's int_fast8_t and int_fast16_t are int (and unsigned int), as
 * the system's libraries were built with them, whichever compiler
 * builds the program.
 */
ATF_TC_WITHOUT_HEAD(fast_types_abi);
ATF_TC_BODY(fast_types_abi, tc)
{
#if defined(__x86_64__) || defined(__i386__) || defined(__aarch64__) || \
    defined(__arm__) || defined(__riscv)
	ATF_CHECK(_Generic((int_fast8_t)0, int: 1, default: 0));
	ATF_CHECK(_Generic((int_fast16_t)0, int: 1, default: 0));
	ATF_CHECK(_Generic((uint_fast8_t)0, unsigned int: 1, default: 0));
	ATF_CHECK(_Generic((uint_fast16_t)0, unsigned int: 1, default: 0));
	ATF_CHECK_EQ(INT_FAST8_MAX, INT32_MAX);
	ATF_CHECK_EQ(INT_FAST16_MIN, INT32_MIN);
	ATF_CHECK_EQ(UINT_FAST16_MAX, UINT32_MAX);
	ATF_CHECK_STREQ(PRIdFAST8, "d");
	ATF_CHECK_STREQ(PRIuFAST16, "u");
	ATF_CHECK_STREQ(SCNxFAST8, "x");
#else
	atf_tc_skip("NetBSD's choice not recorded for this port");
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fast_types_abi);
	ATF_TP_ADD_TC(tp, int8);
	ATF_TP_ADD_TC(tp, int16);

	return atf_no_error();
}
