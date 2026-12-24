/* $NetBSD: t_ttypty.c,v 1.3 2019/02/15 18:57:15 mgorny Exp $ */

/*-
 * Copyright (c) 2002, 2008, 2019 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Luke Mewburn and Jaromir Dolecek.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__COPYRIGHT("@(#) Copyright (c) 2008, 2019\
 The NetBSD Foundation, inc. All rights reserved.");
__RCSID("$NetBSD: t_ttypty.c,v 1.3 2019/02/15 18:57:15 mgorny Exp $");

#include <sys/event.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

#include <atf-c.h>

#include "h_macros.h"

static void
h_check(bool check_master)
{
	char slavetty[1024];
	char buffer[128];
	struct kevent event[1];
	pid_t child;
	int amaster, aslave, acurrent;
	int kq, n, status;
#if 0
	int fl;
#endif
	struct pollfd pfd;
	struct termios tio;

	RL(openpty(&amaster, &aslave, slavetty, NULL, NULL));

	(void)printf("tty: openpty master %d slave %d tty '%s'\n",
		amaster, aslave, slavetty);
	acurrent = check_master ? amaster : aslave;

	RL(child = fork());
	if (child == 0) {
		sleep(1);

		(void)printf("tty: child writing 'f00\\n'\n");
		(void)write(check_master ? aslave : amaster, "f00\n", 4);

		_exit(0);
	}

	/* switch ONLCR off, to not get confused by newline translation */
	RL(tcgetattr(acurrent, &tio));
	tio.c_oflag &= ~ONLCR;
	RL(tcsetattr(acurrent, TCSADRAIN, &tio));

	pfd.fd = acurrent;
	pfd.events = POLLIN;
	(void)printf("tty: polling ...\n");
	RL(poll(&pfd, 1, INFTIM));
	(void)printf("tty: returned from poll - %d\n", pfd.revents);

#if 0
	fl = 1;
	if (ioctl(acurrent, TIOCPKT, &fl) < 0)
		err(1, "ioctl");
#endif

	RL(kq = kqueue());

	EV_SET(&event[0], acurrent, EVFILT_READ, EV_ADD|EV_ENABLE, 0, 0, 0);
	RL(kevent(kq, event, 1, NULL, 0, NULL));

	RL(n = kevent(kq, NULL, 0, event, 1, NULL));

	(void)printf("kevent num %d filt %d flags: %#x, fflags: %#x, "
	    "data: %" PRId64 "\n", n, event[0].filter, event[0].flags,
	    event[0].fflags, event[0].data);

	ATF_REQUIRE_EQ(event[0].filter, EVFILT_READ);

	RL(n = read(acurrent, buffer, 128));
	(void)printf("tty: read '%.*s' (n=%d)\n", n, buffer, n);

	(void)waitpid(child, &status, 0);
	(void)printf("tty: successful end\n");
}

ATF_TC(master);
ATF_TC_HEAD(master, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks EVFILT_READ for master tty");
}
ATF_TC_BODY(master, tc)
{
	h_check(true);
}

ATF_TC(slave);
ATF_TC_HEAD(slave, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks EVFILT_READ for slave tty");
}
ATF_TC_BODY(slave, tc)
{
	h_check(false);
}

ATF_TC(closed_slave);
ATF_TC_HEAD(closed_slave, tc)
{
	atf_tc_set_md_var(tc, "descr",
		"Checks EVFILT_READ reporting for slave tty being closed");
}
ATF_TC_BODY(closed_slave, tc)
{
	char slavetty[1024];
	struct kevent event[1];
	int amaster, aslave;
	int kq, n;
	struct timespec timeout = {5, 0};

	RL(openpty(&amaster, &aslave, slavetty, NULL, NULL));

	(void)printf("tty: openpty master %d slave %d tty '%s'\n",
		amaster, aslave, slavetty);

	RL(kq = kqueue());

	EV_SET(&event[0], amaster, EVFILT_READ, EV_ADD|EV_ENABLE, 0, 0, 0);
	RL(kevent(kq, event, 1, NULL, 0, NULL));

	RL(close(aslave));

	RL(n = kevent(kq, NULL, 0, event, 1, &timeout));

	(void)printf("kevent num %d filt %d flags: %#x, fflags: %#x, "
	    "data: %" PRId64 "\n", n, event[0].filter, event[0].flags,
	    event[0].fflags, event[0].data);

	ATF_REQUIRE_EQ(n, 1);
	ATF_REQUIRE_EQ(event[0].filter, EVFILT_READ);
	ATF_REQUIRE_EQ(event[0].flags & EV_EOF, EV_EOF);
}

