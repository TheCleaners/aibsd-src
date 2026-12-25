/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _NETINET6_NETBOOT6_H_
#define _NETINET6_NETBOOT6_H_

/*
 * Network boot over IPv6: the packets and URLs that configure it.
 *
 * Shared by the boot loaders (libsa), the kernel (a root on NFS) and
 * their tests.  Nothing here sends, receives or allocates: these are
 * functions from bytes to structures and back.  What they read comes
 * from the network and is trusted in nothing: every length is checked
 * against the packet's end, and pointers in the results point into the
 * packet.
 */

#include <sys/types.h>

#include <netinet/in.h>

#define	NB6_LLADDRLEN	6		/* Ethernet */
#define	NB6_ADDRSTRLEN	46		/* as INET6_ADDRSTRLEN */

/* ---- Text: addresses (RFC 4291, 5952) and URLs (RFC 3986, 5970) ---- */

bool	nb6_addr_parse(const char *, size_t, struct in6_addr *);
size_t	nb6_addr_format(char *, size_t, const struct in6_addr *);

enum nb6_scheme { NB6_TFTP = 1, NB6_NFS, NB6_HTTP };

#define	NB6_PATHLEN	128		/* with the terminating NUL */

struct nb6_url {
	enum nb6_scheme	nu_scheme;
	struct in6_addr	nu_host;	/* literals only: no names */
	uint16_t	nu_port;	/* host order, 0 when not given */
	char		nu_path[NB6_PATHLEN]; /* decoded */
};

bool	nb6_url_parse(const char *, size_t, struct nb6_url *);

/* ---- Neighbour discovery (RFC 4861) ---- */

#define	NB6_RA_NPREFIX	4

struct nb6_prefix {
	struct in6_addr	np_prefix;
	uint8_t		np_len;
	bool		np_onlink;
	bool		np_auto;
	uint32_t	np_vltime;	/* seconds, ~0 for ever */
	uint32_t	np_pltime;
};

struct nb6_ra {
	bool		ra_managed;	/* addresses by DHCPv6 */
	bool		ra_other;	/* other things by DHCPv6 */
	uint16_t	ra_lifetime;	/* as default router, seconds */
	uint32_t	ra_mtu;		/* 0 when not given */
	bool		ra_haslladdr;
	uint8_t		ra_lladdr[NB6_LLADDRLEN];
	u_int		ra_nprefix;
	struct nb6_prefix ra_prefix[NB6_RA_NPREFIX];
};

struct nb6_nd {
	uint8_t		nd_type;	/* ND_NEIGHBOR_{SOLICIT,ADVERT} */
	uint8_t		nd_flags;	/* of an advertisement, NB6_NA_* */
	struct in6_addr	nd_target;
	bool		nd_haslladdr;	/* source or target address option */
	uint8_t		nd_lladdr[NB6_LLADDRLEN];
};

#define	NB6_NA_ROUTER		0x80
#define	NB6_NA_SOLICITED	0x40
#define	NB6_NA_OVERRIDE		0x20

#define	NB6_ND_MAXLEN	32		/* what the nb6_*_build() here need */

bool	nb6_ra_parse(const void *, size_t, struct nb6_ra *);
bool	nb6_nd_parse(const void *, size_t, struct nb6_nd *);
size_t	nb6_rs_build(void *, size_t, const uint8_t *);
size_t	nb6_ns_build(void *, size_t, const struct in6_addr *, const uint8_t *);
size_t	nb6_na_build(void *, size_t, const struct in6_addr *, const uint8_t *,
	    uint8_t);

void	nb6_linklocal(const uint8_t *, struct in6_addr *);
void	nb6_solicited_node(const struct in6_addr *, struct in6_addr *);
bool	nb6_prefix_match(const struct in6_addr *, const struct in6_addr *,
	    u_int);
bool	nb6_unicast(const struct in6_addr *);
uint16_t nb6_cksum(const struct in6_addr *, const struct in6_addr *, uint8_t,
	    const void *, size_t);

/* ---- DHCPv6 (RFC 8415) with the boot options (RFC 5970) ---- */

#define	NB6_DHCP_CLIENT_PORT	546
#define	NB6_DHCP_SERVER_PORT	547

#define	NB6_DHCP_SOLICIT	1
#define	NB6_DHCP_ADVERTISE	2
#define	NB6_DHCP_REQUEST	3
#define	NB6_DHCP_REPLY		7
#define	NB6_DHCP_INFOREQ	11

#define	NB6_DUIDLEN	130		/* longest: type and 128 octets */

