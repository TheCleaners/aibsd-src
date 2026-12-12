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

#ifndef _TESTS_NET_NET80211_KERNSPACE_WTAP_TESTS_H_
#define _TESTS_NET_NET80211_KERNSPACE_WTAP_TESTS_H_

/*
 * Tests of the 802.11 stack on wtap(4) radios, run in the rump kernel
 * (between rump_schedule and rump_unschedule).  Each returns the number
 * of checks that failed; the kernel log names them.
 */
extern uint32_t rumptest_net80211_debug;
extern void *(*net80211_test_udata)(const void *, size_t);

int	rumptest_net80211_vap_clone(void);
int	rumptest_net80211_scan_down(void);
int	rumptest_net80211_assoc_open(void);
int	rumptest_net80211_assoc_ccmp(void);
int	rumptest_net80211_assoc_tkip(void);
int	rumptest_net80211_assoc_wep(void);
int	rumptest_net80211_rawtx(void);
int	rumptest_net80211_regdomain(void);
int	rumptest_net80211_mgt_pending(void);
int	rumptest_net80211_swbmiss(void);
int	rumptest_net80211_adhoc(void);
int	rumptest_net80211_roam(void);

#endif /* _TESTS_NET_NET80211_KERNSPACE_WTAP_TESTS_H_ */
