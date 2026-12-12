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

#ifndef _TESTS_NET_NET80211_KERNSPACE_KAT_H_
#define _TESTS_NET_NET80211_KERNSPACE_KAT_H_

/*
 * The 802.11i known-answer tests, run in the rump kernel (between
 * rump_schedule and rump_unschedule).  Each returns 0 when every test
 * vector passes; the kernel log has the details.
 */
int	rumptest_net80211_ccmp(void);
int	rumptest_net80211_tkip(void);
int	rumptest_net80211_wep(void);

/*
 * The known-answer tests of FreeBSD's dist/tests, run as their module
 * init functions do (init_crypto_*_test), but with the com, the vap and
 * the interface allocated: on the stack of the init functions they take
 * some 31 KB, twice a kernel stack, which a rump kernel's large stacks
 * hide and a kernel does not survive.  The dist files stay as they are;
 * each glue file includes one and expands this with its vector array and
 * its name.  runtest, tests and debug are the dist file's own.
 */
#define	KAT_RUN(fn, vectors, what)					\
static int								\
fn(void)								\
{									\
	struct ieee80211com *ic;					\
	struct ieee80211vap *vap;					\
	struct ifnet *ifp;						\
	int i, pass, total;						\
									\
	ic = kmem_zalloc(sizeof(*ic), KM_SLEEP);			\
	vap = kmem_zalloc(sizeof(*vap), KM_SLEEP);			\
	ifp = kmem_zalloc(sizeof(*ifp), KM_SLEEP);			\
	ieee80211_crypto_attach(ic);					\
	strlcpy(ifp->if_xname, "test_" what, sizeof(ifp->if_xname));	\
	vap->iv_ic = ic;						\
	vap->iv_ifp = ifp;						\
	if (debug)							\
		vap->iv_debug = IEEE80211_MSG_CRYPTO;			\
	ieee80211_crypto_vattach(vap);					\
	pass = total = 0;						\
	for (i = 0; i < (int)nitems(vectors); i++)			\
		if (tests & (1 << i)) {					\
			total++;					\
			pass += runtest(vap, &vectors[i]);		\
		}							\
	printf("%u of %u 802.11i " what " test vectors passed\n",	\
	    pass, total);						\
	ieee80211_crypto_vdetach(vap);					\
	ieee80211_crypto_detach(ic);					\
	kmem_free(ifp, sizeof(*ifp));					\
	kmem_free(vap, sizeof(*vap));					\
	kmem_free(ic, sizeof(*ic));					\
	return pass == total ? 0 : -1;					\
}

#endif /* _TESTS_NET_NET80211_KERNSPACE_KAT_H_ */
