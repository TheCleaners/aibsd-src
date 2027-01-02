/*	$NetBSD: linux_socket.c,v 1.164 2026/10/17 14:59:45 alnsn Exp $	*/

/*-
 * Copyright (c) 1995, 1998, 2008 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Frank van der Linden and Eric Haszlakiewicz.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Functions in multiarch:
 *	linux_sys_socketcall		: linux_socketcall.c
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_socket.c,v 1.164 2026/10/17 14:59:45 alnsn Exp $");

#if defined(_KERNEL_OPT)
#include "opt_inet.h"
#endif /* defined(_KERNEL_OPT) */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/buf.h>
#include <sys/ioctl.h>
#include <sys/tty.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/socketvar.h>
#include <sys/un.h>
#include <sys/unpcb.h>
#include <sys/domain.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/if_types.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/ip_var.h>
#include <netinet/in_pcb.h>
#include <sys/mount.h>
#include <sys/proc.h>
#include <sys/vnode.h>
#include <sys/device.h>
#include <sys/protosw.h>
#include <sys/mbuf.h>
#include <sys/syslog.h>
#include <sys/exec.h>
#include <sys/kauth.h>
#include <sys/syscallargs.h>
#include <sys/ktrace.h>

#include <lib/libkern/libkern.h>

#include <netinet/ip6.h>
#include <netinet6/ip6_var.h>

#include <compat/sys/socket.h>
#include <compat/sys/sockio.h>

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_util.h>
#include <compat/linux/common/linux_signal.h>
#include <compat/linux/common/linux_ioctl.h>
#include <compat/linux/common/linux_sched.h>
#include <compat/linux/common/linux_socket.h>
#include <compat/linux/common/linux_netlink.h>
#include <compat/linux/common/linux_packet.h>
#include <compat/linux/common/linux_fcntl.h>
#if !defined(__aarch64__) && !defined(__alpha__) && !defined(__amd64__)
#include <compat/linux/common/linux_socketcall.h>
#endif
#include <compat/linux/common/linux_sockio.h>
#include <compat/linux/common/linux_ipc.h>
#include <compat/linux/common/linux_sem.h>

#include <compat/linux/linux_syscallargs.h>

#ifdef DEBUG_LINUX
#define DPRINTF(a) uprintf a
#else
#define DPRINTF(a)
#endif

/*
 * The calls in this file are entered either via the linux_socketcall()
 * interface or, on the Alpha, as individual syscalls.  The
 * linux_socketcall function does any massaging of arguments so that all
 * the calls in here need not think that they are anything other
 * than a normal syscall.
 */

static int linux_to_bsd_domain(int);
static int bsd_to_linux_domain(int);
static int linux_to_bsd_type(int);
int linux_to_bsd_sopt_level(int);
int linux_to_bsd_so_sockopt(int);
int linux_to_bsd_ip_sockopt(int);
int linux_to_bsd_ipv6_sockopt(int);
int linux_to_bsd_tcp_sockopt(int);
int linux_to_bsd_udp_sockopt(int);
int linux_getifname(struct lwp *, register_t *, void *);
int linux_getifconf(struct lwp *, register_t *, void *);
static int linux_get_sa(struct lwp *, int, struct sockaddr_big *,
		const struct osockaddr *, socklen_t);
static int linux_getsock_domain(int, int *);
static int linux_autobind(struct lwp *, int, bool);
static int linux_copyout_name(struct osockaddr *, int *, socklen_t *,
    struct sockaddr_big *);
static int linux_to_bsd_msg_flags(int);
static int linux_send_flags(int, int, int *);
static int bsd_to_linux_msg_flags(int);
static int linux_to_bsd_msghdr(const struct linux_msghdr *, struct msghdr *);
static void bsd_to_linux_msghdr(const struct msghdr *, struct linux_msghdr *);

static const int linux_to_bsd_domain_[LINUX_AF_MAX] = {
	AF_UNSPEC,
	AF_UNIX,
	AF_INET,
	AF_CCITT,	/* LINUX_AF_AX25 */
	AF_IPX,
	AF_APPLETALK,
	-1,		/* LINUX_AF_NETROM */
	-1,		/* LINUX_AF_BRIDGE */
	-1,		/* LINUX_AF_ATMPVC */
	AF_CCITT,	/* LINUX_AF_X25 */
	AF_INET6,
	-1,		/* LINUX_AF_ROSE */
	AF_DECnet,
	-1,		/* LINUX_AF_NETBEUI */
	-1,		/* LINUX_AF_SECURITY */
	pseudo_AF_KEY,
	AF_LINUX_NETLINK,
	-1,		/* LINUX_AF_PACKET */
	-1,		/* LINUX_AF_ASH */
	-1,		/* LINUX_AF_ECONET */
	-1,		/* LINUX_AF_ATMSVC */
	AF_SNA,
	/* rest up to LINUX_AF_MAX-1 is not allocated */
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static const int bsd_to_linux_domain_[AF_MAX] = {
	LINUX_AF_UNSPEC,
	LINUX_AF_UNIX,
	LINUX_AF_INET,
	-1,		/* AF_IMPLINK */
	-1,		/* AF_PUP */
	-1,		/* AF_CHAOS */
	-1,		/* AF_NS */
	-1,		/* AF_ISO */
	-1,		/* AF_ECMA */
	-1,		/* AF_DATAKIT */
	LINUX_AF_AX25,	/* AF_CCITT */
	LINUX_AF_SNA,
	LINUX_AF_DECnet,
	-1,		/* AF_DLI */
	-1,		/* AF_LAT */
	-1,		/* AF_HYLINK */
	LINUX_AF_APPLETALK,
	-1,		/* AF_OROUTE */
	-1,		/* AF_LINK */
	-1,		/* AF_XTP */
	-1,		/* AF_COIP */
	-1,		/* AF_CNT */
	-1,		/* pseudo_AF_RTIP */
	LINUX_AF_IPX,
	LINUX_AF_INET6,
	-1,		/* pseudo_AF_PIP */
	-1,		/* AF_ISDN */
	-1,		/* AF_NATM */
	-1,		/* AF_ARP */
	LINUX_pseudo_AF_KEY,
	-1,		/* pseudo_AF_HDRCMPLT */
};

static const struct {
	int bfl;
	int lfl;
} bsd_to_linux_msg_flags_[] = {
	{MSG_OOB,		LINUX_MSG_OOB},
	{MSG_PEEK,		LINUX_MSG_PEEK},
	{MSG_DONTROUTE,		LINUX_MSG_DONTROUTE},
	{MSG_EOR,		LINUX_MSG_EOR},
	{MSG_TRUNC,		LINUX_MSG_TRUNC},
	{MSG_CTRUNC,		LINUX_MSG_CTRUNC},
	{MSG_WAITALL,		LINUX_MSG_WAITALL},
	{MSG_DONTWAIT,		LINUX_MSG_DONTWAIT},
	{MSG_BCAST,		0},		/* not supported, clear */
	{MSG_MCAST,		0},		/* not supported, clear */
	{MSG_NOSIGNAL,		LINUX_MSG_NOSIGNAL},
	{MSG_CMSG_CLOEXEC,	LINUX_MSG_CMSG_CLOEXEC},
	{0, /* only a hint */	LINUX_MSG_CONFIRM},
	{0, /* only a hint */	LINUX_MSG_MORE},	/* linux_send_flags */
	{-1, /* not supp */	LINUX_MSG_PROBE},
	{-1, /* not supp */	LINUX_MSG_FIN},
	{-1, /* not supp */	LINUX_MSG_SYN},
	{-1, /* not supp */	LINUX_MSG_RST},
	{-1, /* not supp */	LINUX_MSG_ERRQUEUE},	/* linux_recv_flags */
};

/*
 * Convert between Linux and BSD socket domain values
 */
static int
linux_to_bsd_domain(int ldom)
{
	if (ldom < 0 || ldom >= LINUX_AF_MAX)
		return (-1);

	return linux_to_bsd_domain_[ldom];
}

/*
 * Convert between BSD and Linux socket domain values
 */
static int
bsd_to_linux_domain(int bdom)
{
	/* Outside the table: no domain of ours has these numbers. */
	if (bdom == AF_LINUX_NETLINK)
		return LINUX_AF_NETLINK;
	if (bdom == AF_LINUX_PACKET)
		return LINUX_AF_PACKET;
	if (bdom < 0 || bdom >= AF_MAX)
		return (-1);

	return bsd_to_linux_domain_[bdom];
}

static int
linux_to_bsd_type(int ltype)
{
	int type, flags;

	/* Real types are identical between Linux and NetBSD */
	type = ltype & LINUX_SOCK_TYPE_MASK;

	/* But flags are not .. */
	flags = ltype & ~LINUX_SOCK_TYPE_MASK;
	if (flags & ~(LINUX_SOCK_CLOEXEC|LINUX_SOCK_NONBLOCK))
		return -1;

	if (flags & LINUX_SOCK_CLOEXEC)
		type |= SOCK_CLOEXEC;
	if (flags & LINUX_SOCK_NONBLOCK)
		type |= SOCK_NONBLOCK;

	return type;
}

static int
linux_to_bsd_msg_flags(int lflag)
{
	int i, lfl, bfl;
	int bflag = 0;

	if (lflag == 0)
		return (0);

	for(i = 0; i < __arraycount(bsd_to_linux_msg_flags_); i++) {
		bfl = bsd_to_linux_msg_flags_[i].bfl;
		lfl = bsd_to_linux_msg_flags_[i].lfl;

		if (lfl == 0)
			continue;

		if (lflag & lfl) {
			if (bfl < 0)
				return (-1);

			bflag |= bfl;
		}
	}

	return (bflag);
}

static int
bsd_to_linux_msg_flags(int bflag)
{
	int i, lfl, bfl;
	int lflag = 0;

	if (bflag == 0)
		return (0);

	for(i = 0; i < __arraycount(bsd_to_linux_msg_flags_); i++) {
		bfl = bsd_to_linux_msg_flags_[i].bfl;
		lfl = bsd_to_linux_msg_flags_[i].lfl;

		if (bfl <= 0)
			continue;

		if (bflag & bfl) {
			if (lfl < 0)
				return (-1);

			lflag |= lfl;
		}
	}

	return (lflag);
}

/*
 * Linux programs write and read the IP header of a raw socket as it is on
 * the wire.  IPPROTO_RAW is there to send whole packets with.
 */
static void
linux_raw_wirehdr(int fd, int proto)
{
	struct socket *so;

	if (fd_getsock(fd, &so) != 0)
		return;
	if (so->so_proto->pr_usrreqs == &rip_usrreqs) {
		solock(so);
		sotoinpcb(so)->inp_flags |= INP_WIREHDR |
		    (proto == IPPROTO_RAW ? INP_HDRINCL : 0);
		sounlock(so);
	}
	fd_putfile(fd);
}

int
linux_sys_socket(struct lwp *l, const struct linux_sys_socket_args *uap, register_t *retval)
{
	/* {
		syscallarg(int)	domain;
		syscallarg(int)	type;
		syscallarg(int) protocol;
	} */
	struct sys___socket30_args bsa;
	int error;

	if (SCARG(uap, domain) == LINUX_AF_NETLINK) {
		const int type = linux_to_bsd_type(SCARG(uap, type));

		if (type == -1)
			return EINVAL;
		return linux_netlink_socket(l, type, SCARG(uap, protocol),
		    retval);
	}
	if (SCARG(uap, domain) == LINUX_AF_PACKET) {
		const int type = linux_to_bsd_type(SCARG(uap, type));

		if (type == -1)
			return EINVAL;
		return linux_packet_socket(l, type, SCARG(uap, protocol),
		    retval);
	}

	memset(&bsa, 0, sizeof(bsa));
	SCARG(&bsa, protocol) = SCARG(uap, protocol);
	SCARG(&bsa, domain) = linux_to_bsd_domain(SCARG(uap, domain));
	/* Programs look for a family by trying to use it. */
	if (SCARG(&bsa, domain) == -1)
		return EAFNOSUPPORT;
	SCARG(&bsa, type) = linux_to_bsd_type(SCARG(uap, type));
	if (SCARG(&bsa, type) == -1)
		return EINVAL;
	error = sys___socket30(l, &bsa, retval);
	if (!error && SCARG(&bsa, domain) == PF_INET)
		linux_raw_wirehdr(*retval, SCARG(uap, protocol));

#ifdef INET6
	/*
	 * Linux AF_INET6 socket has IPV6_V6ONLY setsockopt set to 0 by
	 * default and some apps depend on this. So, set V6ONLY to 0
	 * for Linux apps if the sysctl value is set to 1.
	 */
	if (!error && ip6_v6only && SCARG(&bsa, domain) == PF_INET6) {
		struct socket *so;

		if (fd_getsock(*retval, &so) == 0) {
			int val = 0;

			/* ignore error */
			(void)so_setsockopt(l, so, IPPROTO_IPV6, IPV6_V6ONLY,
			    &val, sizeof(val));

			fd_putfile(*retval);
		}
	}
#endif

	return (error);
}

int
linux_sys_socketpair(struct lwp *l, const struct linux_sys_socketpair_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) domain;
		syscallarg(int) type;
		syscallarg(int) protocol;
		syscallarg(int *) rsv;
	} */
	struct sys_socketpair_args bsa;

	if (SCARG(uap, domain) == LINUX_AF_NETLINK ||
	    SCARG(uap, domain) == LINUX_AF_PACKET)
		return EOPNOTSUPP;

	memset(&bsa, 0, sizeof(bsa));
	SCARG(&bsa, domain) = linux_to_bsd_domain(SCARG(uap, domain));
	if (SCARG(&bsa, domain) == -1)
		return EAFNOSUPPORT;
	SCARG(&bsa, type) = linux_to_bsd_type(SCARG(uap, type));
	if (SCARG(&bsa, type) == -1)
		return EINVAL;
	SCARG(&bsa, protocol) = SCARG(uap, protocol);
	SCARG(&bsa, rsv) = SCARG(uap, rsv);

	return sys_socketpair(l, &bsa, retval);
}

