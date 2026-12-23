/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <net/if.h>
#include <netinet/in.h>

#include <atf-c.h>
#include <err.h>
#include <errno.h>
#include <ifaddrs.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	IFFILE	"interface"
#define	NADDRS	200

/*
 * Add NADDRS addresses to the interface and take them away, for as long
 * as the test runs.
 */
static void
churn(const char *ifname)
{
	struct ifaliasreq add;
	struct ifreq del;
	struct sockaddr_in sin;
	int i, s;

	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) == -1)
		err(1, "socket");
	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	while (getppid() != 1) {
		for (i = 1; i <= NADDRS; i++) {
			memset(&add, 0, sizeof(add));
			strlcpy(add.ifra_name, ifname, sizeof(add.ifra_name));
			/* 198.18.0.0/15 is for tests (RFC 2544). */
			sin.sin_addr.s_addr = htonl(0xc6120000 + i);
			memcpy(&add.ifra_addr, &sin, sizeof(sin));
			sin.sin_addr.s_addr = htonl(0xffffffff);
			memcpy(&add.ifra_mask, &sin, sizeof(sin));
			if (ioctl(s, SIOCAIFADDR, &add) == -1)
				err(1, "SIOCAIFADDR");
		}
		for (i = 1; i <= NADDRS; i++) {
			memset(&del, 0, sizeof(del));
			strlcpy(del.ifr_name, ifname, sizeof(del.ifr_name));
			sin.sin_addr.s_addr = htonl(0xc6120000 + i);
			memcpy(&del.ifr_addr, &sin, sizeof(sin));
			if (ioctl(s, SIOCDIFADDR, &del) == -1)
				err(1, "SIOCDIFADDR");
		}
	}
}

ATF_TC_WITH_CLEANUP(growing);
ATF_TC_HEAD(growing, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "getifaddrs(3) succeeds while addresses come and go");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(growing, tc)
{
	struct timespec now, end;
	struct ifaddrs *ifa, *i;
	struct ifreq ifr;
	unsigned calls = 0, most = 0, n;
	pid_t pid;
	FILE *fp;
	int s, status, unit;

	ATF_REQUIRE((s = socket(AF_INET, SOCK_DGRAM, 0)) != -1);
	for (unit = 100; unit < 200; unit++) {
		memset(&ifr, 0, sizeof(ifr));
		snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "lo%d", unit);
		if (ioctl(s, SIOCIFCREATE, &ifr) == 0)
			break;
		ATF_REQUIRE_MSG(errno == EEXIST, "SIOCIFCREATE: %s",
		    strerror(errno));
	}
	ATF_REQUIRE(unit < 200);
	ATF_REQUIRE((fp = fopen(IFFILE, "w")) != NULL);
	fprintf(fp, "%s\n", ifr.ifr_name);
	fclose(fp);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		churn(ifr.ifr_name);
		_exit(1);
	}

	clock_gettime(CLOCK_MONOTONIC, &end);
	end.tv_sec += 5;
	do {
		ATF_REQUIRE_MSG(getifaddrs(&ifa) == 0,
		    "getifaddrs, call %u: %s", calls + 1, strerror(errno));
		for (n = 0, i = ifa; i != NULL; i = i->ifa_next)
			n++;
		if (n > most)
			most = n;
		freeifaddrs(ifa);
		calls++;
		clock_gettime(CLOCK_MONOTONIC, &now);
	} while (timespeccmp(&now, &end, <));

	/* The other process was at it all the time. */
	ATF_REQUIRE_EQ(waitpid(pid, &status, WNOHANG), 0);
	ATF_REQUIRE_EQ(kill(pid, SIGKILL), 0);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	printf("%u calls, up to %u entries\n", calls, most);
	ATF_CHECK(most > NADDRS / 4);
}

ATF_TC_CLEANUP(growing, tc)
{
	struct ifreq ifr;
	FILE *fp;
	int s;

	if ((fp = fopen(IFFILE, "r")) == NULL)
		return;
	memset(&ifr, 0, sizeof(ifr));
	if (fscanf(fp, "%15s", ifr.ifr_name) == 1 &&
	    (s = socket(AF_INET, SOCK_DGRAM, 0)) != -1)
		(void)ioctl(s, SIOCIFDESTROY, &ifr);
	fclose(fp);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, growing);
	return atf_no_error();
}
