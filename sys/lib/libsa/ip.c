/* $NetBSD: ip.c,v 1.5 2022/07/08 07:02:47 skrll Exp $ */

/*
 * Copyright (c) 1992 Regents of the University of California.
 * Copyright (c) 2010 Zoltan Arnold NAGY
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

#include <sys/param.h>
#include <sys/socket.h>
#include <net/if.h>
#include <net/if_ether.h>
#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/ip_var.h>
#include <netinet/udp.h>
#include <netinet/udp_var.h>

#ifdef _STANDALONE
#include <lib/libkern/libkern.h>
#else
#include <string.h>
#endif

#include "stand.h"
#include "net.h"

/*
 * sends an IP packet, if it's already constructed
*/
static ssize_t
_sendip(struct iodesc *d, struct ip *ip, size_t len)
{
	u_char *ea;

	if (ip->ip_dst.s_addr == INADDR_BROADCAST || ip->ip_src.s_addr == 0 ||
	    netmask == 0 || SAMENET(ip->ip_src, ip->ip_dst, netmask)) {
		ea = arpwhohas(d, ip->ip_dst);
	} else {
		ea = arpwhohas(d, gateip);
	}

	return sendether(d, ip, len, ea, ETHERTYPE_IP);
}

/*
 * fills out the IP header
 * Caller must leave room for ethernet, ip and udp headers in front!
*/
ssize_t
sendip(struct iodesc *d, void *pkt, size_t len, u_int8_t proto)
{
	ssize_t cc;
	struct ip *ip;

	ip = (struct ip *)pkt - 1;
	len += sizeof(*ip);

	memset(ip, 0, sizeof(*ip));

	ip->ip_v = IPVERSION;
	ip->ip_hl = sizeof(*ip) >> 2;
	ip->ip_len = htons(len);
	ip->ip_p = proto;
	ip->ip_ttl = IPDEFTTL;
	ip->ip_src = d->myip.na_in;
	ip->ip_dst = d->destip.na_in;
	ip->ip_sum = ip_cksum(ip, sizeof(*ip));

	cc = _sendip(d, ip, len);

	if (cc == -1)
		return -1;
	if ((size_t)cc != len)
		panic("%s: bad write (%zd != %zu)", __func__, cc, len);
	return (cc - (sizeof(*ip)));
}

/*
 * Frames are received into a buffer of their own, so that the fragments
 * of a datagram can be put together in the caller's buffer.  Fragments
 * let a server send datagrams larger than the link's MTU, e.g. NFS reads
 * of several KB, which saves most of the round trips of 1 KB reads.
 * One datagram is reassembled at a time: the protocols here have one
 * request outstanding at a time.
 */
#define IPREASS_MAXDATA	(16 * 1024 + 512)	/* largest datagram payload */

union ipframe ipframe;

static struct {
	void		*pkt;		/* caller's buffer, NULL when idle */
	struct netaddr	src;
	u_int32_t	id;
	size_t		total;		/* payload length, 0 until known */
	size_t		units;		/* 8-byte units received */
	u_int8_t	seen[(IPREASS_MAXDATA / 8 + 7) / 8];
} ipreass;

/*
 * A fragment of a datagram from src with this id: its data goes to off
 * in pkt, which has room for len bytes, and more says that it is not
 * the last.  Returns the length of the datagram once all of it is
 * there, else -1.  One datagram at a time is put together; a fragment
 * of another one starts anew.
 */
ssize_t
ip_reass(void *pkt, size_t len, const struct netaddr *src, u_int32_t id,
    size_t off, int more, const void *data, size_t plen)
{
	size_t u, end, old;

	if (ipreass.pkt != pkt || ipreass.id != id ||
	    !netaddr_equal(&ipreass.src, src)) {
		ipreass.pkt = pkt;
		ipreass.id = id;
		ipreass.src = *src;
		ipreass.total = 0;
		ipreass.units = 0;
		memset(ipreass.seen, 0, sizeof(ipreass.seen));
	}
	if (plen > len || off > len - plen || off + plen > IPREASS_MAXDATA)
		return -1;
	if (more && (plen & 7) != 0)
		return -1;
	if (ipreass.total != 0 && off + plen > ipreass.total)
		return -1;

	/*
	 * One that was seen already is a duplicate; one that only
	 * overlaps is nothing a sender makes, and the datagram is
	 * dropped (RFC 5722).
	 */
	end = (off + plen + 7) >> 3;
	old = 0;
	for (u = off >> 3; u < end; u++) {
		if ((ipreass.seen[u >> 3] & (1 << (u & 7))) != 0)
			old++;
	}
	if (old != 0) {
		if (old != end - (off >> 3))
			ipreass.pkt = NULL;
		return -1;
	}
	memcpy((u_char *)pkt + off, data, plen);
	for (u = off >> 3; u < end; u++)
		ipreass.seen[u >> 3] |= 1 << (u & 7);
	ipreass.units += end - (off >> 3);
	if (!more)
		ipreass.total = off + plen;
	if (ipreass.total == 0 || ipreass.units != (ipreass.total + 7) >> 3)
		return -1;
	ipreass.pkt = NULL;
	return ipreass.total;
}

/*
 * Receive a IP packet and validate it is for us.
 * The caller leaves room for the Ethernet and IP headers before pkt;
 * the returned size is that of the (reassembled) IP payload.
 */
ssize_t
readip(struct iodesc *d, void *pkt, size_t len, time_t tleft, u_int8_t proto)
{
	ssize_t n;
	size_t hlen, plen, off;
	struct netaddr src;
	struct ip *ip, *fip;
	u_int16_t etype, ipoff;

	ip = (struct ip *)pkt - 1;
	fip = IPFRAME_PKT;

	n = readether(d, fip, IPFRAME_LEN, tleft, &etype);
	if (n == -1 || (size_t)n < sizeof(*fip))
		return -1;

	if (etype == ETHERTYPE_ARP) {
		struct arphdr *ah = (void *)fip;
		if (n < (ssize_t)(sizeof(*ah) + 2 * (ah->ar_hln + ah->ar_pln))) {
			return -1;
		}
		if (ah->ar_op == htons(ARPOP_REQUEST)) {
			/* Send ARP reply */
			arp_reply(d, ah);
		}
		return -1;
	}
	if (etype != ETHERTYPE_IP) {
		return -1;
	}

	if (fip->ip_v != IPVERSION || fip->ip_p != proto) {
		return -1;
	}

	hlen = fip->ip_hl << 2;
	if (hlen != sizeof(*fip) || ip_cksum(fip, hlen) != 0) {
		return -1;
	}
	if (ntohs(fip->ip_len) < hlen) {
		return -1;
	}
	if (n < ntohs(fip->ip_len)) {
		return -1;
	}
	if (d->myip.na_in.s_addr &&
	    fip->ip_dst.s_addr != d->myip.na_in.s_addr) {
		return -1;
	}
	plen = ntohs(fip->ip_len) - hlen;

	ipoff = ntohs(fip->ip_off);
	off = (size_t)(ipoff & IP_OFFMASK) << 3;
	if (off == 0 && (ipoff & IP_MF) == 0) {
		/* not fragmented */
		if (plen > len)
			return -1;
		memcpy(ip, fip, hlen + plen);
		return plen;
	}

	src = netaddr_in(fip->ip_src);
	n = ip_reass(pkt, len, &src, fip->ip_id, off, (ipoff & IP_MF) != 0,
	    fip + 1, plen);
	if (n == -1)
		return -1;

	/* complete */
	memcpy(ip, fip, hlen);
	ip->ip_len = htons(hlen + n);
	ip->ip_off = 0;
	return n;
}
