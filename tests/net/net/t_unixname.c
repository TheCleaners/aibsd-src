/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Local sockets with names that are not files: unix(4), "Names that are
 * not files".
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define	OK(x)		ATF_REQUIRE_EQ_MSG(0, (x), "%s: %s", #x,	\
			    strerror(errno))
#define	FD(x)		ATF_REQUIRE_MSG((x) != -1, "%s: %s", #x,	\
			    strerror(errno))
#define	FAILS(e, x)	ATF_REQUIRE_ERRNO(e, (x) == -1)
#define	SA(a)		((struct sockaddr *)(a))

/*
 * The name is a zero, the PID, tag, another zero, and last.  Nothing says
 * where a name ends but the length, so the rest is filled with junk.
 */
static socklen_t
name(struct sockaddr_un *a, const char *tag, char last)
{
	int n;

	memset(a, 'J', sizeof(*a));
	a->sun_family = AF_LOCAL;
	a->sun_path[0] = '\0';
	n = 1 + snprintf(a->sun_path + 1, sizeof(a->sun_path) - 3, "%d.%s",
	    (int)getpid(), tag) + 1;
	a->sun_path[n++] = last;
	return offsetof(struct sockaddr_un, sun_path) + n;
}

static int
named(int type, const char *tag)
{
	struct sockaddr_un a;
	const socklen_t len = name(&a, tag, 'x');
	int s;

	FD(s = socket(AF_LOCAL, type, 0));
	OK(bind(s, SA(&a), len));
	return s;
}

/* Connect a new socket to the name; -1 and errno if that fails. */
static int
reach(int type, const char *tag)
{
	struct sockaddr_un a;
	const socklen_t len = name(&a, tag, 'x');
	int s, e;

	FD(s = socket(AF_LOCAL, type, 0));
	if (connect(s, SA(&a), len) == -1) {
		e = errno;
		OK(close(s));
		errno = e;
		return -1;
	}
	return s;
}

static void
talk(int from, int to)
{
	char ch = 0;

	ATF_REQUIRE_EQ(1, write(from, "t", 1));
	ATF_REQUIRE_EQ(1, read(to, &ch, 1));
	ATF_REQUIRE_EQ('t', ch);
}

static void
is(int (*get)(int, struct sockaddr *, socklen_t *), int s,
    const struct sockaddr_un *a, socklen_t len)
{
	struct sockaddr_un r;
	socklen_t n = sizeof(r);

	OK(get(s, SA(&r), &n));
	ATF_REQUIRE_EQ_MSG(len, n, "length %u, not %u", (unsigned)n,
	    (unsigned)len);
	ATF_REQUIRE_EQ(AF_LOCAL, r.sun_family);
	ATF_REQUIRE_EQ(0, memcmp(r.sun_path, a->sun_path,
	    len - offsetof(struct sockaddr_un, sun_path)));
}

static void
connections(int type)
{
	struct sockaddr_un a, b;
	const socklen_t len = name(&a, "conn", 'a');
	int s, s2, c, d;

	(void)name(&b, "conn", 'b');
	FD(s = socket(AF_LOCAL, type, 0));
	OK(bind(s, SA(&a), len));
	FAILS(EINVAL, bind(s, SA(&b), len));
	is(getsockname, s, &a, len);

	/* It exists, but does not listen yet. */
	FD(c = socket(AF_LOCAL, type, 0));
	FAILS(ECONNREFUSED, connect(c, SA(&a), len));
	OK(listen(s, 5));

	/* The name is taken; other bytes or another length are other names. */
	FD(s2 = socket(AF_LOCAL, type, 0));
	FAILS(EADDRINUSE, bind(s2, SA(&a), len));
	FAILS(ECONNREFUSED, connect(c, SA(&b), len));
	FAILS(ECONNREFUSED, connect(c, SA(&a), len - 1));
	OK(bind(s2, SA(&a), len - 1));
	OK(close(s2));

	OK(connect(c, SA(&a), len));
	is(getpeername, c, &a, len);
	FD(d = accept(s, NULL, NULL));
	is(getsockname, d, &a, len);
	talk(c, d);
	talk(d, c);

	/* The name goes with s, the connection stays. */
	OK(close(s));
	FD(s = socket(AF_LOCAL, type, 0));
	FAILS(ECONNREFUSED, connect(s, SA(&a), len));
	OK(bind(s, SA(&a), len));
	talk(c, d);
	OK(close(s));
	OK(close(c));
	OK(close(d));
}

