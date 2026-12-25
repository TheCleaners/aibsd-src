/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The NFS server, asked in its own language: version 3 requests made by
 * hand and sent over UDP and TCP, IPv4 and IPv6, so that they can be
 * repeated like a client does that got no answer.  Then some answers
 * are looked at more closely than our client does.
 *
 * One rump kernel has the server, the exported FFS, and the sockets of
 * all clients.  They talk over lo0 and are told apart by its addresses.
 * It needs neither root nor a network.
 */

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include <net/if.h>
#include <netinet/in.h>
#include <netinet/in_var.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>

#include <nfs/rpcv2.h>
#include <nfs/nfsproto.h>
#include <nfs/nfs.h>

#include <atf-c.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <rump/rump.h>
#include <rump/rump_namei.h>
#include <rump/rump_syscalls.h>
#include <rump/rumpvnode_if.h>

#include "../../h_macros.h"
#include "../common/h_fsmacros.h"

#define	EXPORT		"/export"
#define	NFSDS		8
#define	PORT		2049

/* How the requests go. */
enum transport { UDP4, TCP4, UDP6, TCP6 };
#define	IS_TCP(tr)	((tr) == TCP4 || (tr) == TCP6)
#define	IS_V6(tr)	((tr) == UDP6 || (tr) == TCP6)

/*
 * XDR
 */
struct buf {
	size_t	len;
	size_t	off;		/* for reading */
	uint8_t	data[70000];
};

struct fh {
	size_t	len;
	uint8_t	data[NFSX_V3FHMAX];
};

static void
put(struct buf *b, const void *p, size_t len)
{

	ATF_REQUIRE(b->len + roundup(len, 4) <= sizeof(b->data));
	memcpy(b->data + b->len, p, len);
	memset(b->data + b->len + len, 0, roundup(len, 4) - len);
	b->len += roundup(len, 4);
}

static void
put32(struct buf *b, uint32_t v)
{

	v = htonl(v);
	put(b, &v, sizeof(v));
}

static void
put64(struct buf *b, uint64_t v)
{

	put32(b, v >> 32);
	put32(b, v & 0xffffffffU);
}

static void
putopaque(struct buf *b, const void *p, size_t len)
{

	put32(b, len);
	put(b, p, len);
}

static const void *
get(struct buf *b, size_t len)
{
	const void *p = b->data + b->off;

	ATF_REQUIRE_MSG(b->off + roundup(len, 4) <= b->len,
	    "reply of %zu bytes is too short", b->len);
	b->off += roundup(len, 4);
	return p;
}

static uint32_t
get32(struct buf *b)
{
	uint32_t v;

	memcpy(&v, get(b, sizeof(v)), sizeof(v));
	return ntohl(v);
}

/*
 * The server
 */
static void *
nfsd(void *arg)
{
	struct nfsd_srvargs nsd;

	memset(&nsd, 0, sizeof(nsd));
	if (rump_sys_nfssvc(NFSSVC_NFSD, &nsd) == -1)
		warn("nfsd");
	return NULL;
}

/* Give new connections to the nfsds. */
static void *
acceptor(void *arg)
{
	int s = *(int *)arg;

	for (;;) {
		struct sockaddr_storage ss;
		socklen_t len = sizeof(ss);
		struct nfsd_args na;
		int fd;

		fd = rump_sys_accept(s, (struct sockaddr *)&ss, &len);
		if (fd == -1) {
			warn("accept");
			return NULL;
		}
		na.sock = fd;
		na.name = &ss;
		na.namelen = len;
		if (rump_sys_nfssvc(NFSSVC_ADDSOCK, &na) == -1)
			warn("nfssvc: connection");
		rump_sys_close(fd);
	}
}

/* Address number "host", from 1; 1 is the server's. */
static socklen_t
address(struct sockaddr_storage *ss, bool v6, unsigned host, unsigned port)
{
	struct sockaddr_in *sin = (struct sockaddr_in *)ss;
	struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ss;

	memset(ss, 0, sizeof(*ss));
	if (v6) {
		sin6->sin6_len = sizeof(*sin6);
		sin6->sin6_family = AF_INET6;
		sin6->sin6_port = htons(port);
		if (host != 1)
			sin6->sin6_addr.s6_addr[0] = 0xfd;
		sin6->sin6_addr.s6_addr[15] = host;
		return sizeof(*sin6);
	} else {
		sin->sin_len = sizeof(*sin);
		sin->sin_family = AF_INET;
		sin->sin_port = htons(port);
		sin->sin_addr.s_addr = htonl(INADDR_LOOPBACK - 1 + host);
		return sizeof(*sin);
	}
}

