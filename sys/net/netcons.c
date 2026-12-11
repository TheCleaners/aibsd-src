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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Network console.
 *
 * Output.  Every character written to the console is also appended to a
 * ring buffer.  Complete lines are sent as UDP datagrams from port 6665
 * to port 6666, either as broadcasts (source 0.0.0.0, destination
 * 255.255.255.255: no address, route or ARP entry needed) or to one
 * host, whose Ethernet address is configured or learned with an ARP
 * request of our own.  The frames are built here and handed straight to
 * the driver, so output gets out of a machine whose soft interrupts or
 * network stack have stopped, and out of ddb.  Text that cannot go yet
 * stays in the ring.  The kernel message buffer is sent first, so a
 * receiver sees the boot from its start.  Each datagram starts with the
 * line "netcons <mac> <seq> <nonce>"; seq counts datagrams, nonce is
 * new each boot.
 *
 * Input.  Datagrams to port 6666 carrying
 *
 *	netcons-cmd <nonce> <seq> <signature>\n<command>
 *
 * are commands, where nonce is this boot's, seq is larger than that of
 * any command accepted before, and signature is the Ed25519 signature of
 * "<nonce> <seq> <command>", in hex, by the key whose public half is
 * configured.  Without a public key commands are refused, unless the
 * configuration says "noauth" or the kernel was built with
 * NETCONS_NOAUTH, which leaves all crypto out; then the signature field
 * is ignored and anyone on the segment can reset the machine.  The driver hands received frames
 * to netcons_input from its interrupt handler, before the network stack
 * sees them, so commands work while soft interrupts are stuck.
 * Commands: "ping", "reset" (reset at once, no shutdown), "ddb" (enter
 * the kernel debugger) and "input <text>" (console input, read by ddb).
 *
 * Configuration (x86: the boot loader's "netcons" command or boot.cfg
 * line; arm: the kernel argument netcons=, words joined by commas),
 * words separated by spaces or commas:
 *
 *	off			no network console
 *	broadcast		send broadcasts (the default)
 *	A.B.C.D			send to this host only
 *	mac=xx:xx:xx:xx:xx:xx	its Ethernet address (else learned by ARP)
 *	key=<key>		accept commands signed by this Ed25519 key:
 *				64 hex digits, or the base64 part of an
 *				OpenSSH "ssh-ed25519 AAAA..." public key
 *	noauth			accept unsigned commands
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#ifdef _KERNEL_OPT
#include "opt_ddb.h"
#include "opt_netcons.h"
#endif

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/cpu.h>
#include <sys/intr.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/msgbuf.h>
#include <sys/systm.h>

#include <dev/cons.h>

#include <net/if.h>
#include <net/if_arp.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/netcons.h>

#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/udp.h>

#ifdef DDB
#include <ddb/db_active.h>
#endif

#if defined(__i386__) || defined(__x86_64__)
#include <machine/bootinfo.h>
#include <machine/cpu.h>
#include <machine/cpu_counter.h>
#define	NC_HAVE_BOOTINFO
#elif defined(__aarch64__) || defined(__arm__)
#include <sys/kmem.h>
#include <sys/reboot.h>
#include <arm/bootconfig.h>
#include <machine/cpu.h>
#include <machine/cpu_counter.h>
#define	NC_HAVE_BOOTARGS
#endif

#define	NC_RINGSZ	(64 * 1024)		/* power of two */
#define	NC_INSZ		256			/* power of two */
#define	NC_HDRSZ	(ETHER_HDR_LEN + sizeof(struct ip) + \
			    sizeof(struct udphdr))
#define	NC_TAGSZ	64			/* "netcons <mac> <seq> <n>\n" */
#define	NC_TEXTSZ	(NETCONS_MAXFRAME - NC_HDRSZ - NC_TAGSZ)
#define	NC_CMDMAX	512
#define	NC_SIGSZ	64			/* Ed25519 signature */
#define	NC_PKSZ		32			/* Ed25519 public key */

#if defined(NETCONS) && !defined(NETCONS_NOAUTH)
#define	NC_AUTH
/* libsodium, built in through the libsodium_sign attribute. */
int	crypto_sign_ed25519_verify_detached(const unsigned char *,
	    const unsigned char *, unsigned long long, const unsigned char *);
#endif