int
linux_sys_sendto(struct lwp *l, const struct linux_sys_sendto_args *uap, register_t *retval)
{
	/* {
		syscallarg(int)				s;
		syscallarg(void *)			msg;
		syscallarg(int)				len;
		syscallarg(int)				flags;
		syscallarg(struct osockaddr *)		to;
		syscallarg(int)				tolen;
	} */
	struct msghdr   msg;
	struct iovec    aiov;
	struct sockaddr_big nam;
	struct mbuf *m;
	int bflags;
	int error;

	/* Translate message flags.  */
	error = linux_send_flags(SCARG(uap, s), SCARG(uap, flags), &bflags);
	if (error)
		return error;

	msg.msg_flags = 0;
	msg.msg_name = NULL;
	msg.msg_control = NULL;

	error = linux_autobind(l, SCARG(uap, s), true);
	if (error)
		return error;

	if (SCARG(uap, tolen)) {
		/* Read in and convert the sockaddr */
		error = linux_get_sa(l, SCARG(uap, s), &nam, SCARG(uap, to),
		    SCARG(uap, tolen));
		if (error)
			return error;
		error = sockargs(&m, &nam, nam.sb_len, UIO_SYSSPACE, MT_SONAME);
		if (error)
			return error;
		msg.msg_flags |= MSG_NAMEMBUF;
		msg.msg_name = m;
		msg.msg_namelen = nam.sb_len;
	}

	msg.msg_iov = &aiov;
	msg.msg_iovlen = 1;
	aiov.iov_base = __UNCONST(SCARG(uap, msg));
	aiov.iov_len = SCARG(uap, len);

	return do_sys_sendmsg(l, SCARG(uap, s), &msg, bflags, retval);
}

static int
linux_to_bsd_msghdr(const struct linux_msghdr *lmsg, struct msghdr *bmsg)
{

	/*
	 * Verify no integer truncation of the inputs.  For overly
	 * large inputs, fail with the same error codes Linux uses.
	 */
	if (lmsg->msg_namelen < 0)
		return EINVAL;
	CTASSERT(!__type_is_signed(__typeof(lmsg->msg_iovlen)));
	if (lmsg->msg_iovlen > UIO_MAXIOV)
		return EMSGSIZE;
	CTASSERT(!__type_is_signed(__typeof(lmsg->msg_controllen)));
	if (lmsg->msg_controllen > __type_max(__typeof(bmsg->msg_controllen)))
		return ENOBUFS;

	memset(bmsg, 0, sizeof(*bmsg));
	bmsg->msg_name = lmsg->msg_name;
	bmsg->msg_namelen = MIN(lmsg->msg_namelen,
	    sizeof(struct sockaddr_storage));
	bmsg->msg_iov = lmsg->msg_iov;
	bmsg->msg_iovlen = lmsg->msg_iovlen;
	bmsg->msg_control = lmsg->msg_control;
	bmsg->msg_controllen = lmsg->msg_controllen;
	bmsg->msg_flags = lmsg->msg_flags;

	return 0;
}

static void
bsd_to_linux_msghdr(const struct msghdr *bmsg, struct linux_msghdr *lmsg)
{

	/*
	 * Assert no truncation on the way out.
	 *
	 * - msg_namelen should have been preserved or set to the length
	 *   of an address by linux_copyout_from.
	 * - msg_iovlen should have been preserved and previously
	 *   confirmed by linux_to_bsd_msghdr to lie in [0,UIO_MAXIOV].
	 * - msg_controllen can always be faithfully converted from BSD
	 *   struct msghdr to Linux struct msghdr without truncation.
	 */
	CTASSERT(__type_min(__typeof(bmsg->msg_namelen)) == 0);
	KASSERT(bmsg->msg_namelen <= __type_max(__typeof(lmsg->msg_namelen)));
	CTASSERT(__type_min(__typeof(lmsg->msg_iovlen)) <= 0);
	KASSERT(lmsg->msg_iovlen <= UIO_MAXIOV);
	CTASSERT(__type_min(__typeof(lmsg->msg_controllen)) <=
	    __type_min(__typeof(bmsg->msg_controllen)));
	CTASSERT(__type_max(__typeof(lmsg->msg_controllen)) >=
	    __type_max(__typeof(bmsg->msg_controllen)));

	memset(lmsg, 0, sizeof(*lmsg));
	lmsg->msg_name = bmsg->msg_name;
	lmsg->msg_namelen = bmsg->msg_namelen;
	lmsg->msg_iov = bmsg->msg_iov;
	lmsg->msg_iovlen = bmsg->msg_iovlen;
	lmsg->msg_control = bmsg->msg_control;
	lmsg->msg_controllen = bmsg->msg_controllen;
	lmsg->msg_flags = bmsg->msg_flags;
}

/*
 * The type of a control message that a Linux program sends, below the level
 * of the socket.  Returns -1 if we don't know it.
 */
static int
linux_to_bsd_cmsg_type(int level, int type)
{

	switch (level) {
	case LINUX_SOL_IP:
		return type == LINUX_IP_PKTINFO ? IP_PKTINFO : -1;
#ifdef INET6
	case LINUX_SOL_IPV6:
		switch (type) {
		case LINUX_IPV6_PKTINFO:
		case LINUX_IPV6_HOPLIMIT:
		case LINUX_IPV6_HOPOPTS:
		case LINUX_IPV6_RTHDRDSTOPTS:
		case LINUX_IPV6_RTHDR:
		case LINUX_IPV6_DSTOPTS:
		case LINUX_IPV6_DONTFRAG:
		case LINUX_IPV6_TCLASS:
			return linux_to_bsd_ipv6_sockopt(type);
		}
		return -1;
#endif
	default:
		return -1;
	}
}

/* The header of a control message as 32-bit programs have it. */
struct linux32_cmsghdr {
	uint32_t	cmsg_len;
	int32_t		cmsg_level;
	int32_t		cmsg_type;
};

static size_t
linux_cmsg_hdrlen(bool c32)
{

	return c32 ? sizeof(struct linux32_cmsghdr) :
	    sizeof(struct linux_cmsghdr);
}

static size_t
linux_cmsg_align(size_t len, bool c32)
{

	return c32 ? roundup2(len, sizeof(uint32_t)) : LINUX_CMSG_ALIGN(len);
}

static int
linux_cmsg_copyin(const void *uaddr, struct linux_cmsghdr *lc, bool c32)
{
	struct linux32_cmsghdr lc32;
	int error;

	if (!c32)
		return copyin(uaddr, lc, sizeof(*lc));
	if ((error = copyin(uaddr, &lc32, sizeof(lc32))) != 0)
		return error;
	memset(lc, 0, sizeof(*lc));
	lc->cmsg_len = lc32.cmsg_len;
	lc->cmsg_level = lc32.cmsg_level;
	lc->cmsg_type = lc32.cmsg_type;
	return 0;
}

static int
linux_cmsg_copyout(const struct linux_cmsghdr *lc, void *uaddr, bool c32)
{
	struct linux32_cmsghdr lc32;

	if (!c32)
		return copyout(lc, uaddr, sizeof(*lc));
	lc32.cmsg_len = lc->cmsg_len;
	lc32.cmsg_level = lc->cmsg_level;
	lc32.cmsg_type = lc->cmsg_type;
	return copyout(&lc32, uaddr, sizeof(lc32));
}

/* What a control message for a Linux program holds, if not the same. */
union linux_cmsg_buf {
	struct linux_ucred	ucred;
	struct linux_in_pktinfo	pktinfo;
	struct linux_timeval	tv;
	int32_t			tv32[2];	/* of 32-bit programs */
	int			val;
};

/*
 * Make level, type and data of a control message those of Linux.  *data and
 * *len are ours on entry.  Returns false for a message Linux doesn't have.
 */
static bool
bsd_to_linux_cmsg(struct linux_cmsghdr *lc, const void **data, size_t *len,
    union linux_cmsg_buf *buf)
{
	struct sockcred sc;
	struct in_pktinfo pi;
	struct timeval tv;

	memset(buf, 0, sizeof(*buf));
	switch (lc->cmsg_level) {
	case SOL_SOCKET:
		lc->cmsg_level = LINUX_SOL_SOCKET;
		switch (lc->cmsg_type) {
		case SCM_RIGHTS:
			/* Linux SCM_RIGHTS is same as NetBSD */
			return true;
		case SCM_CREDS:
			if (*len < SOCKCREDSIZE(0))
				return false;
			memcpy(&sc, *data, offsetof(struct sockcred,
			    sc_ngroups));
			buf->ucred.pid = sc.sc_pid;
			buf->ucred.uid = sc.sc_uid;
			buf->ucred.gid = sc.sc_gid;
			lc->cmsg_type = LINUX_SCM_CREDENTIALS;
			*data = &buf->ucred;
			*len = sizeof(buf->ucred);
			return true;
		case SCM_TIMESTAMP:
			if (*len < sizeof(tv))
				return false;
			memcpy(&tv, *data, sizeof(tv));
			buf->tv.tv_sec = tv.tv_sec;
			buf->tv.tv_usec = tv.tv_usec;
			lc->cmsg_type = LINUX_SCM_TIMESTAMP;
			*data = &buf->tv;
			*len = sizeof(buf->tv);
			return true;
		}
		return false;

	case IPPROTO_IP:
		switch (lc->cmsg_type) {
		case IP_PKTINFO:
			if (*len < sizeof(pi))
				return false;
			memcpy(&pi, *data, sizeof(pi));
			buf->pktinfo.lipi_ifindex = pi.ipi_ifindex;
			buf->pktinfo.lipi_spec_dst = pi.ipi_addr;
			buf->pktinfo.lipi_addr = pi.ipi_addr;
			lc->cmsg_type = LINUX_IP_PKTINFO;
			*data = &buf->pktinfo;
			*len = sizeof(buf->pktinfo);
			return true;
		case IP_RECVTTL:
			if (*len < sizeof(uint8_t))
				return false;
			buf->val = *(const uint8_t *)*data;
			lc->cmsg_type = LINUX_IP_TTL;
			*data = &buf->val;
			*len = sizeof(buf->val);
			return true;
		}
		return false;

	case LINUX_SOL_PACKET:
		/* Of packet sockets; the data is Linux's already. */
		switch (lc->cmsg_type) {
		case LINUX_PK_CMSG_AUXDATA:
			return true;
		case LINUX_PK_CMSG_TSNS:
		case LINUX_PK_CMSG_TS_NEW:
		case LINUX_PK_CMSG_TSNS_NEW:
			lc->cmsg_level = LINUX_SOL_SOCKET;
			return true;
		}
		return false;

#ifdef INET6
	case IPPROTO_IPV6:
		switch (lc->cmsg_type) {
		case IPV6_PKTINFO:
			lc->cmsg_type = LINUX_IPV6_PKTINFO;
			return true;
		case IPV6_HOPLIMIT:
			lc->cmsg_type = LINUX_IPV6_HOPLIMIT;
			return true;
		case IPV6_TCLASS:
			lc->cmsg_type = LINUX_IPV6_TCLASS;
			return true;
		case IPV6_HOPOPTS:
			lc->cmsg_type = LINUX_IPV6_HOPOPTS;
			return true;
		case IPV6_DSTOPTS:
			lc->cmsg_type = LINUX_IPV6_DSTOPTS;
			return true;
		case IPV6_RTHDR:
			lc->cmsg_type = LINUX_IPV6_RTHDR;
			return true;
		case IPV6_PATHMTU:
			lc->cmsg_type = LINUX_IPV6_PATHMTU;
			return true;
		}
		return false;
#endif

	default:
		return false;
	}
}

/*
 * Convert the flags of a call that sends.
 */
