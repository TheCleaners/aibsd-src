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
 * Names a strict POSIX.1-2024 build must not see.  This file is
 * compiled with -std=c17 -D_POSIX_C_SOURCE=202405L; every header it
 * includes is a POSIX header.  A hidden function is redefined here as
 * an object and a hidden macro is tested with #ifdef, so a header that
 * leaks one of them again breaks the build.  Built with _NETBSD_SOURCE
 * the file must fail: that checks the check.
 */

/* <endian.h> first and alone: its page has no htonl() family. */
#include <endian.h>
#if defined(htonl) || defined(ntohs) || defined(HTONL) || defined(NTOHS) || \
    defined(in_addr_t)	/* the headers define it as a macro too */
#error "<endian.h> leaks the network byte order names"
#endif

#include <aio.h>
#include <arpa/inet.h>
#include <ctype.h>
#include <glob.h>
#include <limits.h>
#include <math.h>
#include <mqueue.h>
#include <netdb.h>
#include <netinet/in.h>
#include <search.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/sem.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <threads.h>
#include <time.h>
#include <unistd.h>
#include <utmpx.h>
#include <wchar.h>

#include <atf-c.h>

/* Removed in Issue 8, BSD-only, or never specified. */
#define	HIDDEN_FUNCS(X)							\
	X(asctime_r) X(ctime_r) X(getitimer) X(setitimer)		\
	X(gettimeofday) X(sighold) X(sigignore) X(sigpause)		\
	X(sigrelse) X(sigset) X(siginterrupt) X(sigstack)		\
	X(gets) X(tempnam) X(setpgrp) X(getwd) X(usleep)		\
	X(ualarm) X(brk) X(sbrk) X(getpagesize) X(getdtablesize)	\
	X(chroot) X(getpass) X(mktemp) X(valloc) X(ttyslot)		\
	X(getw) X(putw) X(gethostbyname) X(gethostbyaddr)		\
	X(wait3) X(wait4) X(wait6) X(getmntinfo) X(getvfsstat)		\
	X(paccept) X(finite) X(gamma) X(scalb) X(lgamma_r)		\
	X(bswap16) X(bswap32) X(pthread_atfork) X(cuserid)		\
	X(wmempcpy) X(fgetwln) X(wcwidth_l) X(semtimedop)		\
	X(isascii) X(toascii)

#define	DEFINE_OBJECT(name)	static int name;
HIDDEN_FUNCS(DEFINE_OBJECT)

#if defined(MAXFLOAT) || defined(P_tmpdir) || defined(CLK_TCK) || \
    defined(ITIMER_REAL) || defined(SOCK_RDM) || defined(AF_LINK) || \
    defined(PF_INET) || defined(MSG_BCAST) || defined(HOST_NOT_FOUND) || \
    defined(EAI_NODATA) || defined(MNT_RDONLY) || defined(ST_LOCAL) || \
    defined(SUNPATHLEN) || defined(WAIT_ANY) || defined(W_EXITCODE) || \
    defined(CLOCK_VIRTUAL) || \
    defined(IN6ADDR_LINKLOCAL_ALLNODES_INIT) || defined(ipi_spec_dst) || \
    defined(CTL_IPPROTO_IPSEC) || defined(fae_path) || defined(fae_mode) || \
    defined(NAME_MAX) || defined(LINK_MAX)	/* vary by file system */
#error "a header leaks a name strict POSIX.1-2024 does not allow"
#endif


/* Tags that would clash with a leaked definition. */
struct sigstack { int x; };
struct itimerval { int x; };
struct ip6_mtuinfo { int x; };
union wait { int x; };
struct stat { int x; };
union siginfo { int x; };
enum fae_action { FAE_OPEN };

ATF_TC_WITHOUT_HEAD(hidden);
ATF_TC_BODY(hidden, tc)
{
#define	TOUCH(name)	ATF_CHECK_EQ(name, 0);
	HIDDEN_FUNCS(TOUCH)
	/* The names POSIX keeps still work. */
	ATF_CHECK_EQ(ntohs(htons(0x1234)), 0x1234);
	ATF_CHECK_EQ(ST_RDONLY, 1);
	ATF_CHECK(sizeof(((struct sockaddr_un *)0)->sun_path) == 104);
	ATF_CHECK_EQ(PATH_MAX, 1024);
	ATF_CHECK_EQ(_XOPEN_NAME_MAX, 255);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, hidden);
	return atf_no_error();
}
