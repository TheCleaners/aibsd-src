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
 * Names that POSIX.1-2024 makes visible in strict mode.  This file is
 * compiled with -std=c17 and only a POSIX (or X/Open) feature macro,
 * so a header that hides one of the names fails the build; the test
 * cases then check that the names work.
 */

/* <stdlib.h> first: it alone must give the wait and open() names. */
#include <stdlib.h>

#if !defined(WEXITSTATUS) || !defined(WIFEXITED) || !defined(WIFSIGNALED) || \
    !defined(WIFSTOPPED) || !defined(WSTOPSIG) || !defined(WTERMSIG) || \
    !defined(WCOREDUMP) || !defined(WNOHANG) || !defined(WUNTRACED)
#error "<stdlib.h> lacks the <sys/wait.h> status macros"
#endif
#if !defined(O_APPEND) || !defined(O_CLOEXEC) || !defined(O_CLOFORK) || \
    !defined(O_SYNC) || !defined(O_DSYNC) || !defined(O_RSYNC)
#error "<stdlib.h> lacks the <fcntl.h> flags for mkostemp()"
#endif
/* O_RDWR and O_NOCTTY come with <stdlib.h> in X/Open mode only. */
#if defined(_XOPEN_SOURCE) != defined(O_RDWR) || \
    defined(_XOPEN_SOURCE) != defined(O_NOCTTY)
#error "<stdlib.h> O_RDWR or O_NOCTTY in the wrong mode"
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <endian.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <ftw.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <pthread.h>
#include <search.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <netinet/tcp.h>
#include <termios.h>
#include <threads.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#include <atf-c.h>

#if !defined(LONG_BIT) || !defined(WORD_BIT) || !defined(SEM_VALUE_MAX) || \
    !defined(_POSIX_CLOCKRES_MIN) || !defined(_POSIX_RTSIG_MAX) || \
    !defined(_POSIX_SEM_VALUE_MAX)
#error "<limits.h> lacks a POSIX.1-2024 value"
#endif
#if !defined(BYTE_ORDER) || !defined(LITTLE_ENDIAN) || !defined(BIG_ENDIAN)
#error "<endian.h> lacks the byte order macros"
#endif
#if !defined(MSG_CMSG_CLOEXEC) || !defined(MSG_CMSG_CLOFORK)
#error "<sys/socket.h> lacks MSG_CMSG_CLOEXEC/MSG_CMSG_CLOFORK"
#endif
#if !defined(SO_DOMAIN) || !defined(SO_PROTOCOL) || !defined(POSIX_SPAWN_SETSID)
#error "SO_DOMAIN, SO_PROTOCOL or POSIX_SPAWN_SETSID is missing"
#endif
#if !defined(FNM_CASEFOLD) || !defined(IXANY) || !defined(TCP_NODELAY) || \
    !defined(_SC_NPROCESSORS_CONF) || !defined(_SC_NPROCESSORS_ONLN)
#error "a POSIX.1-2024 constant is hidden"
#endif
#if !defined(FNM_IGNORECASE) || !defined(NSIG_MAX) || \
    !defined(_SC_NSIG) || !defined(_PC_TEXTDOMAIN_MAX) || \
    !defined(SHM_FAILED) || !defined(PTHREAD_NULL) || \
    !defined(S_TYPEISMQ) || !defined(S_TYPEISSEM) || !defined(S_TYPEISSHM) || \
    !defined(S_TYPEISTMO)
#error "a POSIX.1-2024 name from <fnmatch.h>, <ftw.h>, <limits.h>, \
<unistd.h>, <sys/shm.h>, <pthread.h> or <sys/stat.h> is missing"
#endif
#ifndef O_TTY_INIT
#error "O_TTY_INIT hidden"
#endif
/*
 * XSI names: the <math.h> constants (new and old, double and long
 * double) and FTW_XDEV only in X/Open mode; DT_TMO belongs to typed
 * memory objects, which this system does not provide.
 */
#ifdef _XOPEN_SOURCE
#if !defined(M_PI) || !defined(M_EGAMMA) || !defined(M_PHI) || \
    !defined(M_SQRT3) || !defined(M_1_SQRTPI) || !defined(M_PIl) || \
    !defined(M_SQRT1_3l) || !defined(FTW_XDEV)