static int
linux_send_flags(int s, int lflags, int *flags)
{
	struct socket *so;
	int error, type;

	/*
	 * That more is to come is a hint for a stream, but it makes one
	 * datagram of several calls, which we can't do.
	 */
	if ((lflags & LINUX_MSG_MORE) != 0) {
		error = fd_getsock(s, &so);
		if (error)
			return error;
		type = so->so_type;
		fd_putfile(s);
		if (type != SOCK_STREAM)
			return EOPNOTSUPP;
	}

	*flags = linux_to_bsd_msg_flags(lflags);
	return *flags < 0 ? EINVAL : 0;
}

/*
 * Convert the flags of a call that receives.
 */
static int
linux_recv_flags(int s, int lflags, int *flags)
{
	struct socket *so;
	int error;

	/* Errors have a queue of their own there; ours is always empty. */
	if ((lflags & LINUX_MSG_ERRQUEUE) != 0) {
		error = fd_getsock(s, &so);
		if (error)
			return error;
		fd_putfile(s);
		return EAGAIN;
	}

	*flags = linux_to_bsd_msg_flags(lflags);
	return *flags < 0 ? EINVAL : 0;
}

/*
 * The flags of a received message, without those of the call.
 */
static int
linux_received_flags(int flags)
{

	return bsd_to_linux_msg_flags(flags & (MSG_OOB | MSG_EOR | MSG_TRUNC |
	    MSG_CTRUNC | MSG_CMSG_CLOEXEC));
}

/*
 * Convert the header of a message to send.  The name and the control
 * messages end up in mbufs, which do_sys_sendmsg() frees; on failure
 * nothing is left to free.
 */
static int
linux_send_msghdr(struct lwp *l, int s, const struct linux_msghdr *lmsg,
    struct msghdr *msg, bool c32)
{
	struct sockaddr_big nam;
	struct mbuf *ctl_mbuf = NULL, *m;
	u_int8_t *control = NULL;
	int error;

	error = linux_to_bsd_msghdr(lmsg, msg);
	if (error)
		return error;

	msg->msg_flags = c32 ? 0 : MSG_IOVUSRSPACE;

	error = linux_autobind(l, s, true);
	if (error)
		return error;

	if (msg->msg_name != NULL) {
		error = linux_get_sa(l, s, &nam, msg->msg_name,
		    msg->msg_namelen);
		if (error)
			return error;
		error = sockargs(&m, &nam, nam.sb_len, UIO_SYSSPACE,
		    MT_SONAME);
		if (error)
			return error;
		msg->msg_flags |= MSG_NAMEMBUF;
		msg->msg_name = m;
		msg->msg_namelen = nam.sb_len;
	}

	/*
	 * Handle cmsg if there is any.
	 */
	if (lmsg->msg_controllen >= linux_cmsg_hdrlen(c32)) {
		const size_t hdrlen = linux_cmsg_hdrlen(c32);
		struct linux_cmsghdr l_cmsg;
		const char *l_cc = lmsg->msg_control;
		struct cmsghdr *cmsg;
		socklen_t resid = msg->msg_controllen;
		size_t clen, cidx = 0, cspace, dlen, step;
		int bsdtype;
		bool pktinfo;

		ctl_mbuf = m_get(M_WAIT, MT_CONTROL);
		clen = MLEN;
		control = mtod(ctl_mbuf, void *);

		for (; resid >= hdrlen; resid -= step, l_cc += step) {
			error = linux_cmsg_copyin(l_cc, &l_cmsg, c32);
			if (error)
				goto done;

			/*
			 * The message lies within what is left.  The last
			 * one may come without its padding.
			 */
			if (l_cmsg.cmsg_len < hdrlen ||
			    l_cmsg.cmsg_len > resid) {
				error = EINVAL;
				goto done;
			}
			dlen = l_cmsg.cmsg_len - hdrlen;
			step = MIN(linux_cmsg_align(l_cmsg.cmsg_len, c32),
			    resid);

			/*
			 * Refuse unsupported control messages, and
			 * translate fields as appropriate.
			 */
			pktinfo = false;
			switch (l_cmsg.cmsg_level) {
			case LINUX_SOL_SOCKET:
				/* It only differs on some archs */
				if (LINUX_SOL_SOCKET != SOL_SOCKET)
					l_cmsg.cmsg_level = SOL_SOCKET;

				switch(l_cmsg.cmsg_type) {
				case LINUX_SCM_RIGHTS:
					/* Linux SCM_RIGHTS is same as NetBSD */
					break;

				case LINUX_SCM_CREDENTIALS:
					/*
					 * The kernel tells the receiver who
					 * sent it, if it wants to know.
					 */
					continue;

				default:
					/* other types not supported */
					error = EINVAL;
					goto done;
				}
				break;
			case LINUX_SOL_IP:
				if (l_cmsg.cmsg_type == LINUX_IP_PKTINFO) {
					if (dlen !=
					    sizeof(struct linux_in_pktinfo)) {
						error = EINVAL;
						goto done;
					}
					pktinfo = true;
				}
				/* FALLTHROUGH */
			default:
				bsdtype = linux_to_bsd_cmsg_type(
				    l_cmsg.cmsg_level, l_cmsg.cmsg_type);
				if (bsdtype < 0) {
					error = EINVAL;
					goto done;
				}
				l_cmsg.cmsg_type = bsdtype;
				break;
			}

			cspace = CMSG_SPACE(dlen);

			/* Check the buffer is big enough */
			if (__predict_false(cidx + cspace > clen)) {
				u_int8_t *nc;
				size_t nclen;

				nclen = cidx + cspace;
				if (nclen >= PAGE_SIZE) {
					error = EINVAL;
					goto done;
				}
				nc = realloc(clen <= MLEN ? NULL : control,
						nclen, M_MBUF, M_WAITOK);
				if (!nc) {
					error = ENOMEM;
					goto done;
				}
				if (cidx <= MLEN)
					/* Old buffer was in mbuf... */
					memcpy(nc, control, cidx);
				control = nc;
				clen = nclen;
			}

			/* Copy header */
			cmsg = (void *)&control[cidx];
			cmsg->cmsg_len = CMSG_LEN(dlen);
			cmsg->cmsg_level = l_cmsg.cmsg_level;
			cmsg->cmsg_type = l_cmsg.cmsg_type;

			/* Zero area between header and data */
			memset(cmsg + 1, 0,
				CMSG_ALIGN(sizeof(*cmsg)) - sizeof(*cmsg));

			/* Copyin the data */
			error = copyin(l_cc + hdrlen, CMSG_DATA(cmsg), dlen);
			if (error)
				goto done;

			if (pktinfo) {
				struct linux_in_pktinfo lpi;
				struct in_pktinfo pi;

				/* The address to send from is spec_dst. */
				memcpy(&lpi, CMSG_DATA(cmsg), sizeof(lpi));
				memset(&pi, 0, sizeof(pi));
				pi.ipi_addr = lpi.lipi_spec_dst;
				pi.ipi_ifindex = lpi.lipi_ifindex;
				memcpy(CMSG_DATA(cmsg), &pi, sizeof(pi));
				cmsg->cmsg_len = CMSG_LEN(sizeof(pi));
				cspace = CMSG_SPACE(sizeof(pi));
			}

			cidx += cspace;
		}

		if (cidx == 0) {
			/* Nothing but what we drop. */
			m_free(ctl_mbuf);
			ctl_mbuf = NULL;
			msg->msg_control = NULL;
			msg->msg_controllen = 0;
			return 0;
		}

		/* If we allocated a buffer, attach to mbuf */
		if (cidx > MLEN) {
			MEXTADD(ctl_mbuf, control, clen, M_MBUF, NULL, NULL);
			ctl_mbuf->m_flags |= M_EXT_RW;
		}
		control = NULL;
		ctl_mbuf->m_len = cidx;

		msg->msg_control = ctl_mbuf;
		msg->msg_flags |= MSG_CONTROLMBUF;

		ktrkuser("mbcontrol", mtod(ctl_mbuf, void *),
		    msg->msg_controllen);
	}
	return 0;

done:
	if (control != NULL && control != mtod(ctl_mbuf, void *))
		free(control, M_MBUF);
	m_free(ctl_mbuf);
	if ((msg->msg_flags & MSG_NAMEMBUF) != 0)
		m_freem(msg->msg_name);
	return error;
}

int
linux_sys_sendmsg(struct lwp *l, const struct linux_sys_sendmsg_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(struct linux_msghdr *) msg;
		syscallarg(u_int) flags;
	} */
	struct linux_msghdr lmsg;
	int		error;

	error = copyin(SCARG(uap, msg), &lmsg, sizeof(lmsg));
	if (error)
		return error;
	return linux_do_sendmsg(l, SCARG(uap, s), &lmsg, SCARG(uap, flags),
	    false, retval);
}

/*
 * With c32 for a 32-bit program: control messages have the layout they have
 * there, and msg_iov is the caller's, in the kernel.
 */
int
linux_do_sendmsg(struct lwp *l, int s, const struct linux_msghdr *lmsg,
    int flags, bool c32, register_t *retval)
{
	struct msghdr msg;
	int error, bflags;

	error = linux_send_flags(s, flags, &bflags);
	if (error)
		return error;

	error = linux_send_msghdr(l, s, lmsg, &msg, c32);
	if (error)
		return error;
	return do_sys_sendmsg(l, s, &msg, bflags, retval);
}

/*
 * Copy out where a message came from, and free it.  Without a name, and that
 * goes for a local socket that isn't bound too, the length is 0.
 */
static int
linux_copyout_from(struct osockaddr *name, int *ulen, socklen_t *klen,
    struct mbuf *from)
{
	struct sockaddr_big sb;

	sb.sb_len = 0;
	if (from != NULL) {
		memcpy(&sb, mtod(from, void *), MIN(from->m_len, sizeof(sb)));
		m_freem(from);
		if (sb.sb_family == AF_LOCAL &&
		    sb.sb_len <= offsetof(struct sockaddr_un, sun_path))
			sb.sb_len = 0;
	}
	if (name == NULL)
		return 0;
	return linux_copyout_name(name, ulen, klen, &sb);
}

/* do_sys_recvmsg_so(), with what some of our sockets do besides. */
static int
linux_recvmsg_so(struct lwp *l, int s, struct socket *so, struct msghdr *mp,
    struct mbuf **from, struct mbuf **control, register_t *retval)
{

	if (linux_packet_so_p(so))
		return linux_packet_recvmsg_so(l, s, so, mp, from, control,
		    retval);
	return linux_netlink_recvmsg_so(l, s, so, mp, from, control, retval);
}

/* The same for a descriptor. */
static int
linux_recvmsg(struct lwp *l, int s, struct msghdr *mp, struct mbuf **from,
    struct mbuf **control, register_t *retval)
{
	struct socket *so;
	int error;

	if ((error = fd_getsock(s, &so)) != 0)
		return error;
	error = linux_recvmsg_so(l, s, so, mp, from, control, retval);
	fd_putfile(s);
	return error;
}

int
linux_sys_recvfrom(struct lwp *l, const struct linux_sys_recvfrom_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(void *) buf;
		syscallarg(int) len;
		syscallarg(int) flags;
		syscallarg(struct osockaddr *) from;
		syscallarg(int *) fromlenaddr;
	} */
	int		error;
	int		bflags;
	struct msghdr	msg = {0};
	struct iovec	aiov;
	struct mbuf	*from;

	/*
	 * Translate message flags.
	 */
	error = linux_recv_flags(SCARG(uap, s), SCARG(uap, flags), &bflags);
	if (error)
		return error;

	msg.msg_iov = &aiov;
	msg.msg_iovlen = 1;
	aiov.iov_base = SCARG(uap, buf);
	aiov.iov_len = SCARG(uap, len);
	msg.msg_flags = bflags & MSG_USERFLAGS;

	error = linux_recvmsg(l, SCARG(uap, s), &msg, &from, NULL, retval);
	if (error)
		return error;

	return linux_copyout_from(SCARG(uap, from), SCARG(uap, fromlenaddr),
	    NULL, from);
}

static int
linux_copyout_msg_control(struct lwp *l, struct msghdr *mp,
    struct mbuf *control, bool c32)
{
	const size_t hdrlen = linux_cmsg_hdrlen(c32);
	int error = 0;
	struct cmsghdr *cmsg;
	struct linux_cmsghdr linux_cmsg;
	union linux_cmsg_buf buf;
	struct mbuf *m;
	const void *data;
	size_t dlen;
	char *q, *q_end;

	if (mp->msg_controllen <= 0 || control == 0) {
		mp->msg_controllen = 0;
		free_control_mbuf(l, control, control);
		return 0;
	}

	ktrkuser("msgcontrol", mtod(control, void *), mp->msg_controllen);

	q = (char *)mp->msg_control;
	q_end = q + mp->msg_controllen;

