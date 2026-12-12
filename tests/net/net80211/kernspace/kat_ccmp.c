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
 * FreeBSD's CCMP test vectors (tools/regression/net80211/ccmp).
 *
 * They are IEEE 802.11i's (2004).  Four of them (mpdu 3, 4, 5, 8) are
 * QoS data frames with the Order bit set, which 802.11i left in the
 * CCM additional authenticated data; since 802.11n it is masked there
 * (it announces an HT Control field), and the stack follows the
 * current standard.  For those four the expected frames are recomputed
 * under the current rule by ccmp-80211n.py (ccmp_80211n.h); it checks
 * that the 802.11i rule reproduces every original frame first.
 */

#include <sys/kmem.h>
#include "ccmp/test_ccmp.c"

#include "ccmp_80211n.h"
#include "kat.h"

static const struct {
	const char	*name;
	const u_int8_t	*encrypted;
	size_t		len;
} ccmp_80211n[] = {
	{ "CCMP test mpdu 3", test3_encrypted_80211n,
	    sizeof(test3_encrypted_80211n) },
	{ "CCMP test mpdu 4", test4_encrypted_80211n,
	    sizeof(test4_encrypted_80211n) },
	{ "CCMP test mpdu 5", test5_encrypted_80211n,
	    sizeof(test5_encrypted_80211n) },
	{ "CCMP test mpdu 8", test8_encrypted_80211n,
	    sizeof(test8_encrypted_80211n) },
};

KAT_RUN(kat_run_ccmp, ccmptests, "CCMP")

int
rumptest_net80211_ccmp(void)
{
	size_t i, j;

	for (i = 0; i < nitems(ccmptests); i++)
		for (j = 0; j < nitems(ccmp_80211n); j++)
			if (strcmp(ccmptests[i].name, ccmp_80211n[j].name) == 0) {
				KASSERT(ccmptests[i].encrypted_len ==
				    ccmp_80211n[j].len);
				ccmptests[i].encrypted = ccmp_80211n[j].encrypted;
			}
	return kat_run_ccmp();
}
