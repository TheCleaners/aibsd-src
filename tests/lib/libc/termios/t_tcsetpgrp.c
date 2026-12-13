/*	$NetBSD: t_tcsetpgrp.c,v 1.3 2012/03/18 07:14:08 jruoho Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jukka Ruohonen.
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
__RCSID("$NetBSD: t_tcsetpgrp.c,v 1.3 2012/03/18 07:14:08 jruoho Exp $");

#include <sys/ioctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

ATF_TC(tcsetpgrp_err);
ATF_TC_HEAD(tcsetpgrp_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from tcsetpgrp(3)"
	    " (PR lib/41673)");
}

ATF_TC_BODY(tcsetpgrp_err, tc)
{
	int master, slave, rv, sta, err;
	pid_t pid, gc;

	/*
	 * A pty as the controlling terminal of a session of our own, so
	 * the test does not depend on how it was started: a runner may
	 * start it in a new session without a terminal, or with stdin
	 * on a terminal that is not its controlling terminal.
	 */
	ATF_REQUIRE(openpty(&master, &slave, NULL, NULL, NULL) == 0);

	pid = fork();
	ATF_REQUIRE(pid >= 0);

	if (pid == 0) {
		if (setsid() == -1 || ioctl(slave, TIOCSCTTY, 0) == -1)
			_exit(2);
		gc = fork();
		if (gc == -1)
			_exit(2);
		if (gc == 0) {
			pause();
			_exit(0);
		}

		/*
		 * The grandchild is in our process group, so its process
		 * ID doesn't match any active process group ID, and the
		 * following call should fail with EPERM (and not EINVAL).
		 */
		errno = 0;
		rv = tcsetpgrp(slave, gc);
		err = errno;
		(void)kill(gc, SIGKILL);
		(void)waitpid(gc, NULL, 0);

		if (rv == 0)
			_exit(3);
		_exit(err == EPERM ? EXIT_SUCCESS : 10 + (err & 0x7f));
	}

	ATF_REQUIRE(waitpid(pid, &sta, 0) == pid);
	(void)close(slave);
	(void)close(master);

	ATF_REQUIRE_MSG(WIFEXITED(sta), "child status %#x", sta);
	switch (WEXITSTATUS(sta)) {
	case EXIT_SUCCESS:
		break;
	case 2:
		atf_tc_fail("could not set up a session with the pty");
	case 3:
		atf_tc_fail("tcsetpgrp succeeded");
	default:
		atf_tc_fail("wrong errno %d, expected EPERM",
		    WEXITSTATUS(sta) - 10);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, tcsetpgrp_err);

	return atf_no_error();
}