static void
add_address(bool v6, unsigned host)
{
	struct sockaddr_storage ss;
	struct ifaliasreq ia;
	struct in6_aliasreq ia6;
	int s;

	RL(s = rump_sys_socket(v6 ? AF_INET6 : AF_INET, SOCK_DGRAM, 0));
	address(&ss, v6, host, 0);
	if (v6) {
		memset(&ia6, 0, sizeof(ia6));
		strlcpy(ia6.ifra_name, "lo0", sizeof(ia6.ifra_name));
		memcpy(&ia6.ifra_addr, &ss, sizeof(ia6.ifra_addr));
		ia6.ifra_prefixmask.sin6_len = sizeof(ia6.ifra_prefixmask);
		ia6.ifra_prefixmask.sin6_family = AF_INET6;
		memset(&ia6.ifra_prefixmask.sin6_addr, 0xff,
		    sizeof(ia6.ifra_prefixmask.sin6_addr));
		ia6.ifra_lifetime.ia6t_vltime = ND6_INFINITE_LIFETIME;
		ia6.ifra_lifetime.ia6t_pltime = ND6_INFINITE_LIFETIME;
		RL(rump_sys_ioctl(s, SIOCAIFADDR_IN6, &ia6));
	} else {
		memset(&ia, 0, sizeof(ia));
		strlcpy(ia.ifra_name, "lo0", sizeof(ia.ifra_name));
		memcpy(&ia.ifra_addr, &ss, sizeof(ia.ifra_addr));
		((struct sockaddr_in *)&ss)->sin_addr.s_addr = 0xffffffffU;
		memcpy(&ia.ifra_mask, &ss, sizeof(ia.ifra_mask));
		RL(rump_sys_ioctl(s, SIOCAIFADDR, &ia));
	}
	RL(rump_sys_close(s));
}

static void
serve(bool v6)
{
	static int listener[2];
	struct sockaddr_storage ss;
	struct nfsd_args na;
	socklen_t len;
	pthread_t t;
	int one = 1, af = v6 ? AF_INET6 : AF_INET, s;

	len = address(&ss, v6, 1, PORT);
	if (v6)
		((struct sockaddr_in6 *)&ss)->sin6_addr = in6addr_any;
	else
		((struct sockaddr_in *)&ss)->sin_addr.s_addr = INADDR_ANY;

	RL(s = rump_sys_socket(af, SOCK_DGRAM, 0));
	if (v6) {
		RL(rump_sys_setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY,
		    &one, sizeof(one)));
	}
	RL(rump_sys_bind(s, (struct sockaddr *)&ss, len));
	memset(&na, 0, sizeof(na));
	na.sock = s;
	RL(rump_sys_nfssvc(NFSSVC_ADDSOCK, &na));
	RL(rump_sys_close(s));

	RL(s = rump_sys_socket(af, SOCK_STREAM, 0));
	if (v6) {
		RL(rump_sys_setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY,
		    &one, sizeof(one)));
	}
	RL(rump_sys_bind(s, (struct sockaddr *)&ss, len));
	RL(rump_sys_listen(s, 64));
	listener[v6] = s;
	RZ(pthread_create(&t, NULL, acceptor, &listener[v6]));
}

static struct fh rootfh;

static void
getfh_path(const char *path, struct fh *fh)
{

	fh->len = sizeof(fh->data);
	RL(rump_sys_getfh(path, fh->data, &fh->len));
}

/* Start the server, with an empty file system for everybody. */
static void
setup(const atf_tc_t *tc)
{
	struct mountd_exports_list mel;
	struct export_args ea;
	pthread_t t;
	void *fsarg;
	int i;

	RZ(rump_init());
	if (ffs_fstest_newfs(tc, &fsarg, FSTEST_IMGNAME, FSTEST_IMGSIZE,
	    NULL) != 0)
		atf_tc_fail("newfs failed");
	if (ffs_fstest_mount(tc, fsarg, EXPORT, 0) != 0)
		atf_tc_fail_errno("mount failed");
	RL(rump_sys_chmod(EXPORT, 0777));

	/* To all, from any port, root stays root. */
	memset(&ea, 0, sizeof(ea));
	ea.ex_flags = MNT_EXPORTED | MNT_EXNORESPORT;
	mel.mel_path = EXPORT;
	mel.mel_nexports = 1;
	mel.mel_exports = &ea;
	RL(rump_sys_nfssvc(NFSSVC_REPLACEEXPORTSLIST, &mel));
	getfh_path(EXPORT, &rootfh);

	for (i = 0; i < NFSDS; i++)
		RZ(pthread_create(&t, NULL, nfsd, NULL));
	add_address(false, 2);
	add_address(true, 2);
	serve(false);
	serve(true);

	/* An lwp of our own, for the vnode locks. */
	RZ(rump_pub_lwproc_newlwp(rump_sys_getpid()));
}

/*
 * A client
 */
struct client {
	enum transport	tr;
	int		fd;
};

