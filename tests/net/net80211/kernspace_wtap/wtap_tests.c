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
 * The 802.11 stack on wtap(4) radios, in one kernel: vaps as clones,
 * a vap taken down and away while it scans, a radio that goes with its
 * vaps, and an access point and a station on two radios that associate
 * and pass frames.
 *
 * There is one network stack, so IP between two local interfaces never
 * crosses the radio: the frames checked are Ethernet frames of an
 * unknown type, counted where they are sent and where they arrive.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/kernel.h>
#include <sys/mbuf.h>
#include <sys/proc.h>
#include <sys/socket.h>
#include <sys/socketvar.h>
#include <sys/sockio.h>

#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/if_media.h>

#include <netinet/in.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>

#include <net80211/ieee80211_var.h>
#include <net80211/ieee80211_ioctl.h>

#include <dev/wtap/if_wtapvar.h>

#include "wtap_tests.h"

#define	ETHERTYPE_TEST	0x88b5		/* IEEE 802 local experimental 1 */
#define	NFRAMES		20

static int fails;

/* The stack's debug messages (IEEE80211_MSG_*) for the vaps of a test. */
uint32_t rumptest_net80211_debug;

/*
 * Where the data of a request lies: in the kernel's own memory in a
 * rump kernel; whoever runs the tests elsewhere sets the function that
 * puts a block where copyin(9) finds it.
 */
void *(*net80211_test_udata)(const void *, size_t);

static void *
udata(void *p, size_t len)
{

	if (net80211_test_udata != NULL && p != NULL)
		return (*net80211_test_udata)(p, len);
	return p;
}

#define	CHECK(c) do {							\
	if (!(c)) {							\
		(printf)("net80211 test: %s:%d: %s\n", __func__,	\
		    __LINE__, #c);					\
		fails++;						\
	}								\
} while (0)

static int vdestroy(const char *);

/*
 * No IPv6 of its own on a test interface.  On a booted kernel an
 * interface that comes up takes a link-local address and sends
 * duplicate address detection and multicast listener reports: frames
 * the exact counts of passframes_dst() would see.  (A rump kernel
 * does not.)  As "ndp -i <if> -auto_linklocal" does; nothing to do on
 * a kernel without IPv6.
 */
static int
noinet6(const char *name)
{
	struct in6_ndireq nd;
	struct socket *so;
	int error;

	error = socreate(AF_INET6, &so, SOCK_DGRAM, 0, curlwp, NULL);
	if (error == EAFNOSUPPORT || error == EPROTONOSUPPORT)
		return 0;
	if (error)
		return error;
	memset(&nd, 0, sizeof(nd));
	strlcpy(nd.ifname, name, sizeof(nd.ifname));
	error = ifioctl(so, SIOCGIFINFO_IN6, &nd, curlwp);
	if (error == 0) {
		nd.ndi.flags &= ~ND6_IFF_AUTO_LINKLOCAL;
		error = ifioctl(so, SIOCSIFINFO_FLAGS, &nd, curlwp);
	}
	soclose(so);
	return error;
}

static int
vcreate(const char *name, const char *parent, int opmode, char *out)
{
	struct ieee80211_clone_params cp;
	struct if_cclonearg req;
	int error;

	memset(&cp, 0, sizeof(cp));
	strlcpy(cp.icp_parent, parent, sizeof(cp.icp_parent));
	cp.icp_opmode = opmode;
	memset(&req, 0, sizeof(req));
	strlcpy(req.ifr_name, name, sizeof(req.ifr_name));
	req.ifc_arg_size = sizeof(cp);
	req.ifc_args = udata(&cp, sizeof(cp));
	error = ifioctl(NULL, SIOCIFCREATEARGS, &req, curlwp);
	if (out != NULL)
		strlcpy(out, req.ifr_name, IFNAMSIZ);
	if (error == 0 && (error = noinet6(req.ifr_name)) != 0)
		(void)vdestroy(req.ifr_name);
	if (error == 0 && rumptest_net80211_debug != 0) {
		struct psref psref;
		struct ifnet *ifp;
		const int bound = curlwp_bind();

		ifp = if_get(req.ifr_name, &psref);
		if (ifp != NULL) {
			((struct ieee80211vap *)ifp->if_softc)->iv_debug =
			    rumptest_net80211_debug;
			if_put(ifp, &psref);
		}
		curlwp_bindx(bound);
	}
	return error;
}

static int
vdestroy(const char *name)
{
	struct ifreq ifr;

	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, name, sizeof(ifr.ifr_name));
	return ifioctl(NULL, SIOCIFDESTROY, &ifr, curlwp);
}

static bool
exists(const char *name)
{
	struct psref psref;
	struct ifnet *ifp;
	const int bound = curlwp_bind();
	bool r;

	ifp = if_get(name, &psref);
	r = ifp != NULL;
	if (ifp != NULL)
		if_put(ifp, &psref);
	curlwp_bindx(bound);
	return r;
}

static int
updown(const char *name, bool up)
{
	struct ifreq ifr;
	int error;

	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, name, sizeof(ifr.ifr_name));
	error = ifioctl(NULL, SIOCGIFFLAGS, &ifr, curlwp);
	if (error)
		return error;
	if (up)
		ifr.ifr_flags |= IFF_UP;
	else
		ifr.ifr_flags &= ~IFF_UP;
	return ifioctl(NULL, SIOCSIFFLAGS, &ifr, curlwp);
}

static int
set80211(const char *name, int type, int val, void *data, size_t len)
{
	struct ieee80211req ireq;

	memset(&ireq, 0, sizeof(ireq));
	strlcpy(ireq.i_name, name, sizeof(ireq.i_name));
	ireq.i_type = type;
	ireq.i_val = val;
	ireq.i_data = udata(data, len);
	ireq.i_len = len;
	return ifioctl(NULL, SIOCS80211, &ireq, curlwp);
}