#error "<math.h> constants or FTW_XDEV hidden in X/Open mode"
#endif
#else
#if defined(M_PI) || defined(M_E) || defined(M_EGAMMA) || defined(M_PIl) || \
    defined(FTW_XDEV)
#error "XSI <math.h> constants or FTW_XDEV visible in POSIX mode"
#endif
#endif
#ifdef DT_TMO
#error "DT_TMO visible"
#endif
#if !defined(ALTMON_1) || !defined(ALTMON_12) || !defined(ABALTMON_1) || \
    !defined(ABALTMON_12)
#error "<langinfo.h> lacks the stand-alone month names"
#endif
#if TSS_DTOR_ITERATIONS != PTHREAD_DESTRUCTOR_ITERATIONS
#error "TSS_DTOR_ITERATIONS differs from PTHREAD_DESTRUCTOR_ITERATIONS"
#endif
#if defined(_XOPEN_SOURCE) && (!defined(NLDLY) || !defined(CR3) || \
    !defined(TAB3) || !defined(BSDLY) || !defined(VT1) || !defined(FFDLY) || \
    !defined(OFILL) || !defined(OFDEL))
#error "<termios.h> lacks the XSI output delays"
#endif

/* Declarations only need to be visible; taking the address checks that. */
static void (*const used[])(void) __used = {
	(void (*)(void))fchdir, (void (*)(void))fchmod,
	(void (*)(void))fchown, (void (*)(void))getpgid,
	(void (*)(void))lchown, (void (*)(void))psignal,
	(void (*)(void))symlink, (void (*)(void))tcgetsid,
#ifdef _XOPEN_SOURCE
	(void (*)(void))getdate,
#endif
};

ATF_TC_WITHOUT_HEAD(limits);
ATF_TC_BODY(limits, tc)
{
	ATF_CHECK_EQ(LONG_BIT, sizeof(long) * CHAR_BIT);
	ATF_CHECK_EQ(WORD_BIT, sizeof(int) * CHAR_BIT);
	ATF_CHECK(SEM_VALUE_MAX >= _POSIX_SEM_VALUE_MAX);
	ATF_CHECK_EQ(_POSIX_SEM_VALUE_MAX, 32767);
	ATF_CHECK_EQ(_POSIX_CLOCKRES_MIN, 20000000);
	ATF_CHECK_EQ(_POSIX_RTSIG_MAX, 8);
#ifdef _XOPEN_SOURCE
	ATF_CHECK_EQ(_XOPEN_NAME_MAX, 255);
#endif
	ATF_CHECK(sysconf(_SC_NPROCESSORS_CONF) >= 1);
	ATF_CHECK(sysconf(_SC_NPROCESSORS_ONLN) >= 1);
	ATF_CHECK(sizeof(used) > 0);
}

ATF_TC_WITHOUT_HEAD(stdlib_names);
ATF_TC_BODY(stdlib_names, tc)
{
	char path[] = "/tmp/t_posix2024.XXXXXX", buf[PATH_MAX];
	int fd, st;

	st = system("exit 3");
	ATF_REQUIRE(WIFEXITED(st));
	ATF_CHECK_EQ(WEXITSTATUS(st), 3);
	ATF_CHECK(!WIFSIGNALED(st) && !WIFSTOPPED(st));

	fd = mkostemp(path, O_CLOEXEC | O_APPEND);
	ATF_REQUIRE(fd != -1);
	ATF_CHECK(fcntl(fd, F_GETFD) & FD_CLOEXEC);
	ATF_CHECK(fcntl(fd, F_GETFL) & O_APPEND);
	ATF_REQUIRE(realpath(path, buf) != NULL);
	ATF_CHECK_EQ(buf[0], '/');
	(void)close(fd);
	(void)unlink(path);

#ifdef _XOPEN_SOURCE
	/* XSI: the pseudo-terminal functions and O_NOCTTY */
	fd = posix_openpt(O_RDWR | O_NOCTTY);
	ATF_REQUIRE(fd != -1);
	ATF_REQUIRE(grantpt(fd) == 0 && unlockpt(fd) == 0);
	ATF_REQUIRE_EQ(ptsname_r(fd, buf, sizeof(buf)), 0);
	ATF_CHECK(strncmp(buf, "/dev/", 5) == 0);
	ATF_CHECK_EQ(ptsname_r(fd, buf, 1), ERANGE);
	(void)close(fd);
#endif
}

