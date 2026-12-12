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

#include "wtap_tests.h"

/*
 * The 802.11 stack on wtap(4) radios, in a rump kernel: the tests
 * themselves are kernel code (kernspace_wtap), since they look at the
 * state of vaps and wait on it.  Frames between the two radios are
 * sent below IP, with an Ethernet type no protocol takes.
 */
#define	WTAP(name, what)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", what);				\
	atf_tc_set_md_var(tc, "timeout", "180");			\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	int failed;							\
									\
	ATF_REQUIRE_EQ(rump_init(), 0);					\
	rump_schedule();						\
	failed = rumptest_net80211_##name();				\
	rump_unschedule();						\
	ATF_REQUIRE_EQ_MSG(failed, 0, "%d checks failed, see log",	\
	    failed);							\
}

WTAP(vap_clone, "vaps are created by name and by unit, destroyed, and "
    "destroyed with their radio")
WTAP(scan_down, "a vap that scans is brought down, destroyed, and "
    "loses its radio")
WTAP(assoc_open, "a station associates with an access point on a "
    "second radio and frames pass both ways")
WTAP(assoc_ccmp, "with CCMP keys as after a WPA2 handshake frames pass "
    "both ways; a repeated packet number and a wrong key are refused")
WTAP(assoc_tkip, "with TKIP keys as after a WPA handshake frames pass "
    "both ways; a repeated packet number and a wrong key are refused")
WTAP(assoc_wep, "with a WEP key frames pass both ways; a wrong key is "
    "refused")
WTAP(rawtx, "a raw frame written to the radiotap tap is sent with its "
    "parameters; what is not parameters and a frame is refused")
WTAP(regdomain, "the regulatory domain and channel list of a radio "
    "are set with its vaps down and refused while one runs")
WTAP(mgt_pending, "a vap and a radio are destroyed while a station "
    "waits for the answer to its authentication request")
WTAP(swbmiss, "the beacon miss timer runs under the com lock, is "
    "stopped when due and freed, and notices a silent access point")
WTAP(adhoc, "two stations form an IBSS and frames pass both ways")
WTAP(roam, "a station moves between two access points when the one "
    "it is with falls silent")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, vap_clone);
	ATF_TP_ADD_TC(tp, scan_down);
	ATF_TP_ADD_TC(tp, assoc_open);
	ATF_TP_ADD_TC(tp, assoc_ccmp);
	ATF_TP_ADD_TC(tp, assoc_tkip);
	ATF_TP_ADD_TC(tp, assoc_wep);
	ATF_TP_ADD_TC(tp, rawtx);
	ATF_TP_ADD_TC(tp, regdomain);
	ATF_TP_ADD_TC(tp, mgt_pending);
	ATF_TP_ADD_TC(tp, swbmiss);
	ATF_TP_ADD_TC(tp, adhoc);
	ATF_TP_ADD_TC(tp, roam);
	return atf_no_error();
}