static struct {
	__cpu_simple_lock_t	lock;		/* rings and counters */
	char			ring[NC_RINGSZ];
	uint64_t		head;		/* bytes written */
	uint64_t		tail;		/* bytes sent */
	char			in[NC_INSZ];	/* console input */
	unsigned		inhead, intail;
	volatile unsigned	sending;	/* frame being sent */
	struct ifnet		*ifp;
	const struct netcons_ops *ops;
	void			*arg;
	uint8_t			enaddr[ETHER_ADDR_LEN];
	char			macstr[3 * ETHER_ADDR_LEN];
	uint32_t		seq;
	uint32_t		nonce;
	uint8_t			frame[NETCONS_MAXFRAME];
	callout_t		retry;
	bool			callout_ready;

	/* Configuration. */
	bool			unicast;
	struct in_addr		dst;
	uint8_t			dstmac[ETHER_ADDR_LEN];
	bool			dstmac_known;
	uint8_t			pubkey[NC_PKSZ];
	bool			haskey;
	bool			noauth;		/* accept unsigned commands */

	/* Input. */
	uint64_t		cmdseq;		/* last command accepted */
	volatile bool		want_reset;
	volatile bool		want_ddb;
} nc = {
	.lock = __SIMPLELOCK_UNLOCKED,
};

static void	netcons_putc(int);
static int	netcons_getc(void);
static void	netcons_flush(bool);

#define	NC_LOCK(s)	do { (s) = splhigh(); \
			    __cpu_simple_lock(&nc.lock); } while (0)
#define	NC_UNLOCK(s)	do { __cpu_simple_unlock(&nc.lock); \
			    splx(s); } while (0)

bool
netcons_forcing(void)
{
#ifdef DDB
	if (db_active)
		return true;
#endif
	return panicstr != NULL;
}

/*
 * Output.
 */

static void
netcons_append(const char *p, size_t n)
{
	int s;

	NC_LOCK(s);
	while (n-- > 0) {
		nc.ring[nc.head++ & (NC_RINGSZ - 1)] = *p++;
		if (nc.head - nc.tail > NC_RINGSZ)
			nc.tail = nc.head - NC_RINGSZ;	/* lose the oldest */
	}
	NC_UNLOCK(s);
}

/* What programs write to /dev/console. */
static void
netcons_write(const char *p, size_t n)
{

	netcons_append(p, n);
	if (memchr(p, '\n', n) != NULL)
		netcons_flush(false);
}

static void
netcons_putc(int c)
{
	char ch = c;

	if (c == '\0')
		return;
	netcons_append(&ch, 1);
	if (c == '\n')
		netcons_flush(false);
}

static uint16_t
netcons_cksum(const void *p, size_t len)
{
	const uint8_t *b = p;
	uint32_t sum = 0;

	for (; len > 1; len -= 2, b += 2)
		sum += (b[0] << 8) | b[1];
	if (len)
		sum += b[0] << 8;
	while (sum >> 16)
		sum = (sum & 0xffff) + (sum >> 16);
	return htons(~sum & 0xffff);
}

/* Hand a frame to the driver; when forcing, make room by polling. */
static int
netcons_send(size_t len)
{
	int error, tries;

	for (tries = 0; tries < 1000; tries++) {
		error = (*nc.ops->nco_send)(nc.arg, nc.frame, len);
		if (error != ENOBUFS || !netcons_forcing())
			break;
		(*nc.ops->nco_poll)(nc.arg);
		DELAY(10);
	}
	return error;
}

/* Ask who has the destination address, as an ARP probe (sender 0). */
static void
netcons_arp(void)
{
	struct ether_header *eh = (void *)nc.frame;
	struct arphdr *ah = (void *)(eh + 1);
	uint8_t *p = (uint8_t *)(ah + 1);

	memset(eh->ether_dhost, 0xff, ETHER_ADDR_LEN);
	memcpy(eh->ether_shost, nc.enaddr, ETHER_ADDR_LEN);
	eh->ether_type = htons(ETHERTYPE_ARP);
	ah->ar_hrd = htons(ARPHRD_ETHER);
	ah->ar_pro = htons(ETHERTYPE_IP);
	ah->ar_hln = ETHER_ADDR_LEN;
	ah->ar_pln = sizeof(struct in_addr);
	ah->ar_op = htons(ARPOP_REQUEST);
	memcpy(p, nc.enaddr, ETHER_ADDR_LEN);		/* sender hw */
	memset(p + 6, 0, 4);				/* sender ip: none */
	memset(p + 10, 0, ETHER_ADDR_LEN);		/* target hw */
	memcpy(p + 16, &nc.dst, 4);			/* target ip */
	(void)netcons_send(ETHER_HDR_LEN + sizeof(*ah) + 20);
}