	for (m = control; m != NULL; m = m->m_next) {
		cmsg = mtod(m, struct cmsghdr *);

		/*
		 * Fixup cmsg. We handle three things:
		 * 0. different sizeof cmsg_len.
		 * 1. different values for level/type, and different data
		 * 2. different alignment of CMSG_DATA on some archs
		 */
		memset(&linux_cmsg, 0, sizeof(linux_cmsg));
		KASSERTMSG(cmsg->cmsg_len >= CMSG_LEN(0),
		    "cmsg->cmsg_len=%u", cmsg->cmsg_len);
		linux_cmsg.cmsg_level = cmsg->cmsg_level;
		linux_cmsg.cmsg_type = cmsg->cmsg_type;
		data = CCMSG_DATA(cmsg);
		dlen = cmsg->cmsg_len - CMSG_LEN(0);
		if (!bsd_to_linux_cmsg(&linux_cmsg, &data, &dlen, &buf))
			continue;
		if (c32 && cmsg->cmsg_level == SOL_SOCKET &&
		    cmsg->cmsg_type == SCM_TIMESTAMP) {
			const struct linux_timeval tv = buf.tv;

			buf.tv32[0] = tv.tv_sec;
			buf.tv32[1] = tv.tv_usec;
			dlen = sizeof(buf.tv32);
		}
		/* The old nanosecond stamp is two longs of the program's. */
		if ((c32 || sizeof(long) == sizeof(int32_t)) &&
		    cmsg->cmsg_level == LINUX_SOL_PACKET &&
		    cmsg->cmsg_type == LINUX_PK_CMSG_TSNS) {
			int64_t ts[2];

			memcpy(ts, data, sizeof(ts));
			buf.tv32[0] = ts[0];
			buf.tv32[1] = ts[1];
			data = buf.tv32;
			dlen = sizeof(buf.tv32);
		}
		linux_cmsg.cmsg_len = hdrlen + dlen;

		if (linux_cmsg.cmsg_len > q_end - q) {
			/* Not enough room for the parameter */
			mp->msg_flags |= MSG_CTRUNC;
			if (q_end - q <= hdrlen)
				/* Discard if header wont fit */
				break;
			if (cmsg->cmsg_level == SOL_SOCKET &&
			    cmsg->cmsg_type == SCM_RIGHTS)
				/* Do not truncate me ... */
				break;
			dlen = q_end - q - hdrlen;
			linux_cmsg.cmsg_len = hdrlen + dlen;
		}

		/* There can be padding between the header and data... */
		error = linux_cmsg_copyout(&linux_cmsg, q, c32);
		if (error != 0)
			break;
		error = copyout(data, q + hdrlen, dlen);
		if (error != 0)
			break;
		q += MIN(hdrlen + linux_cmsg_align(dlen, c32), q_end - q);
	}

	/* The files of messages that didn't get there are closed. */
	free_control_mbuf(l, control, error ? control : m);

	mp->msg_controllen = q - (char *)mp->msg_control;
	return error;
}

int
linux_sys_recvmsg(struct lwp *l, const struct linux_sys_recvmsg_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(struct linux_msghdr *) msg;
		syscallarg(u_int) flags;
	} */
	struct linux_msghdr lmsg;
	int		error;

	error = copyin(SCARG(uap, msg), &lmsg, sizeof(lmsg));
	if (error)
		return error;
	error = linux_do_recvmsg(l, SCARG(uap, s), &lmsg, SCARG(uap, flags),
	    false, retval);
	if (error)
		return error;
	return copyout(&lmsg, SCARG(uap, msg), sizeof(lmsg));
}

/* As linux_do_sendmsg.  Lengths and flags in *lmsg are updated. */
int
linux_do_recvmsg(struct lwp *l, int s, struct linux_msghdr *lmsg, int flags,
    bool c32, register_t *retval)
{
	struct msghdr msg;
	struct mbuf *from, *control;
	int error;

	error = linux_to_bsd_msghdr(lmsg, &msg);
	if (error)
		return error;

	error = linux_recv_flags(s, flags, &msg.msg_flags);
	if (error)
		return error;
	if (!c32)
		msg.msg_flags |= MSG_IOVUSRSPACE;

	error = linux_recvmsg(l, s, &msg, &from,
	    msg.msg_control != NULL ? &control : NULL, retval);
	if (error != 0)
		return error;

	if (msg.msg_control != NULL)
		error = linux_copyout_msg_control(l, &msg, control, c32);

	if (error == 0)
		error = linux_copyout_from(msg.msg_name, NULL,
		    &msg.msg_namelen, from);
	else
		m_freem(from);
	if (error)
		return error;

	msg.msg_flags = linux_received_flags(msg.msg_flags);
	if (msg.msg_flags < 0)
		/* Some flag unsupported by Linux */
		return EINVAL;
	ktrkuser("msghdr", &msg, sizeof(msg));
	bsd_to_linux_msghdr(&msg, lmsg);
	return 0;
}

/*
 * Convert socket option level from Linux to NetBSD value. Only SOL_SOCKET
 * is different, the rest matches IPPROTO_* on both systems.
 */
int
linux_to_bsd_sopt_level(int llevel)
{

	switch (llevel) {
	case LINUX_SOL_SOCKET:
		return SOL_SOCKET;
	case LINUX_SOL_IP:
		return IPPROTO_IP;
#ifdef INET6
	case LINUX_SOL_IPV6:
		return IPPROTO_IPV6;
#endif
	case LINUX_SOL_TCP:
		return IPPROTO_TCP;
	case LINUX_SOL_UDP:
		return IPPROTO_UDP;
	default:
		return -1;
	}
}

/*
 * Convert Linux socket level socket option numbers to NetBSD values.
 */
int
linux_to_bsd_so_sockopt(int lopt)
{

	switch (lopt) {
	case LINUX_SO_DEBUG:
		return SO_DEBUG;
	case LINUX_SO_REUSEPORT:
	case LINUX_SO_REUSEADDR:
		/*
		 * Linux allows reuse of
		 * a host:port pair through SO_REUSEADDR even if the address
		 * is not a multicast-address. Effectively, this means that we
		 * should use SO_REUSEPORT to allow Linux applications to not
		 * exit with EADDRINUSE
		 */
		return SO_REUSEPORT;
	case LINUX_SO_TYPE:
		return SO_TYPE;
	case LINUX_SO_ERROR:
		return SO_ERROR;
	case LINUX_SO_DONTROUTE:
		return SO_DONTROUTE;
	case LINUX_SO_BROADCAST:
		return SO_BROADCAST;
	case LINUX_SO_SNDBUF:
		return SO_SNDBUF;
	case LINUX_SO_RCVBUF:
		return SO_RCVBUF;
	case LINUX_SO_KEEPALIVE:
		return SO_KEEPALIVE;
	case LINUX_SO_OOBINLINE:
		return SO_OOBINLINE;
	case LINUX_SO_NO_CHECK:
		return -1;
	case LINUX_SO_PRIORITY:
		return -2;	/* a hint */
	case LINUX_SO_LINGER:
		return SO_LINGER;
	case LINUX_SO_BSDCOMPAT:
	case LINUX_SO_PASSCRED:		/* not on this level, see below */
	case LINUX_SO_PEERCRED:
		return -1;
	case LINUX_SO_RCVLOWAT:
		return SO_RCVLOWAT;
	case LINUX_SO_SNDLOWAT:
		return SO_SNDLOWAT;
	case LINUX_SO_RCVTIMEO:
#if defined(LINUX_SO_RCVTIMEO_NEW) && defined(_LP64)
	case LINUX_SO_RCVTIMEO_NEW:
#endif
		return SO_RCVTIMEO;
	case LINUX_SO_SNDTIMEO:
#if defined(LINUX_SO_SNDTIMEO_NEW) && defined(_LP64)
	case LINUX_SO_SNDTIMEO_NEW:
#endif
		return SO_SNDTIMEO;
	case LINUX_SO_SECURITY_AUTHENTICATION:
	case LINUX_SO_SECURITY_ENCRYPTION_TRANSPORT:
	case LINUX_SO_SECURITY_ENCRYPTION_NETWORK:
	case LINUX_SO_BINDTODEVICE:
	case LINUX_SO_ATTACH_FILTER:
	case LINUX_SO_DETACH_FILTER:
	case LINUX_SO_PEERNAME:
		return -1;
	case LINUX_SO_TIMESTAMP:
		return SO_TIMESTAMP;
	case LINUX_SO_ACCEPTCONN:
		return SO_ACCEPTCONN;
	case LINUX_SO_PROTOCOL:
		return SO_PROTOCOL;
	case LINUX_SO_DOMAIN:
		return SO_DOMAIN;
	case LINUX_SO_PEERSEC:
	case LINUX_SO_SNDBUFFORCE:
	case LINUX_SO_RCVBUFFORCE:
	case LINUX_SO_PASSSEC:
	case LINUX_SO_TIMESTAMPNS:
	case LINUX_SO_MARK:
	case LINUX_SO_TIMESTAMPING:
	case LINUX_SO_RXQ_OVFL:
	case LINUX_SO_WIFI_STATUS:
	case LINUX_SO_PEEK_OFF:
	case LINUX_SO_NOFCS:
	default:
		return -1;
	}
}

/*
 * Convert Linux IP level socket option number to NetBSD values.
 */
int
linux_to_bsd_ip_sockopt(int lopt)
{

	switch (lopt) {
	case LINUX_IP_TOS:
		return IP_TOS;
	case LINUX_IP_TTL:
		return IP_TTL;
	case LINUX_IP_RETOPTS:
		return IP_RETOPTS;
	case LINUX_IP_PKTINFO:
		return IP_PKTINFO;
	case LINUX_IP_RECVOPTS:
		return IP_RECVOPTS;
	case LINUX_IP_HDRINCL:
		return IP_HDRINCL;
	case LINUX_IP_MULTICAST_TTL:
		return IP_MULTICAST_TTL;
	case LINUX_IP_MULTICAST_LOOP:
		return IP_MULTICAST_LOOP;
	case LINUX_IP_MULTICAST_IF:
		return IP_MULTICAST_IF;
	case LINUX_IP_ADD_MEMBERSHIP:
		return IP_ADD_MEMBERSHIP;
	case LINUX_IP_DROP_MEMBERSHIP:
		return IP_DROP_MEMBERSHIP;
	case LINUX_IP_RECVTTL:
		return IP_RECVTTL;
	case LINUX_IP_MINTTL:
		return IP_MINTTL;
	case LINUX_IP_MTU_DISCOVER:
	case LINUX_IP_RECVERR:
	case LINUX_IP_FREEBIND:
	case LINUX_IP_BIND_ADDRESS_NO_PORT:
		return -2;	/* ignored */
	case LINUX_IP_MULTICAST_ALL:
		return -3;	/* noprotoopt */
	default:
		return -1;
	}
}

/*
 * Convert Linux IPV6 level socket option number to NetBSD values.
 */
#ifdef INET6
int
linux_to_bsd_ipv6_sockopt(int lopt)
{

	switch (lopt) {
	case LINUX_IPV6_V6ONLY:
		return IPV6_V6ONLY;
	case LINUX_IPV6_CHECKSUM:
		return IPV6_CHECKSUM;
	case LINUX_IPV6_UNICAST_HOPS:
		return IPV6_UNICAST_HOPS;
	case LINUX_IPV6_MULTICAST_IF:
		return IPV6_MULTICAST_IF;
	case LINUX_IPV6_MULTICAST_HOPS:
		return IPV6_MULTICAST_HOPS;
	case LINUX_IPV6_MULTICAST_LOOP:
		return IPV6_MULTICAST_LOOP;
	case LINUX_IPV6_JOIN_GROUP:
		return IPV6_JOIN_GROUP;
	case LINUX_IPV6_LEAVE_GROUP:
		return IPV6_LEAVE_GROUP;
	case LINUX_IPV6_RECVPKTINFO:
		return IPV6_RECVPKTINFO;
	case LINUX_IPV6_PKTINFO:
		return IPV6_PKTINFO;
	case LINUX_IPV6_RECVHOPLIMIT:
		return IPV6_RECVHOPLIMIT;
	case LINUX_IPV6_HOPLIMIT:
		return IPV6_HOPLIMIT;
	case LINUX_IPV6_RECVHOPOPTS:
		return IPV6_RECVHOPOPTS;
	case LINUX_IPV6_HOPOPTS:
		return IPV6_HOPOPTS;
	case LINUX_IPV6_RTHDRDSTOPTS:
		return IPV6_RTHDRDSTOPTS;
	case LINUX_IPV6_RECVRTHDR:
		return IPV6_RECVRTHDR;
	case LINUX_IPV6_RTHDR:
		return IPV6_RTHDR;
	case LINUX_IPV6_RECVDSTOPTS:
		return IPV6_RECVDSTOPTS;
	case LINUX_IPV6_DSTOPTS:
		return IPV6_DSTOPTS;
	case LINUX_IPV6_RECVPATHMTU:
		return IPV6_RECVPATHMTU;
	case LINUX_IPV6_PATHMTU:
		return IPV6_PATHMTU;
	case LINUX_IPV6_DONTFRAG:
		return IPV6_DONTFRAG;
	case LINUX_IPV6_RECVTCLASS:
		return IPV6_RECVTCLASS;
	case LINUX_IPV6_TCLASS:
		return IPV6_TCLASS;
	case LINUX_IPV6_MTU_DISCOVER:
	case LINUX_IPV6_RECVERR:
		return -2;	/* ignored */
	case LINUX_IPV6_MULTICAST_ALL:
		return -3;	/* noprotoopt */
	default:
		return -1;
	}
}
#endif