ATF_TC(connect);
ATF_TC_HEAD(connect, tc)
{
	atf_tc_set_md_var(tc, "descr", "bind, listen, connect and accept "
	    "with a name that is not a file, and its end at close");
}
ATF_TC_BODY(connect, tc)
{

	connections(SOCK_STREAM);
	connections(SOCK_SEQPACKET);
}

ATF_TC(types);
ATF_TC_HEAD(types, tc)
{
	atf_tc_set_md_var(tc, "descr", "each type of socket has its names");
}
ATF_TC_BODY(types, tc)
{

	(void)named(SOCK_DGRAM, "t");
	FAILS(ECONNREFUSED, reach(SOCK_STREAM, "t"));
	OK(listen(named(SOCK_STREAM, "t"), 5));
	OK(listen(named(SOCK_SEQPACKET, "t"), 5));
	FD(reach(SOCK_STREAM, "t"));
	FD(reach(SOCK_SEQPACKET, "t"));
	FD(reach(SOCK_DGRAM, "t"));
}

ATF_TC(sendto);
ATF_TC_HEAD(sendto, tc)
{
	atf_tc_set_md_var(tc, "descr", "datagrams to a name, and back to the "
	    "name they came from");
}
ATF_TC_BODY(sendto, tc)
{
	struct sockaddr_un a, b, r;
	const socklen_t len = name(&a, "to", 'x');
	socklen_t n;
	char ch;
	int s, c;

	(void)name(&b, "back", 'x');
	s = named(SOCK_DGRAM, "to");
	c = named(SOCK_DGRAM, "back");
	ATF_REQUIRE_EQ(1, sendto(c, "1", 1, 0, SA(&a), len));
	n = sizeof(r);
	ATF_REQUIRE_EQ(1, recvfrom(s, &ch, 1, 0, SA(&r), &n));
	ATF_REQUIRE_EQ('1', ch);
	ATF_REQUIRE_EQ(len + 2, n);
	ATF_REQUIRE_EQ(0, memcmp(r.sun_path, b.sun_path,
	    n - offsetof(struct sockaddr_un, sun_path)));
	ATF_REQUIRE_EQ(1, sendto(s, "2", 1, 0, SA(&r), n));
	ATF_REQUIRE_EQ(1, read(c, &ch, 1));
	ATF_REQUIRE_EQ('2', ch);
	OK(close(s));
	FAILS(ECONNREFUSED, sendto(c, "3", 1, 0, SA(&a), len));
}

ATF_TC(zeros);
ATF_TC_HEAD(zeros, tc)
{
	atf_tc_set_md_var(tc, "descr", "a path that was forgotten does not "
	    "become a name");
}
ATF_TC_BODY(zeros, tc)
{
	struct sockaddr_un a;
	socklen_t len;
	int s;

	memset(&a, 0, sizeof(a));
	a.sun_family = AF_LOCAL;
	FD(s = socket(AF_LOCAL, SOCK_DGRAM, 0));
	for (len = offsetof(struct sockaddr_un, sun_path) + 1;
	    len <= sizeof(a); len++) {
		FAILS(ENOENT, bind(s, SA(&a), len));
		FAILS(ENOENT, connect(s, SA(&a), len));
	}
	/* No path at all is no address. */
	len = offsetof(struct sockaddr_un, sun_path);
	FAILS(EINVAL, bind(s, SA(&a), len));

	/* One byte at the very end is enough. */
	a.sun_path[sizeof(a.sun_path) - 1] = 1;
	OK(bind(s, SA(&a), sizeof(a)));
}

