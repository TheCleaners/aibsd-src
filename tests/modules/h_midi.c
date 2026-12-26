/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * h_midi CASE DEVICE: use a midi(4) or sequencer(4) device.
 *
 *	open	open and close it
 *	revoke	revoke it while another process opens it
 *	write	revoke it while another process waits for room to write;
 *		sequencer(4) only
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/midiio.h>
#include <sys/wait.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
put(int fd, const seq_event_t *ev)
{
	ssize_t n;

	n = write(fd, ev, sizeof(*ev));
	if (n == -1)
		err(1, "write");
	if (n != (ssize_t)sizeof(*ev))
		errx(1, "write: %zd bytes", n);
}

static void
do_open(const char *dev)
{
	int fd;

	if ((fd = open(dev, O_RDWR)) == -1)
		err(1, "open: %s", dev);
	if (close(fd) == -1)
		err(1, "close");
}

/* The child ends when it can't write any more. */
static void
fill(const char *dev)
{
	int fd;

	if ((fd = open(dev, O_WRONLY)) == -1)
		err(1, "open: %s", dev);
	put(fd, &SEQ_MK_TIMING(START));
	put(fd, &SEQ_MK_TIMING(WAIT_REL, .divisions = 1000000));
	for (;;) {
		const seq_event_t ev = SEQ_MK_CHN(NOTEON, .device = 0,
		    .channel = 0, .key = 60, .velocity = 64);

		if (write(fd, &ev, sizeof(ev)) == -1)
			_exit(0);
	}
}

static void
do_revoke(const char *dev, bool dowrite)
{
	pid_t pid;
	int fd, status;

	if ((pid = fork()) == -1)
		err(1, "fork");
	if (pid == 0) {
		if (dowrite)
			fill(dev);
		/* Whether this succeeds is a matter of time. */
		if ((fd = open(dev, O_RDWR)) != -1)
			(void)close(fd);
		_exit(0);
	}

	/* An open takes one second for each device behind it. */
	if (dowrite)
		sleep(3);
	else
		usleep(300000);
	alarm(30);
	if (revoke(dev) == -1)
		err(1, "revoke: %s", dev);
	if (waitpid(pid, &status, 0) == -1)
		err(1, "waitpid");
	if (status != 0)
		errx(1, "the child has status %#x", status);
	alarm(0);

	/* The device is usable afterwards. */
	do_open(dev);
}

int
main(int argc, char **argv)
{

	if (argc != 3)
		errx(1, "usage: h_midi case device");
	if (strcmp(argv[1], "open") == 0)
		do_open(argv[2]);
	else if (strcmp(argv[1], "revoke") == 0)
		do_revoke(argv[2], false);
	else if (strcmp(argv[1], "write") == 0)
		do_revoke(argv[2], true);
	else
		errx(1, "no case %s", argv[1]);
	return 0;
}
