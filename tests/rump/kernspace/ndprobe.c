/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nd_probe_now() (sys/net/nd.c) from inside the kernel: an interface
 * given an address, a datagram sent so that a neighbour is resolved,
 * the neighbours probed, and what became of them.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/mbuf.h>
#include <sys/socket.h>
#include <sys/socketvar.h>
#include <sys/sockio.h>
#include <sys/systm.h>

#include <net/if.h>
#include <net/if_llatbl.h>
#include <net/nd.h>

#include <netinet/in.h>
#include <netinet/in_var.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>

#include <rump/rumpuser.h>

#include "kernspace.h"

/* Host number n on the test network: 10.0.0.n, fd00::n. */
static void
sa_set(struct sockaddr_storage *ss, int af, unsigned host)
{
	struct sockaddr_in * const sin = (void *)ss;
	struct sockaddr_in6 * const sin6 = (void *)ss;

	memset(ss, 0, sizeof(*ss));
	if (af == AF_INET) {
		sin->sin_len = sizeof(*sin);
		sin->sin_family = AF_INET;
		sin->sin_addr.s_addr = htonl(0x0a000000U | host);
	} else {
		sin6->sin6_len = sizeof(*sin6);
		sin6->sin6_family = AF_INET6;
		sin6->sin6_addr.s6_addr[0] = 0xfd;
		sin6->sin6_addr.s6_addr[15] = host;
	}
}

int
rumptest_nd_ifaddr(const char *ifname, int af, unsigned host)
{
	struct sockaddr_storage ss;
	struct ifaliasreq ia;
	struct in6_aliasreq ia6;
	struct socket *so;
	int error;

	error = socreate(af, &so, SOCK_DGRAM, 0, curlwp, NULL);
	if (error)
		return error;
	if (af == AF_INET) {
		memset(&ia, 0, sizeof(ia));
		strlcpy(ia.ifra_name, ifname, sizeof(ia.ifra_name));
		sa_set(&ss, af, host);
		memcpy(&ia.ifra_addr, &ss, sizeof(struct sockaddr_in));
		((struct sockaddr_in *)&ss)->sin_addr.s_addr =
		    htonl(0xffffff00U);
		memcpy(&ia.ifra_mask, &ss, sizeof(struct sockaddr_in));
		((struct sockaddr_in *)&ss)->sin_addr.s_addr =
		    htonl(0x0a0000ffU);
		memcpy(&ia.ifra_broadaddr, &ss, sizeof(struct sockaddr_in));
		error = ifioctl(so, SIOCAIFADDR, &ia, curlwp);
	} else {
		memset(&ia6, 0, sizeof(ia6));
		strlcpy(ia6.ifra_name, ifname, sizeof(ia6.ifra_name));
		sa_set(&ss, af, host);
		memcpy(&ia6.ifra_addr, &ss, sizeof(struct sockaddr_in6));
		ia6.ifra_prefixmask.sin6_len = sizeof(struct sockaddr_in6);
		ia6.ifra_prefixmask.sin6_family = AF_INET6;
		memset(&ia6.ifra_prefixmask.sin6_addr, 0xff, 8);
		ia6.ifra_lifetime.ia6t_vltime = ND6_INFINITE_LIFETIME;
		ia6.ifra_lifetime.ia6t_pltime = ND6_INFINITE_LIFETIME;
		/*
		 * Usable once duplicate address detection is through:
		 * the caller sends until the neighbour is reachable.
		 */
		error = ifioctl(so, SIOCAIFADDR_IN6, &ia6, curlwp);
	}
	soclose(so);
	return error;
}

int
rumptest_nd_send(int af, unsigned host)
{
	struct sockaddr_storage ss;
	struct socket *so;
	struct mbuf *m;
	int error;

	error = socreate(af, &so, SOCK_DGRAM, 0, curlwp, NULL);
	if (error)
		return error;
	sa_set(&ss, af, host);
	/* sin_port and sin6_port are at the same place. */
	((struct sockaddr_in *)&ss)->sin_port = htons(9);
	m = m_gethdr(M_WAIT, MT_DATA);
	m->m_len = m->m_pkthdr.len = 8;
	memset(mtod(m, void *), 0, 8);
	error = sosend(so, (struct sockaddr *)&ss, NULL, m, NULL, 0, curlwp);
	soclose(so);
	return error;
}

int
rumptest_nd_state(const char *ifname, int af, unsigned host)
{
	struct ifnet * const ifp = ifunit(ifname);
	struct sockaddr_storage ss;
	struct llentry *ln;
	int state = -100;

	if (ifp == NULL)
		return -100;
	sa_set(&ss, af, host);
	IF_AFDATA_RLOCK(ifp);
	ln = lla_lookup(af == AF_INET ? LLTABLE(ifp) : LLTABLE6(ifp), 0,
	    (struct sockaddr *)&ss);
	IF_AFDATA_RUNLOCK(ifp);
	if (ln != NULL) {
		state = ln->ln_state;
		LLE_RUNLOCK(ln);
	}
	return state;
}

int
rumptest_nd_probe_now(const char *ifname, unsigned *np)
{
	struct ifnet * const ifp = ifunit(ifname);

	return ifp == NULL ? ENXIO : nd_probe_now(ifp, np);
}

unsigned
rumptest_nd_lost(const char *ifname)
{
	struct ifnet * const ifp = ifunit(ifname);

	return ifp == NULL ? ~0U : ifp->if_nud_lost;
}