/*
 * Send what the ring holds: whole lines, or everything when partial is
 * set or a line is longer than a datagram.  Only one CPU sends at a
 * time; the others leave their text for it.
 */
static void
netcons_flush(bool partial)
{
	struct ether_header *eh = (void *)nc.frame;
	struct ip *ip = (void *)(eh + 1);
	struct udphdr *uh = (void *)(ip + 1);
	char *text = (char *)(uh + 1);
	uint64_t tail, avail;
	size_t n, tag, i, len;
	int s;

	if (nc.ops == NULL)
		return;
	if (atomic_cas_uint(&nc.sending, 0, 1) != 0)
		return;
	membar_acquire();
	/*
	 * Deregistered between the look and the lock: nothing to send
	 * through.  While the lock is held the ops stay (deregistering
	 * takes it before clearing them).
	 */
	if (nc.ops == NULL)
		goto out;

	if (nc.unicast && !nc.dstmac_known) {
		if (partial)		/* from the retry timer only */
			netcons_arp();
		goto out;		/* the text waits for the address */
	}

	for (;;) {
		NC_LOCK(s);
		tail = nc.tail;
		avail = nc.head - tail;
		n = MIN(avail, NC_TEXTSZ);
		if (n > 0 && !partial && avail <= NC_TEXTSZ) {
			/* Whole lines only, unless more than a datagram. */
			while (n > 0 &&
			    nc.ring[(tail + n - 1) & (NC_RINGSZ - 1)] != '\n')
				n--;
		}
		tag = snprintf(text, NC_TAGSZ, "netcons %s %u %08x\n",
		    nc.macstr, nc.seq, nc.nonce);
		for (i = 0; i < n; i++)
			text[tag + i] = nc.ring[(tail + i) & (NC_RINGSZ - 1)];
		NC_UNLOCK(s);
		if (n == 0)
			break;

		if (nc.unicast)
			memcpy(eh->ether_dhost, nc.dstmac, ETHER_ADDR_LEN);
		else
			memset(eh->ether_dhost, 0xff, ETHER_ADDR_LEN);
		memcpy(eh->ether_shost, nc.enaddr, ETHER_ADDR_LEN);
		eh->ether_type = htons(ETHERTYPE_IP);

		len = sizeof(*ip) + sizeof(*uh) + tag + n;
		memset(ip, 0, sizeof(*ip));
		ip->ip_v = IPVERSION;
		ip->ip_hl = sizeof(*ip) >> 2;
		ip->ip_len = htons(len);
		ip->ip_id = htons(nc.seq & 0xffff);
		ip->ip_ttl = 1;
		ip->ip_p = IPPROTO_UDP;
		/*
		 * The kernel may not have an address yet, so the source
		 * is 0.0.0.0, and receivers drop unicast IP from there
		 * (a "martian" source).  Unicast is done on the link:
		 * the frame goes to the receiver's MAC only, and the IP
		 * destination stays the limited broadcast, which a
		 * zero source may use, as in DHCP.
		 */
		ip->ip_src.s_addr = INADDR_ANY;
		ip->ip_dst.s_addr = INADDR_BROADCAST;
		ip->ip_sum = netcons_cksum(ip, sizeof(*ip));

		uh->uh_sport = htons(NETCONS_SRCPORT);
		uh->uh_dport = htons(NETCONS_PORT);
		uh->uh_ulen = htons(sizeof(*uh) + tag + n);
		uh->uh_sum = 0;		/* none, allowed over IPv4 */

		if (netcons_send(ETHER_HDR_LEN + len) != 0)
			break;		/* try again later */

		NC_LOCK(s);
		if (nc.tail == tail)	/* else the ring overran meanwhile */
			nc.tail = tail + n;
		nc.seq++;
		NC_UNLOCK(s);
	}
out:
	membar_release();
	nc.sending = 0;
}

