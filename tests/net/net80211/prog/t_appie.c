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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Application information elements handed to a vap from memory that is
 * mapped but not in core.  The stack copies the element in with the
 * com lock held; the request holds the pages in memory around that so
 * that the copy cannot sleep for them.  Runs on a kernel with wtap(4)
 * and the 802.11 stack that goes with it.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>

#include <net/if.h>

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

/*
 * The requests of the stack, whose headers are not installed yet:
 * sys/net80211/dist/net80211/ieee80211_ioctl.h.
 */
struct ieee80211req {
	char		i_name[IFNAMSIZ];
	uint16_t	i_type;
	int16_t		i_val;
	uint16_t	i_len;
	void		*i_data;
};
#define	SIOCS80211		 _IOW('i', 234, struct ieee80211req)
#define	SIOCG80211		_IOWR('i', 235, struct ieee80211req)
#define	IEEE80211_IOC_APPIE	95
#define	IEEE80211_MAX_APPIE	1024

struct ieee80211_clone_params {
	char		icp_parent[IFNAMSIZ];
	uint16_t	icp_opmode;
	uint16_t	icp_flags;
	uint8_t		icp_bssid[6];
	uint8_t		icp_macaddr[6];
};
#define	IEEE80211_M_STA		1

/* A management frame's type and subtype: probe request. */
#define	FC0_PROBE_REQ		0x40

#define	RADIO	7		/* wtap7 */

static int sock = -1;
static char vapname[IFNAMSIZ];

static void
radio(const char *what)
{
	int id = RADIO;

	(void)sysctlbyname(what, NULL, NULL, &id, sizeof(id));
}

static void
setup(void)
{
	struct ieee80211_clone_params cp;
	struct if_cclonearg req;
	int id = RADIO;

	if (sysctlbyname("net.wtap.create", NULL, NULL, &id, sizeof(id))
	    == -1) {
		if (errno == ENOENT)
			atf_tc_skip("no wtap(4) in this kernel");
		atf_tc_fail("net.wtap.create: %s", strerror(errno));
	}
	ATF_REQUIRE((sock = socket(AF_INET, SOCK_DGRAM, 0)) != -1);

	memset(&cp, 0, sizeof(cp));
	snprintf(cp.icp_parent, sizeof(cp.icp_parent), "wtap%d", RADIO);
	cp.icp_opmode = IEEE80211_M_STA;
	memset(&req, 0, sizeof(req));
	strlcpy(req.ifr_name, "wlan", sizeof(req.ifr_name));
	req.ifc_arg_size = sizeof(cp);
	req.ifc_args = &cp;
	ATF_REQUIRE_MSG(ioctl(sock, SIOCIFCREATEARGS, &req) == 0,
	    "create a vap: %s", strerror(errno));
	strlcpy(vapname, req.ifr_name, sizeof(vapname));
}

static int
appie(u_long cmd, void *data, size_t len)
{
	struct ieee80211req ireq;

	memset(&ireq, 0, sizeof(ireq));
	strlcpy(ireq.i_name, vapname, sizeof(ireq.i_name));
	ireq.i_type = IEEE80211_IOC_APPIE;
	ireq.i_val = FC0_PROBE_REQ;
	ireq.i_data = data;
	ireq.i_len = len;
	return ioctl(sock, cmd, &ireq) == -1 ? errno : 0;
}

static bool
incore(void *p, size_t len)
{
	char vec[8];
	size_t i, n = howmany(len, (size_t)sysconf(_SC_PAGESIZE));

	ATF_REQUIRE(n <= sizeof(vec));
	ATF_REQUIRE(mincore(p, len, vec) == 0);
	for (i = 0; i < n; i++) {
		if (vec[i] != 0)
			return true;
	}
	return false;
}

