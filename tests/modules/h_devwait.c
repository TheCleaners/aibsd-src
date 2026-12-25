/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * h_devwait node seconds: wait for input from a device, with poll(2) in
 * one thread and kevent(2) in another, until the time is over, and never
 * read any.  If the device goes away meanwhile, what the driver keeps
 * for the two has to go first; closing the descriptors shows whether it
 * did.  Fails only if the node can't be opened.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/event.h>
#include <sys/time.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fd;
static time_t end;

static bool
over(void)
{

	return time(NULL) >= end;
}

static void *
poller(void *cookie)
{
	struct pollfd pfd = { .fd = fd, .events = POLLIN | POLLRDNORM };

	while (!over()) {
		/* If there is input, or an error, this returns at once. */
		if (poll(&pfd, 1, 1000) != 0)
			usleep(10000);
	}
	return NULL;
}

int
main(int argc, char **argv)
{
	const struct timespec second = { .tv_sec = 1 };
	struct kevent ev;
	pthread_t t;
	int error, kq;

	if (argc != 3)
		errx(EXIT_FAILURE, "usage: h_devwait node seconds");
	end = time(NULL) + atoi(argv[2]);

	if ((fd = open(argv[1], O_RDONLY | O_NONBLOCK)) == -1)
		err(EXIT_FAILURE, "%s", argv[1]);
	if ((error = pthread_create(&t, NULL, poller, NULL)) != 0)
		errx(EXIT_FAILURE, "pthread_create: %s", strerror(error));

	/* Not every device has kevents.  EV_CLEAR: only news. */
	if ((kq = kqueue()) == -1)
		err(EXIT_FAILURE, "kqueue");
	EV_SET(&ev, fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, 0);
	if (kevent(kq, &ev, 1, NULL, 0, NULL) == -1)
		warn("%s: no kevents", argv[1]);
	while (!over()) {
		if (kevent(kq, NULL, 0, &ev, 1, &second) != 0)
			usleep(10000);
	}

	if ((error = pthread_join(t, NULL)) != 0)
		errx(EXIT_FAILURE, "pthread_join: %s", strerror(error));
	close(kq);
	close(fd);
	return EXIT_SUCCESS;
}