/*
 * Convert Linux TCP level socket option number to NetBSD values.
 */
int
linux_to_bsd_tcp_sockopt(int lopt)
{

	switch (lopt) {
	case LINUX_TCP_NODELAY:
		return TCP_NODELAY;
	case LINUX_TCP_MAXSEG:
		return TCP_MAXSEG;
	case LINUX_TCP_KEEPIDLE:
		return TCP_KEEPIDLE;
	case LINUX_TCP_KEEPINTVL:
		return TCP_KEEPINTVL;
	case LINUX_TCP_KEEPCNT:
		return TCP_KEEPCNT;
	case LINUX_TCP_CONGESTION:
		return TCP_CONGCTL;
	case LINUX_TCP_CORK:
	case LINUX_TCP_SYNCNT:
	case LINUX_TCP_DEFER_ACCEPT:
	case LINUX_TCP_QUICKACK:
		return -2;	/* hints */
	default:
		return -1;
	}
}

/*
 * Convert Linux UDP level socket option number to NetBSD values.
 */
int
linux_to_bsd_udp_sockopt(int lopt)
{

	switch (lopt) {
	default:
		return -1;
	}
}

/*
 * Linux has the options for credentials at the level of the socket, and
 * says EOPNOTSUPP where they mean nothing.
 */
static int
linux_check_local(int s)
{
	struct socket *so;
	int error, family;

	/* fd_getsock() will use the descriptor for us */
	error = fd_getsock(s, &so);
	if (error)
		return error;
	family = so->so_proto->pr_domain->dom_family;
	fd_putfile(s);
	return family == AF_LOCAL ? 0 : EOPNOTSUPP;
}

/*
 * SO_PEERCRED: who was at the other end when it connected.
 */
static int
linux_getpeercred(int s, void *val, int *vallen)
{
	struct linux_ucred cred = { .pid = 0, .uid = -1, .gid = -1 };
	struct unpcbid id;
	struct sockopt sopt;
	struct socket *so;
	socklen_t len;
	int error;

	error = copyin(vallen, &len, sizeof(len));
	if (error)
		return error;
	if (len > INT_MAX)
		return EINVAL;

	/* fd_getsock() will use the descriptor for us */
	error = fd_getsock(s, &so);
	if (error)
		return error;
	if (so->so_proto->pr_domain->dom_family == AF_LOCAL) {
		sockopt_init(&sopt, SOL_LOCAL, LOCAL_PEEREID, sizeof(id));
		if (sogetopt(so, &sopt) == 0 &&
		    sockopt_get(&sopt, &id, sizeof(id)) == 0) {
			cred.pid = id.unp_pid;
			cred.uid = id.unp_euid;
			cred.gid = id.unp_egid;
		}
		sockopt_destroy(&sopt);
	}
	fd_putfile(s);

	len = MIN(len, sizeof(cred));
	error = copyout(&cred, val, len);
	if (error)
		return error;
	return copyout(&len, vallen, sizeof(len));
}

/*
 * Another reasonably straightforward function: setsockopt(2).
 * The level and option numbers are converted; the values passed
 * are not (yet) converted, the ones currently implemented don't
 * need conversion, as they are the same on both systems.
 */
/*
 * Linux gives a socket as large a buffer as it allows and says nothing.
 * Programs ask for far more than that, and take an error for a socket that
 * does not work.
 */
static int
linux_set_sockbuf(struct lwp *l, int fd, int name, const void *uval, int len)
{
	struct socket *so;
	u_int val;
	u_long max;
	int error, ival;

	if (len < (int)sizeof(val))
		return EINVAL;
	error = copyin(uval, &val, sizeof(val));
	if (error)
		return error;
	/* A negative size is a very large one, as on Linux. */
	max = sb_max_reservable();
	if (val > max)
		val = max;
	if (val < MLEN)
		val = MLEN;

	error = fd_getsock(fd, &so);
	if (error)
		return error;
	ival = val;
	error = so_setsockopt(l, so, SOL_SOCKET, name, &ival, sizeof(ival));
	fd_putfile(fd);
	return error;
}

/*
 * Options that are an int for Linux and something else for us: another
 * size, other units or other numbers.
 */
static bool
linux_int_sockopt_p(int level, int name)
{

	switch (level) {
	case SOL_SOCKET:
		return name == SO_ERROR;
	case IPPROTO_IP:
		return name == IP_MULTICAST_TTL || name == IP_MULTICAST_LOOP;
	default:
		return false;
	}
}

static int
linux_get_int_sockopt(int s, int level, int name, void *optval,
    socklen_t *optlen)
{
	struct sockopt sopt;
	struct socket *so;
	unsigned int uval = 0;
	uint8_t byte = 0;
	socklen_t len;
	size_t n;
	int error, val = 0;

	error = copyin(optlen, &len, sizeof(len));
	if (error)
		return error;
	if ((int)len < 0)
		return EINVAL;

	error = fd_getsock(s, &so);
	if (error)
		return error;
	/* The multicast options are a u_char for us. */
	sockopt_init(&sopt, level, name,
	    level == IPPROTO_IP ? sizeof(byte) : sizeof(uval));
	error = sogetopt(so, &sopt);
	if (error == 0) {
		if (level == IPPROTO_IP) {
			error = sockopt_get(&sopt, &byte, sizeof(byte));
			val = byte;
		} else {
			error = sockopt_get(&sopt, &uval, sizeof(uval));
			val = uval;
		}
	}
	sockopt_destroy(&sopt);
	fd_putfile(s);
	if (error)
		return error;

	if (level == SOL_SOCKET)
		val = -native_to_linux_errno[val];

	if (level == IPPROTO_IP && len < sizeof(val)) {
		byte = val;
		n = MIN(len, sizeof(byte));
		error = copyout(&byte, optval, n);
	} else {
		n = MIN(len, sizeof(val));
		error = copyout(&val, optval, n);
	}
	if (error)
		return error;
	len = n;
	return copyout(&len, optlen, sizeof(len));
}

/* Linux takes no more than this; in seconds, as we do. */
static int
linux_set_keepalive(struct lwp *l, int s, int name, const void *optval,
    socklen_t optlen)
{
	struct socket *so;
	unsigned int seconds;
	int error, val;

	if (optlen < sizeof(val))
		return EINVAL;
	error = copyin(optval, &val, sizeof(val));
	if (error)
		return error;
	if (val < 1 || val > LINUX_MAX_TCP_KEEPIDLE)
		return EINVAL;
	seconds = val;

	error = fd_getsock(s, &so);
	if (error)
		return error;
	error = so_setsockopt(l, so, IPPROTO_TCP, name, &seconds,
	    sizeof(seconds));
	fd_putfile(s);
	return error;
}

/* Is this an option that a packet socket sets itself? */
static bool
linux_packet_setopt_p(int level, int name)
{

	if (level == LINUX_SOL_PACKET)
		return true;
	if (level != LINUX_SOL_SOCKET)
		return false;
	switch (name) {
	case LINUX_SO_ATTACH_FILTER:
	case LINUX_SO_DETACH_FILTER:
	case LINUX_SO_LOCK_FILTER:
	case LINUX_SO_TIMESTAMPNS:
	case LINUX_SO_TIMESTAMPNS_NEW:
	case LINUX_SO_TIMESTAMP_NEW:
		return true;
	default:
		return false;
	}
}

int
linux_sys_setsockopt(struct lwp *l, const struct linux_sys_setsockopt_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(int) level;
		syscallarg(int) optname;
		syscallarg(void *) optval;
		syscallarg(int) optlen;
	} */
	struct sys_setsockopt_args bsa;
	int name;

	if (SCARG(uap, level) == LINUX_SOL_NETLINK &&
	    linux_netlink_fd_p(SCARG(uap, s)))
		return linux_netlink_setsockopt(l, SCARG(uap, s),
		    SCARG(uap, optname), SCARG(uap, optval),
		    SCARG(uap, optlen));
	if (SCARG(uap, level) == LINUX_SOL_SOCKET &&
	    (SCARG(uap, optname) == LINUX_SO_SNDBUF ||
	    SCARG(uap, optname) == LINUX_SO_RCVBUF) &&
	    linux_netlink_fd_p(SCARG(uap, s)))
		return linux_netlink_setbuf(l, SCARG(uap, s),
		    linux_to_bsd_so_sockopt(SCARG(uap, optname)),
		    SCARG(uap, optval), SCARG(uap, optlen));
	if (linux_packet_setopt_p(SCARG(uap, level), SCARG(uap, optname)) &&
	    linux_packet_fd_p(SCARG(uap, s)))
		return linux_packet_setsockopt(l, SCARG(uap, s),
		    SCARG(uap, level), SCARG(uap, optname),
		    SCARG(uap, optval), SCARG(uap, optlen));

	memset(&bsa, 0, sizeof(bsa));
	SCARG(&bsa, s) = SCARG(uap, s);
	SCARG(&bsa, level) = linux_to_bsd_sopt_level(SCARG(uap, level));
	SCARG(&bsa, val) = SCARG(uap, optval);
	SCARG(&bsa, valsize) = SCARG(uap, optlen);

	if (SCARG(uap, level) == LINUX_SOL_SOCKET &&
	    SCARG(uap, optname) == LINUX_SO_PASSCRED) {
		int error = linux_check_local(SCARG(uap, s));

		if (error)
			return error;
		SCARG(&bsa, level) = SOL_LOCAL;
		SCARG(&bsa, name) = LOCAL_CREDS;
		return sys_setsockopt(l, &bsa, retval);
	}

	if (SCARG(uap, level) == LINUX_SOL_SOCKET &&
	    (SCARG(uap, optname) == LINUX_SO_SNDBUF ||
	    SCARG(uap, optname) == LINUX_SO_RCVBUF)) {
		return linux_set_sockbuf(l, SCARG(uap, s),
		    SCARG(uap, optname) == LINUX_SO_SNDBUF ?
		    SO_SNDBUF : SO_RCVBUF,
		    SCARG(uap, optval), SCARG(uap, optlen));
	}

	/*
	 * Linux supports only SOL_SOCKET for AF_LOCAL domain sockets
	 * and returns EOPNOTSUPP for other levels
	 */
	if (SCARG(&bsa, level) != SOL_SOCKET) {
		struct socket *so;
		int error, family;

		/* fd_getsock() will use the descriptor for us */
	    	if ((error = fd_getsock(SCARG(&bsa, s), &so)) != 0)
		    	return error;
		family = so->so_proto->pr_domain->dom_family;
		fd_putfile(SCARG(&bsa, s));

		if (family == AF_LOCAL)
			return EOPNOTSUPP;
	}

	switch (SCARG(&bsa, level)) {
	case SOL_SOCKET:
		name = linux_to_bsd_so_sockopt(SCARG(uap, optname));
		break;
	case IPPROTO_IP:
		name = linux_to_bsd_ip_sockopt(SCARG(uap, optname));
		break;
#ifdef INET6
	case IPPROTO_IPV6:
		name = linux_to_bsd_ipv6_sockopt(SCARG(uap, optname));
		break;
#endif
	case IPPROTO_TCP:
		name = linux_to_bsd_tcp_sockopt(SCARG(uap, optname));
		break;
	case IPPROTO_UDP:
		name = linux_to_bsd_udp_sockopt(SCARG(uap, optname));
		break;
	default:
		return EINVAL;
	}

	switch (name) {
	case -2:
		return 0;
	case -1:
	case -3:
		return ENOPROTOOPT;
	}
	SCARG(&bsa, name) = name;

	if (SCARG(&bsa, level) == IPPROTO_TCP &&
	    (name == TCP_KEEPIDLE || name == TCP_KEEPINTVL)) {
		return linux_set_keepalive(l, SCARG(uap, s), name,
		    SCARG(uap, optval), SCARG(uap, optlen));
	}

	return sys_setsockopt(l, &bsa, retval);
}

/*
 * getsockopt(2) is very much the same as setsockopt(2) (see above)
 */