static void
client_open(struct client *cl, enum transport tr, unsigned host)
{
	struct sockaddr_storage ss;
	struct timeval tv = { .tv_sec = 20 };
	socklen_t len;

	cl->tr = tr;
	RL(cl->fd = rump_sys_socket(IS_V6(tr) ? AF_INET6 : AF_INET,
	    IS_TCP(tr) ? SOCK_STREAM : SOCK_DGRAM, 0));
	RL(rump_sys_setsockopt(cl->fd, SOL_SOCKET, SO_RCVTIMEO,
	    &tv, sizeof(tv)));
	len = address(&ss, IS_V6(tr), host, 0);
	RL(rump_sys_bind(cl->fd, (struct sockaddr *)&ss, len));
	if (IS_TCP(tr)) {
		len = address(&ss, IS_V6(tr), 1, PORT);
		RL(rump_sys_connect(cl->fd, (struct sockaddr *)&ss, len));
	}
}

static void
client_close(struct client *cl)
{

	RL(rump_sys_close(cl->fd));
}

/* Send the bytes; over TCP they are "n" records, already marked. */
static void
client_write(struct client *cl, const void *p, size_t size)
{
	struct sockaddr_storage ss;
	socklen_t len;
	ssize_t n;

	if (IS_TCP(cl->tr)) {
		n = rump_sys_write(cl->fd, p, size);
	} else {
		len = address(&ss, IS_V6(cl->tr), 1, PORT);
		n = rump_sys_sendto(cl->fd, p, size, 0,
		    (struct sockaddr *)&ss, len);
	}
	if (n == -1)
		atf_tc_fail_errno("send");
	ATF_REQUIRE_EQ((size_t)n, size);
}

static void
client_send(struct client *cl, const struct buf *call)
{
	static uint8_t rec[sizeof(call->data) + 4];
	uint32_t mark = htonl(0x80000000U | call->len);

	if (!IS_TCP(cl->tr)) {
		client_write(cl, call->data, call->len);
		return;
	}
	memcpy(rec, &mark, sizeof(mark));
	memcpy(rec + sizeof(mark), call->data, call->len);
	client_write(cl, rec, call->len + sizeof(mark));
}

/* Read a whole reply.  Returns false if none comes in time. */
static bool
client_recv(struct client *cl, struct buf *reply)
{
	uint32_t mark;
	size_t want, have;
	ssize_t n;

	reply->off = 0;
	if (!IS_TCP(cl->tr)) {
		n = rump_sys_recvfrom(cl->fd, reply->data,
		    sizeof(reply->data), 0, NULL, NULL);
		if (n == -1 && errno == EAGAIN)
			return false;
		if (n == -1)
			atf_tc_fail_errno("receive");
		reply->len = n;
		return true;
	}

	for (have = 0; have < sizeof(mark); have += n) {
		n = rump_sys_read(cl->fd, (char *)&mark + have,
		    sizeof(mark) - have);
		if (n == -1 && errno == EAGAIN && have == 0)
			return false;
		if (n == -1)
			atf_tc_fail_errno("read");
		ATF_REQUIRE_MSG(n != 0, "server closed the connection");
	}
	want = ntohl(mark) & 0x7fffffff;
	ATF_REQUIRE((ntohl(mark) & 0x80000000U) != 0);
	ATF_REQUIRE(want <= sizeof(reply->data));
	for (have = 0; have < want; have += n) {
		n = rump_sys_read(cl->fd, reply->data + have, want - have);
		if (n == -1)
			atf_tc_fail_errno("read");
		ATF_REQUIRE_MSG(n != 0, "server closed the connection");
	}
	reply->len = want;
	return true;
}

/* No reply is expected; do not wait for it as long as for others. */
static void
client_silence(struct client *cl)
{
	static struct buf reply;
	struct timeval tv = { .tv_sec = 1 };

	RL(rump_sys_setsockopt(cl->fd, SOL_SOCKET, SO_RCVTIMEO,
	    &tv, sizeof(tv)));
	ATF_CHECK_MSG(!client_recv(cl, &reply), "one reply too many");
}

/* Take the reply's header off, and return the NFS status. */
static uint32_t
status(struct buf *reply, const struct buf *call)
{

	ATF_REQUIRE(memcmp(get(reply, 4), call->data, 4) == 0);	/* xid */
	ATF_REQUIRE_EQ(get32(reply), RPC_REPLY);
	ATF_REQUIRE_EQ(get32(reply), RPC_MSGACCEPTED);
	get32(reply);						/* verifier */
	(void)get(reply, get32(reply));
	ATF_REQUIRE_EQ(get32(reply), 0);			/* success */
	return get32(reply);
}

/* Send a request, wait for the reply, and return its status. */
static uint32_t
ask(struct client *cl, const struct buf *call, struct buf *reply)
{

	client_send(cl, call);
	ATF_REQUIRE_MSG(client_recv(cl, reply), "no reply");
	return status(reply, call);
}

/*
 * Requests
 */
static void
start(struct buf *b, uint32_t xid, uint32_t proc, uid_t uid)
{

	b->len = 0;
	put32(b, xid);
	put32(b, RPC_CALL);
	put32(b, RPC_VER2);
	put32(b, NFS_PROG);
	put32(b, NFS_VER3);
	put32(b, proc);
	put32(b, RPCAUTH_UNIX);
	put32(b, 5 * 4);
	put32(b, 0);			/* stamp */
	put32(b, 0);			/* machine name */
	put32(b, uid);
	put32(b, uid);			/* group */
	put32(b, 0);			/* other groups */
	put32(b, RPCAUTH_NULL);
	put32(b, 0);
}

