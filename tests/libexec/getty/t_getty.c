/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * getty(8) on a pseudo terminal.
 */

#include <sys/ioctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

static char seen[8192];
static size_t nseen;

/* Read what getty writes until str has come, after offset from. */
static bool
expect(int fd, size_t from, const char *str)
{
	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	ssize_t n;

	while (strstr(seen + from, str) == NULL) {
		if (nseen == sizeof(seen) - 1 || poll(&pfd, 1, 5000) != 1)
			return false;
		n = read(fd, seen + nseen, sizeof(seen) - 1 - nseen);
		if (n <= 0)
			return false;
		/* Without the parity bits. */
		for (ssize_t i = 0; i < n; i++)
			seen[nseen + i] &= 0177;
		nseen += n;
		seen[nseen] = '\0';
	}
	return true;
}

ATF_TC(redraw);
ATF_TC_HEAD(redraw, tc)
{

	atf_tc_set_md_var(tc, "descr", "SIGWINCH has getty draw its prompt "
	    "again, with what was typed so far");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "require.progs", "/usr/libexec/getty");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(redraw, tc)
{
	struct winsize ws = { .ws_row = 24, .ws_col = 80 };
	size_t from;
	pid_t pid;
	int fd, round, status;

	ATF_REQUIRE((pid = forkpty(&fd, NULL, NULL, &ws)) != -1);
	if (pid == 0) {
		execl("/usr/libexec/getty", "getty", "Pc", "-", NULL);
		_exit(127);
	}

	ATF_REQUIRE_MSG(expect(fd, 0, "login: "), "no prompt: '%s'", seen);
	ATF_REQUIRE_EQ(write(fd, "ab", 2), 2);
	ATF_REQUIRE_MSG(expect(fd, 0, "login: ab"), "no echo: '%s'", seen);

	for (round = 0; round < 20; round++) {
		from = nseen;
		ws.ws_row++;
		ATF_REQUIRE(ioctl(fd, TIOCSWINSZ, &ws) == 0);
		ATF_REQUIRE_MSG(expect(fd, from, "login: ab"),
		    "round %d: not drawn again: '%s'", round, seen + from);
	}

	/* The name can still be edited and gone on with. */
	from = nseen;
	ATF_REQUIRE_EQ(write(fd, "\bc", 2), 2);
	ATF_REQUIRE_MSG(expect(fd, from, "c"), "no echo: '%s'", seen + from);
	from = nseen;
	ws.ws_row++;
	ATF_REQUIRE(ioctl(fd, TIOCSWINSZ, &ws) == 0);
	ATF_REQUIRE_MSG(expect(fd, from, "login: ac"),
	    "not drawn again after editing: '%s'", seen + from);

	ATF_REQUIRE(kill(pid, SIGKILL) == 0);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, redraw);
	return atf_no_error();
}