/* The vap's state, or -1 without the interface. */
static int
vstate(const char *name)
{
	struct psref psref;
	struct ifnet *ifp;
	const int bound = curlwp_bind();
	int state = -1;

	ifp = if_get(name, &psref);
	if (ifp != NULL) {
		state = ((struct ieee80211vap *)ifp->if_softc)->iv_state;
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	return state;
}

static bool
wait_state(const char *name, int state, int secs)
{
	int i;

	for (i = 0; i < secs * 20; i++) {
		if (vstate(name) == state)
			return true;
		kpause("80211tst", false, MAX(hz / 20, 1), NULL);
	}
	(printf)("net80211 test: %s is in state %d, not %d\n", name,
	    vstate(name), state);
	return false;
}

static void
getaddr(const char *name, uint8_t *mac)
{
	struct psref psref;
	struct ifnet *ifp;
	const int bound = curlwp_bind();

	memset(mac, 0, ETHER_ADDR_LEN);
	ifp = if_get(name, &psref);
	if (ifp != NULL) {
		memcpy(mac, CLLADDR(ifp->if_sadl), ETHER_ADDR_LEN);
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
}

static void
getstats(const char *name, struct if_data *ifi)
{
	struct ifdatareq ifdr;

	memset(&ifdr, 0, sizeof(ifdr));
	strlcpy(ifdr.ifdr_name, name, sizeof(ifdr.ifdr_name));
	if (ifioctl(NULL, SIOCGIFDATA, &ifdr, curlwp) != 0)
		memset(&ifdr.ifdr_data, 0, sizeof(ifdr.ifdr_data));
	*ifi = ifdr.ifdr_data;
}

/* One Ethernet frame of the test's type out of the interface. */
static int
sendframe(const char *name, const uint8_t *dst, int seq)
{
	struct sockaddr sa;
	struct ether_header *eh;
	struct psref psref;
	struct ifnet *ifp;
	struct mbuf *m;
	int bound, error;

	/* Room in front for the headers, as protocols leave it. */
	m = m_gethdr(M_WAIT, MT_DATA);
	MCLGET(m, M_WAIT);
	m->m_data += 128;
	m->m_len = m->m_pkthdr.len = 64;
	memset(mtod(m, void *), seq + 1, 64);

	memset(&sa, 0, sizeof(sa));
	sa.sa_len = sizeof(sa);
	sa.sa_family = AF_UNSPEC;
	eh = (struct ether_header *)sa.sa_data;
	memcpy(eh->ether_dhost, dst, ETHER_ADDR_LEN);
	eh->ether_type = htons(ETHERTYPE_TEST);

	bound = curlwp_bind();
	ifp = if_get(name, &psref);
	if (ifp == NULL) {
		curlwp_bindx(bound);
		m_freem(m);
		return ENXIO;
	}
	error = if_output_lock(ifp, ifp, m, &sa, NULL);
	if_put(ifp, &psref);
	curlwp_bindx(bound);
	return error;
}

/* A counter of the vap's statistics, by its offset in them. */
static uint32_t
vstat(const char *name, size_t off)
{
	struct psref psref;
	struct ifnet *ifp;
	const int bound = curlwp_bind();
	uint32_t v = 0;

	ifp = if_get(name, &psref);
	if (ifp != NULL) {
		struct ieee80211vap *vap = ifp->if_softc;

		v = *(const uint32_t *)((const char *)&vap->iv_stats + off);
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	return v;
}
#define	VSTAT(name, field) \
	vstat((name), offsetof(struct ieee80211_stats, field))

/* Why the receiver dropped frames, for the log of a failed check. */
static void
rxstats(const char *name)
{
#define	ST(f)	vstat(name, offsetof(struct ieee80211_stats, f))
	(printf)("net80211 test: %s rx: wepfail %u ccmp replay %u mic %u "
	    "format %u, tkip replay %u mic %u icv %u, noprivacy %u "
	    "unencrypted %u badkeyid %u decap %u unauth %u dup %u\n", name,
	    ST(is_rx_wepfail), ST(is_rx_ccmpreplay), ST(is_rx_ccmpmic),
	    ST(is_rx_ccmpformat), ST(is_rx_tkipreplay), ST(is_rx_tkipmic),
	    ST(is_rx_tkipicv), ST(is_rx_noprivacy), ST(is_rx_unencrypted),
	    ST(is_rx_badkeyid), ST(is_rx_decap), ST(is_rx_unauth),
	    ST(is_rx_dup));
#undef ST
}

/*
 * NFRAMES frames from one interface to an address the other takes:
 * sent are counted at the sender, received and "no protocol" at the
 * receiver.  With sent false the sender must refuse them, with arrive
 * false none of them may come out at the receiver.
 */
static void
passframes_dst(const char *from, const char *to, const uint8_t *dst,
    bool sent, bool arrive)
{
	struct if_data s0, s1, r0, r1;
	const u_int want = arrive ? NFRAMES : 0;
	int error, i;

	getstats(from, &s0);
	getstats(to, &r0);
	for (i = 0; i < NFRAMES; i++) {
		error = sendframe(from, dst, i);
		CHECK(sent ? error == 0 : error != 0);
		kpause("80211tst", false, MAX(hz / 100, 1), NULL);
	}
	/* The medium and the receiver work in their own threads. */
	for (i = 0; i < (arrive ? 100 : 10); i++) {
		getstats(to, &r1);
		if (arrive && r1.ifi_noproto - r0.ifi_noproto >= NFRAMES)
			break;
		kpause("80211tst", false, MAX(hz / 20, 1), NULL);
	}
	getstats(from, &s1);
	(printf)("net80211 test: %s -> %s: sent %d, out %ju, in %ju, "
	    "no protocol %ju, out errors %ju%s\n", from, to, NFRAMES,
	    (uintmax_t)(s1.ifi_opackets - s0.ifi_opackets),
	    (uintmax_t)(r1.ifi_ipackets - r0.ifi_ipackets),
	    (uintmax_t)(r1.ifi_noproto - r0.ifi_noproto),
	    (uintmax_t)(s1.ifi_oerrors - s0.ifi_oerrors),
	    arrive ? "" : " (none may arrive)");
	if (sent) {
		CHECK(s1.ifi_opackets - s0.ifi_opackets == NFRAMES);
		CHECK(s1.ifi_oerrors == s0.ifi_oerrors);
	} else
		CHECK(s1.ifi_opackets == s0.ifi_opackets);
	CHECK(r1.ifi_ipackets - r0.ifi_ipackets == want);
	CHECK(r1.ifi_noproto - r0.ifi_noproto == want);
	if (r1.ifi_noproto - r0.ifi_noproto != want)
		rxstats(to);
}

static void
passframes(const char *from, const char *to)
{
	uint8_t dst[ETHER_ADDR_LEN];

	getaddr(to, dst);
	passframes_dst(from, to, dst, true, true);
}

static void
report(const char *what)
{

	(printf)("net80211 test: %s: %d failed\n", what, fails);
#ifdef DIAGNOSTIC
	ieee80211_rlock_print();
#endif
}

/*
 * Vaps as clones: a name without a unit gets the lowest free one and
 * comes back, the device's error counts show in the vap's statistics,
 * a vap that is down takes a new link-level address, a destroyed vap
 * frees its unit, and a radio that goes takes its vaps and only its
 * own.
 */
int
rumptest_net80211_vap_clone(void)
{
	static const uint8_t newmac[ETHER_ADDR_LEN] =
	    { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
	char name[IFNAMSIZ];
	struct ifreq ifr;
	struct if_data ifi;
	struct if_laddrreq iflr;
	struct sockaddr_dl *sdl;
	struct ieee80211com *ic;
	struct ieee80211vap *vap;
	struct ifnet *ifp;
	struct socket *so;
	struct psref psref;
	int error, bound;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);

	/* SIOCIFCREATE cannot tell the name it picked. */
	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, "wlan", sizeof(ifr.ifr_name));
	CHECK(ifioctl(NULL, SIOCIFCREATE, &ifr, curlwp) == EINVAL);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan0") == 0);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan1") == 0);
	CHECK(vcreate("wlan5", "wtap0", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan5") == 0);
	CHECK(vcreate("wlan5", "wtap0", IEEE80211_M_STA, name) == EEXIST);
	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan2") == 0);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan3") == 0);
	CHECK(vcreate("wlan", "nosuch0", IEEE80211_M_STA, name) == ENXIO);
	CHECK(!exists("wlan4"));
	/* A cloner without arguments does not take any. */
	CHECK(vcreate("lo", "wtap0", IEEE80211_M_STA, name) == EINVAL);

	ic = ieee80211_find_com("wtap0");
	CHECK(ic != NULL);
	if (ic != NULL) {
		counter_u64_add(ic->ic_ierrors, 3);
		counter_u64_add(ic->ic_oerrors, 5);
	}
	getstats("wlan0", &ifi);
	CHECK(ifi.ifi_ierrors == 3);
	CHECK(ifi.ifi_oerrors == 5);
	getstats("wlan1", &ifi);
	CHECK(ifi.ifi_ierrors == 0);

	error = socreate(AF_LINK, &so, SOCK_DGRAM, 0, curlwp, NULL);
	CHECK(error == 0);
	if (error == 0) {
		memset(&iflr, 0, sizeof(iflr));
		strlcpy(iflr.iflr_name, "wlan0", sizeof(iflr.iflr_name));
		iflr.flags = IFLR_ACTIVE;
		sdl = (struct sockaddr_dl *)&iflr.addr;
		sdl->sdl_len = sizeof(*sdl);
		sdl->sdl_family = AF_LINK;
		sdl->sdl_alen = ETHER_ADDR_LEN;
		memcpy(LLADDR(sdl), newmac, ETHER_ADDR_LEN);
		CHECK(ifioctl(so, SIOCALIFADDR, &iflr, curlwp) == 0);
		soclose(so);
		bound = curlwp_bind();
		ifp = if_get("wlan0", &psref);
		CHECK(ifp != NULL);
		if (ifp != NULL) {
			vap = ifp->if_softc;
			CHECK(memcmp(CLLADDR(ifp->if_sadl), newmac,
			    ETHER_ADDR_LEN) == 0);
			CHECK(memcmp(vap->iv_myaddr, newmac,
			    ETHER_ADDR_LEN) == 0);
			if_put(ifp, &psref);
		}
		curlwp_bindx(bound);
	}

	CHECK(vdestroy("wlan1") == 0);
	CHECK(!exists("wlan1"));
	CHECK(vdestroy("wlan1") == ENXIO);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan1") == 0);

	CHECK(wtap_destroy(0) == 0);
	CHECK(!exists("wlan0"));
	CHECK(!exists("wlan2"));
	CHECK(!exists("wlan5"));
	CHECK(exists("wlan1"));
	CHECK(exists("wlan3"));
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, name) == 0);
	CHECK(strcmp(name, "wlan0") == 0);
	CHECK(wtap_destroy(1) == 0);
	CHECK(!exists("wlan0"));
	CHECK(!exists("wlan1"));
	CHECK(!exists("wlan3"));

	report("vap_clone");
	return fails;
}