static void
putname(struct buf *b, const struct fh *dir, const char *name)
{

	putopaque(b, dir->data, dir->len);
	putopaque(b, name, strlen(name));
}

static void
putmode(struct buf *b, mode_t mode)
{

	put32(b, 1);			/* set the mode */
	put32(b, mode);
	put32(b, 0);			/* not the user, group, size, */
	put32(b, 0);
	put32(b, 0);
	put32(b, 0);			/* access nor modification time */
	put32(b, 0);
}

static const struct buf *
remove_call(uint32_t xid, uid_t uid, const char *name)
{
	static struct buf b;

	start(&b, xid, NFSPROC_REMOVE, uid);
	putname(&b, &rootfh, name);
	return &b;
}

static const struct buf *
mkdir_call(uint32_t xid, const char *name)
{
	static struct buf b;

	start(&b, xid, NFSPROC_MKDIR, 0);
	putname(&b, &rootfh, name);
	putmode(&b, 0755);
	return &b;
}

static const struct buf *
rename_call(uint32_t xid, const char *from, const char *to)
{
	static struct buf b;

	start(&b, xid, NFSPROC_RENAME, 0);
	putname(&b, &rootfh, from);
	putname(&b, &rootfh, to);
	return &b;
}

static const struct buf *
create_call(uint32_t xid, const char *name, uint64_t verifier)
{
	static struct buf b;

	start(&b, xid, NFSPROC_CREATE, 0);
	putname(&b, &rootfh, name);
	put32(&b, NFSV3CREATE_EXCLUSIVE);
	put64(&b, verifier);
	return &b;
}

static const struct buf *
write_call(uint32_t xid, const struct fh *fh, uint64_t off, const char *data,
    uint32_t stable)
{
	static struct buf b;

	start(&b, xid, NFSPROC_WRITE, 0);
	putopaque(&b, fh->data, fh->len);
	put64(&b, off);
	put32(&b, strlen(data));
	put32(&b, stable);
	putopaque(&b, data, strlen(data));
	return &b;
}

static const struct buf *
truncate_call(uint32_t xid, const struct fh *fh, uint64_t size)
{
	static struct buf b;

	start(&b, xid, NFSPROC_SETATTR, 0);
	putopaque(&b, fh->data, fh->len);
	put32(&b, 0);			/* not the mode, user, group */
	put32(&b, 0);
	put32(&b, 0);
	put32(&b, 1);
	put64(&b, size);
	put32(&b, 0);			/* nor the times */
	put32(&b, 0);
	put32(&b, 0);			/* no condition */
	return &b;
}

static const struct buf *
getattr_call(uint32_t xid, const struct fh *fh)
{
	static struct buf b;

	start(&b, xid, NFSPROC_GETATTR, 0);
	putopaque(&b, fh->data, fh->len);
	return &b;
}

static const struct buf *
commit_call(uint32_t xid, const struct fh *fh)
{
	static struct buf b;

	start(&b, xid, NFSPROC_COMMIT, 0);
	putopaque(&b, fh->data, fh->len);
	put64(&b, 0);			/* the whole file */
	put32(&b, 0);
	return &b;
}

/* Skip the attributes after the operation, and those before it. */
static void
get_attr(struct buf *b)
{

	if (get32(b))
		(void)get(b, NFSX_V3FATTR);
}

static void
get_wcc(struct buf *b)
{

	if (get32(b))
		(void)get(b, 6 * 4);	/* size, mtime, ctime */
	get_attr(b);
}

/*
 * The exported files, seen by the server
 */
static void
touch(const char *path)
{
	int fd;

	RL(fd = rump_sys_open(path, O_CREAT | O_RDWR, 0666));
	RL(rump_sys_close(fd));
}

static bool
exists(const char *path)
{
	struct stat st;

	if (rump_sys_lstat(path, &st) == 0)
		return true;
	ATF_REQUIRE_EQ(errno, ENOENT);
	return false;
}

/*
 * A test for each way to send requests.
 */