static void
netcons_retry(void *arg)
{

	netcons_flush(true);
	callout_schedule(&nc.retry, hz / 2);
}

/*
 * Input.
 */

static int
netcons_hexval(int c)
{

	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* Parse hex into out, at most max bytes; return the length or -1. */
static int
netcons_unhex(const char *p, size_t plen, uint8_t *out, size_t max)
{
	size_t i;
	int hi, lo;

	if (plen % 2 != 0 || plen / 2 > max)
		return -1;
	for (i = 0; i < plen / 2; i++) {
		if ((hi = netcons_hexval(p[2 * i])) < 0 ||
		    (lo = netcons_hexval(p[2 * i + 1])) < 0)
			return -1;
		out[i] = hi << 4 | lo;
	}
	return plen / 2;
}

static void
netcons_command(const char *cmd, size_t len)
{
	size_t n = len;
	int s;

	/* Input goes verbatim; the other commands may end in a newline. */
	if (len >= 6 && memcmp(cmd, "input ", 6) == 0) {
		NC_LOCK(s);
		for (cmd += 6, len -= 6; len > 0; cmd++, len--) {
			if (nc.inhead - nc.intail >= NC_INSZ)
				break;
			nc.in[nc.inhead++ & (NC_INSZ - 1)] = *cmd;
		}
		NC_UNLOCK(s);
		return;
	}
	while (n > 0 && (cmd[n - 1] == '\n' || cmd[n - 1] == '\r'))
		n--;
	len = n;
	if (len == 4 && memcmp(cmd, "ping", 4) == 0) {
		printf("netcons: pong\n");
	} else if (len == 5 && memcmp(cmd, "reset", 5) == 0) {
		nc.want_reset = true;
	} else if (len == 3 && memcmp(cmd, "ddb", 3) == 0) {
		nc.want_ddb = true;
	} else {
		printf("netcons: unknown command\n");
	}
}

/*
 * A command: "netcons-cmd <nonce> <seq> <signature>\n<command>".  Anything
 * that does not check out is dropped without a word: a reply would help
 * whoever is probing.
 */
static void
netcons_datagram(const char *p, size_t len)
{
	char buf[NC_CMDMAX + 1];
	const char *f[4], *cmd;
	size_t flen[4], cmdlen, signedlen;
	uint64_t seq;
	unsigned i, d;
	uint32_t nonce;

	if ((!nc.haskey && !nc.noauth) || len > NC_CMDMAX)
		return;
	memcpy(buf, p, len);
	buf[len] = '\0';
	if (strncmp(buf, "netcons-cmd ", 12) != 0)
		return;

	/* Split the first line into its four words. */
	p = buf;
	for (i = 0; i < 4; i++) {
		while (*p == ' ')
			p++;
		f[i] = p;
		while (*p != ' ' && *p != '\n' && *p != '\0')
			p++;
		flen[i] = p - f[i];
	}
	if (*p != '\n')
		return;
	cmd = p + 1;
	cmdlen = len - (cmd - buf);	/* verbatim: it is what was signed */

	nonce = 0;
	for (i = 0; i < flen[1]; i++) {
		if ((d = netcons_hexval(f[1][i])) == (unsigned)-1)
			return;
		nonce = nonce << 4 | d;
	}
	seq = 0;
	for (i = 0; i < flen[2]; i++) {
		if (f[2][i] < '0' || f[2][i] > '9')
			return;
		seq = seq * 10 + (f[2][i] - '0');
	}
	if (flen[1] == 0 || flen[2] == 0 || nonce != nc.nonce ||
	    seq <= nc.cmdseq)
		return;
	if (!nc.noauth) {
#ifdef NC_AUTH
		uint8_t sig[NC_SIGSZ];

		if (netcons_unhex(f[3], flen[3], sig, sizeof(sig)) !=
		    (int)sizeof(sig))
			return;
		/* The signed text: "<nonce> <seq> <command>". */
		signedlen = f[3] - f[1] - 1;	/* "<nonce> <seq>" */
		memmove(buf, f[1], signedlen);
		buf[signedlen++] = ' ';
		memmove(buf + signedlen, cmd, cmdlen);
		cmd = buf + signedlen;
		signedlen += cmdlen;
		if (crypto_sign_ed25519_verify_detached(sig,
			(const unsigned char *)buf, signedlen, nc.pubkey) != 0)
			return;
#else
		return;
#endif
	}

	nc.cmdseq = seq;
	netcons_command(cmd, cmdlen);
}

bool
netcons_input(struct ifnet *ifp, const void *frame, size_t len)
{
	const struct ether_header *eh = frame;
	const struct ip *ip;
	const struct udphdr *uh;
	size_t hl, iplen;

	if (ifp != nc.ifp || nc.ops == NULL || len < sizeof(*eh))
		return false;

	if (eh->ether_type == htons(ETHERTYPE_ARP)) {
		/* Learn the destination's address; the stack gets it too. */
		const struct arphdr *ah = (const void *)(eh + 1);
		const uint8_t *a = (const uint8_t *)(ah + 1);

		if (nc.unicast && !nc.dstmac_known &&
		    len >= sizeof(*eh) + sizeof(*ah) + 20 &&
		    ah->ar_hrd == htons(ARPHRD_ETHER) &&
		    ah->ar_pro == htons(ETHERTYPE_IP) &&
		    ah->ar_hln == ETHER_ADDR_LEN && ah->ar_pln == 4 &&
		    ah->ar_op == htons(ARPOP_REPLY) &&
		    memcmp(a + 6, &nc.dst, 4) == 0) {
			memcpy(nc.dstmac, a, ETHER_ADDR_LEN);
			membar_producer();
			nc.dstmac_known = true;
		}
		return false;
	}

	if (eh->ether_type != htons(ETHERTYPE_IP) ||
	    len < sizeof(*eh) + sizeof(*ip) + sizeof(*uh))
		return false;
	ip = (const void *)(eh + 1);
	hl = ip->ip_hl << 2;
	iplen = ntohs(ip->ip_len);
	if (ip->ip_v != IPVERSION || ip->ip_p != IPPROTO_UDP ||
	    hl < sizeof(*ip) || iplen < hl + sizeof(*uh) ||
	    sizeof(*eh) + iplen > len ||
	    (ntohs(ip->ip_off) & (IP_MF | IP_OFFMASK)) != 0)
		return false;
	uh = (const void *)((const char *)ip + hl);
	if (uh->uh_dport != htons(NETCONS_PORT))
		return false;
	if (ntohs(uh->uh_ulen) < sizeof(*uh) ||
	    ntohs(uh->uh_ulen) > iplen - hl)
		return true;

	netcons_datagram((const char *)(uh + 1),
	    ntohs(uh->uh_ulen) - sizeof(*uh));
	return true;
}

void
netcons_intr(void)
{

	if (nc.want_reset) {
		nc.want_reset = false;
		printf("netcons: reset\n");
		netcons_flush(true);
		DELAY(100000);		/* let the frame go */
#ifdef NC_HAVE_BOOTINFO
		cpu_reset();
#else
		cpu_reboot(RB_NOSYNC | RB_AUTOBOOT, NULL);
#endif
	}
	if (nc.want_ddb) {
		nc.want_ddb = false;
		if (!netcons_forcing()) {
			printf("netcons: entering ddb\n");
			console_debugger();
		}
	}
}

/* Console input, for ddb: what "input" commands brought. */
static int
netcons_getc(void)
{
	const struct netcons_ops *ops;
	int c = -1, s;

	if (nc.ops == NULL)
		return -1;
	if (netcons_forcing()) {
		/*
		 * ddb or a panic: the other CPUs are stopped, so nothing
		 * deregisters, and one of them may hold the send lock.
		 */
		if ((ops = nc.ops) != NULL)
			(*ops->nco_poll)(nc.arg);
	} else if (atomic_cas_uint(&nc.sending, 0, 1) == 0) {
		/* Else a sender has it: the input waits for the next call. */
		membar_acquire();
		if (nc.ops != NULL)
			(*nc.ops->nco_poll)(nc.arg);
		membar_release();
		nc.sending = 0;
	}
	netcons_intr();
	NC_LOCK(s);
	if (nc.inhead != nc.intail)
		c = (unsigned char)nc.in[nc.intail++ & (NC_INSZ - 1)];
	NC_UNLOCK(s);
	if (c < 0)
		netcons_flush(true);	/* show a prompt waiting for input */
	if (c == '\n')
		c = '\r';
	return c;
}

/*
 * Configuration.
 */

static bool
netcons_parse_inaddr(const char *p, size_t len, struct in_addr *ia)
{
	uint32_t a = 0, part = 0;
	unsigned dots = 0, digits = 0;
	size_t i;

	for (i = 0; i < len; i++) {
		if (p[i] == '.') {
			if (digits == 0 || ++dots > 3)
				return false;
			a = a << 8 | part;
			part = digits = 0;
		} else if (p[i] >= '0' && p[i] <= '9') {
			part = part * 10 + (p[i] - '0');
			if (part > 255 || ++digits > 3)
				return false;
		} else
			return false;
	}
	if (dots != 3 || digits == 0)
		return false;
	ia->s_addr = htonl(a << 8 | part);
	return true;
}

static int
netcons_b64val(int c)
{

	if (c >= 'A' && c <= 'Z')
		return c - 'A';
	if (c >= 'a' && c <= 'z')
		return c - 'a' + 26;
	if (c >= '0' && c <= '9')
		return c - '0' + 52;
	if (c == '+')
		return 62;
	if (c == '/')
		return 63;
	return -1;
}

/*
 * An Ed25519 public key: 64 hex digits, or the base64 blob of an
 * OpenSSH public key (string "ssh-ed25519", then the 32-byte key).
 */
static bool
netcons_parse_key(const char *p, size_t len)
{
	static const uint8_t sshhdr[] = {
		0, 0, 0, 11, 's', 's', 'h', '-', 'e', 'd', '2', '5', '5',
		'1', '9', 0, 0, 0, 32,
	};
	uint8_t blob[sizeof(sshhdr) + NC_PKSZ];
	uint32_t acc = 0;
	size_t i, n = 0;
	int bits = 0, v;

	if (netcons_unhex(p, len, nc.pubkey, sizeof(nc.pubkey)) == NC_PKSZ)
		return true;
	for (i = 0; i < len && p[i] != '='; i++) {
		if ((v = netcons_b64val(p[i])) < 0)
			return false;
		acc = acc << 6 | v;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			if (n == sizeof(blob))
				return false;
			blob[n++] = acc >> bits;
		}
	}
	if (n != sizeof(blob) || memcmp(blob, sshhdr, sizeof(sshhdr)) != 0)
		return false;
	memcpy(nc.pubkey, blob + sizeof(sshhdr), NC_PKSZ);
	return true;
}

