/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nd_probe_now(): two rump kernels on one shmif bus.  A neighbour that
 * is there answers the probes and is not lost; one that falls silent
 * is counted lost within the three probes; one never resolved, and
 * one given up, are not probed; a second burst at once is refused.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"

/* Hosts on the test network: 10.0.0.n and fd00::n. */
#define	ADDR_A	1
#define	ADDR_B	2
#define	ADDR_C	3	/* nobody */
#define	IFNAME	"shmif0"
#define	BUS	"ndprobe.bus"
#define	REACHABLE	1	/* ND_LLINFO_REACHABLE */

static double
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int af;		/* the family under test */

static int
boot(unsigned addr)
{
	int ifnum, error;

	if (rump_init() != 0)
		return -1;
	if ((error = rump_pub_shmif_create(BUS, &ifnum)) != 0)
		return error;
	rump_schedule();
	error = rumptest_nd_ifaddr(IFNAME, AF_INET, addr);
	if (error == 0 && af == AF_INET6)
		error = rumptest_nd_ifaddr(IFNAME, AF_INET6, addr);
	rump_unschedule();
	return error;
}

static int
state(unsigned addr)
{
	int st;

	rump_schedule();
	st = rumptest_nd_state(IFNAME, af, addr);
	rump_unschedule();
	return st;
}

static unsigned
lost(void)
{
	unsigned n;

	rump_schedule();
	n = rumptest_nd_lost(IFNAME);
	rump_unschedule();
	return n;
}

static int
probe(unsigned *np)
{
	int error;

	rump_schedule();
	error = rumptest_nd_probe_now(IFNAME, np);
	rump_unschedule();
	return error;
}

static void
send_to(unsigned addr)
{

	rump_schedule();
	(void)rumptest_nd_send(af, addr);
	rump_unschedule();
}

static void
probe_now_body(void)
{
	unsigned n, lost0, l;
	double t0, t;
	pid_t peer;
	int st, error;

	peer = fork();
	ATF_REQUIRE(peer != -1);
	if (peer == 0) {
		if (boot(ADDR_B) != 0)
			_exit(1);
		for (;;)
			pause();
	}
	error = boot(ADDR_A);
	ATF_REQUIRE_MSG(error == 0, "boot: error %d", error);

	/* The neighbour is resolved and reachable. */
	st = -100;
	for (t0 = now(); now() - t0 < 10;) {
		send_to(ADDR_B);
		usleep(200000);
		if ((st = state(ADDR_B)) == REACHABLE)
			break;
	}
	if (st != REACHABLE) {
		kill(peer, SIGKILL);
		atf_tc_fail("the peer is not reachable (state %d)", st);
	}
	lost0 = lost();

	/* It is there: probed, answers, nothing lost. */
	error = probe(&n);
	ATF_CHECK_EQ(error, 0);
	ATF_CHECK_EQ(n, 1);
	/* A second burst at once is refused. */
	error = probe(&n);
	ATF_CHECK(error != 0);
	ATF_CHECK_EQ(n, 0);
	sleep(5);
	ATF_CHECK_EQ(lost(), lost0);
	ATF_CHECK_EQ(state(ADDR_B), REACHABLE);

	/* One never resolved is not probed and not lost. */
	send_to(ADDR_C);
	sleep(1);
	error = probe(&n);
	ATF_CHECK_EQ(error, 0);
	ATF_CHECK_EQ(n, 1);
	sleep(5);
	ATF_CHECK_EQ(lost(), lost0);

	/* It falls silent: probed, lost within the three probes. */
	kill(peer, SIGSTOP);
	error = probe(&n);
	ATF_CHECK_EQ(error, 0);
	ATF_CHECK_EQ(n, 1);
	l = lost0;
	for (t0 = now(); (t = now() - t0) < 8; usleep(50000)) {
		if ((l = lost()) != lost0)
			break;
	}
	ATF_CHECK_EQ(l, lost0 + 1);
	ATF_CHECK_MSG(t > 2.0 && t < 4.5, "lost after %.2f s", t);

	/* Given up, it is not one to probe. */
	sleep(5);
	error = probe(&n);
	ATF_CHECK_EQ(error, 0);
	ATF_CHECK_EQ(n, 0);
	ATF_CHECK_EQ(lost(), lost0 + 1);

	kill(peer, SIGKILL);
	(void)waitpid(peer, &st, 0);
}

ATF_TC(probe_now);
ATF_TC_HEAD(probe_now, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "nd_probe_now: neighbours in use are probed; the silent are lost "
	    "(ARP)");
	atf_tc_set_md_var(tc, "timeout", "60");
}

ATF_TC_BODY(probe_now, tc)
{

	af = AF_INET;
	probe_now_body();
}

ATF_TC(probe_now_inet6);
ATF_TC_HEAD(probe_now_inet6, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "nd_probe_now: neighbours in use are probed; the silent are lost "
	    "(IPv6 neighbour discovery)");
	atf_tc_set_md_var(tc, "timeout", "60");
}

ATF_TC_BODY(probe_now_inet6, tc)
{

	af = AF_INET6;
	probe_now_body();
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, probe_now);
	ATF_TP_ADD_TC(tp, probe_now_inet6);

	return atf_no_error();
}