/*
 * A station that scans and finds nobody: taken down while it scans,
 * brought up again, destroyed while it scans, and a radio taken away
 * with a scanning vap on it.
 */
int
rumptest_net80211_scan_down(void)
{
	char ssid[] = "nobody-there";
	char name[IFNAMSIZ];
	int round;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_STA, name) == 0);
	CHECK(set80211(name, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	for (round = 0; round < 3; round++) {
		CHECK(updown(name, true) == 0);
		CHECK(wait_state(name, IEEE80211_S_SCAN, 5));
		CHECK(updown(name, false) == 0);
		CHECK(wait_state(name, IEEE80211_S_INIT, 5));
	}

	CHECK(updown(name, true) == 0);
	CHECK(wait_state(name, IEEE80211_S_SCAN, 5));
	CHECK(vdestroy(name) == 0);
	CHECK(!exists(name));

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_STA, name) == 0);
	CHECK(set80211(name, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(updown(name, true) == 0);
	CHECK(wait_state(name, IEEE80211_S_SCAN, 5));
	CHECK(wtap_destroy(0) == 0);
	CHECK(!exists(name));

	wtap_medium(false);
	report("scan_down");
	return fails;
}

/*
 * Two radios that hear each other, an access point on one and a
 * station on the other, open authentication: the station associates,
 * frames pass both ways, the station scans in the background while
 * associated and stays, and both go while they run.
 */
int
rumptest_net80211_assoc_open(void)
{
	char ssid[] = "wtap-open";
	char ap[IFNAMSIZ], sta[IFNAMSIZ];
	struct ieee80211_scan_req sr;
	u_int sleeps;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);
	CHECK(wtap_link(0, 1, true) == 0);
	CHECK(wtap_link(1, 0, true) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_HOSTAP, ap) == 0);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, sta) == 0);
	CHECK(set80211(ap, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);

	CHECK(updown(ap, true) == 0);
	CHECK(wait_state(ap, IEEE80211_S_RUN, 10));
	CHECK(updown(sta, true) == 0);
	CHECK(wait_state(sta, IEEE80211_S_RUN, 20));

	if (fails == 0) {
		passframes(sta, ap);
		passframes(ap, sta);

		/* A background scan: the station sleeps on its com lock. */
		memset(&sr, 0, sizeof(sr));
		sr.sr_flags = IEEE80211_IOC_SCAN_ACTIVE |
		    IEEE80211_IOC_SCAN_BGSCAN | IEEE80211_IOC_SCAN_ONCE |
		    IEEE80211_IOC_SCAN_NOPICK;
		sr.sr_duration = 200;
		sr.sr_mindwell = 20;
		sr.sr_maxdwell = 100;
		sleeps = ieee80211_compat_rm_sleeps;
		CHECK(set80211(sta, IEEE80211_IOC_SCAN_REQ, 0, &sr,
		    sizeof(sr)) == 0);
		kpause("80211tst", false, hz, NULL);
		CHECK(wait_state(sta, IEEE80211_S_RUN, 5));
		/* It slept, and so with the lock entered once. */
		CHECK(ieee80211_compat_rm_sleeps > sleeps);
		passframes(sta, ap);
	}

	/* The station leaves; the access point goes with its radio. */
	CHECK(updown(sta, false) == 0);
	CHECK(wait_state(sta, IEEE80211_S_INIT, 5));
	CHECK(updown(sta, true) == 0);
	CHECK(wait_state(sta, IEEE80211_S_RUN, 20));
	CHECK(vdestroy(sta) == 0);
	CHECK(wtap_destroy(0) == 0);
	CHECK(!exists(ap));
	CHECK(wtap_destroy(1) == 0);

	wtap_link(0, 1, false);
	wtap_link(1, 0, false);
	wtap_medium(false);
	report("assoc_open");
	return fails;
}

/*
 * What hostapd and wpa_supplicant do to a vap once their handshake is
 * over, done from here with keys both sides know beforehand: the
 * information element that announces the cipher, a pairwise key per
 * station, a group key, and the access point's port opened.
 */