#define	TEST_ONE(name, tr, trname, descr)				\
ATF_TC(name##_##trname);						\
ATF_TC_HEAD(name##_##trname, tc)					\
{									\
	atf_tc_set_md_var(tc, "descr", descr " (" #trname ")");	\
	atf_tc_set_md_var(tc, "require.progs", "newfs");		\
}									\
ATF_TC_BODY(name##_##trname, tc)					\
{									\
	setup(tc);							\
	name(tr);							\
}
#define	TEST_ALL(name, descr)						\
	TEST_ONE(name, UDP4, udp4, descr)				\
	TEST_ONE(name, TCP4, tcp4, descr)				\
	TEST_ONE(name, UDP6, udp6, descr)				\
	TEST_ONE(name, TCP6, tcp6, descr)
#define	TEST_TCP(name, descr)						\
	TEST_ONE(name, TCP4, tcp4, descr)				\
	TEST_ONE(name, TCP6, tcp6, descr)

#define	ADD_TCP(tp, name)						\
	ATF_TP_ADD_TC(tp, name##_tcp4);					\
	ATF_TP_ADD_TC(tp, name##_tcp6)
#define	ADD_ALL(tp, name)						\
	ATF_TP_ADD_TC(tp, name##_udp4);					\
	ATF_TP_ADD_TC(tp, name##_udp6);					\
	ADD_TCP(tp, name)

static struct buf first, second;

/* The second reply must be the first one, to the last byte. */
static void
check_same(void)
{

	ATF_CHECK_EQ(first.len, second.len);
	ATF_CHECK(memcmp(first.data, second.data, first.len) == 0);
}

/*
 * A request is sent and answered.  Then its effect is undone on the
 * server, so that doing it again would show, and it is sent again: with
 * the same id nothing may happen, but the answer is the same.  With
 * another id it is another request.
 */
static void
repeat(enum transport tr)
{
	struct client cl;
	struct fh fh;
	char data[4] = "";
	int fd;

	client_open(&cl, tr, 1);

	touch(EXPORT "/file");
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "file"), &first), NFS_OK);
	ATF_CHECK(!exists(EXPORT "/file"));
	touch(EXPORT "/file");
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "file"), &second), NFS_OK);
	check_same();
	ATF_CHECK(exists(EXPORT "/file"));
	ATF_CHECK_EQ(ask(&cl, remove_call(2, 0, "file"), &second), NFS_OK);
	ATF_CHECK(!exists(EXPORT "/file"));
	ATF_CHECK_EQ(ask(&cl, remove_call(3, 0, "file"), &first),
	    NFSERR_NOENT);
	/* An error is an answer, too. */
	touch(EXPORT "/file");
	ATF_CHECK_EQ(ask(&cl, remove_call(3, 0, "file"), &second),
	    NFSERR_NOENT);
	check_same();

	ATF_CHECK_EQ(ask(&cl, mkdir_call(4, "dir"), &first), NFS_OK);
	RL(rump_sys_rmdir(EXPORT "/dir"));
	ATF_CHECK_EQ(ask(&cl, mkdir_call(4, "dir"), &second), NFS_OK);
	check_same();
	ATF_CHECK(!exists(EXPORT "/dir"));
	ATF_CHECK_EQ(ask(&cl, mkdir_call(5, "dir"), &second), NFS_OK);
	ATF_CHECK(exists(EXPORT "/dir"));
	ATF_CHECK_EQ(ask(&cl, mkdir_call(6, "dir"), &second), NFSERR_EXIST);

	touch(EXPORT "/from");
	ATF_CHECK_EQ(ask(&cl, rename_call(7, "from", "to"), &first), NFS_OK);
	touch(EXPORT "/from");
	ATF_CHECK_EQ(ask(&cl, rename_call(7, "from", "to"), &second), NFS_OK);
	check_same();
	ATF_CHECK(exists(EXPORT "/from"));
	ATF_CHECK_EQ(ask(&cl, rename_call(8, "from", "to"), &second), NFS_OK);
	ATF_CHECK(!exists(EXPORT "/from"));

	ATF_CHECK_EQ(ask(&cl, create_call(9, "excl", 77), &first), NFS_OK);
	RL(rump_sys_unlink(EXPORT "/excl"));
	ATF_CHECK_EQ(ask(&cl, create_call(9, "excl", 77), &second), NFS_OK);
	check_same();
	ATF_CHECK(!exists(EXPORT "/excl"));
	ATF_CHECK_EQ(ask(&cl, create_call(10, "excl", 77), &second), NFS_OK);
	ATF_CHECK(exists(EXPORT "/excl"));
	/* The verifier says that this is still the same creation. */
	ATF_CHECK_EQ(ask(&cl, create_call(11, "excl", 77), &second), NFS_OK);
	ATF_CHECK_EQ(ask(&cl, create_call(12, "excl", 78), &second),
	    NFSERR_EXIST);

	/* A late copy must not bring old data back. */
	touch(EXPORT "/data");
	getfh_path(EXPORT "/data", &fh);
	ATF_CHECK_EQ(ask(&cl, write_call(13, &fh, 0, "old",
	    NFSV3WRITE_FILESYNC), &first), NFS_OK);
	RL(fd = rump_sys_open(EXPORT "/data", O_RDWR));
	ATF_CHECK_EQ(rump_sys_pwrite(fd, "new", 3, 0), 3);
	ATF_CHECK_EQ(ask(&cl, write_call(13, &fh, 0, "old",
	    NFSV3WRITE_FILESYNC), &second), NFS_OK);
	check_same();
	ATF_CHECK_EQ(rump_sys_pread(fd, data, 3, 0), 3);
	ATF_CHECK_STREQ(data, "new");
	RL(rump_sys_close(fd));

	client_close(&cl);
}
TEST_ALL(repeat, "A repeated request is answered, not done again")

/* Clients count on their own: the same id means nothing between them. */
static void
other_client(enum transport tr)
{
	struct client cl, other;

	client_open(&cl, tr, 1);
	client_open(&other, tr, 2);

	touch(EXPORT "/file");
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "file"), &first), NFS_OK);
	ATF_CHECK_EQ(ask(&other, remove_call(1, 0, "file"), &second),
	    NFSERR_NOENT);
	touch(EXPORT "/file");
	ATF_CHECK_EQ(ask(&other, remove_call(1, 0, "file"), &second),
	    NFSERR_NOENT);
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "file"), &second), NFS_OK);
	check_same();
	ATF_CHECK(exists(EXPORT "/file"));

	client_close(&other);
	client_close(&cl);
}
TEST_ALL(other_client, "The same id from another address is another request")

