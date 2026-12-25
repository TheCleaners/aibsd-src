/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Send a neighbor solicitation as is, with any source address and any
 * source link-layer address option, and show the advertisement that
 * answers it, link-layer header included.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <net/bpf.h>
#include <net/if.h>
#include <net/if_ether.h>

#include <netinet/in.h>
#include <netinet/icmp6.h>
#include <netinet/ip6.h>

#include <arpa/inet.h>

#include <err.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define OPTLEN		8	/* option header and an Ethernet address */
#define NDLEN		(sizeof(struct nd_neighbor_solicit) + OPTLEN)

static void __dead
usage(void)
{

	fprintf(stderr, "usage: %s [-l lladdr | -n] [-u dst-lladdr] [-b bpf] "
	    "[-w seconds] interface lladdr source target\n", getprogname());
	exit(2);
}

static void
get_lladdr(const char *s, uint8_t *lladdr)
{
	unsigned int b[ETHER_ADDR_LEN];
	size_t i;
	char c;

	if (sscanf(s, "%x:%x:%x:%x:%x:%x%c", &b[0], &b[1], &b[2], &b[3], &b[4],
	    &b[5], &c) != ETHER_ADDR_LEN)
		errx(2, "%s: bad link-layer address", s);
	for (i = 0; i < ETHER_ADDR_LEN; i++)
		lladdr[i] = (uint8_t)b[i];
}

static void
get_addr(const char *s, struct in6_addr *addr)
{

	if (inet_pton(AF_INET6, s, addr) != 1)
		errx(2, "%s: bad address", s);
}

/* The checksum of an ICMPv6 message, 0 if the one in it is right. */
static uint16_t
cksum(const struct ip6_hdr *ip6, const uint8_t *data, size_t len)
{
	uint8_t pseudo[2 * sizeof(struct in6_addr) + 8] = { 0 };
	uint32_t sum = 0;
	size_t i;

	memcpy(pseudo, &ip6->ip6_src, sizeof(ip6->ip6_src));
	memcpy(pseudo + 16, &ip6->ip6_dst, sizeof(ip6->ip6_dst));
	pseudo[34] = (uint8_t)(len >> 8);
	pseudo[35] = (uint8_t)len;
	pseudo[39] = IPPROTO_ICMPV6;
	for (i = 0; i < sizeof(pseudo); i++)
		sum += (uint32_t)pseudo[i] << (i % 2 == 0 ? 8 : 0);
	for (i = 0; i < len; i++)
		sum += (uint32_t)data[i] << (i % 2 == 0 ? 8 : 0);
	while (sum >> 16 != 0)
		sum = (sum & 0xffff) + (sum >> 16);
	return htons((uint16_t)~sum);
}

static int
open_bpf(const char *path, const char *ifname, u_int *buflen)
{
	struct ifreq ifr;
	u_int on = 1;
	int fd;

	if ((fd = open(path, O_RDWR)) == -1)
		err(2, "%s", path);
	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
	if (ioctl(fd, BIOCIMMEDIATE, &on) == -1 ||
	    ioctl(fd, BIOCSETIF, &ifr) == -1 ||
	    ioctl(fd, BIOCPROMISC, NULL) == -1 ||
	    ioctl(fd, BIOCSHDRCMPLT, &on) == -1 ||
	    ioctl(fd, BIOCGBLEN, buflen) == -1)
		err(2, "%s: %s", path, ifname);
	return fd;
}

/* If this frame advertises the target, show it. */
static bool
show(const uint8_t *frame, size_t len, const struct in6_addr *target)
{
	struct ether_header eh;
	struct ip6_hdr ip6;
	struct nd_neighbor_advert na;
	char src[INET6_ADDRSTRLEN], dst[INET6_ADDRSTRLEN];
	const uint8_t *icmp = frame + sizeof(eh) + sizeof(ip6);
	size_t plen;
	uint32_t flags;

	if (len < sizeof(eh) + sizeof(ip6) + sizeof(na))
		return false;
	memcpy(&eh, frame, sizeof(eh));
	memcpy(&ip6, frame + sizeof(eh), sizeof(ip6));
	memcpy(&na, icmp, sizeof(na));
	if (eh.ether_type != htons(ETHERTYPE_IPV6) ||
	    ip6.ip6_nxt != IPPROTO_ICMPV6 ||
	    na.nd_na_type != ND_NEIGHBOR_ADVERT ||
	    !IN6_ARE_ADDR_EQUAL(&na.nd_na_target, target))
		return false;
	plen = ntohs(ip6.ip6_plen);
	if (plen < sizeof(na) || plen > len - sizeof(eh) - sizeof(ip6))
		return false;

	inet_ntop(AF_INET6, &ip6.ip6_src, src, sizeof(src));
	inet_ntop(AF_INET6, &ip6.ip6_dst, dst, sizeof(dst));
	flags = na.nd_na_flags_reserved;
	printf("from %s", ether_ntoa((struct ether_addr *)eh.ether_shost));
	printf(" to %s", ether_ntoa((struct ether_addr *)eh.ether_dhost));
	printf(" source %s destination %s hops %u flags %s%s%s", src, dst,
	    ip6.ip6_hlim, (flags & ND_NA_FLAG_ROUTER) != 0 ? "R" : "",
	    (flags & ND_NA_FLAG_SOLICITED) != 0 ? "S" : "",
	    (flags & ND_NA_FLAG_OVERRIDE) != 0 ? "O" : "");
	if (plen >= sizeof(na) + OPTLEN &&
	    icmp[sizeof(na)] == ND_OPT_TARGET_LINKADDR) {
		struct ether_addr ea;

		memcpy(&ea, icmp + sizeof(na) + 2, sizeof(ea));
		printf(" lladdr %s", ether_ntoa(&ea));
	}
	printf("%s\n", cksum(&ip6, icmp, plen) == 0 ? "" : " BAD CHECKSUM");
	return true;
}