ATF_TC(root);
ATF_TC_HEAD(root, tc)
{
	atf_tc_set_md_var(tc, "descr", "each root directory has its names");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(root, tc)
{
	int s, in, c, d, top;

	FD(top = open("/", O_RDONLY | O_DIRECTORY));
	OK(mkdir("jail", 0755));
	OK(mkdir("jail/deeper", 0755));
	OK(listen(s = named(SOCK_STREAM, "r"), 5));
	FD(c = reach(SOCK_STREAM, "r"));
	FD(d = accept(s, NULL, NULL));

	/* The same directory by another name is the same root. */
	OK(chroot("/"));
	FD(reach(SOCK_STREAM, "r"));

	/* Below a new root the name is not seen, and not in the way. */
	OK(chroot("jail"));
	OK(chdir("/"));
	FAILS(ECONNREFUSED, reach(SOCK_STREAM, "r"));
	OK(listen(in = named(SOCK_STREAM, "r"), 5));
	OK(close(s));
	FD(reach(SOCK_STREAM, "r"));

	/* A connection from outside goes on. */
	talk(c, d);
	talk(d, c);

	/* And again further down. */
	OK(chroot("deeper"));
	FAILS(ECONNREFUSED, reach(SOCK_STREAM, "r"));
	OK(close(in));
	(void)named(SOCK_STREAM, "r");

	/* The result file is out there. */
	OK(fchroot(top));
}

ATF_TC(exit);
ATF_TC_HEAD(exit, tc)
{
	atf_tc_set_md_var(tc, "descr", "a name is free when the last process "
	    "with the socket has exited, and not before");
}
ATF_TC_BODY(exit, tc)
{
	struct sockaddr_un a;
	const socklen_t len = name(&a, "e", 'x');
	int c, s, status;
	pid_t pid;

	OK(listen(s = named(SOCK_STREAM, "kept"), 5));
	FD(c = socket(AF_LOCAL, SOCK_STREAM, 0));
	FD(pid = fork());
	if (pid == 0) {
		if (bind(c, SA(&a), len) == -1)
			_exit(1);
		if (close(s) == -1)
			_exit(2);
		_exit(0);
	}
	ATF_REQUIRE_EQ(pid, waitpid(pid, &status, 0));
	ATF_REQUIRE_EQ(0, status);

	/* The child bound our socket, and closed only its own copy of s. */
	is(getsockname, c, &a, len);
	FD(reach(SOCK_STREAM, "kept"));

	OK(close(c));
	FD(pid = fork());
	if (pid == 0) {
		if ((c = socket(AF_LOCAL, SOCK_STREAM, 0)) == -1)
			_exit(1);
		if (bind(c, SA(&a), len) == -1)
			_exit(2);
		if (listen(c, 5) == -1)
			_exit(3);
		_exit(0);
	}
	ATF_REQUIRE_EQ(pid, waitpid(pid, &status, 0));
	ATF_REQUIRE_EQ(0, status);
	FAILS(ECONNREFUSED, reach(SOCK_STREAM, "e"));
	(void)named(SOCK_STREAM, "e");
}

ATF_TC(descriptor);
ATF_TC_HEAD(descriptor, tc)
{
	atf_tc_set_md_var(tc, "descr", "a socket with a name is passed over "
	    "a connection made by name, and takes its name along");
}
ATF_TC_BODY(descriptor, tc)
{
	union {
		struct cmsghdr h;
		char space[CMSG_SPACE(sizeof(int))];
	} u;
	struct msghdr m;
	struct iovec v;
	struct cmsghdr *h;
	int s, c, d, passed;
	char ch = 'p';

	OK(listen(s = named(SOCK_STREAM, "over"), 5));
	FD(c = reach(SOCK_STREAM, "over"));
	FD(d = accept(s, NULL, NULL));
	OK(listen(passed = named(SOCK_SEQPACKET, "passed"), 5));

	memset(&m, 0, sizeof(m));
	memset(&u, 0, sizeof(u));
	v.iov_base = &ch;
	v.iov_len = 1;
	m.msg_iov = &v;
	m.msg_iovlen = 1;
	m.msg_control = &u;
	m.msg_controllen = sizeof(u);
	h = CMSG_FIRSTHDR(&m);
	h->cmsg_len = CMSG_LEN(sizeof(int));
	h->cmsg_level = SOL_SOCKET;
	h->cmsg_type = SCM_RIGHTS;
	memcpy(CMSG_DATA(h), &passed, sizeof(int));
	ATF_REQUIRE_EQ(1, sendmsg(c, &m, 0));
	OK(close(passed));

	/* On its way it still has its name. */
	FD(reach(SOCK_SEQPACKET, "passed"));

	memset(&u, 0, sizeof(u));
	m.msg_controllen = sizeof(u);
	ATF_REQUIRE_EQ(1, recvmsg(d, &m, 0));
	h = CMSG_FIRSTHDR(&m);
	ATF_REQUIRE(h != NULL);
	ATF_REQUIRE_EQ(SCM_RIGHTS, h->cmsg_type);
	memcpy(&passed, CMSG_DATA(h), sizeof(int));
	FD(reach(SOCK_SEQPACKET, "passed"));
	FD(accept(passed, NULL, NULL));
	OK(close(passed));
	FAILS(ECONNREFUSED, reach(SOCK_SEQPACKET, "passed"));
}

#define	MANY	100

ATF_TC(many);
ATF_TC_HEAD(many, tc)
{
	atf_tc_set_md_var(tc, "descr", "each of many names leads to its own "
	    "socket");
}
ATF_TC_BODY(many, tc)
{
	struct sockaddr_un a;
	char tag[8], ch;
	int s[MANY], c, i;
	socklen_t len;

	for (i = 0; i < MANY; i++) {
		snprintf(tag, sizeof(tag), "m%d", i);
		s[i] = named(SOCK_DGRAM, tag);
	}
	for (i = 0; i < MANY; i += 2)
		OK(close(s[i]));
	FD(c = socket(AF_LOCAL, SOCK_DGRAM, 0));
	for (i = 0; i < MANY; i++) {
		snprintf(tag, sizeof(tag), "m%d", i);
		len = name(&a, tag, 'x');
		if (i % 2 == 0) {
			FAILS(ECONNREFUSED,
			    sendto(c, "", 1, 0, SA(&a), len));
			continue;
		}
		ch = (char)i;
		ATF_REQUIRE_EQ(1, sendto(c, &ch, 1, 0, SA(&a), len));
		ch = 0;
		ATF_REQUIRE_EQ(1, read(s[i], &ch, 1));
		ATF_REQUIRE_EQ((char)i, ch);
	}
}

#define	RACERS	8
#define	ROUNDS	20000

static const char *volatile raceerr;

/*
 * All threads bind, listen, connect and close the same three names.  Any
 * order is possible; the kernel must stay up and give the errors that make
 * sense.
 */
static void *
racer(void *cookie)
{
	unsigned x = (unsigned)(uintptr_t)cookie * 7919 + 1;
	static const char *const tags[] = { "r0", "r1", "r2" };
	static const int types[] = {
		SOCK_DGRAM, SOCK_STREAM, SOCK_SEQPACKET, SOCK_SEQPACKET
	};
	struct sockaddr_un a;
	socklen_t len;
	int s, d, type;

	for (int i = 0; i < ROUNDS && raceerr == NULL; i++) {
		x = x * 1103515245 + 12345;
		len = name(&a, tags[(x >> 16) % 3], 'x');
		type = types[(x >> 20) & 3];
		if ((s = socket(AF_LOCAL, type, 0)) == -1) {
			raceerr = "socket";
			break;
		}
		if ((x >> 24) & 1) {
			if (bind(s, SA(&a), len) == -1) {
				if (errno != EADDRINUSE)
					raceerr = "bind";
			} else if (type != SOCK_DGRAM) {
				if (listen(s, 5) == -1)
					raceerr = "listen";
				(void)fcntl(s, F_SETFL, O_NONBLOCK);
				if ((d = accept(s, NULL, NULL)) != -1)
					(void)close(d);
			}
		} else if (connect(s, SA(&a), len) == -1) {
			if (errno != ECONNREFUSED && errno != ECONNRESET)
				raceerr = "connect";
		} else
			(void)write(s, "r", 1);
		if (close(s) == -1)
			raceerr = "close";
	}
	return NULL;
}

ATF_TC(race);
ATF_TC_HEAD(race, tc)
{
	atf_tc_set_md_var(tc, "descr", "bind, listen, connect and close of "
	    "the same names by many threads");
}
ATF_TC_BODY(race, tc)
{
	static const char *const tags[] = { "r0", "r1", "r2" };
	pthread_t t[RACERS];

	(void)signal(SIGPIPE, SIG_IGN);
	for (uintptr_t i = 0; i < RACERS; i++)
		ATF_REQUIRE_EQ(0, pthread_create(&t[i], NULL, racer,
		    (void *)i));
	for (int i = 0; i < RACERS; i++)
		ATF_REQUIRE_EQ(0, pthread_join(t[i], NULL));
	ATF_REQUIRE_MSG(raceerr == NULL, "unexpected error of %s", raceerr);

	/* No name is left over. */
	for (int i = 0; i < 3; i++) {
		(void)named(SOCK_DGRAM, tags[i]);
		(void)named(SOCK_STREAM, tags[i]);
		(void)named(SOCK_SEQPACKET, tags[i]);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, connect);
	ATF_TP_ADD_TC(tp, types);
	ATF_TP_ADD_TC(tp, sendto);
	ATF_TP_ADD_TC(tp, zeros);
	ATF_TP_ADD_TC(tp, root);
	ATF_TP_ADD_TC(tp, exit);
	ATF_TP_ADD_TC(tp, descriptor);
	ATF_TP_ADD_TC(tp, many);
	ATF_TP_ADD_TC(tp, race);
	return atf_no_error();
}