static int
symbol(void)
{
	return 0;
}

ATF_TC_WITHOUT_HEAD(dladdr_info);
ATF_TC_BODY(dladdr_info, tc)
{
	Dl_info_t info;
	void *addr;

	ATF_REQUIRE(dladdr((void *)(uintptr_t)symbol, &info) != 0);
	ATF_CHECK(info.dli_fname != NULL);
	ATF_CHECK(info.dli_fbase != NULL);
	addr = info.dli_saddr;		/* void *, as the standard has it */
	/* the nearest symbol at or below the address, if any */
	ATF_CHECK(addr == NULL ||
	    (uintptr_t)addr <= (uintptr_t)symbol);
}

ATF_TC_WITHOUT_HEAD(strings);
ATF_TC_BODY(strings, tc)
{
	locale_t loc;
	wchar_t *w;

	ATF_CHECK_EQ(fnmatch("A*C", "abc", FNM_CASEFOLD), 0);
	ATF_CHECK_EQ(fnmatch("A*C", "abc", 0), FNM_NOMATCH);

	loc = newlocale(LC_ALL_MASK, "C", (locale_t)0);
	ATF_REQUIRE(loc != (locale_t)0);
	ATF_CHECK(nl_langinfo_l(CODESET, loc)[0] != '\0');
	freelocale(loc);

	ATF_CHECK_EQ(wcscasecmp(L"AbC", L"abc"), 0);
	ATF_CHECK_EQ(wcsncasecmp(L"ABx", L"aby", 2), 0);
	w = wcsdup(L"posix");
	ATF_REQUIRE(w != NULL);
	ATF_CHECK(wcscmp(w, L"posix") == 0);
	free(w);
}

ATF_TC_WITHOUT_HEAD(byteorder);
ATF_TC_BODY(byteorder, tc)
{
	const union { uint32_t u; unsigned char b[4]; } v = { 0x01020304 };

	ATF_CHECK(BYTE_ORDER == LITTLE_ENDIAN || BYTE_ORDER == BIG_ENDIAN);
	ATF_CHECK_EQ(v.b[0], BYTE_ORDER == LITTLE_ENDIAN ? 4 : 1);
	ATF_CHECK_EQ(be32toh(htobe32(0xdeadbeef)), 0xdeadbeef);
	ATF_CHECK_EQ(le64toh(htole64(0x0102030405060708ULL)),
	    0x0102030405060708ULL);
	ATF_CHECK_EQ(htobe16(0x1234), BYTE_ORDER == BIG_ENDIAN ? 0x1234 : 0x3412);
}

ATF_TC_WITHOUT_HEAD(renameat_stdio);
ATF_TC_BODY(renameat_stdio, tc)
{
	struct stat sb;
	int fd;

	fd = open("from", O_CREAT | O_WRONLY, 0600);
	ATF_REQUIRE(fd != -1);
	ATF_REQUIRE_EQ(fchmod(fd, 0640), 0);
	(void)close(fd);
	ATF_REQUIRE_EQ(renameat(AT_FDCWD, "from", AT_FDCWD, "to"), 0);
	ATF_REQUIRE_EQ(stat("to", &sb), 0);
	ATF_CHECK_EQ(sb.st_mode & 0777, 0640);
	ATF_CHECK_EQ(getpgid(0), getpgrp());
}

ATF_TC_WITHOUT_HEAD(asprintf_base);
ATF_TC_BODY(asprintf_base, tc)
{
	char *s = NULL;

	ATF_REQUIRE_EQ(asprintf(&s, "%d-%s", 2024, "base"), 9);
	ATF_CHECK_STREQ(s, "2024-base");
	free(s);
}