int
linux_sys_getsockopt(struct lwp *l, const struct linux_sys_getsockopt_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(int) level;
		syscallarg(int) optname;
		syscallarg(void *) optval;
		syscallarg(int *) optlen;
	} */
	struct sys_getsockopt_args bga;
	int name, error;

	if (SCARG(uap, level) == LINUX_SOL_NETLINK &&
	    linux_netlink_fd_p(SCARG(uap, s)))
		return linux_netlink_getsockopt(l, SCARG(uap, s),
		    SCARG(uap, optname), SCARG(uap, optval),
		    SCARG(uap, optlen));
	/* We have no protocol numbers for a packet socket; it knows. */
	if ((SCARG(uap, level) == LINUX_SOL_PACKET ||
	    (SCARG(uap, level) == LINUX_SOL_SOCKET &&
	    (SCARG(uap, optname) == LINUX_SO_PROTOCOL ||
	    SCARG(uap, optname) == LINUX_SO_LOCK_FILTER))) &&
	    linux_packet_fd_p(SCARG(uap, s)))
		return linux_packet_getsockopt(l, SCARG(uap, s),
		    SCARG(uap, level), SCARG(uap, optname),
		    SCARG(uap, optval), SCARG(uap, optlen));

	memset(&bga, 0, sizeof(bga));
	SCARG(&bga, s) = SCARG(uap, s);
	SCARG(&bga, level) = linux_to_bsd_sopt_level(SCARG(uap, level));
	SCARG(&bga, val) = SCARG(uap, optval);
	SCARG(&bga, avalsize) = (socklen_t *)SCARG(uap, optlen);

	if (SCARG(uap, level) == LINUX_SOL_SOCKET) {
		switch (SCARG(uap, optname)) {
		case LINUX_SO_PASSCRED:
			error = linux_check_local(SCARG(uap, s));
			if (error)
				return error;
			SCARG(&bga, level) = SOL_LOCAL;
			SCARG(&bga, name) = LOCAL_CREDS;
			return sys_getsockopt(l, &bga, retval);
		case LINUX_SO_PEERCRED:
			return linux_getpeercred(SCARG(uap, s),
			    SCARG(uap, optval), SCARG(uap, optlen));
		}
	}

	switch (SCARG(&bga, level)) {
	case SOL_SOCKET:
		name = linux_to_bsd_so_sockopt(SCARG(uap, optname));
		break;
	case IPPROTO_IP:
		name = linux_to_bsd_ip_sockopt(SCARG(uap, optname));
		break;
#ifdef INET6
	case IPPROTO_IPV6:
		name = linux_to_bsd_ipv6_sockopt(SCARG(uap, optname));
		break;
#endif
	case IPPROTO_TCP:
		name = linux_to_bsd_tcp_sockopt(SCARG(uap, optname));
		break;
	case IPPROTO_UDP:
		name = linux_to_bsd_udp_sockopt(SCARG(uap, optname));
		break;
	default:
		return EINVAL;
	}

	switch (name) {
	case -1:
	case -2: /* we can't ignore, since we don't know what to return */
	case -3:
		return ENOPROTOOPT;
	}
	SCARG(&bga, name) = name;

	if (linux_int_sockopt_p(SCARG(&bga, level), name)) {
		return linux_get_int_sockopt(SCARG(uap, s),
		    SCARG(&bga, level), name, SCARG(uap, optval),
		    (socklen_t *)SCARG(uap, optlen));
	}

	error = sys_getsockopt(l, &bga, retval);
	if (error == 0 && SCARG(&bga, level) == SOL_SOCKET &&
	    name == SO_DOMAIN && SCARG(uap, optval) != NULL) {
		/*
		 * The family is a number in each system's own AF_ space.
		 * Write the translated one over no more bytes than
		 * getsockopt wrote, which the caller's length bounds.
		 */
		struct socket *so;
		socklen_t len;
		int dom;

		error = copyin(SCARG(uap, optlen), &len, sizeof(len));
		if (error == 0 && len > 0 &&
		    (error = fd_getsock(SCARG(uap, s), &so)) == 0) {
			dom = bsd_to_linux_domain(
			    so->so_proto->pr_domain->dom_family);
			fd_putfile(SCARG(uap, s));
			error = copyout(&dom, SCARG(uap, optval),
			    MIN(len, sizeof(dom)));
		}
	}
	return error;
}

int
linux_getifname(struct lwp *l, register_t *retval, void *data)
{
	struct ifnet *ifp;
	struct linux_ifreq ifr;
	int error;
	int s;

	error = copyin(data, &ifr, sizeof(ifr));
	if (error)
		return error;

	s = pserialize_read_enter();
	ifp = if_byindex(ifr.ifr_ifru.ifru_ifindex);
	if (ifp == NULL) {
		pserialize_read_exit(s);
		return ENODEV;
	}

	strncpy(ifr.ifr_name, ifp->if_xname, sizeof(ifr.ifr_name));
	pserialize_read_exit(s);

	return copyout(&ifr, data, sizeof(ifr));
}

/*
 * Interface flags in Linux's bits.  Several of ours mean something else
 * there.
 */
uint32_t
linux_ifflags(int f, int link_state)
{
	uint32_t lf;

	/* These have the same bits. */
	lf = f & (IFF_UP | IFF_BROADCAST | IFF_DEBUG | IFF_LOOPBACK |
	    IFF_POINTOPOINT | IFF_NOARP | IFF_PROMISC | IFF_ALLMULTI);
	if (f & IFF_MULTICAST)
		lf |= LINUX_IFF_MULTICAST;
	/* There, both mean that frames can move. */
	if ((f & IFF_UP) != 0 && (f & IFF_RUNNING) != 0 &&
	    link_state != LINK_STATE_DOWN)
		lf |= LINUX_IFF_RUNNING | LINUX_IFF_LOWER_UP;
	return lf;
}

uint16_t
linux_iftype(const struct ifnet *ifp)
{

	switch (ifp->if_type) {
	case IFT_LOOP:
		return LINUX_ARPHRD_LOOPBACK;
	case IFT_BRIDGE:
		return LINUX_ARPHRD_ETHER;
	case IFT_PPP:
		return LINUX_ARPHRD_PPP;
	case IFT_GIF:
		return LINUX_ARPHRD_TUNNEL;
	case IFT_STF:
		return LINUX_ARPHRD_SIT;
	case IFT_IEEE1394:
		return LINUX_ARPHRD_IEEE1394;
	case IFT_INFINIBAND:
		return LINUX_ARPHRD_INFINIBAND;
	default:
		return ifp->if_addrlen == ETHER_ADDR_LEN ?
		    LINUX_ARPHRD_ETHER : LINUX_ARPHRD_NONE;
	}
}

/* The interface of that name, held. */
static struct ifnet *
linux_if_get(const char *name, struct psref *psref)
{
	struct ifnet *ifp;

	ifp = if_get(name, psref);
	/* if_get() also takes a number for an index; a name is meant. */
	if (ifp != NULL && strcmp(ifp->if_xname, name) != 0) {
		if_put(ifp, psref);
		ifp = NULL;
	}
	/* The name of the loopback interface there. */
	if (ifp == NULL && strcmp(name, "lo") == 0)
		ifp = if_get("lo0", psref);
	return ifp;
}

/*
 * SIOCGIFFLAGS and SIOCSIFFLAGS, for both ABIs: they have the name and the
 * flags in the same places.
 */