ATF_TC_WITH_CLEANUP(appie_not_resident);
ATF_TC_HEAD(appie_not_resident, tc)
{

	atf_tc_set_md_var(tc, "descr", "an application IE is taken from "
	    "pages that are mapped but not in core, anonymous and of a "
	    "file, across a page boundary; what is not mapped is refused");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(appie_not_resident, tc)
{
	const size_t pgsz = sysconf(_SC_PAGESIZE);
	const size_t len = 200;
	uint8_t pat[2 * 4096 + 4096], got[IEEE80211_MAX_APPIE];
	uint8_t *anon, *filep, *ie;
	size_t i;
	int fd, round;

	ATF_REQUIRE(2 * pgsz <= sizeof(pat));
	setup();

	/* Anonymous memory nobody has touched: nothing but zeroes. */
	for (round = 0; round < 50; round++) {
		anon = mmap(NULL, 2 * pgsz, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		ATF_REQUIRE(anon != MAP_FAILED);
		ie = anon + pgsz - len / 2;
		ATF_CHECK(!incore(anon, 2 * pgsz));
		ATF_REQUIRE_EQ_MSG(appie(SIOCS80211, ie, len), 0,
		    "set from untouched memory: %s", strerror(errno));
		memset(got, 0xa5, sizeof(got));
		ATF_REQUIRE_EQ(appie(SIOCG80211, got, len), 0);
		for (i = 0; i < len; i++)
			ATF_REQUIRE_EQ_MSG(got[i], 0, "byte %zu", i);
		ATF_REQUIRE(munmap(anon, 2 * pgsz) == 0);
	}

	/* A file: vendor elements with a pattern, read through a map. */
	for (i = 0; i < sizeof(pat); i++)
		pat[i] = (uint8_t)(i * 7 + 3);
	ATF_REQUIRE((fd = open("ie", O_RDWR | O_CREAT | O_TRUNC, 0600))
	    != -1);
	ATF_REQUIRE(write(fd, pat, 2 * pgsz) == (ssize_t)(2 * pgsz));
	ATF_REQUIRE(fsync(fd) == 0);
	for (round = 0; round < 50; round++) {
		filep = mmap(NULL, 2 * pgsz, PROT_READ, MAP_FILE | MAP_SHARED,
		    fd, 0);
		ATF_REQUIRE(filep != MAP_FAILED);
		ie = filep + pgsz - len / 2 - round;
		ATF_REQUIRE_EQ_MSG(appie(SIOCS80211, ie, len), 0,
		    "set from a mapped file: %s", strerror(errno));
		memset(got, 0xa5, sizeof(got));
		ATF_REQUIRE_EQ(appie(SIOCG80211, got, len), 0);
		ATF_REQUIRE(memcmp(got, pat + pgsz - len / 2 - round, len)
		    == 0);
		ATF_REQUIRE(munmap(filep, 2 * pgsz) == 0);
	}
	(void)close(fd);

	/* Memory that ends before the element does, and none at all. */
	anon = mmap(NULL, 2 * pgsz, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE(anon != MAP_FAILED);
	ATF_REQUIRE(munmap(anon + pgsz, pgsz) == 0);
	ATF_CHECK_EQ(appie(SIOCS80211, anon + pgsz - len / 2, len), EFAULT);
	ATF_CHECK_EQ(appie(SIOCS80211, anon + pgsz, len), EFAULT);
	/* Too long an element is refused before anything is read. */
	ATF_CHECK_EQ(appie(SIOCS80211, anon + pgsz, IEEE80211_MAX_APPIE + 1),
	    EINVAL);
	/* What was set last is still there, and goes with length 0. */
	ATF_CHECK_EQ(appie(SIOCG80211, got, len), 0);
	ATF_CHECK_EQ(appie(SIOCS80211, NULL, 0), 0);
	ATF_CHECK_EQ(appie(SIOCG80211, got, len), EINVAL);
	ATF_REQUIRE(munmap(anon, pgsz) == 0);

	radio("net.wtap.destroy");
}
ATF_TC_CLEANUP(appie_not_resident, tc)
{

	radio("net.wtap.destroy");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, appie_not_resident);

	return atf_no_error();
}