struct ciphertest {
	const char	*ct_name;
	int		ct_cipher;	/* IEEE80211_CIPHER_* */
	int		ct_wpa;		/* IEEE80211_IOC_WPA: 1, 2; 0 WEP */
	const uint8_t	*ct_ie;
	size_t		ct_ielen;
	size_t		ct_keylen;	/* as IEEE80211_IOC_WPAKEY wants it */
	size_t		ct_replay;	/* statistics: a number seen before */
	size_t		ct_fail;	/* statistics: does not decrypt */
};

static const uint8_t rsn_ccmp_ie[] = {
	0x30, 0x14, 0x01, 0x00,
	0x00, 0x0f, 0xac, 0x04,			/* group: CCMP */
	0x01, 0x00, 0x00, 0x0f, 0xac, 0x04,	/* pairwise: CCMP */
	0x01, 0x00, 0x00, 0x0f, 0xac, 0x02,	/* key management: PSK */
	0x00, 0x00,
};
static const uint8_t wpa_tkip_ie[] = {
	0xdd, 0x16, 0x00, 0x50, 0xf2, 0x01, 0x01, 0x00,
	0x00, 0x50, 0xf2, 0x02,			/* group: TKIP */
	0x01, 0x00, 0x00, 0x50, 0xf2, 0x02,	/* pairwise: TKIP */
	0x01, 0x00, 0x00, 0x50, 0xf2, 0x02,	/* key management: PSK */
};

static const struct ciphertest ct_ccmp = {
	"assoc_ccmp", IEEE80211_CIPHER_AES_CCM, 2,
	rsn_ccmp_ie, sizeof(rsn_ccmp_ie), 16,
	offsetof(struct ieee80211_stats, is_rx_ccmpreplay),
	offsetof(struct ieee80211_stats, is_rx_ccmpmic),
};
static const struct ciphertest ct_tkip = {
	"assoc_tkip", IEEE80211_CIPHER_TKIP, 1,
	wpa_tkip_ie, sizeof(wpa_tkip_ie), 32,
	offsetof(struct ieee80211_stats, is_rx_tkipreplay),
	offsetof(struct ieee80211_stats, is_rx_tkipicv),
};
static const struct ciphertest ct_wep = {
	"assoc_wep", IEEE80211_CIPHER_WEP, 0,
	NULL, 0, 13,
	0,					/* WEP knows no replay */
	offsetof(struct ieee80211_stats, is_rx_wepfail),
};

/*
 * Key material: byte i of key number n.  A TKIP key is followed by
 * the two Michael keys, the sender's first; the peer has them the
 * other way round.
 */
static void
mkkey(const struct ciphertest *ct, int n, bool peer, uint8_t *key)
{
	uint8_t mic[8];
	size_t i;

	for (i = 0; i < ct->ct_keylen; i++)
		key[i] = (uint8_t)(0x40 + 0x10 * n + i);
	if (ct->ct_cipher == IEEE80211_CIPHER_TKIP && peer) {
		memcpy(mic, key + 16, 8);
		memcpy(key + 16, key + 24, 8);
		memcpy(key + 24, mic, 8);
	}
}

static int
setkey(const char *name, const struct ciphertest *ct, int keyix, int flags,
    const uint8_t *mac, int n, bool peer)
{
	struct ieee80211req_key ik;

	memset(&ik, 0, sizeof(ik));
	ik.ik_type = ct->ct_cipher;
	ik.ik_keyix = keyix;
	ik.ik_keylen = ct->ct_keylen;
	ik.ik_flags = flags;
	memcpy(ik.ik_macaddr, mac, ETHER_ADDR_LEN);
	mkkey(ct, n, peer, ik.ik_keydata);
	return set80211(name, IEEE80211_IOC_WPAKEY, 0, &ik, sizeof(ik));
}

static int
setwepkey(const char *name, const struct ciphertest *ct, int n)
{
	uint8_t key[IEEE80211_KEYBUF_SIZE];
	int error;

	mkkey(ct, n, false, key);
	error = set80211(name, IEEE80211_IOC_WEPKEY, 0, key, ct->ct_keylen);
	if (error == 0)
		error = set80211(name, IEEE80211_IOC_WEPTXKEY, 0, NULL, 0);
	return error;
}

/* Key numbers: 1 pairwise, 2 group, 3 a pairwise key the peer lacks. */
#define	K_PAIR	1
#define	K_GROUP	2
#define	K_WRONG	3
#define	GROUP_KEYIX	1