int
main(int argc, char *argv[])
{
	uint8_t frame[sizeof(struct ether_header) + sizeof(struct ip6_hdr) +
	    NDLEN] = { 0 };
	uint8_t nd[NDLEN] = { 0 };
	struct ether_header eh;
	struct ip6_hdr ip6;
	struct nd_neighbor_solicit ns;
	struct in6_addr target;
	uint8_t optaddr[ETHER_ADDR_LEN];
	struct pollfd pfd;
	const char *bpf = "/dev/bpf", *opt = NULL, *unicast = NULL;
	bool noopt = false;
	time_t end;
	size_t ndlen;
	uint8_t *buf;
	uint16_t sum;
	u_int buflen;
	int c, fd, secs = 2;

	while ((c = getopt(argc, argv, "b:l:nu:w:")) != -1) {
		switch (c) {
		case 'b':
			bpf = optarg;
			break;
		case 'l':
			opt = optarg;
			break;
		case 'n':
			noopt = true;
			break;
		case 'u':
			unicast = optarg;
			break;
		case 'w':
			secs = atoi(optarg);
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc != 4 || (noopt && opt != NULL))
		usage();

	get_lladdr(argv[1], eh.ether_shost);
	get_lladdr(opt != NULL ? opt : argv[1], optaddr);
	get_addr(argv[3], &target);

	memset(&ip6, 0, sizeof(ip6));
	get_addr(argv[2], &ip6.ip6_src);
	if (unicast != NULL) {
		get_lladdr(unicast, eh.ether_dhost);
		ip6.ip6_dst = target;
	} else {
		/* The solicited-node multicast address. */
		get_addr("ff02::1:ff00:0", &ip6.ip6_dst);
		memcpy(&ip6.ip6_dst.s6_addr[13], &target.s6_addr[13], 3);
		eh.ether_dhost[0] = eh.ether_dhost[1] = 0x33;
		memcpy(&eh.ether_dhost[2], &ip6.ip6_dst.s6_addr[12], 4);
	}

	memset(&ns, 0, sizeof(ns));
	ns.nd_ns_type = ND_NEIGHBOR_SOLICIT;
	ns.nd_ns_target = target;
	memcpy(nd, &ns, sizeof(ns));
	ndlen = sizeof(ns);
	if (!noopt) {
		nd[ndlen] = ND_OPT_SOURCE_LINKADDR;
		nd[ndlen + 1] = OPTLEN / 8;
		memcpy(nd + ndlen + 2, optaddr, sizeof(optaddr));
		ndlen += OPTLEN;
	}

	ip6.ip6_vfc = IPV6_VERSION;
	ip6.ip6_plen = htons((uint16_t)ndlen);
	ip6.ip6_nxt = IPPROTO_ICMPV6;
	ip6.ip6_hlim = 255;
	sum = cksum(&ip6, nd, ndlen);
	memcpy(nd + offsetof(struct nd_neighbor_solicit, nd_ns_cksum), &sum,
	    sizeof(sum));

	fd = open_bpf(bpf, argv[0], &buflen);
	pfd.fd = fd;
	pfd.events = POLLIN;
	if ((buf = malloc(buflen)) == NULL)
		err(2, "malloc");

	/*
	 * Going promiscuous resets the interface, and shmif(4) then gets the
	 * last packet on its bus again together with the next one.  Have
	 * that over with, by a frame that nobody understands.
	 */
	eh.ether_type = htons(0x88b5);	/* for local experiments */
	memcpy(frame, &eh, sizeof(eh));
	if (write(fd, frame, sizeof(eh) + sizeof(ip6) + ndlen) == -1)
		err(2, "write");
	while (poll(&pfd, 1, 300) > 0) {
		if (read(fd, buf, buflen) == -1)
			err(2, "read");
	}

	eh.ether_type = htons(ETHERTYPE_IPV6);
	memcpy(frame, &eh, sizeof(eh));
	memcpy(frame + sizeof(eh), &ip6, sizeof(ip6));
	memcpy(frame + sizeof(eh) + sizeof(ip6), nd, ndlen);
	if (write(fd, frame, sizeof(eh) + sizeof(ip6) + ndlen) == -1)
		err(2, "write");

	for (end = time(NULL) + secs; time(NULL) <= end;) {
		struct bpf_hdr bh;
		ssize_t n;
		size_t off;

		if (poll(&pfd, 1, 200) <= 0)
			continue;
		if ((n = read(fd, buf, buflen)) == -1)
			err(2, "read");
		for (off = 0; off + sizeof(bh) <= (size_t)n;
		    off += BPF_WORDALIGN(bh.bh_hdrlen + bh.bh_caplen)) {
			memcpy(&bh, buf + off, sizeof(bh));
			if (bh.bh_hdrlen + (size_t)bh.bh_caplen >
			    (size_t)n - off)
				break;
			if (show(buf + off + bh.bh_hdrlen, bh.bh_caplen,
			    &target))
				return 0;
		}
	}
	printf("no answer\n");
	return 1;
}
