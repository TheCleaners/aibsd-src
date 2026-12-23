/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Packets of one sender through the loopback interface arrive in the order
 * in which they were sent, whichever CPU the sender is on.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include <atf-c.h>
#include <err.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"

#define	NCPU	4
#define	NBUSY	(NCPU + 2)
#define	BURST	32		/* far below what the socket buffer holds */
#define	SECONDS	10

static atomic_bool done;

/* Keeps the CPUs busy, so that the sender has to move. */
static void *
busy(void *arg)
{

	RZ(rump_pub_lwproc_newlwp(rump_sys_getpid()));
	while (!done)
		(void)rump_sys_getppid();
	rump_pub_lwproc_releaselwp();
	return NULL;
}

ATF_TC(udp);
ATF_TC_HEAD(udp, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "UDP packets through lo0 stay in order when the sender changes "
	    "its CPU");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(udp, tc)
{
	struct sockaddr_in sin;
	struct timeval tv = { .tv_sec = 20 };
	socklen_t len = sizeof(sin);
	pthread_t t[NBUSY];
	uint32_t seq = 0, want = 0, got;
	unsigned early = 0;
	time_t end;
	int r, s;

	ATF_REQUIRE_EQ(setenv("RUMP_NCPU", "4", 1), 0);
	RZ(rump_init());

	RL(r = rump_sys_socket(PF_INET, SOCK_DGRAM, 0));
	RL(s = rump_sys_socket(PF_INET, SOCK_DGRAM, 0));
	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	RL(rump_sys_bind(r, (struct sockaddr *)&sin, sizeof(sin)));
	RL(rump_sys_getsockname(r, (struct sockaddr *)&sin, &len));
	RL(rump_sys_connect(s, (struct sockaddr *)&sin, sizeof(sin)));
	RL(rump_sys_setsockopt(r, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)));

	for (size_t i = 0; i < NBUSY; i++)
		RZ(pthread_create(&t[i], NULL, busy, NULL));

	end = time(NULL) + SECONDS;
	while (time(NULL) < end) {
		for (int i = 0; i < BURST; i++, seq++)
			ATF_REQUIRE_EQ(rump_sys_write(s, &seq, sizeof(seq)),
			    (ssize_t)sizeof(seq));
		for (int i = 0; i < BURST; i++, want++) {
			ATF_REQUIRE_EQ_MSG(rump_sys_read(r, &got, sizeof(got)),
			    (ssize_t)sizeof(got), "packet %d of the burst "
			    "from %u is lost: %s", i, seq - BURST,
			    strerror(errno));
			if (got != want && early++ < 5)
				atf_tc_fail_nonfatal("packet %u came in the "
				    "place of %u", got, want);
		}
	}
	done = true;
	for (size_t i = 0; i < NBUSY; i++)
		RZ(pthread_join(t[i], NULL));
	printf("%u packets, %u out of place\n", seq, early);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, udp);
	return atf_no_error();
}
