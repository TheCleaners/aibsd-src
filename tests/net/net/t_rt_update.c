/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Several updates of one route at a time.
 *
 * An address that several interfaces have has one local route.  When it
 * is taken from one of them, the route is changed to another's
 * (rt_ifa_remlocal), and with options NET_MPSAFE that waits until
 * nobody else holds the route.  Two that do it at a time must not wait
 * for each other.
 *
 * This runs on the machine itself: rump kernels are built without
 * NET_MPSAFE.  If it fails, the routing table takes no more changes
 * until a reboot, so it needs the configuration variable run_unsafe.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <net/if.h>
#include <netinet/in.h>
#include <netinet/in_var.h>
#include <arpa/inet.h>

#include <atf-c.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	NIFS	5		/* the first one keeps the address */
#define	UNIT	9000		/* tap9000 and on */
#define	ADDR	"192.0.2.1"	/* TEST-NET-1 */
#define	SECONDS	20

static void
setname(char *name, int i)
{

	snprintf(name, IFNAMSIZ, "tap%d", UNIT + i);
}

static int
addaddr(int s, int i)
{
	struct in_aliasreq ifra;

	memset(&ifra, 0, sizeof(ifra));
	setname(ifra.ifra_name, i);
	ifra.ifra_addr.sin_len = sizeof(ifra.ifra_addr);
	ifra.ifra_addr.sin_family = AF_INET;
	ifra.ifra_addr.sin_addr.s_addr = inet_addr(ADDR);
	ifra.ifra_mask.sin_len = sizeof(ifra.ifra_mask);
	ifra.ifra_mask.sin_family = AF_INET;
	ifra.ifra_mask.sin_addr.s_addr = inet_addr("255.255.255.0");
	return ioctl(s, SIOCAIFADDR, &ifra);
}

static int
deladdr(int s, int i)
{
	struct ifreq ifr;
	struct sockaddr_in sin;

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = inet_addr(ADDR);
	memset(&ifr, 0, sizeof(ifr));
	setname(ifr.ifr_name, i);
	memcpy(&ifr.ifr_addr, &sin, sizeof(sin));
	return ioctl(s, SIOCDIFADDR, &ifr);
}

static void
destroy(int s)
{
	struct ifreq ifr;
	int i;

	for (i = 0; i < NIFS; i++) {
		memset(&ifr, 0, sizeof(ifr));
		setname(ifr.ifr_name, i);
		(void)ioctl(s, SIOCIFDESTROY, &ifr);
	}
}

ATF_TC_WITH_CLEANUP(samelocal);
ATF_TC_HEAD(samelocal, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Take one address from several interfaces at a time");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(samelocal, tc)
{
	volatile unsigned long *count;
	unsigned long total = 0;
	struct ifreq ifr;
	pid_t pid[NIFS];
	time_t end;
	int i, left, s;

	if (!atf_tc_get_config_var_as_bool_wd(tc, "run_unsafe", false))
		atf_tc_skip("run_unsafe is not set");

	count = mmap(NULL, NIFS * sizeof(*count), PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	ATF_REQUIRE(count != MAP_FAILED);
	ATF_REQUIRE((s = socket(AF_INET, SOCK_DGRAM, 0)) != -1);
	for (i = 0; i < NIFS; i++) {
		memset(&ifr, 0, sizeof(ifr));
		setname(ifr.ifr_name, i);
		if (ioctl(s, SIOCIFCREATE, &ifr) == -1) {
			if (i == 0)
				atf_tc_skip("no tap(4): %s", strerror(errno));
			atf_tc_fail("%s: %s", ifr.ifr_name, strerror(errno));
		}
	}
	ATF_REQUIRE_MSG(addaddr(s, 0) == 0, "%s", strerror(errno));

	end = time(NULL) + SECONDS;
	for (i = 1; i < NIFS; i++) {
		ATF_REQUIRE((pid[i] = fork()) != -1);
		if (pid[i] == 0) {
			while (time(NULL) < end) {
				/*
				 * Either may fail: a lookup misses a
				 * route that is being changed.
				 */
				(void)addaddr(s, i);
				if (deladdr(s, i) == 0)
					count[i]++;
			}
			_exit(0);
		}
	}

	/* Those that hang can't be killed: don't wait for them. */
	for (left = NIFS - 1; left > 0 && time(NULL) < end + 30; sleep(1)) {
		for (i = 1; i < NIFS; i++) {
			if (pid[i] == 0 ||
			    waitpid(pid[i], NULL, WNOHANG) != pid[i])
				continue;
			pid[i] = 0;
			left--;
		}
	}
	for (i = 1; i < NIFS; i++) {
		total += count[i];
		if (pid[i] != 0)
			(void)kill(pid[i], SIGKILL);
	}
	printf("%lu changes\n", total);
	ATF_REQUIRE_EQ_MSG(0, left, "%d processes hang", left);
	ATF_CHECK(total > 0);
}
ATF_TC_CLEANUP(samelocal, tc)
{
	int s;

	/* If it hung, this would too; atf-run has a timeout for that. */
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) != -1)
		destroy(s);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, samelocal);

	return atf_no_error();
}
