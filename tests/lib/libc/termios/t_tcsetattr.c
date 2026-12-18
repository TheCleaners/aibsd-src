/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * The XSI output delay selections are kept by tcsetattr and returned by
 * tcgetattr; and the first open of a terminal sets its termios and
 * winsize to the defaults, which is why O_TTY_INIT is 0.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/ioctl.h>

#include <atf-c.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#if O_TTY_INIT != 0
#error "O_TTY_INIT is a flag of its own, but terminals always reset"
#endif

static int
open_pty(int *slave, char *name, size_t namelen)
{
	int master;

	master = posix_openpt(O_RDWR | O_NOCTTY);
	ATF_REQUIRE(master != -1);
	ATF_REQUIRE_EQ(grantpt(master), 0);
	ATF_REQUIRE_EQ(unlockpt(master), 0);
	ATF_REQUIRE_EQ(ptsname_r(master, name, namelen), 0);
	*slave = open(name, O_RDWR | O_NOCTTY | O_TTY_INIT);
	ATF_REQUIRE(*slave != -1);
	return master;
}

ATF_TC(delays_roundtrip);
ATF_TC_HEAD(delays_roundtrip, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Every output delay selection survives tcsetattr and tcgetattr");
}
ATF_TC_BODY(delays_roundtrip, tc)
{
	static const struct {
		const char *name;
		tcflag_t mask, value;
	} sel[] = {
		{ "NL1", NLDLY, NL1 }, { "NL0", NLDLY, NL0 },
		{ "CR1", CRDLY, CR1 }, { "CR2", CRDLY, CR2 },
		{ "CR3", CRDLY, CR3 }, { "CR0", CRDLY, CR0 },
		{ "TAB1", TABDLY, TAB1 }, { "TAB2", TABDLY, TAB2 },
		{ "TAB3", TABDLY, TAB3 }, { "TAB0", TABDLY, TAB0 },
		{ "BS1", BSDLY, BS1 }, { "BS0", BSDLY, BS0 },
		{ "VT1", VTDLY, VT1 }, { "VT0", VTDLY, VT0 },
		{ "FF1", FFDLY, FF1 }, { "FF0", FFDLY, FF0 },
		{ "OFILL", OFILL, OFILL }, { "OFDEL", OFDEL, OFDEL },
	};
	static const tcflag_t masks[] = {
		NLDLY, CRDLY, TABDLY, BSDLY, VTDLY, FFDLY, OFILL, OFDEL,
	};
	char name[64];
	struct termios t;
	int master, slave;
	size_t i, j;

	/* The masks are disjoint from each other and the other flags. */
	for (i = 0; i < __arraycount(masks); i++) {
		ATF_CHECK_EQ(masks[i] & (OPOST | ONLCR | OCRNL | ONOCR |
		    ONLRET | ONOEOT), 0);
		for (j = i + 1; j < __arraycount(masks); j++)
			ATF_CHECK_MSG((masks[i] & masks[j]) == 0,
			    "masks %#x and %#x overlap", (unsigned)masks[i],
			    (unsigned)masks[j]);
	}
	ATF_CHECK_EQ(TAB3, OXTABS);

	master = open_pty(&slave, name, sizeof(name));
	for (i = 0; i < __arraycount(sel); i++) {
		ATF_REQUIRE_EQ(tcgetattr(slave, &t), 0);
		t.c_oflag = (t.c_oflag & ~sel[i].mask) | sel[i].value;
		ATF_REQUIRE_EQ(tcsetattr(slave, TCSANOW, &t), 0);
		memset(&t, 0, sizeof(t));
		ATF_REQUIRE_EQ(tcgetattr(slave, &t), 0);
		ATF_CHECK_MSG((t.c_oflag & sel[i].mask) == sel[i].value,
		    "%s: c_oflag %#x", sel[i].name, (unsigned)t.c_oflag);
		ATF_CHECK_MSG((t.c_oflag & OPOST) != 0,
		    "%s: OPOST lost", sel[i].name);
	}
	(void)close(slave);
	(void)close(master);
}

ATF_TC(first_open_defaults);
ATF_TC_HEAD(first_open_defaults, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The first open of a pty's subsidiary side sets termios and "
	    "winsize to the defaults");
}
ATF_TC_BODY(first_open_defaults, tc)
{
	char name[64];
	struct termios t;
	struct winsize ws;
	int master, slave;

	master = open_pty(&slave, name, sizeof(name));
	ATF_REQUIRE_EQ(tcgetattr(slave, &t), 0);
	t.c_oflag &= ~OPOST;
	t.c_oflag |= NL1 | CR2;
	t.c_lflag |= ECHOPRT;
	t.c_lflag &= ~ICANON;
	ATF_REQUIRE_EQ(tcsetattr(slave, TCSANOW, &t), 0);
	memset(&ws, 0, sizeof(ws));
	ws.ws_row = 24;
	ws.ws_col = 80;
	ATF_REQUIRE_EQ(ioctl(slave, TIOCSWINSZ, &ws), 0);
	ATF_REQUIRE_EQ(close(slave), 0);

	/* No process has the subsidiary side open now. */
	slave = open(name, O_RDWR | O_NOCTTY | O_TTY_INIT);
	ATF_REQUIRE(slave != -1);
	ATF_REQUIRE_EQ(tcgetattr(slave, &t), 0);
	ATF_CHECK((t.c_oflag & OPOST) != 0);
	ATF_CHECK_EQ(t.c_oflag & (NLDLY | CRDLY), 0);
	ATF_CHECK_EQ(t.c_lflag & ECHOPRT, 0);
	ATF_CHECK((t.c_lflag & ICANON) != 0);
	ATF_REQUIRE_EQ(ioctl(slave, TIOCGWINSZ, &ws), 0);
	ATF_CHECK_EQ(ws.ws_row, 0);
	ATF_CHECK_EQ(ws.ws_col, 0);
	(void)close(slave);
	(void)close(master);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, delays_roundtrip);
	ATF_TP_ADD_TC(tp, first_open_defaults);
	return atf_no_error();
}
