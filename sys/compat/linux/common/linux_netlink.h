/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Netlink, as netlink(7) and rtnetlink(7) describe it: the layouts and
 * numbers programs see, and what the protocol families behind the sockets
 * are written against.
 */

#ifndef _LINUX_NETLINK_H_
#define _LINUX_NETLINK_H_

#define	LINUX_NETLINK_ROUTE		0

/* The socket option level and its options. */
#define	LINUX_SOL_NETLINK		270
#define	LINUX_NETLINK_ADD_MEMBERSHIP	1
#define	LINUX_NETLINK_DROP_MEMBERSHIP	2
#define	LINUX_NETLINK_CAP_ACK		10
#define	LINUX_NETLINK_EXT_ACK		11
#define	LINUX_NETLINK_GET_STRICT_CHK	12

#define	LINUX_NLM_F_REQUEST		0x0001
#define	LINUX_NLM_F_MULTI		0x0002
#define	LINUX_NLM_F_ACK			0x0004
#define	LINUX_NLM_F_DUMP_FILTERED	0x0020
#define	LINUX_NLM_F_DUMP		0x0300
#define	LINUX_NLM_F_CAPPED		0x0100	/* in an error message */

#define	LINUX_NLMSG_ERROR		2
#define	LINUX_NLMSG_DONE		3
#define	LINUX_NLMSG_MIN_TYPE		16

#define	LINUX_NLA_TYPE_MASK		0x3fff

struct linux_nlmsghdr {
	uint32_t	nlmsg_len;
	uint16_t	nlmsg_type;
	uint16_t	nlmsg_flags;
	uint32_t	nlmsg_seq;
	uint32_t	nlmsg_pid;
};

struct linux_nlattr {
	uint16_t	nla_len;
	uint16_t	nla_type;
};

#define	LINUX_NL_ALIGN(x)	roundup2((x), 4)
#define	LINUX_NL_HDRLEN		sizeof(struct linux_nlmsghdr)
#define	LINUX_NLA_HDRLEN	sizeof(struct linux_nlattr)

/*
 * A netlink address as the socket layer has it: struct sockaddr_nl with
 * its 16-bit family split into our length and family.
 */
struct linux_sockaddr_lnl {
	uint8_t		nl_len;
	uint8_t		nl_family;
	uint16_t	nl_pad;
	uint32_t	nl_pid;
	uint32_t	nl_groups;
};

/*
 * The family number of these sockets in the kernel.  No domain is
 * registered for it, so socket(2) does not know it; only the Linux
 * emulation makes such sockets.
 */
#define	AF_LINUX_NETLINK	253

/*
 * Replies are built into datagrams of at most LINUX_NL_CHUNK bytes, which
 * fit the page-sized buffer that programs read them with.  Nothing queued
 * is longer than LINUX_NL_MAXDGRAM.
 */
#define	LINUX_NL_CHUNK		3776
#define	LINUX_NL_MSGMAX		1024
#define	LINUX_NL_MAXECHO	8192
#define	LINUX_NL_MAXDGRAM	(LINUX_NL_MAXECHO + 64)

#ifdef _KERNEL

struct nl_writer;

/* One request, being answered. */
struct nl_request {
	struct linux_nlmsghdr	nr_hdr;
	const uint8_t		*nr_data;	/* what follows the header */
	size_t			nr_datalen;
	uint8_t			nr_family;	/* its first byte */
	bool			nr_strict;	/* NETLINK_GET_STRICT_CHK */
	struct lwp		*nr_lwp;
	struct nl_writer	*nr_writer;	/* the reply */
};

/*
 * What a protocol family does for one message type.  nh_get answers with
 * one object; nh_dump with all of them, and the end of the dump is added
 * for it.  Either may be NULL.  Errors are native errno values.
 */
struct nl_handler {
	uint16_t	nh_type;
	int		(*nh_get)(struct nl_request *);
	int		(*nh_dump)(struct nl_request *);
};

struct nl_family {
	int			nf_protocol;
	uint16_t		nf_maxtype;
	const struct nl_handler	*nf_handlers;
	size_t			nf_nhandlers;
};

extern const struct nl_family linux_rtnetlink_family;

/* Writing messages.  A failed writer says so when it is finished. */
void	*linux_nl_msg_begin(struct nl_writer *, uint16_t, size_t);
void	linux_nl_msg_end(struct nl_writer *);
void	*linux_nl_attr(struct nl_writer *, uint16_t, const void *, size_t);
void	linux_nl_attr_u8(struct nl_writer *, uint16_t, uint8_t);
void	linux_nl_attr_u32(struct nl_writer *, uint16_t, uint32_t);
void	linux_nl_attr_str(struct nl_writer *, uint16_t, const char *);
size_t	linux_nl_nest_begin(struct nl_writer *, uint16_t);
void	linux_nl_nest_end(struct nl_writer *, size_t);
void	linux_nl_filtered(struct nl_writer *);

/* The attributes of a request, by type; EINVAL if they are broken. */
int	linux_nl_parse(const struct nl_request *, size_t,
	    const struct linux_nlattr **, size_t);
const void *linux_nla_data(const struct linux_nlattr *);
size_t	linux_nla_len(const struct linux_nlattr *);
uint32_t linux_nla_u32(const struct linux_nlattr *);

/* For the module and the socket system calls. */
struct msghdr;
struct mbuf;
struct socket;

void	linux_netlink_init(void);
int	linux_netlink_fini(void);
int	linux_netlink_socket(struct lwp *, int, int, register_t *);
bool	linux_netlink_so_p(const struct socket *);
bool	linux_netlink_fd_p(int);
int	linux_netlink_setsockopt(struct lwp *, int, int, const void *,
	    unsigned int);
int	linux_netlink_getsockopt(struct lwp *, int, int, void *, int *);
int	linux_netlink_setbuf(struct lwp *, int, int, const void *,
	    unsigned int);
int	linux_netlink_recvmsg_so(struct lwp *, int, struct socket *,
	    struct msghdr *, struct mbuf **, struct mbuf **, register_t *);
int	linux_netlink_recvmsg(struct lwp *, int, struct msghdr *,
	    struct mbuf **, struct mbuf **, register_t *);

#endif /* _KERNEL */

#endif /* !_LINUX_NETLINK_H_ */