/* Pairwise and group keys of both sides; the access point's port. */
static void
installkeys(const struct ciphertest *ct, const char *ap, const char *sta,
    int stapair)
{
	static const uint8_t bcast[ETHER_ADDR_LEN] =
	    { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	uint8_t apmac[ETHER_ADDR_LEN], stamac[ETHER_ADDR_LEN];
	struct ieee80211req_mlme mlme;

	if (ct->ct_wpa == 0) {
		CHECK(setwepkey(sta, ct, stapair) == 0);
		return;
	}
	getaddr(ap, apmac);
	getaddr(sta, stamac);

	CHECK(setkey(ap, ct, IEEE80211_KEYIX_NONE,
	    IEEE80211_KEY_XMIT | IEEE80211_KEY_RECV, stamac, K_PAIR,
	    false) == 0);
	CHECK(setkey(ap, ct, GROUP_KEYIX,
	    IEEE80211_KEY_XMIT | IEEE80211_KEY_DEFAULT | IEEE80211_KEY_GROUP,
	    bcast, K_GROUP, false) == 0);
	CHECK(setkey(sta, ct, IEEE80211_KEYIX_NONE,
	    IEEE80211_KEY_XMIT | IEEE80211_KEY_RECV, apmac, stapair,
	    true) == 0);
	CHECK(setkey(sta, ct, GROUP_KEYIX,
	    IEEE80211_KEY_RECV | IEEE80211_KEY_GROUP, apmac, K_GROUP,
	    true) == 0);

	memset(&mlme, 0, sizeof(mlme));
	mlme.im_op = IEEE80211_MLME_AUTHORIZE;
	memcpy(mlme.im_macaddr, stamac, ETHER_ADDR_LEN);
	CHECK(set80211(ap, IEEE80211_IOC_MLME, 0, &mlme, sizeof(mlme)) == 0);
}

/*
 * The transmit counter of the key the station sends to its access
 * point with, moved by delta; returns the counter before.
 */
static uint64_t
sta_txcounter(const char *sta, int delta)
{
	struct psref psref;
	struct ifnet *ifp;
	const int bound = curlwp_bind();
	uint64_t tsc = 0;

	ifp = if_get(sta, &psref);
	if (ifp != NULL) {
		struct ieee80211vap *vap = ifp->if_softc;
		struct ieee80211_node *ni = ieee80211_ref_node(vap->iv_bss);

		tsc = ni->ni_ucastkey.wk_keytsc;
		ni->ni_ucastkey.wk_keytsc += delta;
		ieee80211_free_node(ni);
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	return tsc;
}

static int
cipher_run(const struct ciphertest *ct)
{
	static const uint8_t bcast[ETHER_ADDR_LEN] =
	    { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	char ssid[] = "wtap-keys";
	char ap[IFNAMSIZ], sta[IFNAMSIZ];
	uint8_t apmac[ETHER_ADDR_LEN], stamac[ETHER_ADDR_LEN];
	struct if_data r0, r1;
	uint64_t tsc;
	uint32_t c0;
	int i;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);
	CHECK(wtap_link(0, 1, true) == 0);
	CHECK(wtap_link(1, 0, true) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_HOSTAP, ap) == 0);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, sta) == 0);
	CHECK(set80211(ap, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);

	if (ct->ct_wpa != 0) {
		/* As hostapd configures its vap... */
		CHECK(set80211(ap, IEEE80211_IOC_APPIE, IEEE80211_APPIE_WPA,
		    __UNCONST(ct->ct_ie), ct->ct_ielen) == 0);
		CHECK(set80211(ap, IEEE80211_IOC_WPA, ct->ct_wpa, NULL,
		    0) == 0);
		CHECK(set80211(ap, IEEE80211_IOC_AUTHMODE,
		    IEEE80211_AUTH_WPA, NULL, 0) == 0);
		CHECK(set80211(ap, IEEE80211_IOC_PRIVACY, 1, NULL, 0) == 0);
		/* ...and wpa_supplicant its. */
		CHECK(set80211(sta, IEEE80211_IOC_AUTHMODE,
		    IEEE80211_AUTH_OPEN, NULL, 0) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_APPIE, IEEE80211_APPIE_WPA,
		    __UNCONST(ct->ct_ie), ct->ct_ielen) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_WPA, ct->ct_wpa, NULL,
		    0) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_PRIVACY, 1, NULL, 0) == 0);
	} else {
		/* WEP: one key both sides have before they meet. */
		CHECK(setwepkey(ap, ct, K_PAIR) == 0);
		CHECK(setwepkey(sta, ct, K_PAIR) == 0);
		CHECK(set80211(ap, IEEE80211_IOC_WEP, IEEE80211_WEP_ON,
		    NULL, 0) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_WEP, IEEE80211_WEP_ON,
		    NULL, 0) == 0);
	}
	CHECK(set80211(ap, IEEE80211_IOC_DROPUNENCRYPTED, 1, NULL, 0) == 0);
	CHECK(set80211(sta, IEEE80211_IOC_DROPUNENCRYPTED, 1, NULL, 0) == 0);

	CHECK(updown(ap, true) == 0);
	CHECK(wait_state(ap, IEEE80211_S_RUN, 10));
	CHECK(updown(sta, true) == 0);
	CHECK(wait_state(sta, IEEE80211_S_RUN, 20));
	if (fails != 0)
		goto out;
	getaddr(ap, apmac);
	getaddr(sta, stamac);

	if (ct->ct_wpa != 0) {
		/* Associated, no keys yet: the station cannot send. */
		passframes_dst(sta, ap, apmac, false, false);
		installkeys(ct, ap, sta, K_PAIR);
	}

	/* Both ways with the pairwise key, and to all with the group key. */
	tsc = sta_txcounter(sta, 0);
	passframes(sta, ap);
	if (ct->ct_wpa != 0)
		CHECK(sta_txcounter(sta, 0) - tsc == NFRAMES);
	passframes(ap, sta);
	passframes_dst(ap, sta, bcast, true, true);

	/*
	 * A frame numbered like one the receiver has had: the sender's
	 * counter is set back by one, so the next frame repeats the
	 * last one's number.
	 */
	if (ct->ct_replay != 0) {
		c0 = vstat(ap, ct->ct_replay);
		getstats(ap, &r0);
		(void)sta_txcounter(sta, -1);
		CHECK(sendframe(sta, apmac, 0) == 0);
		for (i = 0; i < 40 && vstat(ap, ct->ct_replay) == c0; i++)
			kpause("80211tst", false, MAX(hz / 20, 1), NULL);
		getstats(ap, &r1);
		CHECK(vstat(ap, ct->ct_replay) - c0 == 1);
		CHECK(r1.ifi_noproto == r0.ifi_noproto);
		/* The next number is new again. */
		passframes(sta, ap);
	}

	/*
	 * The station takes a pairwise key the access point does not
	 * have: what the access point sends does not decrypt there,
	 * and what the station sends does not decrypt at the access
	 * point (or repeats numbers, where numbers are checked first).
	 */
	installkeys(ct, ap, sta, K_WRONG);
	c0 = vstat(sta, ct->ct_fail);
	passframes_dst(ap, sta, stamac, true, false);
	CHECK(vstat(sta, ct->ct_fail) - c0 == NFRAMES);
	c0 = vstat(ap, ct->ct_fail) +
	    (ct->ct_replay != 0 ? vstat(ap, ct->ct_replay) : 0);
	passframes_dst(sta, ap, apmac, true, false);
	CHECK(vstat(ap, ct->ct_fail) +
	    (ct->ct_replay != 0 ? vstat(ap, ct->ct_replay) : 0) - c0 ==
	    NFRAMES);

	/* New keys on both sides, the same again: all is well. */
	installkeys(ct, ap, sta, K_PAIR);
	passframes(sta, ap);
	passframes(ap, sta);
	passframes_dst(ap, sta, bcast, true, true);

out:
	CHECK(vdestroy(sta) == 0);
	CHECK(vdestroy(ap) == 0);
	CHECK(wtap_destroy(0) == 0);
	CHECK(wtap_destroy(1) == 0);
	wtap_link(0, 1, false);
	wtap_link(1, 0, false);
	wtap_medium(false);
	report(ct->ct_name);
	return fails;
}

/*
 * A station and an access point with keys installed as after a WPA2
 * handshake (CCMP), a WPA handshake (TKIP), or configured (WEP):
 * nothing passes before the keys are there; then frames pass both
 * ways and to the broadcast address; a repeated packet number is
 * refused and counted; a key the peer lacks lets nothing through and
 * is counted; new keys work again.
 */
int
rumptest_net80211_assoc_ccmp(void)
{

	return cipher_run(&ct_ccmp);
}

int
rumptest_net80211_assoc_tkip(void)
{

	return cipher_run(&ct_tkip);
}

int
rumptest_net80211_assoc_wep(void)
{

	return cipher_run(&ct_wep);
}

/*
 * The station's beacon miss timer, a callout tied to the com lock
 * (wtap asks for the stack's own beacon watch on every vap).  Returns
 * the vap with its interface held, or NULL.
 */
static struct ieee80211vap *
vhold(const char *name, struct psref *psref, int *bound)
{
	struct ifnet *ifp;

	*bound = curlwp_bind();
	ifp = if_get(name, psref);
	if (ifp == NULL) {
		curlwp_bindx(*bound);
		return NULL;
	}
	return ifp->if_softc;
}

static void
vrele(struct ieee80211vap *vap, struct psref *psref, int bound)
{

	if_put(vap->iv_ifp, psref);
	curlwp_bindx(bound);
}