static bool
netcons_configure(const char *spec)
{
	const char *w;
	size_t len;
	unsigned i;
	int n;

	for (;;) {
		while (*spec == ' ' || *spec == '\t' || *spec == ',')
			spec++;
		if (*spec == '\0')
			break;
		w = spec;
		while (*spec != '\0' && *spec != ' ' && *spec != '\t' &&
		    *spec != ',')
			spec++;
		len = spec - w;

		if (len == 3 && memcmp(w, "off", 3) == 0)
			return false;
		if (len == 9 && memcmp(w, "broadcast", 9) == 0) {
			nc.unicast = false;
		} else if (len == 6 && memcmp(w, "noauth", 6) == 0) {
			nc.noauth = true;
		} else if (len > 4 && memcmp(w, "key=", 4) == 0) {
			nc.haskey = netcons_parse_key(w + 4, len - 4);
			if (!nc.haskey)
				printf("netcons: bad key; commands refused\n");
		} else if (len == 4 + 17 && memcmp(w, "mac=", 4) == 0) {
			for (i = 0; i < ETHER_ADDR_LEN; i++) {
				n = netcons_unhex(w + 4 + 3 * i, 2,
				    &nc.dstmac[i], 1);
				if (n != 1 || (i < 5 && w[6 + 3 * i] != ':'))
					break;
			}
			nc.dstmac_known = i == ETHER_ADDR_LEN;
		} else if (netcons_parse_inaddr(w, len, &nc.dst)) {
			nc.unicast = true;
		} else {
			printf("netcons: ignoring \"%.*s\"\n", (int)len, w);
		}
	}
	return true;
}