/*
 * After a hang-up both filters of the side that is left report EV_EOF:
 * read(2) returns end of file and write(2) fails, neither of them waits.
 */
static void
h_hangup(bool close_master, bool before)
{
	char slavetty[1024];
	const struct timespec timeout = {5, 0};
	const struct timespec zero = {0, 0};
	struct kevent event[2];
	struct termios tio;
	int amaster, aslave, left, gone;
	int kq, n, i;
	bool rd = false, wr = false;
	char c;

	RL(openpty(&amaster, &aslave, slavetty, NULL, NULL));
	left = close_master ? aslave : amaster;
	gone = close_master ? amaster : aslave;

	/* Not my controlling terminal, but stay alive in any case. */
	REQUIRE_LIBC(signal(SIGHUP, SIG_IGN), SIG_ERR);
	RL(tcgetattr(aslave, &tio));
	cfmakeraw(&tio);
	RL(tcsetattr(aslave, TCSANOW, &tio));

	RL(kq = kqueue());
	if (before)
		RL(close(gone));
	EV_SET(&event[0], left, EVFILT_READ, EV_ADD, 0, 0, 0);
	EV_SET(&event[1], left, EVFILT_WRITE, EV_ADD|EV_CLEAR, 0, 0, 0);
	RL(kevent(kq, event, 2, NULL, 0, NULL));
	if (!before) {
		/* It can be written: take that one off. */
		RL(n = kevent(kq, NULL, 0, event, 2, &zero));
		ATF_REQUIRE_EQ_MSG(n, 1, "n=%d", n);
		ATF_REQUIRE_EQ(event[0].filter, EVFILT_WRITE);
		ATF_REQUIRE_EQ(event[0].flags & EV_EOF, 0);
		RL(close(gone));
	}

	RL(n = kevent(kq, NULL, 0, event, 2, &timeout));
	for (i = 0; i < n; i++) {
		ATF_CHECK_MSG(event[i].flags & EV_EOF, "filter %d flags %#x",
		    (int)event[i].filter, event[i].flags);
		if (event[i].filter == EVFILT_READ)
			rd = true;
		if (event[i].filter == EVFILT_WRITE)
			wr = true;
	}
	ATF_CHECK_MSG(rd, "no event for reading");
	ATF_CHECK_MSG(wr, "no event for writing");

	RL(n = read(left, &c, 1));
	ATF_CHECK_EQ(n, 0);
	ATF_CHECK_ERRNO(EIO, write(left, "x", 1) == -1);
}

ATF_TC(hangup_master);
ATF_TC_HEAD(hangup_master, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks both filters of a slave whose master is closed");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(hangup_master, tc)
{
	h_hangup(true, false);
	h_hangup(true, true);
}

ATF_TC(hangup_slave);
ATF_TC_HEAD(hangup_slave, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks both filters of a master whose slave is closed");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(hangup_slave, tc)
{
	h_hangup(false, false);
	h_hangup(false, true);
}

ATF_TC(reopened_slave);
ATF_TC_HEAD(reopened_slave, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks that EV_EOF ends when the slave is opened again");
}
ATF_TC_BODY(reopened_slave, tc)
{
	char slavetty[1024];
	const struct timespec zero = {0, 0};
	struct kevent event[1];
	int amaster, aslave;
	int kq, n;

	RL(openpty(&amaster, &aslave, slavetty, NULL, NULL));
	RL(kq = kqueue());
	EV_SET(&event[0], amaster, EVFILT_READ, EV_ADD, 0, 0, 0);
	RL(kevent(kq, event, 1, NULL, 0, NULL));
	RL(close(aslave));
	RL(n = kevent(kq, NULL, 0, event, 1, &zero));
	ATF_REQUIRE_EQ(n, 1);
	ATF_REQUIRE(event[0].flags & EV_EOF);

	RL(aslave = open(slavetty, O_RDWR|O_NOCTTY));
	RL(n = kevent(kq, NULL, 0, event, 1, &zero));
	ATF_CHECK_EQ_MSG(n, 0, "n=%d flags %#x", n, event[0].flags);

	RL(n = write(aslave, "x", 1));
	RL(n = kevent(kq, NULL, 0, event, 1, &zero));
	ATF_REQUIRE_EQ(n, 1);
	ATF_CHECK_EQ_MSG(event[0].flags & EV_EOF, 0, "flags %#x",
	    event[0].flags);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, master);
	ATF_TP_ADD_TC(tp, slave);
	ATF_TP_ADD_TC(tp, closed_slave);
	ATF_TP_ADD_TC(tp, hangup_master);
	ATF_TP_ADD_TC(tp, hangup_slave);
	ATF_TP_ADD_TC(tp, reopened_slave);

	return atf_no_error();
}