ATF_TC_WITHOUT_HEAD(cmsg_cloexec);
ATF_TC_BODY(cmsg_cloexec, tc)
{
	union {
		struct cmsghdr hdr;
		char buf[CMSG_SPACE(sizeof(int))];
	} cm;
	struct msghdr msg;
	struct iovec iov;
	char c = 'x';
	int sv[2], fd;

	ATF_REQUIRE_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);
	memset(&msg, 0, sizeof(msg));
	memset(&cm, 0, sizeof(cm));
	iov.iov_base = &c;
	iov.iov_len = 1;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = cm.buf;
	msg.msg_controllen = sizeof(cm.buf);
	cm.hdr.cmsg_len = CMSG_LEN(sizeof(int));
	cm.hdr.cmsg_level = SOL_SOCKET;
	cm.hdr.cmsg_type = SCM_RIGHTS;
	memcpy(CMSG_DATA(&cm.hdr), &sv[0], sizeof(int));
	ATF_REQUIRE_EQ(sendmsg(sv[0], &msg, 0), 1);

	memset(&cm, 0, sizeof(cm));
	msg.msg_controllen = sizeof(cm.buf);
	ATF_REQUIRE_EQ(recvmsg(sv[1], &msg, MSG_CMSG_CLOEXEC), 1);
	ATF_REQUIRE(CMSG_FIRSTHDR(&msg) != NULL);
	memcpy(&fd, CMSG_DATA(CMSG_FIRSTHDR(&msg)), sizeof(int));
	ATF_CHECK(fcntl(fd, F_GETFD) & FD_CLOEXEC);
}

static int
cmp_int(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

#ifdef _XOPEN_SOURCE
static int nftw_seen;

static int
nftw_count(const char *path, const struct stat *st, int flag, struct FTW *f)
{
	nftw_seen++;
	return 0;
}
#endif

ATF_TC_WITHOUT_HEAD(names_2024);
ATF_TC_BODY(names_2024, tc)
{
	static int keys[] = { 3, 1, 2 };
	posix_tnode *root = NULL, *node;
	intptr_t failed = (intptr_t)SHM_FAILED;
	pthread_t none = PTHREAD_NULL;
	struct stat st;
	long name_max, nsig;
	size_t i;

	ATF_CHECK_EQ(FNM_IGNORECASE, FNM_CASEFOLD);
	ATF_CHECK_EQ(fnmatch("A*C", "abc", FNM_IGNORECASE), 0);

	/* the signal count: NSIG, bounded by NSIG_MAX */
	nsig = sysconf(_SC_NSIG);
	ATF_CHECK_EQ(nsig, SIGRTMAX + 1);
	ATF_CHECK(nsig <= NSIG_MAX);

	/* a text domain is "<domain>.mo" in the directory */
	name_max = pathconf("/", _PC_NAME_MAX);
	ATF_REQUIRE(name_max > 3);
	ATF_CHECK_EQ(pathconf("/", _PC_TEXTDOMAIN_MAX), name_max - 3);
	ATF_CHECK(pathconf("/", _PC_TEXTDOMAIN_MAX) >= _POSIX_NAME_MAX - 3);

	for (i = 0; i < __arraycount(keys); i++)
		ATF_REQUIRE(tsearch(&keys[i], &root, cmp_int) != NULL);
	node = tfind(&keys[1], &root, cmp_int);
	ATF_REQUIRE(node != NULL);
	ATF_CHECK_EQ(**(int **)node, 1);

	ATF_CHECK_EQ(failed, -1);
	ATF_CHECK(shmat(-1, NULL, 0) == SHM_FAILED);

	ATF_CHECK(!pthread_equal(none, pthread_self()));

	ATF_REQUIRE(stat("/", &st) == 0);
	ATF_CHECK(!S_TYPEISMQ(&st) && !S_TYPEISSEM(&st) &&
	    !S_TYPEISSHM(&st) && !S_TYPEISTMO(&st));

#ifdef _XOPEN_SOURCE
	/* FTW_XDEV is accepted; within one device it changes nothing */
	nftw_seen = 0;
	ATF_REQUIRE(nftw("/dev/null", nftw_count, 4, FTW_XDEV) == 0);
	ATF_CHECK_EQ(nftw_seen, 1);
#endif
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, limits);
	ATF_TP_ADD_TC(tp, stdlib_names);
	ATF_TP_ADD_TC(tp, dladdr_info);
	ATF_TP_ADD_TC(tp, strings);
	ATF_TP_ADD_TC(tp, byteorder);
	ATF_TP_ADD_TC(tp, renameat_stdio);
	ATF_TP_ADD_TC(tp, asprintf_base);
	ATF_TP_ADD_TC(tp, cmsg_cloexec);
	ATF_TP_ADD_TC(tp, names_2024);
	return atf_no_error();
}