/*
 * Clients behind one address, or two mounts of one client: another port,
 * the same id, the same procedure, but another file or user.
 */
static void
other_request(enum transport tr)
{
	struct client cl, other;

	client_open(&cl, tr, 1);
	client_open(&other, tr, 1);

	touch(EXPORT "/one");
	touch(EXPORT "/two");
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "one"), &first), NFS_OK);
	ATF_CHECK_EQ(ask(&other, remove_call(1, 0, "two"), &second), NFS_OK);
	ATF_CHECK(!exists(EXPORT "/two"));
	ATF_CHECK_EQ(ask(&other, remove_call(1, 5, "one"), &second),
	    NFSERR_NOENT);
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "one"), &second), NFS_OK);
	check_same();

	client_close(&other);
	client_close(&cl);
}
TEST_ALL(other_request, "The same id with other arguments is another request")

/* The connection is lost with the reply; the new one has another port. */
static void
reconnect(enum transport tr)
{
	struct client cl, again;

	client_open(&cl, tr, 1);
	touch(EXPORT "/file");
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "file"), &first), NFS_OK);
	client_close(&cl);

	touch(EXPORT "/file");
	client_open(&again, tr, 1);
	ATF_CHECK_EQ(ask(&again, remove_call(1, 0, "file"), &second), NFS_OK);
	check_same();
	ATF_CHECK(exists(EXPORT "/file"));
	client_close(&again);
}
TEST_TCP(reconnect, "A request repeated over a new connection")

/*
 * Two copies at once.  The directory is locked, so that the first is
 * still being worked on when the second comes.
 */
static void
get_stats(struct nfsstats *st)
{
	const int mib[] = { CTL_VFS, 2 /* NFS */, NFS_NFSSTATS };
	size_t len = sizeof(*st);

	RL(rump_sys___sysctl(mib, __arraycount(mib), st, &len, NULL, 0));
}

#define	WAIT_FOR(field, old) do {					\
	struct nfsstats _st;						\
	int _i;								\
									\
	for (_i = 0; _i < 10000; _i++) {				\
		get_stats(&_st);					\
		if (_st.field != (old).field)				\
			break;						\
		usleep(1000);						\
	}								\
	ATF_REQUIRE_MSG(_i < 10000, #field " does not change");		\
} while (0)

static void
running(enum transport tr)
{
	struct client cl, again, *copy = IS_TCP(tr) ? &again : &cl;
	struct nfsstats st;
	struct vnode *vp;

	client_open(&cl, tr, 1);
	client_open(&again, tr, 1);
	touch(EXPORT "/file");

	RZ(rump_pub_namei(RUMP_NAMEI_LOOKUP, 0, EXPORT, NULL, &vp, NULL));
	RZ(RUMP_VOP_LOCK(vp, RUMP_LK_EXCLUSIVE));
	get_stats(&st);
	client_send(&cl, remove_call(1, 0, "file"));
	WAIT_FOR(srvcache_misses, st);
	client_send(copy, remove_call(1, 0, "file"));
	WAIT_FOR(srvcache_inproghits, st);
	RZ(RUMP_VOP_UNLOCK(vp));
	rump_pub_vp_rele(vp);

	ATF_REQUIRE_MSG(client_recv(&cl, &first), "no reply");
	ATF_CHECK_EQ(status(&first, remove_call(1, 0, "file")), NFS_OK);
	if (IS_TCP(tr)) {
		/* The first connection may be dead: answer here, too. */
		ATF_REQUIRE_MSG(client_recv(&again, &second), "no reply");
		ATF_CHECK_EQ(status(&second, remove_call(1, 0, "file")),
		    NFS_OK);
		check_same();
	} else {
		client_silence(copy);
	}

	client_close(&again);
	client_close(&cl);
}
TEST_ALL(running, "Two copies of a request at once")

/*
 * The replies that are kept outlive the other traffic, but there is a
 * limit: a 512th of the memory.  That is 1 MB here, or about 3500 replies.
 */
#define	CLIENTS		40