int
linux_ioctl_ifflags(struct file *fp, void *data, bool set)
{
	/* Flags a program may change that have the same bit in both. */
	const int same = IFF_UP | IFF_DEBUG | IFF_NOARP | IFF_PROMISC |
	    IFF_ALLMULTI;
	struct {
		char name[IFNAMSIZ];
		uint16_t flags;
	} lreq;
	struct ifreq nreq;
	struct ifnet *ifp;
	struct psref psref;
	int bound, error, flags = 0, link_state = 0;

	error = copyin(data, &lreq, sizeof(lreq));
	if (error)
		return error;
	lreq.name[sizeof(lreq.name) - 1] = '\0';

	bound = curlwp_bind();
	ifp = linux_if_get(lreq.name, &psref);
	if (ifp != NULL) {
		flags = ifp->if_flags;
		link_state = ifp->if_link_state;
		/* Ours, if we were asked by another. */
		if (set)
			strlcpy(lreq.name, ifp->if_xname, sizeof(lreq.name));
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	if (ifp == NULL)
		return ENODEV;

	if (!set) {
		lreq.flags = linux_ifflags(flags, link_state);
		return copyout(&lreq.flags,
		    (char *)data + offsetof(__typeof__(lreq), flags),
		    sizeof(lreq.flags));
	}

	memset(&nreq, 0, sizeof(nreq));
	/* The name comes first; "ifr_name" is Linux's member here. */
	memcpy(&nreq, lreq.name, sizeof(lreq.name));
	nreq.ifr_flags = (flags & ~same) | (lreq.flags & same);
	error = fp->f_ops->fo_ioctl(fp, SIOCSIFFLAGS, &nreq);
	return error == ENXIO ? ENODEV : error;
}

/* The N of a name "ethN", or -1. */
static int
linux_eth_unit(const char *name)
{
	int i, unit = 0;

	if (strncmp(name, "eth", 3) != 0 || name[3] == '\0')
		return -1;
	for (i = 3; name[i] != '\0'; i++) {
		if (name[i] < '0' || name[i] > '9' || unit > 0xffff)
			return -1;
		unit = unit * 10 + name[i] - '0';
	}
	return unit;
}

/*
 * SIOCGIFHWADDR, for both ABIs.  "ethN" that is no interface's name stands
 * for the Nth Ethernet.
 */
int
linux_getifhwaddr(void *data)
{
	struct {
		char name[IFNAMSIZ];
		uint16_t family;
		uint8_t addr[14];
	} lreq;
	struct ifnet *ifp;
	struct psref psref;
	int bound, error, s, unit;

	error = copyin(data, &lreq, sizeof(lreq));
	if (error)
		return error;
	lreq.name[sizeof(lreq.name) - 1] = '\0';

	bound = curlwp_bind();
	ifp = linux_if_get(lreq.name, &psref);
	if (ifp == NULL && (unit = linux_eth_unit(lreq.name)) >= 0) {
		s = pserialize_read_enter();
		IFNET_READER_FOREACH(ifp) {
			if (ifp->if_type == IFT_ETHER && unit-- == 0) {
				if_acquire(ifp, &psref);
				break;
			}
		}
		pserialize_read_exit(s);
	}
	if (ifp == NULL) {
		curlwp_bindx(bound);
		return ENODEV;
	}

	lreq.family = 0;
	memset(lreq.addr, 0, sizeof(lreq.addr));
	IFNET_LOCK(ifp);
	if (if_is_deactivated(ifp)) {
		error = ENODEV;
	} else {
		lreq.family = linux_iftype(ifp);
		/* Loopback has an address of zeros there. */
		if ((ifp->if_flags & IFF_LOOPBACK) == 0 &&
		    ifp->if_sadl != NULL) {
			memcpy(lreq.addr, CLLADDR(ifp->if_sadl),
			    MIN(ifp->if_addrlen, sizeof(lreq.addr)));
		}
	}
	IFNET_UNLOCK(ifp);
	if_put(ifp, &psref);
	curlwp_bindx(bound);
	if (error)
		return error;

	return copyout(&lreq, data, sizeof(lreq));
}

/*
 * SIOCGIFINDEX, for both ABIs: they have the name and the index in the same
 * places, and nothing else of the request is used.
 */
int
linux_getifindex(void *data)
{
	char name[IFNAMSIZ];
	struct ifnet *ifp;
	struct psref psref;
	int bound, error, ifindex = 0;

	error = copyin(data, name, sizeof(name));
	if (error)
		return error;
	name[sizeof(name) - 1] = '\0';

	bound = curlwp_bind();
	ifp = linux_if_get(name, &psref);
	if (ifp == NULL) {
		error = ENODEV;
	} else {
		ifindex = ifp->if_index;
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	if (error)
		return error;

	return copyout(&ifindex, (char *)data + sizeof(name), sizeof(ifindex));
}

int
linux_getifconf(struct lwp *l, register_t *retval, void *data)
{
	struct linux_ifreq ifr, *ifrp = NULL;
	struct linux_ifconf ifc;
	struct ifnet *ifp;
	struct sockaddr *sa;
	struct osockaddr *osa;
	int space = 0, error;
	const int sz = (int)sizeof(ifr);
	bool docopy;
	int s;
	int bound;
	struct psref psref;

	error = copyin(data, &ifc, sizeof(ifc));
	if (error)
		return error;

	docopy = ifc.ifc_req != NULL;
	if (docopy) {
		if (ifc.ifc_len < 0)
			return EINVAL;

		space = ifc.ifc_len;
		ifrp = ifc.ifc_req;
	}
	memset(&ifr, 0, sizeof(ifr));

	bound = curlwp_bind();
	s = pserialize_read_enter();
	IFNET_READER_FOREACH(ifp) {
		struct ifaddr *ifa;
		if_acquire(ifp, &psref);
		pserialize_read_exit(s);

		(void)strncpy(ifr.ifr_name, ifp->if_xname,
		    sizeof(ifr.ifr_name));
		if (ifr.ifr_name[sizeof(ifr.ifr_name) - 1] != '\0') {
			error = ENAMETOOLONG;
			goto release_exit;
		}

		s = pserialize_read_enter();
		IFADDR_READER_FOREACH(ifa, ifp) {
			struct psref psref_ifa;
			ifa_acquire(ifa, &psref_ifa);
			pserialize_read_exit(s);

			sa = ifa->ifa_addr;
			if (sa->sa_family != AF_INET ||
			    sa->sa_len > sizeof(*osa))
				goto next;
			memcpy(&ifr.ifr_addr, sa, sa->sa_len);
			osa = (struct osockaddr *)&ifr.ifr_addr;
			osa->sa_family = sa->sa_family;
			if (space >= sz) {
				error = copyout(&ifr, ifrp, sz);
				if (error != 0) {
					ifa_release(ifa, &psref_ifa);
					goto release_exit;
				}
				ifrp++;
			}
			space -= sz;
		next:
			s = pserialize_read_enter();
			ifa_release(ifa, &psref_ifa);
		}

		KASSERT(pserialize_in_read_section());
		if_release(ifp, &psref);
	}
	pserialize_read_exit(s);
	curlwp_bindx(bound);

	if (docopy)
		ifc.ifc_len -= space;
	else
		ifc.ifc_len = -space;

	return copyout(&ifc, data, sizeof(ifc));

release_exit:
	if_release(ifp, &psref);
	curlwp_bindx(bound);
	return error;
}

int
linux_ioctl_socket(struct lwp *l, const struct linux_sys_ioctl_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(u_long) com;
		syscallarg(void *) data;
	} */
	u_long com;
	int error = 0, isdev = 0, dosys = 1;
	struct sys_ioctl_args ia;
	file_t *fp;
	struct vnode *vp;
	int (*ioctlf)(file_t *, u_long, void *);
	struct ioctl_pt pt;

	if ((fp = fd_getfile(SCARG(uap, fd))) == NULL)
		return (EBADF);

	if (fp->f_type == DTYPE_VNODE) {
		vp = (struct vnode *)fp->f_data;
		isdev = vp->v_type == VCHR;
	}

	/*
	 * Don't try to interpret socket ioctl calls that are done
	 * on a device filedescriptor, just pass them through, to
	 * emulate Linux behaviour. Use PTIOCLINUX so that the
	 * device will only handle these if it's prepared to do
	 * so, to avoid unexpected things from happening.
	 */
	if (isdev) {
		dosys = 0;
		ioctlf = fp->f_ops->fo_ioctl;
		pt.com = SCARG(uap, com);
		pt.data = SCARG(uap, data);
		error = ioctlf(fp, PTIOCLINUX, &pt);
		/*
		 * XXX hack: if the function returns EJUSTRETURN,
		 * it has stuffed a sysctl return value in pt.data.
		 */
		if (error == EJUSTRETURN) {
			retval[0] = (register_t)pt.data;
			error = 0;
		}
		goto out;
	}

	com = SCARG(uap, com);
	retval[0] = 0;

	memset(&ia, 0, sizeof(ia));

	switch (com) {
	case LINUX_SIOCGIFNAME:
		error = linux_getifname(l, retval, SCARG(uap, data));
		dosys = 0;
		break;
	case LINUX_SIOCGIFINDEX:
		error = linux_getifindex(SCARG(uap, data));
		dosys = 0;
		break;
	case LINUX_SIOCGIFCONF:
		error = linux_getifconf(l, retval, SCARG(uap, data));
		dosys = 0;
		break;
	case LINUX_SIOCGIFFLAGS:
	case LINUX_SIOCSIFFLAGS:
		error = linux_ioctl_ifflags(fp, SCARG(uap, data),
		    com == LINUX_SIOCSIFFLAGS);
		dosys = 0;
		break;
	case LINUX_SIOCGIFADDR:
		SCARG(&ia, com) = OOSIOCGIFADDR;
		break;
	case LINUX_SIOCGIFDSTADDR:
		SCARG(&ia, com) = OOSIOCGIFDSTADDR;
		break;
	case LINUX_SIOCGIFBRDADDR:
		SCARG(&ia, com) = OOSIOCGIFBRDADDR;
		break;
	case LINUX_SIOCGIFNETMASK:
		SCARG(&ia, com) = OOSIOCGIFNETMASK;
		break;
	case LINUX_SIOCGIFMTU:
		SCARG(&ia, com) = OSIOCGIFMTU;
		break;
	case LINUX_SIOCADDMULTI:
		SCARG(&ia, com) = OSIOCADDMULTI;
		break;
	case LINUX_SIOCDELMULTI:
		SCARG(&ia, com) = OSIOCDELMULTI;
		break;
	case LINUX_SIOCGIFHWADDR:
		error = linux_getifhwaddr(SCARG(uap, data));
		dosys = 0;
		break;
	default:
		error = EINVAL;
	}

 out:
 	fd_putfile(SCARG(uap, fd));

	if (error ==0 && dosys) {
		SCARG(&ia, fd) = SCARG(uap, fd);
		SCARG(&ia, data) = SCARG(uap, data);
		error = sys_ioctl(curlwp, &ia, retval);
		/* No such interface, in Linux's words. */
		if (error == ENXIO)
			error = ENODEV;
	}

	return error;
}

static int
linux_getsock_domain(int s, int *domain)
{
	struct socket *so;
	int error;

	/* fd_getsock() will use the descriptor for us */
	if ((error = fd_getsock(s, &so)) != 0)
		return error;
	*domain = so->so_proto->pr_domain->dom_family;
	fd_putfile(s);
	return 0;
}

/*
 * Give a local socket the automatic name that Linux gives one that wants
 * credentials, so that the other side can tell who it is: when it connects,
 * or when it sends and isn't a stream.
 */
static int
linux_autobind(struct lwp *l, int s, bool sending)
{
	struct sockaddr sa = {
		.sa_len = offsetof(struct sockaddr_un, sun_path),
		.sa_family = AF_LOCAL,
	};
	struct socket *so;
	struct unpcb *unp;
	bool want = false;
	int error;

	if ((error = fd_getsock(s, &so)) != 0)
		return error;
	if (so->so_proto->pr_domain->dom_family == AF_LOCAL &&
	    !(sending && so->so_type == SOCK_STREAM)) {
		solock(so);
		unp = sotounpcb(so);
		want = unp != NULL && unp->unp_addr == NULL &&
		    (unp->unp_flags & (UNP_WANTCRED | UNP_BUSY)) ==
		    UNP_WANTCRED;
		sounlock(so);
	}
	fd_putfile(s);
	return want ? do_sys_bind(l, s, &sa) : 0;
}

/*
 * Connecting a local datagram socket to an address of no family ends its
 * connection.  Returns false if that isn't what is asked.
 */
static bool
linux_undo_connect(int s, const struct osockaddr *name, int namelen,
    int *errorp)
{
	struct socket *so;
	uint16_t family;

	if (namelen < (int)sizeof(family) ||
	    copyin(name, &family, sizeof(family)) != 0 ||
	    fd_getsock(s, &so) != 0)
		return false;
	if (linux_netlink_so_p(so)) {
		/*
		 * The kernel stays the peer.  Connecting to another family
		 * must fail before it gets to disconnect anything.
		 */
		fd_putfile(s);
		if (family == LINUX_AF_NETLINK)
			return false;
		*errorp = family == LINUX_AF_UNSPEC ? 0 : EINVAL;
		return true;
	}
	if (family != LINUX_AF_UNSPEC ||
	    so->so_proto->pr_domain->dom_family != AF_LOCAL ||
	    so->so_type != SOCK_DGRAM) {
		fd_putfile(s);
		return false;
	}
	solock(so);
	*errorp = (so->so_state & SS_ISCONNECTED) != 0 ? sodisconnect(so) : 0;
	sounlock(so);
	fd_putfile(s);
	return true;
}

int
linux_sys_connect(struct lwp *l, const struct linux_sys_connect_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(const struct sockaddr *) name;
		syscallarg(int) namelen;
	} */
	int		error;
	struct sockaddr_big sb;

	if (linux_undo_connect(SCARG(uap, s), SCARG(uap, name),
	    SCARG(uap, namelen), &error))
		return error;

	error = linux_get_sa(l, SCARG(uap, s), &sb, SCARG(uap, name),
	    SCARG(uap, namelen));
	if (error)
		return (error);

	error = linux_autobind(l, SCARG(uap, s), false);
	if (error)
		return error;

	error = do_sys_connect(l, SCARG(uap, s), (struct sockaddr *)&sb);
	if (error == EAFNOSUPPORT && linux_netlink_fd_p(SCARG(uap, s)))
		error = EINVAL;

	if (error == EISCONN) {
		struct socket *so;
		int state, prflags;

		/* fd_getsock() will use the descriptor for us */
	    	if (fd_getsock(SCARG(uap, s), &so) != 0)
		    	return EISCONN;

		solock(so);
		state = so->so_state;
		prflags = so->so_proto->pr_flags;
		sounlock(so);
		fd_putfile(SCARG(uap, s));
		/*
		 * We should only let this call succeed once per
		 * non-blocking connect; however we don't have
		 * a convenient place to keep that state..
		 */
		if ((state & (SS_ISCONNECTED|SS_NBIO)) ==
		    (SS_ISCONNECTED|SS_NBIO) &&
		    (prflags & PR_CONNREQUIRED))
			return 0;
	}

	return (error);
}

int
linux_sys_bind(struct lwp *l, const struct linux_sys_bind_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(const struct osockaddr *) name;
		syscallarg(int) namelen;
	} */
	int		error;
	struct sockaddr_big sb;
	uint16_t	family;
	int		domain;

	/* A local socket and nothing but the family: choose a name. */
	if (SCARG(uap, namelen) == sizeof(family)) {
		error = linux_getsock_domain(SCARG(uap, s), &domain);
		if (error)
			return error;
		error = copyin(SCARG(uap, name), &family, sizeof(family));
		if (error)
			return error;
		if (domain != AF_LOCAL || family != LINUX_AF_UNIX)
			return EINVAL;
		sb.sb_len = offsetof(struct sockaddr_un, sun_path);
		sb.sb_family = AF_LOCAL;
		return do_sys_bind(l, SCARG(uap, s), (struct sockaddr *)&sb);
	}

	error = linux_get_sa(l, SCARG(uap, s), &sb, SCARG(uap, name),
	    SCARG(uap, namelen));
	if (error)
		return (error);

	error = do_sys_bind(l, SCARG(uap, s), (struct sockaddr *)&sb);
	if (error == EAFNOSUPPORT && (linux_netlink_fd_p(SCARG(uap, s)) ||
	    linux_packet_fd_p(SCARG(uap, s))))
		error = EINVAL;
	return error;
}

int
linux_sys_getsockname(struct lwp *l, const struct linux_sys_getsockname_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fdes;
		syscallarg(void *) asa;
		syscallarg(int *) alen;
	} */
	struct sockaddr_big sb;
	int error;

	sb.sb_len = UCHAR_MAX;
	error = do_sys_getsockname(SCARG(uap, fdes), (struct sockaddr *)&sb);
	if (error)
		return error;

	return linux_copyout_name((struct osockaddr *)SCARG(uap, asa),
	    (int *)SCARG(uap, alen), NULL, &sb);
}

int
linux_sys_getpeername(struct lwp *l, const struct linux_sys_getpeername_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fdes;
		syscallarg(void *) asa;
		syscallarg(int *) alen;
	} */
	struct sockaddr_big sb;
	int error;

	sb.sb_len = UCHAR_MAX;
	error = do_sys_getpeername(SCARG(uap, fdes), (struct sockaddr *)&sb);
	if (error)
		return error;

	return linux_copyout_name((struct osockaddr *)SCARG(uap, asa),
	    (int *)SCARG(uap, alen), NULL, &sb);
}

/*
 * The address of a packet socket, sockaddr_ll.  Our layout is that one, but
 * for the length and the family at its start.
 */
static int
linux_get_sa_packet(struct sockaddr_big *sb, socklen_t namelen,
    sa_family_t family)
{
	const struct linux_sockaddr_ll *sll = (const void *)sb;

	if (namelen < sizeof(*sll) || namelen <
	    offsetof(struct linux_sockaddr_ll, sll_addr) + sll->sll_halen)
		return EINVAL;
	sb->sb_family = family;
	sb->sb_len = sizeof(*sll);
	ktrkuser("mbsoname", sb, sizeof(*sll));
	return 0;
}

/*
 * Copy the osockaddr structure pointed to by name to sb, adjust
 * family and convert to sockaddr.
 */