/* The beacon count the timer looks at and clears; -1 without the vap. */
static int
swbmiss_count(const char *name, int set)
{
	struct ieee80211vap *vap;
	struct psref psref;
	int bound, count;

	if ((vap = vhold(name, &psref, &bound)) == NULL)
		return -1;
	IEEE80211_LOCK(vap->iv_ic);
	count = vap->iv_swbmiss_count;
	if (set >= 0)
		vap->iv_swbmiss_count = set;
	IEEE80211_UNLOCK(vap->iv_ic);
	vrele(vap, &psref, bound);
	return count;
}

/*
 * Take the com lock while the timer is pending and keep it until the
 * timer's time has come: the soft interrupt has then taken the callout
 * and waits for the lock.  Stop the callout under the lock, as the
 * stack does when a vap leaves RUN.  True if it went that way.
 */
static bool
swbmiss_stop_due(const char *name)
{
	struct ieee80211vap *vap;
	struct psref psref;
	int bound, limit;
	bool due = false;

	if ((vap = vhold(name, &psref, &bound)) == NULL)
		return false;
	IEEE80211_LOCK(vap->iv_ic);
	if (callout_pending(&vap->iv_swbmiss)) {
		limit = getticks() + 2 * vap->iv_swbmiss_period + hz;
		while (callout_pending(&vap->iv_swbmiss) &&
		    getticks() - limit < 0)
			yield();
		due = !callout_pending(&vap->iv_swbmiss);
		/* A count the handler would clear or act upon. */
		vap->iv_swbmiss_count = 30000;
		callout_stop(&vap->iv_swbmiss);
	}
	IEEE80211_UNLOCK(vap->iv_ic);
	vrele(vap, &psref, bound);
	return due;
}

/*
 * The radio's regulatory domain and channel list, read from its com
 * and set again unchanged, as ifconfig does for "regdomain" and
 * "country".  The stack takes the com lock, puts the new table in and
 * resets the radar state, where it asks for the two radar timers to be
 * drained; both are tied to the lock it holds.
 */
static int
regdomain_set(const char *name)
{
	struct ieee80211_regdomain_req *req;
	struct ieee80211vap *vap;
	struct ieee80211com *ic;
	struct psref psref;
	int bound, error, i, nchans;
	size_t len;

	if ((vap = vhold(name, &psref, &bound)) == NULL)
		return ENXIO;
	ic = vap->iv_ic;
	IEEE80211_LOCK(ic);
	nchans = ic->ic_nchans;
	len = IEEE80211_REGDOMAIN_SIZE(nchans);
	req = kmem_zalloc(len, KM_SLEEP);
	req->rd = ic->ic_regdomain;
	req->chaninfo.ic_nchans = nchans;
	memcpy(req->chaninfo.ic_chans, ic->ic_channels,
	    nchans * sizeof(struct ieee80211_channel));
	IEEE80211_UNLOCK(ic);
	vrele(vap, &psref, bound);
	/*
	 * What a request has to say and wtap leaves open: where the
	 * radio is, the country by its letters, a regulatory limit.
	 */
	req->rd.location = 'I';
	req->rd.isocc[0] = 'S';
	req->rd.isocc[1] = 'E';
	for (i = 0; i < nchans; i++) {
		if (req->chaninfo.ic_chans[i].ic_maxregpower == 0)
			req->chaninfo.ic_chans[i].ic_maxregpower = 30;
	}

	error = set80211(name, IEEE80211_IOC_REGDOMAIN, 0, req, len);
	kmem_free(req, len);
	return error;
}

int
rumptest_net80211_regdomain(void)
{
	char ssid[] = "nobody-there";
	char name[IFNAMSIZ];
	int round;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_STA, name) == 0);
	CHECK(set80211(name, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	for (round = 0; round < 3; round++)
		CHECK(regdomain_set(name) == 0);

	/* Refused while a vap runs, and done again once it is down. */
	CHECK(updown(name, true) == 0);
	CHECK(wait_state(name, IEEE80211_S_SCAN, 5));
	CHECK(regdomain_set(name) == EBUSY);
	CHECK(updown(name, false) == 0);
	CHECK(wait_state(name, IEEE80211_S_INIT, 5));
	CHECK(regdomain_set(name) == 0);

	/* The vap still works on the table it was given. */
	CHECK(updown(name, true) == 0);
	CHECK(wait_state(name, IEEE80211_S_SCAN, 5));
	CHECK(vdestroy(name) == 0);
	CHECK(wtap_destroy(0) == 0);

	wtap_medium(false);
	report("regdomain");
	return fails;
}

/*
 * True once the station has sent its authentication request and the
 * timer that waits for the answer is pending.
 */
static bool
mgtsend_pending(const char *name)
{
	struct ieee80211vap *vap;
	struct psref psref;
	int bound;
	bool pending;

	if ((vap = vhold(name, &psref, &bound)) == NULL)
		return false;
	pending = vap->iv_state == IEEE80211_S_AUTH &&
	    callout_pending(&vap->iv_mgtsend);
	vrele(vap, &psref, bound);
	return pending;
}

/*
 * A station hears an access point that does not hear it: it finds the
 * access point, asks to be authenticated and waits for an answer with
 * a timer.  The vap is destroyed while that timer is pending, and its
 * radio is taken away under another one that waits the same way.
 */
int
rumptest_net80211_mgt_pending(void)
{
	char ssid[] = "wtap-deaf";
	char ap[IFNAMSIZ], sta[IFNAMSIZ];
	int round, i;
	bool pending;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);
	CHECK(wtap_link(0, 1, true) == 0);	/* one way only */
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_HOSTAP, ap) == 0);
	CHECK(set80211(ap, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(updown(ap, true) == 0);
	CHECK(wait_state(ap, IEEE80211_S_RUN, 10));

	for (round = 0; round < 4; round++) {
		CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, sta) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid,
		    strlen(ssid)) == 0);
		CHECK(updown(sta, true) == 0);
		pending = false;
		for (i = 0; i < 30 * 100 && !pending; i++) {
			pending = mgtsend_pending(sta);
			if (!pending)
				kpause("80211tst", false, MAX(hz / 100, 1),
				    NULL);
		}
		CHECK(pending);
		if (round < 3) {
			CHECK(vdestroy(sta) == 0);
			CHECK(!exists(sta));
		} else {
			CHECK(wtap_destroy(1) == 0);
			CHECK(!exists(sta));
		}
	}

	CHECK(wtap_destroy(0) == 0);
	CHECK(!exists(ap));
	wtap_link(0, 1, false);
	wtap_medium(false);
	/* Past the time the timers were set for. */
	kpause("80211tst", false, (IEEE80211_TRANS_WAIT + 1) * hz, NULL);
	report("mgt_pending");
	return fails;
}

/*
 * What bpf hands to the write function of the radiotap tap: transmit
 * parameters followed by an 802.11 frame.
 */
