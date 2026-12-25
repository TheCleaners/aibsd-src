/*	$NetBSD: net.h,v 1.28 2019/03/31 20:08:45 christos Exp $	*/

/*
 * Copyright (c) 1993 Adam Glass
 * Copyright (c) 1992 Regents of the University of California.
 * All rights reserved.
 *
 * This software was developed by the Computer Systems Engineering group
 * at Lawrence Berkeley Laboratory under DARPA contract BG 91-66 and
 * contributed to Berkeley.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the University of
 *	California, Lawrence Berkeley Laboratory and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _LIBSA_NET_H_
#define _LIBSA_NET_H_

#include <net/if_ether.h>	/* for ETHER_ADDR_LEN */
#include <netinet/in.h>
#include <netinet/in_systm.h>

#ifndef _KERNEL	/* XXX - see <netinet/in.h> */
#undef __IPADDR
#define __IPADDR(x)	htonl((u_int32_t)(x))
#endif

#ifdef _STANDALONE
#include <lib/libsa/iodesc.h>
#else
#include <iodesc.h>
#endif

#define BA { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }

/* Returns true if n_long's on the same net */
#define	SAMENET(a1, a2, m) ((a1.s_addr & m) == (a2.s_addr & m))

#define MACPY(s, d) memcpy(d, s, ETHER_ADDR_LEN)

#define MAXTMO 20	/* seconds */
#define MINTMO 2	/* seconds */

/*
 * With LIBSA_NET_MSEC the machine-dependent code provides getmsecs(), a
 * millisecond clock for measuring intervals, and sendrecv() sends again
 * after a time adapted to the round trips it measures (from 20 ms, and
 * 100 ms before the first) rather than after 2 s, still doubling, and
 * giving up after about as long: a lost reply then costs little.  The
 * timeouts it passes to the receive functions, down to the interface
 * driver's get function, are then in milliseconds.
 */

#define FNAME_SIZE 128
#define	IFNAME_SIZE 16
#define RECV_SIZE 1536	/* XXX delete this */

/*
 * How much room to leave for headers in UDP packets:
 *  14: struct ether_header
 *  20: struct ip, or 40: struct ip6_hdr
 *   8: struct udphdr
 */
#define ETHERNET_HEADER_SIZE 14
#define IP_HEADER_SIZE 20
#define UDP_HEADER_SIZE 8

#ifdef LIBSA_INET6
/*
 * Room for the larger header.  The loader and libsa must agree on
 * LIBSA_INET6.  42 and 62 octets leave the same alignment.
 */
#define IP6_HEADER_SIZE 40
#define	UDP_TOTAL_HEADER_SIZE (ETHERNET_HEADER_SIZE + IP6_HEADER_SIZE + UDP_HEADER_SIZE)
#else
#define	UDP_TOTAL_HEADER_SIZE (ETHERNET_HEADER_SIZE + IP_HEADER_SIZE + UDP_HEADER_SIZE)
#endif

/*
 * How much room to leave for headers in TCP packets:
 *  14: struct ether_header
 *  20: struct ip
 *  20: struct tcphdr
 */
#define TCP_HEADER_SIZE 20

#define TCP_TOTAL_HEADER_SIZE (ETHERNET_HEADER_SIZE + IP_HEADER_SIZE + TCP_HEADER_SIZE)

extern	u_char bcea[ETHER_ADDR_LEN];
extern	char rootpath[FNAME_SIZE];
extern	char bootfile[FNAME_SIZE];
extern	char hostname[FNAME_SIZE];

/* All of these are in network order. */
extern	struct in_addr myip;
extern	struct in_addr rootip;
extern	struct in_addr gateip;
extern	n_long netmask;

extern	int debug;			/* defined in the machdep sources */

#ifdef LIBSA_INET6
#define	NA_IS6(na)	((na)->na_family == AF_INET6)
#else
#define	NA_IS6(na)	0
#endif

static inline struct netaddr
netaddr_in(struct in_addr in)
{
	struct netaddr na = { .na_family = 0 };

	na.na_in = in;
	return na;
}

int	netaddr_equal(const struct netaddr *, const struct netaddr *);

/* ARP/RevARP functions: */
u_char	*arpwhohas(struct iodesc *, struct in_addr);
void	arp_reply(struct iodesc *, void *);
int	rarp_getipaddress(int);

/* Link functions: */
ssize_t sendether(struct iodesc *, void *, size_t, u_char *, int);
ssize_t readether(struct iodesc *, void *, size_t, saseconds_t, u_int16_t *);

ssize_t	sendip __P((struct iodesc *, void *, size_t, u_int8_t));
ssize_t	readip __P((struct iodesc *, void *, size_t, time_t, u_int8_t));

/* Put fragments together: the datagram's length once it is whole, or -1. */
ssize_t	ip_reass(void *, size_t, const struct netaddr *, u_int32_t, size_t,
	    int, const void *, size_t);

/*
 * The frame being read, for both families: behind the Ethernet header
 * the packet is aligned to 4 bytes.
 */
extern union ipframe {
	u_char	b[2 + ETHERNET_HEADER_SIZE + 1500 + 64];
	u_int32_t align;
} ipframe;
#define	IPFRAME_PKT	((void *)(ipframe.b + 2 + ETHERNET_HEADER_SIZE))
#define	IPFRAME_LEN	(sizeof(ipframe.b) - 2 - ETHERNET_HEADER_SIZE)

#ifdef LIBSA_INET6
ssize_t	sendip6(struct iodesc *, void *, size_t, u_int8_t);
ssize_t	readip6(struct iodesc *, void *, size_t, saseconds_t);
#endif

ssize_t	sendudp(struct iodesc *, void *, size_t);
ssize_t	readudp(struct iodesc *, void *, size_t, saseconds_t);

int	tcp_connect __P((struct iodesc *));
ssize_t	sendtcp __P((struct iodesc *, void *, size_t));
ssize_t	readtcp __P((struct iodesc *, void *, size_t, time_t));

ssize_t	sendrecv(struct iodesc *, ssize_t (*)(struct iodesc *, void *, size_t),
    void *, size_t, ssize_t (*)(struct iodesc *, void *, size_t, saseconds_t),
    void *, size_t);
void	net_settimeout(u_int);

/* Utilities: */
char	*ether_sprintf(const u_char *);
int	ip_cksum(const void *, size_t);

/* Machine-dependent functions: */
#ifdef _STANDALONE	/* XXX for mount_nfs(8) SMALLPROG hack */
satime_t	getsecs(void);
#ifdef LIBSA_NET_MSEC
satime_t	getmsecs(void);
#endif
#else
#define getsecs() time(NULL)
#endif

#endif /* !_LIBSA_NET_H_ */