static int
linux_get_sa(struct lwp *l, int s, struct sockaddr_big *sb,
    const struct osockaddr *name, socklen_t namelen)
{
	int error, bdom;

	if (namelen > UCHAR_MAX ||
	    namelen <= offsetof(struct sockaddr_big, sb_data))
		return EINVAL;

	error = copyin(name, sb, namelen);
	if (error)
		return error;

	if (((struct osockaddr *)sb)->sa_family == LINUX_AF_PACKET) {
		error = linux_getsock_domain(s, &bdom);
		if (error)
			return error;
		if (bdom != AF_LINUX_PACKET)
			return EINVAL;
		return linux_get_sa_packet(sb, namelen, AF_LINUX_PACKET);
	}

	/* The family has 16 bits there, where we have a length and 8. */
	bdom = linux_to_bsd_domain(((struct osockaddr *)sb)->sa_family);
	if (bdom == -1)
		return EINVAL;

	/*
	 * If the family is unspecified, use address family of the socket.
	 * This avoid triggering strict family checks in netinet/in_pcb.c et.al.
	 */
	if (bdom == AF_UNSPEC) {
		error = linux_getsock_domain(s, &bdom);
		if (error)
			return error;

		/* Local sockets do insist on it. */
		if (bdom == AF_LOCAL)
			return EINVAL;
		/* A packet socket takes its address like that to send. */
		if (bdom == AF_LINUX_PACKET)
			return linux_get_sa_packet(sb, namelen, AF_UNSPEC);
	}

	/*
	 * Older Linux IPv6 code uses obsolete RFC2133 struct sockaddr_in6,
	 * which lacks the scope id compared with RFC2553 one. If we detect
	 * the situation, reject the address and write a message to system log.
	 *
	 * Still accept addresses for which the scope id is not used.
	 */
	if (bdom == AF_INET6 &&
	    namelen == sizeof(struct sockaddr_in6) - sizeof(uint32_t)) {
		struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)sb;
		if (!IN6_IS_ADDR_V4MAPPED(&sin6->sin6_addr) &&
		    (IN6_IS_ADDR_LINKLOCAL(&sin6->sin6_addr) ||
		     IN6_IS_ADDR_SITELOCAL(&sin6->sin6_addr) ||
		     IN6_IS_ADDR_V4COMPAT(&sin6->sin6_addr) ||
		     IN6_IS_ADDR_UNSPECIFIED(&sin6->sin6_addr) ||
		     IN6_IS_ADDR_MULTICAST(&sin6->sin6_addr))) {
			struct proc *p = l->l_proc;
			int uid = l->l_cred ? kauth_cred_geteuid(l->l_cred) : -1;

			log(LOG_DEBUG,
			    "pid %d (%s), uid %d: obsolete pre-RFC2553 "
			    "sockaddr_in6 rejected",
			    p->p_pid, p->p_comm, uid);
			return EINVAL;
		}
		namelen = sizeof(struct sockaddr_in6);
		sin6->sin6_scope_id = 0;
	}

	/*
	 * Linux is less strict than NetBSD and permits namelen to be larger
	 * than valid struct sockaddr_in*.  If this is the case, truncate
	 * the value to the correct size, so that NetBSD networking does not
	 * return an error.
	 */
	switch (bdom) {
	case AF_INET:
		namelen = MIN(namelen, sizeof(struct sockaddr_in));
		break;
	case AF_INET6:
		namelen = MIN(namelen, sizeof(struct sockaddr_in6));
		break;
	case AF_LOCAL:
		/*
		 * A path ends at the first zero.  A name that begins with
		 * one is no path, and all of its bytes count.
		 */
		if (namelen > LINUX_SOCKADDR_UN_MAX)
			return EINVAL;
		if (sb->sb_data[0] != '\0')
			namelen = offsetof(struct sockaddr_big, sb_data) +
			    strnlen(sb->sb_data, namelen -
			    offsetof(struct sockaddr_big, sb_data));
		break;
	}

	sb->sb_family = bdom;
	sb->sb_len = namelen;
	ktrkuser("mbsoname", sb, namelen);
	return 0;
}

/*
 * Copy out an address and its length, which is at ulen for the program or at
 * klen for us.  As much of the address is copied as fits, but the length is
 * always that of the whole address.
 */
static int
linux_copyout_name(struct osockaddr *name, int *ulen, socklen_t *klen,
    struct sockaddr_big *sb)
{
	const size_t hdrlen = offsetof(struct sockaddr_big, sb_data);
	int error, len, buflen, ldom;

	if (ulen != NULL || klen == NULL) {
		error = copyin(ulen, &buflen, sizeof(buflen));
		if (error)
			return error;
	} else
		buflen = *klen;
	if (buflen < 0)
		return EINVAL;

	len = sb->sb_len;
	if (len >= hdrlen) {
		ktrkuser("mbsoname", sb, len);
		ldom = bsd_to_linux_domain(sb->sb_family);
		if (ldom == -1)
			return EINVAL;
		if (sb->sb_family == AF_LOCAL && len > hdrlen &&
		    sb->sb_data[0] != '\0') {
			/* A path has a zero at the end, and it counts. */
			len = MIN(len, sizeof(*sb) - 1);
			len = hdrlen + strnlen(sb->sb_data, len - hdrlen);
			((char *)sb)[len++] = '\0';
		}
		((struct osockaddr *)sb)->sa_family = ldom;
	}
	if (MIN(len, buflen) > 0) {
		error = copyout(sb, name, MIN(len, buflen));
		if (error)
			return error;
	}
	if (ulen == NULL) {
		*klen = len;
		return 0;
	}
	return copyout(&len, ulen, sizeof(len));
}

#if !defined(__aarch64__) && !defined(__amd64__)
int
linux_sys_recv(struct lwp *l, const struct linux_sys_recv_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(void *) buf;
		syscallarg(int) len;
		syscallarg(int) flags;
	} */
	struct sys_recvfrom_args bra;

	memset(&bra, 0, sizeof(bra));
	SCARG(&bra, s) = SCARG(uap, s);
	SCARG(&bra, buf) = SCARG(uap, buf);
	SCARG(&bra, len) = (size_t) SCARG(uap, len);
	SCARG(&bra, flags) = SCARG(uap, flags);
	SCARG(&bra, from) = NULL;
	SCARG(&bra, fromlenaddr) = NULL;

	return (sys_recvfrom(l, &bra, retval));
}

int
linux_sys_send(struct lwp *l, const struct linux_sys_send_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(void *) buf;
		syscallarg(int) len;
		syscallarg(int) flags;
	} */
	struct sys_sendto_args bsa;

	memset(&bsa, 0, sizeof(bsa));
	SCARG(&bsa, s)		= SCARG(uap, s);
	SCARG(&bsa, buf)	= SCARG(uap, buf);
	SCARG(&bsa, len)	= SCARG(uap, len);
	SCARG(&bsa, flags)	= SCARG(uap, flags);
	SCARG(&bsa, to)		= NULL;
	SCARG(&bsa, tolen)	= 0;

	return (sys_sendto(l, &bsa, retval));
}
#endif

static int
linux_accept(struct lwp *l, int s, struct osockaddr *uname, int *ulen,
    int flags, register_t *retval)
{
	struct sockaddr_big name;
	int error, fd;

	name.sb_len = UCHAR_MAX;
	error = do_sys_accept(l, s, (struct sockaddr *)&name, retval, NULL,
	    flags, 0);
	if (error != 0 || uname == NULL)
		return error;

	error = linux_copyout_name(uname, ulen, NULL, &name);
	if (error != 0) {
		fd = (int)*retval;
		if (fd_getfile(fd) != NULL)
			(void)fd_close(fd);
	}
	return error;
}

int
linux_sys_accept(struct lwp *l, const struct linux_sys_accept_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(struct osockaddr *) name;
		syscallarg(int *) anamelen;
	} */

	return linux_accept(l, SCARG(uap, s), SCARG(uap, name),
	    (int *)SCARG(uap, anamelen), 0, retval);
}

int
linux_sys_accept4(struct lwp *l, const struct linux_sys_accept4_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(struct osockaddr *) name;
		syscallarg(int *) anamelen;
		syscallarg(int) flags;
	} */
	int flags;

	if ((flags = linux_to_bsd_type(SCARG(uap, flags))) == -1)
		return EINVAL;

	return linux_accept(l, SCARG(uap, s), SCARG(uap, name),
	    (int *)SCARG(uap, anamelen), flags, retval);
}

int
linux_sys_sendmmsg(struct lwp *l, const struct linux_sys_sendmmsg_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(struct linux_mmsghdr *) msgvec;
		syscallarg(unsigned int) vlen;
		syscallarg(unsigned int) flags;
	} */
	struct linux_mmsghdr lmsg;
	struct mmsghdr bmsg;
	struct socket *so;
	file_t *fp;
	struct msghdr *msg = &bmsg.msg_hdr;
	int error, s;
	unsigned int vlen, dg;
	int flags;

	s = SCARG(uap, s);
	error = linux_send_flags(s, SCARG(uap, flags), &flags);
	if (error)
		return error;
	flags &= MSG_USERFLAGS;

	if ((error = fd_getsock1(s, &so, &fp)) != 0)
		return error;

	vlen = SCARG(uap, vlen);
	if (vlen > 1024)
		vlen = 1024;

	for (dg = 0; dg < vlen;) {
		error = copyin(SCARG(uap, msgvec) + dg, &lmsg, sizeof(lmsg));
		if (error)
			break;
		error = linux_send_msghdr(l, s, &lmsg.msg_hdr, msg, false);
		if (error)
			break;

		error = do_sys_sendmsg_so(l, s, so, fp, msg, flags, retval);
		if (error)
			break;

		ktrkuser("msghdr", msg, sizeof *msg);
		lmsg.msg_len = *retval;
		error = copyout(&lmsg, SCARG(uap, msgvec) + dg, sizeof(lmsg));
		if (error)
			break;
		dg++;

	}

	*retval = dg;

	fd_putfile(s);

	/*
	 * If we succeeded at least once, return 0.
	 */
	if (dg)
		return 0;
	return error;
}

int
linux_sys_recvmmsg(struct lwp *l, const struct linux_sys_recvmmsg_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) s;
		syscallarg(struct linux_mmsghdr *) msgvec;
		syscallarg(unsigned int) vlen;
		syscallarg(unsigned int) flags;
		syscallarg(struct linux_timespec *) timeout;
	} */
	struct linux_mmsghdr lmsg;
	struct mmsghdr bmsg;
	struct socket *so;
	struct msghdr *msg = &bmsg.msg_hdr;
	int error, s;
	struct mbuf *from, *control;
	struct timespec ts = {0}, now;
	struct linux_timespec lts;
	unsigned int vlen, dg;
	int flags, lflags;
	bool waitforone;

	waitforone = (SCARG(uap, flags) & LINUX_MSG_WAITFORONE) != 0;
	error = linux_recv_flags(SCARG(uap, s), SCARG(uap, flags) &
	    ~LINUX_MSG_WAITFORONE, &flags);
	if (error)
		return error;
	flags = (flags & MSG_USERFLAGS) | MSG_IOVUSRSPACE;

	if (SCARG(uap, timeout)) {
		error = copyin(SCARG(uap, timeout), &lts, sizeof(lts));
		if (error)
			return error;
		ts.tv_sec = lts.tv_sec;
		ts.tv_nsec = lts.tv_nsec;
		getnanotime(&now);
		timespecadd(&now, &ts, &ts);
	}

	s = SCARG(uap, s);
	if ((error = fd_getsock(s, &so)) != 0)
		return error;

	/*
	 * If so->so_rerror holds a deferred error return it now.
	 */
	if (so->so_rerror) {
		error = so->so_rerror;
		so->so_rerror = 0;
		fd_putfile(s);
		return error;
	}

	vlen = SCARG(uap, vlen);
	if (vlen > 1024)
		vlen = 1024;

	from = NULL;

	for (dg = 0; dg < vlen;) {
		error = copyin(SCARG(uap, msgvec) + dg, &lmsg, sizeof(lmsg));
		if (error)
			break;
		error = linux_to_bsd_msghdr(&lmsg.msg_hdr, &bmsg.msg_hdr);
		if (error)
			break;
		msg->msg_flags = flags;

		if (from != NULL) {
			m_free(from);
			from = NULL;
		}

		error = linux_recvmsg_so(l, s, so, msg, &from,
		    msg->msg_control != NULL ? &control : NULL, retval);
		if (error) {
			if (error == EAGAIN && dg > 0)
				error = 0;
			break;
		}

		if (msg->msg_control != NULL)
			error = linux_copyout_msg_control(l, msg, control,
			    false);
		if (error)
			break;

		error = linux_copyout_from(msg->msg_name, NULL,
		    &msg->msg_namelen, from);
		from = NULL;
		if (error)
			break;

		lmsg.msg_len = *retval;
		ktrkuser("msghdr", msg, sizeof(*msg));
		bsd_to_linux_msghdr(msg, &lmsg.msg_hdr);
		lflags = linux_received_flags(msg->msg_flags);
		lmsg.msg_hdr.msg_flags = lflags < 0 ? 0 : lflags;
		error = copyout(&lmsg, SCARG(uap, msgvec) + dg, sizeof(lmsg));
		if (error)
			break;

		dg++;
		if (msg->msg_flags & MSG_OOB)
			break;

		if (SCARG(uap, timeout)) {
			getnanotime(&now);
			timespecsub(&now, &ts, &now);
			if (now.tv_sec > 0)
				break;
		}

		if (waitforone)
			flags |= MSG_DONTWAIT;

	}

	if (from != NULL)
		m_free(from);

	*retval = dg;

	/*
	 * If we succeeded at least once, return 0, hopefully so->so_rerror
	 * will catch it next time.
	 */
	if (error && dg > 0) {
		so->so_rerror = error;
		error = 0;
	}

	fd_putfile(s);

	return error;
}
