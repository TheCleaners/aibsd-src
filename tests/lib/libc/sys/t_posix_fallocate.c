/*	$NetBSD: t_posix_fallocate.c,v 1.1 2015/01/31 23:06:57 christos Exp $	*/

/*-
 * Copyright 2015, Google Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *  * Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *  * Neither the name of Google nor the names of its contributors may
 *    be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD: t_posix_fallocate.c,v 1.1 2015/01/31 23:06:57 christos Exp $");

#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

ATF_TC_WITHOUT_HEAD(ebadf);
ATF_TC_BODY(ebadf, tc)
{
	int rc, saved;

	errno = 1111;
	rc = posix_fallocate(-1, 0, 4096);
	saved = errno;
	if (rc == -1 && saved != 1111)
		atf_tc_fail("Should return error %s without setting errno.",
		    strerror(saved));
	if (rc != EBADF)
		atf_tc_fail("returned %s but expected %s.",
		    strerror(saved), strerror(EBADF));
	if (saved != 1111)
		atf_tc_fail("errno should be %d but got changed to %d.",
		    1111, saved);
}

ATF_TC_WITHOUT_HEAD(einval);
ATF_TC_BODY(einval, tc)
{
	int fd;

	RL(fd = open("file", O_RDWR | O_CREAT, 0644));
	ATF_CHECK_EQ(posix_fallocate(fd, -1, 4096), EINVAL);
	ATF_CHECK_EQ(posix_fallocate(fd, 0, -1), EINVAL);
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 0), EINVAL);
	RL(close(fd));
}

ATF_TC_WITHOUT_HEAD(efbig);
ATF_TC_BODY(efbig, tc)
{
	int fd;

	/* offset + len past the largest off_t */
	RL(fd = open("file", O_RDWR | O_CREAT, 0644));
	ATF_CHECK_EQ(posix_fallocate(fd, __type_max(off_t) - 10, 100), EFBIG);
	RL(close(fd));
}

ATF_TC_WITHOUT_HEAD(ebadf_rdonly);
ATF_TC_BODY(ebadf_rdonly, tc)
{
	int fd;

	RL(fd = open("file", O_RDWR | O_CREAT, 0644));
	RL(close(fd));
	RL(fd = open("file", O_RDONLY));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4096), EBADF);
	RL(close(fd));
}

ATF_TC_WITHOUT_HEAD(espipe);
ATF_TC_BODY(espipe, tc)
{
	int p[2], fd;

	RL(pipe(p));
	ATF_CHECK_EQ(posix_fallocate(p[1], 0, 4096), ESPIPE);
	RL(close(p[0]));
	RL(close(p[1]));

	RL(mkfifo("fifo", 0644));
	RL(fd = open("fifo", O_RDWR));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4096), ESPIPE);
	RL(close(fd));
}

ATF_TC_WITHOUT_HEAD(enodev);
ATF_TC_BODY(enodev, tc)
{
	int fd;

	RL(fd = socket(AF_UNIX, SOCK_STREAM, 0));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4096), ENODEV);
	RL(close(fd));

	RL(fd = open("/dev/null", O_WRONLY));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4096), ENODEV);
	RL(close(fd));
}

ATF_TC_WITHOUT_HEAD(regular);
ATF_TC_BODY(regular, tc)
{
	struct stat st;
	long can;
	int fd, rv;

	/* The file system under the work directory decides. */
	RL(fd = open("file", O_RDWR | O_CREAT, 0644));
	RL(can = fpathconf(fd, _PC_FALLOC));
	rv = posix_fallocate(fd, 4096, 8192);
	RL(fstat(fd, &st));
	if (can) {
		ATF_CHECK_EQ_MSG(rv, 0, "%s", strerror(rv));
		ATF_CHECK_EQ(st.st_size, 12288);
	} else {
		ATF_CHECK_EQ_MSG(rv, ENOTSUP, "%s", strerror(rv));
		ATF_CHECK_EQ(st.st_size, 0);
	}
	RL(close(fd));
}

ATF_TC_WITHOUT_HEAD(memfd);
ATF_TC_BODY(memfd, tc)
{
	struct stat st;
	int fd;

	RL(fd = memfd_create("fallocate", MFD_ALLOW_SEALING));
	ATF_CHECK_EQ(fpathconf(fd, _PC_FALLOC), 1);
	ATF_REQUIRE_EQ(posix_fallocate(fd, 0, 8192), 0);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, 8192);

	RL(fcntl(fd, F_ADD_SEALS, F_SEAL_GROW));
	ATF_CHECK_EQ(posix_fallocate(fd, 0, 4096), 0);
	ATF_CHECK_EQ(posix_fallocate(fd, 4096, 8192), EPERM);
	RL(fstat(fd, &st));
	ATF_CHECK_EQ(st.st_size, 8192);
	RL(close(fd));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, ebadf);
	ATF_TP_ADD_TC(tp, einval);
	ATF_TP_ADD_TC(tp, efbig);
	ATF_TP_ADD_TC(tp, ebadf_rdonly);
	ATF_TP_ADD_TC(tp, espipe);
	ATF_TP_ADD_TC(tp, enodev);
	ATF_TP_ADD_TC(tp, regular);
	ATF_TP_ADD_TC(tp, memfd);
	return atf_no_error();
}