static int
rawwrite(const char *name, const void *buf, size_t len, uint32_t *txdata)
{
	struct ieee80211vap *vap;
	struct psref psref;
	struct mbuf *m;
	int bound, error;

	m = m_gethdr(M_WAIT, MT_DATA);
	MCLGET(m, M_WAIT);
	KASSERT(len <= MCLBYTES);
	memcpy(mtod(m, void *), buf, len);
	m->m_len = m->m_pkthdr.len = len;

	vap = vhold(name, &psref, &bound);
	if (vap == NULL) {
		m_freem(m);
		return ENXIO;
	}
	error = ieee80211_radiotap_write(vap->iv_ifp, m, NULL);
	if (txdata != NULL)
		*txdata = vap->iv_bss->ni_stats.ns_tx_data;
	vrele(vap, &psref, bound);
	return error;
}

/*
 * A raw frame written to the tap of an associated station goes out
 * with the parameters it came with; what is no parameter block or no
 * 802.11 frame is refused.
 */
int
rumptest_net80211_rawtx(void)
{
	char ssid[] = "wtap-raw";
	char ap[IFNAMSIZ], sta[IFNAMSIZ];
	struct {
		struct ieee80211_bpf_params p;
		struct ieee80211_frame wh;
	} __packed pkt;
	uint8_t apmac[ETHER_ADDR_LEN], stamac[ETHER_ADDR_LEN];
	uint32_t before, after;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);
	CHECK(wtap_link(0, 1, true) == 0);
	CHECK(wtap_link(1, 0, true) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_HOSTAP, ap) == 0);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, sta) == 0);
	CHECK(set80211(ap, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(updown(ap, true) == 0);
	CHECK(wait_state(ap, IEEE80211_S_RUN, 10));
	CHECK(updown(sta, true) == 0);
	CHECK(wait_state(sta, IEEE80211_S_RUN, 20));

	if (fails == 0) {
		getaddr(ap, apmac);
		getaddr(sta, stamac);

		memset(&pkt, 0, sizeof(pkt));
		pkt.p.ibp_vers = IEEE80211_BPF_VERSION;
		pkt.p.ibp_len = sizeof(pkt.p);
		pkt.p.ibp_try0 = 1;
		pkt.p.ibp_rate0 = 2;		/* 1 Mb/s */
		pkt.wh.i_fc[0] = IEEE80211_FC0_VERSION_0 |
		    IEEE80211_FC0_TYPE_DATA | IEEE80211_FC0_SUBTYPE_NODATA;
		pkt.wh.i_fc[1] = IEEE80211_FC1_DIR_TODS;
		memcpy(pkt.wh.i_addr1, apmac, ETHER_ADDR_LEN);
		memcpy(pkt.wh.i_addr2, stamac, ETHER_ADDR_LEN);
		memcpy(pkt.wh.i_addr3, apmac, ETHER_ADDR_LEN);

		/* Shorter than the start of a parameter block. */
		CHECK(rawwrite(sta, &pkt, 1, &before) == EINVAL);
		/* Parameters, and no frame behind them. */
		CHECK(rawwrite(sta, &pkt, sizeof(pkt.p), NULL) == EINVAL);
		/* A good frame. */
		CHECK(rawwrite(sta, &pkt, sizeof(pkt), &after) == 0);
		CHECK(after == before + 1);
		/* A parameter block longer than there is room for. */
		pkt.p.ibp_len = 200;
		CHECK(rawwrite(sta, &pkt, sizeof(pkt), NULL) == EMSGSIZE);
		pkt.p.ibp_len = sizeof(pkt.p);
		/* A rate the access point does not take. */
		pkt.p.ibp_rate0 = 3;
		CHECK(rawwrite(sta, &pkt, sizeof(pkt), NULL) != 0);
		pkt.p.ibp_rate0 = 2;
		/* Not version 0 of 802.11. */
		pkt.wh.i_fc[0] |= 1;
		CHECK(rawwrite(sta, &pkt, sizeof(pkt), &before) == EINVAL);
		CHECK(before == after);
		/* The station still talks to its access point. */
		passframes(sta, ap);
	}

	CHECK(vdestroy(sta) == 0);
	CHECK(vdestroy(ap) == 0);
	CHECK(wtap_destroy(0) == 0);
	CHECK(wtap_destroy(1) == 0);
	wtap_link(0, 1, false);
	wtap_link(1, 0, false);
	wtap_medium(false);
	report("rawtx");
	return fails;
}

/*
 * A station that watches its access point's beacons with the stack's
 * timer: the timer's handler runs under the com lock and starts the
 * timer again while beacons come; a callout stopped under the lock
 * while its handler waits for that lock is not called, and the vap it
 * lives in is freed at once; without beacons the station notices and
 * leaves the access point.
 */
int
rumptest_net80211_swbmiss(void)
{
	char ssid[] = "wtap-bmiss";
	char ap[IFNAMSIZ], sta[IFNAMSIZ];
	uint32_t miss;
	int i, round, runs;

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);
	CHECK(wtap_link(0, 1, true) == 0);
	CHECK(wtap_link(1, 0, true) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_HOSTAP, ap) == 0);
	CHECK(set80211(ap, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(updown(ap, true) == 0);
	CHECK(wait_state(ap, IEEE80211_S_RUN, 10));

	for (round = 0; round < 4 && fails == 0; round++) {
		CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, sta) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid,
		    strlen(ssid)) == 0);
		CHECK(updown(sta, true) == 0);
		CHECK(wait_state(sta, IEEE80211_S_RUN, 20));
		if (fails != 0)
			break;

		if (round == 0) {
			/*
			 * The handler runs: it clears a count that only
			 * it clears, three times over, and the station
			 * stays.
			 */
			runs = 0;
			for (i = 0; i < 400 && runs < 3; i++) {
				if (swbmiss_count(sta, -1) == 0)
					kpause("80211tst", false,
					    MAX(hz / 50, 1), NULL);
				else if (swbmiss_count(sta, 30000) >= 0) {
					while (i++ < 400 &&
					    swbmiss_count(sta, -1) >= 30000)
						kpause("80211tst", false,
						    MAX(hz / 50, 1), NULL);
					if (swbmiss_count(sta, -1) < 30000)
						runs++;
				}
			}
			(printf)("net80211 test: beacon miss timer ran %d "
			    "times\n", runs);
			CHECK(runs == 3);
			CHECK(vstate(sta) == IEEE80211_S_RUN);
			CHECK(VSTAT(sta, is_beacon_miss) == 0);
		}

		/*
		 * Stopped under the lock when due, then the vap freed:
		 * the handler was not called (it would have cleared the
		 * count), neither before the free nor into freed memory
		 * after it.
		 */
		CHECK(swbmiss_stop_due(sta));
		kpause("80211tst", false, MAX(hz / 50, 1), NULL);
		i = swbmiss_count(sta, -1);
		if (i < 30000)
			(printf)("net80211 test: round %d: count %d after "
			    "the stop\n", round, i);
		CHECK(i >= 30000);
		CHECK(vdestroy(sta) == 0);
		kpause("80211tst", false, MAX(hz / 10, 1), NULL);
	}

	/* No beacons, no answers: the station gives the access point up. */
	if (fails == 0) {
		CHECK(vcreate("wlan", "wtap1", IEEE80211_M_STA, sta) == 0);
		CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid,
		    strlen(ssid)) == 0);
		CHECK(updown(sta, true) == 0);
		CHECK(wait_state(sta, IEEE80211_S_RUN, 20));
		miss = VSTAT(sta, is_beacon_miss);
		CHECK(wtap_link(0, 1, false) == 0);
		CHECK(wtap_link(1, 0, false) == 0);
		for (i = 0; i < 400 && VSTAT(sta, is_beacon_miss) == miss;
		    i++)
			kpause("80211tst", false, MAX(hz / 20, 1), NULL);
		CHECK(VSTAT(sta, is_beacon_miss) == miss + 1);
		for (i = 0; i < 100 && vstate(sta) == IEEE80211_S_RUN; i++)
			kpause("80211tst", false, MAX(hz / 20, 1), NULL);
		CHECK(vstate(sta) != IEEE80211_S_RUN);
		CHECK(vdestroy(sta) == 0);
	}

	CHECK(wtap_destroy(0) == 0);
	CHECK(wtap_destroy(1) == 0);
	wtap_link(0, 1, false);
	wtap_link(1, 0, false);
	wtap_medium(false);
	report("swbmiss");
	return fails;
}

