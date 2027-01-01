/*	$NetBSD$	*/

/*
 * Copyright (c) 2027 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The per-socket keepalive options, over loopback in a rump kernel.
 * They are given in seconds (tcp(4)).
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/sysctl.h>

#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/ip_var.h>
#include <netinet/tcp.h>
#include <netinet/tcp_timer.h>
#include <netinet/tcp_var.h>

#include <atf-c.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <unistd.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"

static void
set(int s, int level, int name, int value)
{

	RL(rump_sys_setsockopt(s, level, name, &value, sizeof(value)));
}

static unsigned
get(int s, int name)
{
	unsigned value;
	socklen_t len = sizeof(value);

	RL(rump_sys_getsockopt(s, IPPROTO_TCP, name, &value, &len));
	return value;
}

/* Keepalive probes sent by this kernel so far. */
static uint64_t
probes(void)
{
	const int mib[] = { CTL_NET, PF_INET, IPPROTO_TCP, TCPCTL_STATS };
	uint64_t stats[TCP_NSTATS];
	size_t len = sizeof(stats);

	RL(rump_sys___sysctl(mib, __arraycount(mib), stats, &len, NULL, 0));
	return stats[TCP_STAT_KEEPPROBE];
}

static int
listener(struct sockaddr_in *sin)
{
	socklen_t len = sizeof(*sin);
	int s;

	memset(sin, 0, sizeof(*sin));
	sin->sin_family = AF_INET;
	sin->sin_len = sizeof(*sin);
	sin->sin_addr.s_addr = htonl(INADDR_LOOPBACK);

	RL(s = rump_sys_socket(PF_INET, SOCK_STREAM, 0));
	RL(rump_sys_bind(s, (const struct sockaddr *)sin, sizeof(*sin)));
	RL(rump_sys_listen(s, 5));
	RL(rump_sys_getsockname(s, (struct sockaddr *)sin, &len));
	return s;
}

static void
connection(int *client, int *server)
{
	struct sockaddr_in sin;
	int s;

	s = listener(&sin);
	RL(*client = rump_sys_socket(PF_INET, SOCK_STREAM, 0));
	RL(rump_sys_connect(*client, (const struct sockaddr *)&sin,
	    sizeof(sin)));
	RL(*server = rump_sys_accept(s, NULL, NULL));
	RL(rump_sys_close(s));
}

ATF_TC(seconds);
ATF_TC_HEAD(seconds, tc)
{
	atf_tc_set_md_var(tc, "descr", "the times are in seconds");
}
ATF_TC_BODY(seconds, tc)
{
	unsigned value;
	int s;

	RL(rump_init());
	RL(s = rump_sys_socket(PF_INET, SOCK_STREAM, 0));

	ATF_CHECK_EQ(get(s, TCP_KEEPIDLE), 2 * 60 * 60);
	ATF_CHECK_EQ(get(s, TCP_KEEPINTVL), 75);
	ATF_CHECK_EQ(get(s, TCP_KEEPINIT), 75);

	set(s, IPPROTO_TCP, TCP_KEEPIDLE, 60);
	set(s, IPPROTO_TCP, TCP_KEEPINTVL, 10);
	set(s, IPPROTO_TCP, TCP_KEEPINIT, 30);
	ATF_CHECK_EQ(get(s, TCP_KEEPIDLE), 60);
	ATF_CHECK_EQ(get(s, TCP_KEEPINTVL), 10);
	ATF_CHECK_EQ(get(s, TCP_KEEPINIT), 30);

	value = 0;
	ATF_CHECK_ERRNO(EINVAL, rump_sys_setsockopt(s, IPPROTO_TCP,
	    TCP_KEEPIDLE, &value, sizeof(value)) == -1);
	value = UINT_MAX;
	ATF_CHECK_ERRNO(EINVAL, rump_sys_setsockopt(s, IPPROTO_TCP,
	    TCP_KEEPIDLE, &value, sizeof(value)) == -1);
}