ATF_TC(memory);
ATF_TC_HEAD(memory, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Replies are kept long enough, but not without limit");
	atf_tc_set_md_var(tc, "require.progs", "newfs");
}
ATF_TC_BODY(memory, tc)
{
	struct client cl[CLIENTS];
	unsigned i;

	setup(tc);
	for (i = 0; i < CLIENTS; i++) {
		if (i >= 2)
			add_address(false, i + 1);
		client_open(&cl[i], UDP4, i + 1);
	}

	touch(EXPORT "/file");
	ATF_REQUIRE_EQ(ask(&cl[0], remove_call(1, 0, "file"), &first), NFS_OK);
	for (i = 0; i < 5000; i++) {
		ATF_REQUIRE_EQ(ask(&cl[i % CLIENTS],
		    getattr_call(1000 + i, &rootfh), &second), NFS_OK);
	}
	for (i = 0; i < 1000; i++) {
		ATF_REQUIRE_EQ(ask(&cl[i % CLIENTS],
		    remove_call(10000 + i, 0, "none"), &second), NFSERR_NOENT);
	}
	ATF_CHECK_EQ(ask(&cl[0], remove_call(1, 0, "file"), &second), NFS_OK);
	check_same();

	for (i = 0; i < 20000; i++) {
		ATF_REQUIRE_EQ(ask(&cl[i % CLIENTS],
		    remove_call(20000 + i, 0, "none"), &second), NFSERR_NOENT);
	}
	ATF_CHECK_EQ(ask(&cl[0], remove_call(1, 0, "file"), &second),
	    NFSERR_NOENT);
}

/* A record that is no call, and a request right behind it. */
static void
bad_record(enum transport tr)
{
	static struct buf b;
	const struct buf *call = getattr_call(2, &rootfh);
	struct client cl;
	int i;

	client_open(&cl, tr, 1);
	b.len = 0;
	put32(&b, 0x80000000U | 40);
	put32(&b, 1);
	put32(&b, RPC_REPLY);
	for (i = 0; i < 8; i++)
		put32(&b, 0);
	put32(&b, 0x80000000U | call->len);
	put(&b, call->data, call->len);
	client_write(&cl, b.data, b.len);

	ATF_REQUIRE_MSG(client_recv(&cl, &first), "no reply");
	ATF_CHECK_EQ(status(&first, call), NFS_OK);
	client_close(&cl);
}
TEST_TCP(bad_record, "A record that is no request does not hold others up")

/*
 * The verifier of a WRITE that is not stable yet and of the COMMIT must be
 * the same, or the client sends the data again.  It may change only when
 * the server lost data, not when its clock is set.
 */
ATF_TC(write_verifier);
ATF_TC_HEAD(write_verifier, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Setting the clock does not change the write verifier");
	atf_tc_set_md_var(tc, "require.progs", "newfs");
}
ATF_TC_BODY(write_verifier, tc)
{
	struct client cl;
	struct fh fh;
	struct timespec ts;
	uint8_t verf[NFSX_V3WRITEVERF];

	setup(tc);
	client_open(&cl, TCP4, 1);
	touch(EXPORT "/data");
	getfh_path(EXPORT "/data", &fh);

	ATF_REQUIRE_EQ(ask(&cl, write_call(1, &fh, 0, "data",
	    NFSV3WRITE_UNSTABLE), &first), NFS_OK);
	get_wcc(&first);
	ATF_CHECK_EQ(get32(&first), 4);		/* count */
	get32(&first);				/* committed */
	memcpy(verf, get(&first, sizeof(verf)), sizeof(verf));

	RL(rump_sys_clock_gettime(CLOCK_REALTIME, &ts));
	ts.tv_sec += 3600;
	RL(rump_sys_clock_settime(CLOCK_REALTIME, &ts));

	ATF_REQUIRE_EQ(ask(&cl, commit_call(2, &fh), &first), NFS_OK);
	get_wcc(&first);
	ATF_CHECK(memcmp(verf, get(&first, sizeof(verf)), sizeof(verf)) == 0);

	client_close(&cl);
}

/*
 * Read a directory of FILES files whose names are 100 bytes long, with
 * replies of at most "count" bytes, and see each of them once.
 */
#define	FILES		40