/*
 * Two stations without an access point (IBSS): the first makes the
 * network, the second finds and joins it, and frames pass both ways.
 */
int
rumptest_net80211_adhoc(void)
{
	char ssid[] = "wtap-ibss";
	char a[IFNAMSIZ], b[IFNAMSIZ];

	fails = 0;
	CHECK(wtap_create(0) == 0);
	CHECK(wtap_create(1) == 0);
	CHECK(wtap_link(0, 1, true) == 0);
	CHECK(wtap_link(1, 0, true) == 0);
	wtap_medium(true);

	CHECK(vcreate("wlan", "wtap0", IEEE80211_M_IBSS, a) == 0);
	CHECK(vcreate("wlan", "wtap1", IEEE80211_M_IBSS, b) == 0);
	CHECK(set80211(a, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(set80211(b, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);

	CHECK(updown(a, true) == 0);
	CHECK(wait_state(a, IEEE80211_S_RUN, 20));
	CHECK(updown(b, true) == 0);
	CHECK(wait_state(b, IEEE80211_S_RUN, 20));
	if (fails == 0) {
		/* Let each learn of the other from its beacons. */
		kpause("80211tst", false, 3 * hz, NULL);
		passframes(a, b);
		passframes(b, a);
	}

	CHECK(updown(b, false) == 0);
	CHECK(wait_state(b, IEEE80211_S_INIT, 5));
	CHECK(vdestroy(b) == 0);
	CHECK(vdestroy(a) == 0);
	CHECK(wtap_destroy(0) == 0);
	CHECK(wtap_destroy(1) == 0);
	wtap_link(0, 1, false);
	wtap_link(1, 0, false);
	wtap_medium(false);
	report("adhoc");
	return fails;
}

/* The address of the access point the station is with. */
static void
getbssid(const char *name, uint8_t *bssid)
{
	struct ieee80211vap *vap;
	struct psref psref;
	int bound;

	memset(bssid, 0, ETHER_ADDR_LEN);
	if ((vap = vhold(name, &psref, &bound)) == NULL)
		return;
	IEEE80211_LOCK(vap->iv_ic);
	memcpy(bssid, vap->iv_bss->ni_bssid, ETHER_ADDR_LEN);
	IEEE80211_UNLOCK(vap->iv_ic);
	vrele(vap, &psref, bound);
}

/*
 * Three radios: two access points of one network and a station that
 * hears both.  The station is with one of them; that one falls
 * silent, the station misses its beacons, scans, and is with the
 * other; frames pass there.  Then back the same way.
 */
int
rumptest_net80211_roam(void)
{
	char ssid[] = "wtap-roam";
	char ap[2][IFNAMSIZ], sta[IFNAMSIZ];
	uint8_t apmac[2][ETHER_ADDR_LEN], bssid[ETHER_ADDR_LEN];
	int cur, i, other, round;

	fails = 0;
	for (i = 0; i < 3; i++)
		CHECK(wtap_create(i) == 0);
	/* The station (radio 2) and each access point; not the two. */
	for (i = 0; i < 2; i++) {
		CHECK(wtap_link(i, 2, true) == 0);
		CHECK(wtap_link(2, i, true) == 0);
	}
	wtap_medium(true);

	for (i = 0; i < 2; i++) {
		CHECK(vcreate("wlan", i == 0 ? "wtap0" : "wtap1",
		    IEEE80211_M_HOSTAP, ap[i]) == 0);
		CHECK(set80211(ap[i], IEEE80211_IOC_SSID, 0, ssid,
		    strlen(ssid)) == 0);
		CHECK(updown(ap[i], true) == 0);
		CHECK(wait_state(ap[i], IEEE80211_S_RUN, 10));
		getaddr(ap[i], apmac[i]);
	}
	CHECK(vcreate("wlan", "wtap2", IEEE80211_M_STA, sta) == 0);
	CHECK(set80211(sta, IEEE80211_IOC_SSID, 0, ssid, strlen(ssid)) == 0);
	CHECK(updown(sta, true) == 0);
	CHECK(wait_state(sta, IEEE80211_S_RUN, 20));

	for (round = 0; round < 2 && fails == 0; round++) {
		getbssid(sta, bssid);
		cur = memcmp(bssid, apmac[0], ETHER_ADDR_LEN) == 0 ? 0 : 1;
		other = 1 - cur;
		CHECK(memcmp(bssid, apmac[cur], ETHER_ADDR_LEN) == 0);
		passframes(sta, ap[cur]);

		/* The current one out of reach, the other in reach. */
		CHECK(wtap_link(cur, 2, false) == 0);
		CHECK(wtap_link(2, cur, false) == 0);
		CHECK(wtap_link(other, 2, true) == 0);
		CHECK(wtap_link(2, other, true) == 0);
		for (i = 0; i < 600; i++) {
			getbssid(sta, bssid);
			if (vstate(sta) == IEEE80211_S_RUN && memcmp(bssid,
			    apmac[other], ETHER_ADDR_LEN) == 0)
				break;
			kpause("80211tst", false, MAX(hz / 20, 1), NULL);
		}
		(printf)("net80211 test: round %d: with %s after %d ms\n",
		    round, i < 600 ? ap[other] : "nobody", i * 50);
		CHECK(i < 600);
		if (i < 600) {
			passframes(sta, ap[other]);
			passframes(ap[other], sta);
		}
	}

	CHECK(vdestroy(sta) == 0);
	for (i = 0; i < 3; i++)
		CHECK(wtap_destroy(i) == 0);
	for (i = 0; i < 2; i++) {
		wtap_link(i, 2, false);
		wtap_link(2, i, false);
	}
	wtap_medium(false);
	report("roam");
	return fails;
}
