/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The 802.11 ciphers against the 802.11i test vectors (IEEE 802.11i
 * Annex H; FreeBSD's net80211 regression tests), in a rump kernel.
 */

#include <sys/types.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "kat.h"

#define	KAT(name, what)							\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", what " against the 802.11i "	\
	    "test vectors");						\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	int error;							\
									\
	ATF_REQUIRE_EQ(rump_init(), 0);					\
	rump_schedule();						\
	error = rumptest_net80211_##name();				\
	rump_unschedule();						\
	ATF_REQUIRE_EQ_MSG(error, 0, "test vectors failed, see log");	\
}

KAT(ccmp, "AES-CCMP encapsulation and decapsulation")
KAT(tkip, "TKIP encapsulation, MIC and decapsulation")
KAT(wep, "WEP encapsulation and decapsulation")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, ccmp);
	ATF_TP_ADD_TC(tp, tkip);
	ATF_TP_ADD_TC(tp, wep);
	return atf_no_error();
}
