#include <sys/cdefs.h>
__RCSID("$NetBSD: t_udp.c,v 1.2 2013/01/06 02:22:50 christos Exp $");

#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip6.h>
#include <netinet/icmp6.h>
#include <netinet/udp.h>

#include <netdb.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#include <atf-c.h>

static const char msg[] = "sendto test";

static void
sendit(int family)
{
	struct addrinfo hints;
	struct addrinfo *res;
	int             S, s;
	int             e;

	/* lookup localhost addr, depending on argv[1] */
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = SOCK_DGRAM;
	hints.ai_protocol = IPPROTO_UDP;
	hints.ai_flags = 0;

	e = getaddrinfo("localhost", "9999", &hints, &res);
	ATF_REQUIRE_MSG(e == 0, "getaddrinfo AF=%d: %s", family,
	    gai_strerror(e));

	/* server socket */
	S = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	ATF_REQUIRE_MSG(S >= 0, "server-socket AF=%d: %s", family,
	    strerror(errno));

	e = bind(S, res->ai_addr, res->ai_addrlen);
	ATF_REQUIRE_MSG(e == 0, "bind AF=%d: %s", family,
	    strerror(errno));

	/* client socket */
	s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	ATF_REQUIRE_MSG(s >= 0, "client-socket AF=%d: %s", family,
	    strerror(errno));

	/* sendto */
	e = sendto(s, msg, sizeof(msg), 0, res->ai_addr, res->ai_addrlen);
	ATF_REQUIRE_MSG(e == sizeof(msg), "sendto(1) AF=%d: %s", family,
	    strerror(errno));

	e = sendto(s, msg, sizeof(msg), 0, res->ai_addr, res->ai_addrlen);
	ATF_REQUIRE_MSG(e == sizeof(msg), "sendto(2) AF=%d: %s", family,
	    strerror(errno));

	/* connect + send */
	e = connect(s, res->ai_addr, res->ai_addrlen);
	ATF_REQUIRE_MSG(e == 0, "connect(1) AF=%d: %s", family,
	    strerror(errno));

	e = send(s, msg, sizeof(msg), 0);
	ATF_REQUIRE_MSG(e == sizeof(msg), "send(1) AF=%d: %s", family,
	    strerror(errno));

	e = connect(s, res->ai_addr, res->ai_addrlen);
	ATF_REQUIRE_MSG(e == 0, "connect(2) AF=%d: %s", family,
	    strerror(errno));

	e = send(s, msg, sizeof(msg), 0);
	ATF_REQUIRE_MSG(e == sizeof(msg), "send(2) AF=%d: %s", family,
	    strerror(errno));

	close(s);
}

ATF_TC(udp4_send);
ATF_TC_HEAD(udp4_send, tc)
{

	atf_tc_set_md_var(tc, "descr", "Check that inet4 udp send works both"
	    " for connected and unconnected sockets");
}

ATF_TC_BODY(udp4_send, tc)
{
	sendit(AF_INET);
}

ATF_TC(udp6_send);
ATF_TC_HEAD(udp6_send, tc)
{

	atf_tc_set_md_var(tc, "descr", "Check that inet6 udp send works both"
	    " for connected and unconnected sockets");
}

ATF_TC_BODY(udp6_send, tc)
{
	sendit(AF_INET6);
}

/*
 * An ICMPv6 error is for the socket whose ports it quotes.  Port 0 is
 * nobody's, not everybody's.
 */
ATF_TC(udp6_error_ports);
ATF_TC_HEAD(udp6_error_ports, tc)
{

	atf_tc_set_md_var(tc, "descr", "Check that an ICMPv6 error reaches"
	    " only the socket whose ports it quotes");
	atf_tc_set_md_var(tc, "require.user", "root");
}

static int
quote(int raw, const struct sockaddr_in6 *local,
    const struct sockaddr_in6 *peer, in_port_t sport, in_port_t dport, int s)
{
	struct {
		struct icmp6_hdr icmp;
		struct ip6_hdr ip;
		struct udphdr udp;
		char data[32];
	} p;
	struct sockaddr_in6 to = *local;
	socklen_t len;
	int error;

	memset(&p, 0, sizeof(p));
	p.icmp.icmp6_type = ICMP6_DST_UNREACH;
	p.icmp.icmp6_code = ICMP6_DST_UNREACH_NOPORT;
	p.ip.ip6_vfc = IPV6_VERSION;
	p.ip.ip6_plen = htons(sizeof(p.udp) + sizeof(p.data));
	p.ip.ip6_nxt = IPPROTO_UDP;
	p.ip.ip6_hlim = 64;
	p.ip.ip6_src = local->sin6_addr;
	p.ip.ip6_dst = peer->sin6_addr;
	p.udp.uh_sport = sport;
	p.udp.uh_dport = dport;
	p.udp.uh_ulen = p.ip.ip6_plen;
	to.sin6_port = 0;
	ATF_REQUIRE(sendto(raw, &p, sizeof(p), 0, (struct sockaddr *)&to,
	    sizeof(to)) == (ssize_t)sizeof(p));

	/* Loopback delivery is asynchronous. */
	for (int i = 0; i < 20; i++) {
		len = sizeof(error);
		ATF_REQUIRE(getsockopt(s, SOL_SOCKET, SO_ERROR, &error,
		    &len) == 0);
		if (error != 0)
			break;
		usleep(10000);
	}
	return error;
}

ATF_TC_BODY(udp6_error_ports, tc)
{
	struct sockaddr_in6 peer, local;
	socklen_t len = sizeof(peer);
	in_port_t sport, dport;
	int r, s, raw;

	memset(&peer, 0, sizeof(peer));
	peer.sin6_family = AF_INET6;
	peer.sin6_len = sizeof(peer);
	peer.sin6_addr = in6addr_loopback;
	ATF_REQUIRE((r = socket(AF_INET6, SOCK_DGRAM, 0)) != -1);
	ATF_REQUIRE(bind(r, (struct sockaddr *)&peer, len) == 0);
	ATF_REQUIRE(getsockname(r, (struct sockaddr *)&peer, &len) == 0);
	ATF_REQUIRE((s = socket(AF_INET6, SOCK_DGRAM, 0)) != -1);
	ATF_REQUIRE(connect(s, (struct sockaddr *)&peer, len) == 0);
	ATF_REQUIRE(getsockname(s, (struct sockaddr *)&local, &len) == 0);
	ATF_REQUIRE((raw = socket(AF_INET6, SOCK_RAW, IPPROTO_ICMPV6)) != -1);
	sport = local.sin6_port;
	dport = peer.sin6_port;

	ATF_CHECK_EQ(quote(raw, &local, &peer, 0, 0, s), 0);
	ATF_CHECK_EQ(quote(raw, &local, &peer, 0, dport, s), 0);
	ATF_CHECK_EQ(quote(raw, &local, &peer, sport, 0, s), 0);
	ATF_CHECK_EQ(quote(raw, &local, &peer, sport ^ htons(1), dport, s), 0);
	ATF_CHECK_EQ(quote(raw, &local, &peer, sport, dport, s), ECONNREFUSED);

	close(raw);
	close(s);
	close(r);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, udp4_send);
	ATF_TP_ADD_TC(tp, udp6_send);
	ATF_TP_ADD_TC(tp, udp6_error_ports);
	return atf_no_error();
}
