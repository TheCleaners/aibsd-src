/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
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
 * Take a diskless root's network interface away and bring it back, and
 * see the kernel set it up again (nfs_bootroot.c).
 *
 *	h_nfsroot_reattach dev bus ifattr ifname dir [gap-seconds]
 *
 * Detaches dev (the interface's device, or one it hangs off), waits,
 * rescans bus for attribute ifattr, then waits for ifname to have an
 * IPv4 address again and for a file in dir, a directory on the root, to
 * be written, read back and removed.  While the root is unreachable nothing may be
 * loaded from it: the program is static and locks itself in memory, and
 * the root is touched only in a child whose wait is bounded.
 *
 * Exit: 0 restored and the root works; 1 no address within the limit;
 * 2 the root did not answer within the limit; 3 setup failed.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/drvctlio.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <net/if.h>
#include <netinet/in.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	LIMIT_ADDR	90	/* seconds for the address to return */
#define	LIMIT_ROOT	60	/* seconds for the root to answer */

static double
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void
pause_ms(long ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000 };

	nanosleep(&ts, NULL);
}

static bool
has_inet(const char *ifname)
{
	struct ifaddrs *ifa0, *ifa;
	bool found = false;

	if (getifaddrs(&ifa0) == -1)
		return false;
	for (ifa = ifa0; ifa != NULL; ifa = ifa->ifa_next)
		if (ifa->ifa_addr != NULL &&
		    ifa->ifa_addr->sa_family == AF_INET &&
		    strcmp(ifa->ifa_name, ifname) == 0)
			found = true;
	freeifaddrs(ifa0);
	return found;
}

/* In a child: write, read back and remove a file on the root.  */
static int
touch_root(const char *dir)
{
	char path[1024], buf[16];
	int fd;

	snprintf(path, sizeof(path), "%s/.nfsroot_reattach.%d", dir,
	    (int)getpid());
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
	if (fd == -1 || write(fd, "reattach\n", 9) != 9 || fsync(fd) == -1 ||
	    lseek(fd, 0, SEEK_SET) != 0 || read(fd, buf, 9) != 9 ||
	    memcmp(buf, "reattach\n", 9) != 0 || close(fd) == -1 ||
	    unlink(path) == -1)
		return 1;
	return 0;
}

int
main(int argc, char **argv)
{
	struct devdetachargs da;
	struct devrescanargs ra;
	const char *dev, *bus, *ifattr, *ifname, *dir;
	double t0, t;
	long gap;
	pid_t pid;
	int fd, status;

	if (argc < 6 || argc > 7)
		errx(3, "usage: %s dev bus ifattr ifname dir [gap-seconds]",
		    getprogname());
	dev = argv[1];
	bus = argv[2];
	ifattr = argv[3];
	ifname = argv[4];
	dir = argv[5];
	gap = argc == 7 ? strtol(argv[6], NULL, 10) : 3;

	if (mlockall(MCL_CURRENT | MCL_FUTURE) == -1)
		err(3, "mlockall");
	if ((fd = open("/dev/drvctl", O_RDWR)) == -1)
		err(3, "/dev/drvctl");
	if (!has_inet(ifname))
		errx(3, "%s has no IPv4 address to begin with", ifname);

	memset(&da, 0, sizeof(da));
	strlcpy(da.devname, dev, sizeof(da.devname));
	if (ioctl(fd, DRVDETACHDEV, &da) == -1)
		err(3, "detach %s", dev);
	t0 = now();
	pause_ms(gap * 1000);

	memset(&ra, 0, sizeof(ra));
	strlcpy(ra.busname, bus, sizeof(ra.busname));
	strlcpy(ra.ifattr, ifattr, sizeof(ra.ifattr));
	if (ioctl(fd, DRVRESCANBUS, &ra) == -1)
		err(3, "rescan %s", bus);

	while (!has_inet(ifname)) {
		if (now() - t0 > gap + LIMIT_ADDR) {
			printf("no IPv4 address on %s after %.1f s\n", ifname,
			    now() - t0);
			return 1;
		}
		pause_ms(100);
	}
	t = now() - t0;
	printf("%s has its address again %.1f s after the detach "
	    "(%.1f s after the rescan)\n", ifname, t, t - gap);

	pid = fork();
	if (pid == -1)
		err(3, "fork");
	if (pid == 0)
		_exit(touch_root(dir));
	for (;;) {
		pid_t r = waitpid(pid, &status, WNOHANG);

		if (r == pid)
			break;
		if (now() - t0 > t + LIMIT_ROOT) {
			printf("the root did not answer within %d s\n",
			    LIMIT_ROOT);
			kill(pid, SIGKILL);
			return 2;
		}
		pause_ms(100);
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		printf("writing to the root failed\n");
		return 2;
	}
	printf("the root answers %.1f s after the detach\n", now() - t0);
	return 0;
}