struct nb6_dhcp {
	uint8_t		dh_type;
	uint32_t	dh_xid;		/* 24 bits */
	uint16_t	dh_status;	/* 0: success */
	const uint8_t	*dh_clientid;
	size_t		dh_clientidlen;
	const uint8_t	*dh_serverid;
	size_t		dh_serveridlen;
	uint8_t		dh_preference;
	bool		dh_hasaddr;	/* a usable address: */
	struct in6_addr	dh_addr;
	uint32_t	dh_iaid;
	uint32_t	dh_vltime;
	uint32_t	dh_pltime;
	const uint8_t	*dh_url;	/* boot file URL, not terminated */
	size_t		dh_urllen;
	const uint8_t	*dh_param;	/* boot file parameters, encoded */
	size_t		dh_paramlen;
};

struct nb6_dhcp_req {
	uint8_t		dr_type;
	uint32_t	dr_xid;
	uint16_t	dr_elapsed;	/* 1/100 s */
	const uint8_t	*dr_clientid;
	size_t		dr_clientidlen;
	const uint8_t	*dr_serverid;	/* REQUEST */
	size_t		dr_serveridlen;
	uint32_t	dr_iaid;	/* SOLICIT, REQUEST */
	const struct in6_addr *dr_addr;	/* wanted, or NULL */
	const char	*dr_userclass;
};

#define	NB6_DHCP_MAXLEN	512		/* of a request */

bool	nb6_dhcp_parse(const void *, size_t, struct nb6_dhcp *);
size_t	nb6_dhcp_build(void *, size_t, const struct nb6_dhcp_req *);
size_t	nb6_duid_ll(uint8_t *, size_t, const uint8_t *);
bool	nb6_dhcp_root(const struct nb6_dhcp *, struct nb6_url *);
bool	nb6_dhcp_bootfile(const struct nb6_dhcp *, struct nb6_url *);

/* ---- rpcbind over IPv6 (RFC 1833) ---- */

#define	NB6_RPCB_PROG		100000
#define	NB6_RPCB_VERS		3
#define	NB6_RPCB_GETADDR	3
#define	NB6_RPCB_PORT		111
#define	NB6_RPCB_MAXLEN		32	/* of the arguments */

size_t	nb6_rpcb_args(void *, size_t, uint32_t, uint32_t, bool);
bool	nb6_rpcb_port(const void *, size_t, uint16_t *);

/* ---- What the loader tells the kernel ---- */

/*
 * All numbers are in network byte order, so that a loader may start a
 * kernel of the other byte order.  The record grows at the end only;
 * nbi_size tells how much of it the loader knew.
 */
struct nb6_info {
	uint32_t	nbi_magic;
#define	NB6_INFO_MAGIC	0x4e423601	/* "NB6", 1 */
	uint32_t	nbi_size;
	uint32_t	nbi_flags;
#define	NB6_INFO_ADDR	0x01U		/* nbi_addr and its lifetimes */
#define	NB6_INFO_DHCP	0x02U		/* nbi_addr is from DHCPv6 */
#define	NB6_INFO_PREFIX	0x04U		/* nbi_prefix is on the link */
#define	NB6_INFO_ROUTER	0x08U		/* nbi_router: default router */
#define	NB6_INFO_ROOT	0x10U		/* nbi_server, nbi_port, nbi_path */
	uint32_t	nbi_vltime;
	uint32_t	nbi_pltime;
	uint32_t	nbi_mtu;		/* 0: the interface's own */
	uint32_t	nbi_iaid;
	struct in6_addr	nbi_addr;
	struct in6_addr	nbi_prefix;
	struct in6_addr	nbi_router;	/* link-local */
	struct in6_addr	nbi_server;	/* of the root */
	uint16_t	nbi_port;	/* NFS, 0: ask rpcbind */
	uint8_t		nbi_plen;
	uint8_t		nbi_duidlen;	/* 0: none used */
	uint8_t		nbi_duid[NB6_DUIDLEN];
	uint8_t		nbi_pad[2];
	char		nbi_path[NB6_PATHLEN];
};

void	nb6_info_init(struct nb6_info *);
bool	nb6_info_load(struct nb6_info *, const void *, size_t);
void	nb6_info_dhcp(struct nb6_info *, const struct nb6_dhcp *);
void	nb6_info_ra(struct nb6_info *, const struct nb6_ra *,
	    const struct in6_addr *);
bool	nb6_info_auto(struct nb6_info *, const struct nb6_ra *,
	    const uint8_t *, const struct in6_addr *);
void	nb6_info_root(struct nb6_info *, const struct nb6_url *);

#endif /* !_NETINET6_NETBOOT6_H_ */