static void
list(struct client *cl, const struct fh *fh, uint32_t proc, uint32_t count)
{
	static struct buf b, reply;
	uint8_t verf[NFSX_V3COOKIEVERF] = { 0 };
	const uint8_t *cookie, *name;
	uint8_t lastcookie[8] = { 0 };
	int seen[FILES] = { 0 }, others = 0, i;
	uint32_t len, calls = 0;
	bool eof = false;

	while (!eof) {
		ATF_REQUIRE_MSG(++calls < 1000, "no end after 1000 calls");
		start(&b, calls + (proc << 16) + (count << 8), proc, 0);
		putopaque(&b, fh->data, fh->len);
		put(&b, lastcookie, sizeof(lastcookie));
		put(&b, verf, sizeof(verf));
		if (proc == NFSPROC_READDIRPLUS)
			put32(&b, 4096);	/* names alone */
		put32(&b, count);
		ATF_REQUIRE_EQ(ask(cl, &b, &reply), NFS_OK);
		ATF_CHECK_MSG(reply.len - reply.off <= count,
		    "procedure %u: %zu bytes, %u allowed", proc,
		    reply.len - reply.off, count);

		get_attr(&reply);
		memcpy(verf, get(&reply, sizeof(verf)), sizeof(verf));
		while (get32(&reply)) {
			(void)get(&reply, 8);		/* fileid */
			len = get32(&reply);
			name = get(&reply, len);
			cookie = get(&reply, sizeof(lastcookie));
			memcpy(lastcookie, cookie, sizeof(lastcookie));
			if (proc == NFSPROC_READDIRPLUS) {
				get_attr(&reply);
				if (get32(&reply))
					(void)get(&reply, get32(&reply));
			}
			if (len == 100) {
				i = (name[0] - '0') * 10 + name[1] - '0';
				ATF_REQUIRE(i >= 0 && i < FILES);
				seen[i]++;
			} else {
				others++;		/* "." and ".." */
			}
		}
		eof = get32(&reply);
		ATF_CHECK_EQ(reply.off, reply.len);
	}
	ATF_CHECK_EQ(others, 2);
	for (i = 0; i < FILES; i++) {
		ATF_CHECK_MSG(seen[i] == 1, "procedure %u, count %u: "
		    "file %d seen %d times", proc, count, i, seen[i]);
	}
}

ATF_TC(readdir_limits);
ATF_TC_HEAD(readdir_limits, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Directory listings keep to the size the client allows");
	atf_tc_set_md_var(tc, "require.progs", "newfs");
}
ATF_TC_BODY(readdir_limits, tc)
{
	static const uint32_t counts[] = { 600, 1024, 1500, 8192 };
	static struct buf b;
	struct client cl;
	struct fh fh;
	char path[200];
	size_t i;

	setup(tc);
	client_open(&cl, TCP4, 1);
	RL(rump_sys_mkdir(EXPORT "/dir", 0755));
	getfh_path(EXPORT "/dir", &fh);
	for (i = 0; i < FILES; i++) {
		snprintf(path, sizeof(path), EXPORT "/dir/%02zu%098d", i, 0);
		touch(path);
	}

	for (i = 0; i < __arraycount(counts); i++) {
		list(&cl, &fh, NFSPROC_READDIR, counts[i]);
		list(&cl, &fh, NFSPROC_READDIRPLUS, counts[i]);
	}

	/* No room for one entry: say so, not that there may be more. */
	start(&b, 1, NFSPROC_READDIR, 0);
	putopaque(&b, fh.data, fh.len);
	put64(&b, 0);
	put64(&b, 0);
	put32(&b, 110);
	ATF_CHECK_EQ(ask(&cl, &b, &first), NFSERR_TOOSMALL);

	start(&b, 2, NFSPROC_READDIRPLUS, 0);
	putopaque(&b, fh.data, fh.len);
	put64(&b, 0);
	put64(&b, 0);
	put32(&b, 4096);
	put32(&b, 200);
	ATF_CHECK_EQ(ask(&cl, &b, &first), NFSERR_TOOSMALL);

	client_close(&cl);
}

/* What is refused is no I/O error. */
ATF_TC(errors);
ATF_TC_HEAD(errors, tc)
{

	atf_tc_set_md_var(tc, "descr", "Errors keep their meaning");
	atf_tc_set_md_var(tc, "require.progs", "newfs");
}
ATF_TC_BODY(errors, tc)
{
	struct client cl;
	struct fh fh;

	setup(tc);
	client_open(&cl, UDP4, 1);

	touch(EXPORT "/file");
	RL(rump_sys_mkdir(EXPORT "/dir", 0755));
	ATF_CHECK_EQ(ask(&cl, remove_call(1, 0, "dir"), &first), NFSERR_PERM);
	RL(rump_sys_chmod(EXPORT, 01777));
	ATF_CHECK_EQ(ask(&cl, remove_call(2, 5, "file"), &first), NFSERR_PERM);

	getfh_path(EXPORT "/file", &fh);
	ATF_CHECK_EQ(ask(&cl, truncate_call(3, &fh, 1ULL << 62), &first),
	    NFSERR_FBIG);

	client_close(&cl);
}

ATF_TP_ADD_TCS(tp)
{

	ADD_ALL(tp, repeat);
	ADD_ALL(tp, other_client);
	ADD_ALL(tp, other_request);
	ADD_TCP(tp, reconnect);
	ADD_ALL(tp, running);
	ATF_TP_ADD_TC(tp, memory);
	ADD_TCP(tp, bad_record);
	ATF_TP_ADD_TC(tp, write_verifier);
	ATF_TP_ADD_TC(tp, readdir_limits);
	ATF_TP_ADD_TC(tp, errors);

	return atf_no_error();
}