ATF_TC(listener_stays);
ATF_TC_HEAD(listener_stays, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a listening socket with keepalive options goes on listening");
}
ATF_TC_BODY(listener_stays, tc)
{
	struct sockaddr_in sin;
	int s, c;

	RL(rump_init());
	s = listener(&sin);
	set(s, SOL_SOCKET, SO_KEEPALIVE, 1);
	set(s, IPPROTO_TCP, TCP_KEEPINTVL, 1);
	(void)sleep(3);

	RL(c = rump_sys_socket(PF_INET, SOCK_STREAM, 0));
	RL(rump_sys_connect(c, (const struct sockaddr *)&sin, sizeof(sin)));
	RL(rump_sys_accept(s, NULL, NULL));
}

ATF_TC(unconnected_stays);
ATF_TC_HEAD(unconnected_stays, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "options set before connect(2) do not use up the socket");
}
ATF_TC_BODY(unconnected_stays, tc)
{
	struct sockaddr_in sin;
	int s, c;

	RL(rump_init());
	s = listener(&sin);
	RL(c = rump_sys_socket(PF_INET, SOCK_STREAM, 0));
	set(c, SOL_SOCKET, SO_KEEPALIVE, 1);
	set(c, IPPROTO_TCP, TCP_KEEPINTVL, 1);
	(void)sleep(3);

	RL(rump_sys_connect(c, (const struct sockaddr *)&sin, sizeof(sin)));
	RL(rump_sys_accept(s, NULL, NULL));
}

ATF_TC(accepted_inherits);
ATF_TC_HEAD(accepted_inherits, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a connection gets the values of its listening socket");
}
ATF_TC_BODY(accepted_inherits, tc)
{
	struct sockaddr_in sin;
	int s, c, a;

	RL(rump_init());
	s = listener(&sin);
	set(s, IPPROTO_TCP, TCP_KEEPIDLE, 60);
	set(s, IPPROTO_TCP, TCP_KEEPINTVL, 10);
	set(s, IPPROTO_TCP, TCP_KEEPINIT, 30);
	RL(c = rump_sys_socket(PF_INET, SOCK_STREAM, 0));
	RL(rump_sys_connect(c, (const struct sockaddr *)&sin, sizeof(sin)));
	RL(a = rump_sys_accept(s, NULL, NULL));

	ATF_CHECK_EQ(get(a, TCP_KEEPIDLE), 60);
	ATF_CHECK_EQ(get(a, TCP_KEEPINTVL), 10);
	ATF_CHECK_EQ(get(a, TCP_KEEPINIT), 30);
}

ATF_TC(first_probe);
ATF_TC_HEAD(first_probe, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "setting the options does not bring the first probe forward");
}
ATF_TC_BODY(first_probe, tc)
{
	int c, s;

	RL(rump_init());
	connection(&c, &s);
	set(c, SOL_SOCKET, SO_KEEPALIVE, 1);
	set(c, IPPROTO_TCP, TCP_KEEPIDLE, 6);
	set(c, IPPROTO_TCP, TCP_KEEPINTVL, 1);

	(void)sleep(4);
	ATF_CHECK_EQ_MSG(probes(), 0, "probed before the idle time");
	(void)sleep(4);
	ATF_CHECK_MSG(probes() > 0, "not probed after the idle time");
}

ATF_TC(idle_time);
ATF_TC_HEAD(idle_time, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "an idle connection is probed after TCP_KEEPIDLE seconds");
}
ATF_TC_BODY(idle_time, tc)
{
	int c, s;
	char x = 'x';

	RL(rump_init());
	connection(&c, &s);
	set(c, SOL_SOCKET, SO_KEEPALIVE, 1);
	set(c, IPPROTO_TCP, TCP_KEEPIDLE, 6);
	/* What arrives starts the idle time anew. */
	ATF_REQUIRE_EQ(rump_sys_write(s, &x, 1), 1);
	ATF_REQUIRE_EQ(rump_sys_read(c, &x, 1), 1);

	(void)sleep(4);
	ATF_CHECK_EQ_MSG(probes(), 0, "probed before the idle time");
	(void)sleep(4);
	ATF_CHECK_MSG(probes() > 0, "not probed after the idle time");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, seconds);
	ATF_TP_ADD_TC(tp, listener_stays);
	ATF_TP_ADD_TC(tp, unconnected_stays);
	ATF_TP_ADD_TC(tp, accepted_inherits);
	ATF_TP_ADD_TC(tp, first_probe);
	ATF_TP_ADD_TC(tp, idle_time);
	return atf_no_error();
}