/*
 * Send console output through ifp from now on, after what the message
 * buffer holds.  The first interface to register is used.
 */
void
netcons_register(struct ifnet *ifp, const struct netcons_ops *ops,
    void *arg)
{
	long i, start, size;
	int s;

	if (nc.ops != NULL)
		return;

#ifndef NC_AUTH
	nc.noauth = true;		/* nothing to check with */
#endif
#ifdef NC_HAVE_BOOTINFO
	{
		const struct btinfo_netcons *bi =
		    lookup_bootinfo(BTINFO_NETCONS);

		if (bi != NULL && !netcons_configure(bi->spec))
			return;
	}
#endif
#ifdef NC_HAVE_BOOTARGS
	if (boot_args != NULL) {
		char *spec = get_bootconf_string(boot_args, "netcons");

		if (spec != NULL) {
			bool on = netcons_configure(spec);

			kmem_free(spec, strlen(spec) + 1);
			if (!on)
				return;
		}
	}
#endif

	/* Start with what the kernel has printed so far. */
	NC_LOCK(s);
	nc.head = nc.tail = 0;
	if (msgbufenabled && msgbufp->msg_magic == MSG_MAGIC) {
		size = msgbufp->msg_bufs;
		start = msgbufp->msg_bufx;
		for (i = 0; i < size; i++) {
			char c = msgbufp->msg_bufc[(start + i) % size];

			if (c != '\0')
				nc.ring[nc.head++ & (NC_RINGSZ - 1)] = c;
		}
		if (nc.head > NC_RINGSZ)
			nc.tail = nc.head - NC_RINGSZ;
	}
	memcpy(nc.enaddr, CLLADDR(ifp->if_sadl), ETHER_ADDR_LEN);
	strlcpy(nc.macstr, ether_sprintf(nc.enaddr), sizeof(nc.macstr));
#if defined(NC_HAVE_BOOTINFO) || defined(NC_HAVE_BOOTARGS)
	nc.nonce = (cpu_hascounter() ? cpu_counter32() : 0) ^
#else
	nc.nonce = 0 ^
#endif
	    (uint32_t)getticks() * 2654435761U ^
	    (nc.enaddr[2] << 24 | nc.enaddr[3] << 16 |
	     nc.enaddr[4] << 8 | nc.enaddr[5]);
	nc.ifp = ifp;
	nc.arg = arg;
	NC_UNLOCK(s);

	membar_producer();
	nc.ops = ops;
	cn_tap = netcons_putc;
	cn_writetap = netcons_write;
	if (nc.haskey || nc.noauth)
		cn_tapgetc = netcons_getc;

	if (!nc.callout_ready) {
		callout_init(&nc.retry, CALLOUT_MPSAFE);
		callout_setfunc(&nc.retry, netcons_retry, NULL);
		nc.callout_ready = true;
	}
	callout_schedule(&nc.retry, 1);

	if (nc.unicast)
		printf("netcons: console output to %d.%d.%d.%d port %d on "
		    "%s%s\n", (ntohl(nc.dst.s_addr) >> 24) & 0xff,
		    (ntohl(nc.dst.s_addr) >> 16) & 0xff,
		    (ntohl(nc.dst.s_addr) >> 8) & 0xff,
		    ntohl(nc.dst.s_addr) & 0xff, NETCONS_PORT, ifp->if_xname,
		    nc.noauth ? "" : nc.haskey ? ", signed commands" : "");
	else
		printf("netcons: console output broadcast to port %d on "
		    "%s%s\n", NETCONS_PORT, ifp->if_xname,
		    nc.noauth ? "" : nc.haskey ? ", signed commands" : "");
	if (nc.noauth)
		printf("netcons: WARNING: unsigned commands accepted: anyone "
		    "on this network can reset this machine\n");
}

void
netcons_deregister(struct ifnet *ifp)
{

	if (nc.ifp != ifp || nc.ops == NULL)
		return;
	cn_tap = NULL;
	cn_writetap = NULL;
	cn_tapgetc = NULL;
	callout_halt(&nc.retry, NULL);
	/*
	 * The send lock first: a send in progress finishes with the ops it
	 * started with, and a sender that takes the lock after this sees
	 * none (netcons_flush looks again once it holds the lock).
	 */
	while (atomic_cas_uint(&nc.sending, 0, 1) != 0)
		SPINLOCK_BACKOFF_HOOK;
	membar_acquire();
	nc.ops = NULL;
	nc.ifp = NULL;
	membar_release();
	nc.sending = 0;
}
