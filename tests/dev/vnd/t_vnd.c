/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/disk.h>
#include <sys/dkio.h>
#include <sys/ioctl.h>

#include <dev/vndvar.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <util.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"

#define	IMAGE		"/image"
#define	IMAGE_SIZE	(1024 * 1024)
#define	SECONDS		8

static char rvnd[] = "/dev/rvnd0?";
static char vnd[] = "/dev/vnd0?";
static volatile bool done;
static unsigned nset, nclr, nwedge, nopen;

static void
setup(void)
{
	static char zero[65536];
	int fd, i;

	rump_init();

	rvnd[sizeof(rvnd) - 2] = 'a' + getrawpartition();
	vnd[sizeof(vnd) - 2] = 'a' + getrawpartition();

	RL(fd = rump_sys_open(IMAGE, O_RDWR | O_CREAT, 0600));
	for (i = 0; i < IMAGE_SIZE / (int)sizeof(zero); i++)
		RL(rump_sys_write(fd, zero, sizeof(zero)));
	RL(rump_sys_close(fd));
}

static int
configure(int fd)
{
	struct vnd_ioctl vio;
	char image[] = IMAGE;

	memset(&vio, 0, sizeof(vio));
	vio.vnd_file = image;
	return rump_sys_ioctl(fd, VNDIOCSET, &vio);
}

static int
unconfigure(int fd, int flags)
{
	struct vnd_ioctl vio;

	memset(&vio, 0, sizeof(vio));
	vio.vnd_flags = flags;
	return rump_sys_ioctl(fd, VNDIOCCLR, &vio);
}

/* Configure and unconfigure the unit. */
static void *
config_thread(void *arg)
{
	int fd;

	RL(rump_pub_lwproc_rfork(RUMP_RFCFDG));
	while (!done) {
		if ((fd = rump_sys_open(rvnd, O_RDWR)) == -1)
			continue;
		if (configure(fd) == 0)
			atomic_inc_uint(&nset);
		if (unconfigure(fd, VNDIOF_FORCE) == 0)
			atomic_inc_uint(&nclr);
		rump_sys_close(fd);
	}
	rump_pub_lwproc_releaselwp();
	return NULL;
}

/* Add a wedge and open it, which opens the block device. */
static void *
wedge_thread(void *arg)
{
	struct dkwedge_info dkw;
	char path[64];
	int fd, wfd;

	RL(rump_pub_lwproc_rfork(RUMP_RFCFDG));
	while (!done) {
		if ((fd = rump_sys_open(rvnd, O_RDWR)) == -1)
			continue;
		memset(&dkw, 0, sizeof(dkw));
		strlcpy((char *)dkw.dkw_wname, "w", sizeof(dkw.dkw_wname));
		dkw.dkw_offset = 64;
		dkw.dkw_size = 128;
		if (rump_sys_ioctl(fd, DIOCAWEDGE, &dkw) == 0) {
			atomic_inc_uint(&nwedge);
			snprintf(path, sizeof(path), "/dev/r%s",
			    dkw.dkw_devname);
			if ((wfd = rump_sys_open(path, O_RDWR)) != -1)
				rump_sys_close(wfd);
		}
		rump_sys_close(fd);
	}
	rump_pub_lwproc_releaselwp();
	return NULL;
}

/* Open and close the block device. */
static void *
open_thread(void *arg)
{
	int fd;

	RL(rump_pub_lwproc_rfork(RUMP_RFCFDG));
	while (!done) {
		if ((fd = rump_sys_open(vnd, O_RDONLY)) == -1)
			continue;
		atomic_inc_uint(&nopen);
		rump_sys_close(fd);
	}
	rump_pub_lwproc_releaselwp();
	return NULL;
}

static void
stress(void *(*const *func)(void *), size_t n)
{
	pthread_t t[8];
	size_t i;

	ATF_REQUIRE(n <= __arraycount(t));
	for (i = 0; i < n; i++)
		RZ(pthread_create(&t[i], NULL, func[i], NULL));
	sleep(SECONDS);
	done = true;
	for (i = 0; i < n; i++)
		RZ(pthread_join(t[i], NULL));
	printf("%u configured, %u unconfigured, %u wedges, %u opens\n",
	    nset, nclr, nwedge, nopen);
	ATF_CHECK(nset > 0);
	ATF_CHECK(nclr > 0);
}

ATF_TC(shared);
ATF_TC_HEAD(shared, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An unconfigured unit stays while somebody has it open");
}
ATF_TC_BODY(shared, tc)
{
	int fd, bfd;

	setup();

	RL(fd = rump_sys_open(rvnd, O_RDWR));
	RL(configure(fd));
	ATF_CHECK_ERRNO(EBUSY, configure(fd) == -1);
	RL(unconfigure(fd, 0));
	ATF_CHECK_ERRNO(ENXIO, unconfigure(fd, 0) == -1);

	/* The close of the block device is not the last one. */
	RL(bfd = rump_sys_open(vnd, O_RDONLY));
	RL(rump_sys_close(bfd));

	RL(configure(fd));
	RL(unconfigure(fd, 0));
	RL(rump_sys_close(fd));
}

ATF_TC(config);
ATF_TC_HEAD(config, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Configures and unconfigures one unit in several threads");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(config, tc)
{
	void *(*const func[])(void *) = {
		config_thread, config_thread, config_thread, open_thread,
	};

	setup();
	stress(func, __arraycount(func));
}

ATF_TC(wedge);
ATF_TC_HEAD(wedge, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Unconfigures a unit while its wedges are opened");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(wedge, tc)
{
	void *(*const func[])(void *) = {
		config_thread, wedge_thread, wedge_thread,
	};

	setup();
	stress(func, __arraycount(func));
	ATF_CHECK(nwedge > 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, shared);
	ATF_TP_ADD_TC(tp, config);
	ATF_TP_ADD_TC(tp, wedge);

	return atf_no_error();
}
