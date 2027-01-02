/*
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LINUX_PACKET_H_
#define _LINUX_PACKET_H_

/* Linux's packet sockets: the ABI, and what the emulation calls. */

#include <sys/types.h>
#include <sys/socket.h>

/*
 * The domain of these sockets.  It is not a NetBSD one: nothing is
 * registered for it, so socket(2) does not know it; only the Linux
 * emulation makes such sockets.
 */
#define	AF_LINUX_PACKET		252

#define	LINUX_SOL_PACKET	263

/* Socket options of LINUX_SOL_PACKET. */
#define	LINUX_PACKET_ADD_MEMBERSHIP	1
#define	LINUX_PACKET_DROP_MEMBERSHIP	2
#define	LINUX_PACKET_RX_RING		5
#define	LINUX_PACKET_STATISTICS		6
#define	LINUX_PACKET_AUXDATA		8
#define	LINUX_PACKET_ORIGDEV		9
#define	LINUX_PACKET_VERSION		10
#define	LINUX_PACKET_HDRLEN		11
#define	LINUX_PACKET_RESERVE		12
#define	LINUX_PACKET_IGNORE_OUTGOING	23

#define	LINUX_PACKET_MR_MULTICAST	0
#define	LINUX_PACKET_MR_PROMISC		1
#define	LINUX_PACKET_MR_ALLMULTI	2
#define	LINUX_PACKET_MR_UNICAST		3

/* sll_pkttype */
#define	LINUX_PACKET_HOST		0
#define	LINUX_PACKET_BROADCAST		1
#define	LINUX_PACKET_MULTICAST		2
#define	LINUX_PACKET_OTHERHOST		3
#define	LINUX_PACKET_OUTGOING		4

/* sll_protocol, in network order on the wire */
#define	LINUX_ETH_P_802_3		0x0001
#define	LINUX_ETH_P_ALL			0x0003
#define	LINUX_ETH_P_802_2		0x0004

/* Socket options of SOL_SOCKET that linux_socket.h does not name. */
#define	LINUX_SO_LOCK_FILTER		44
#define	LINUX_SO_TIMESTAMP_NEW		63
#define	LINUX_SO_TIMESTAMPNS_NEW	64

/* Offsets past this in a filter load what is not in the packet. */
#define	LINUX_SKF_AD_OFF		((uint32_t)-0x1000)
#define	LINUX_SKF_AD_PROTOCOL		0
#define	LINUX_SKF_AD_PKTTYPE		4
#define	LINUX_SKF_AD_IFINDEX		8
#define	LINUX_SKF_AD_ALU_XOR_X		40

/* struct sockaddr_ll; in the kernel the family is sa_len and sa_family. */
struct linux_sockaddr_ll {
	uint16_t	sll_family;
	uint16_t	sll_protocol;
	int32_t		sll_ifindex;
	uint16_t	sll_hatype;
	uint8_t		sll_pkttype;
	uint8_t		sll_halen;
	uint8_t		sll_addr[8];
};
__CTASSERT(sizeof(struct linux_sockaddr_ll) == 20);

struct linux_packet_mreq {
	int32_t		mr_ifindex;
	uint16_t	mr_type;
	uint16_t	mr_alen;
	uint8_t		mr_address[8];
};
__CTASSERT(sizeof(struct linux_packet_mreq) == 16);

struct linux_tpacket_req {
	uint32_t	tp_block_size;
	uint32_t	tp_block_nr;
	uint32_t	tp_frame_size;
	uint32_t	tp_frame_nr;
};

struct linux_tpacket_req3 {
	struct linux_tpacket_req tp_req;
	uint32_t	tp_retire_blk_tov;	/* milliseconds */
	uint32_t	tp_sizeof_priv;
	uint32_t	tp_feature_req_word;
};
__CTASSERT(sizeof(struct linux_tpacket_req3) == 28);

struct linux_tpacket_stats {
	uint32_t	tp_packets;
	uint32_t	tp_drops;
	uint32_t	tp_freeze_q_cnt;	/* TPACKET_V3 only */
};

#define	LINUX_TPACKET_V1		0
#define	LINUX_TPACKET_V2		1
#define	LINUX_TPACKET_V3		2
#define	LINUX_TPACKET_ALIGNMENT		16
#define	LINUX_TPACKET_ALIGN(x)		roundup2((x), LINUX_TPACKET_ALIGNMENT)

#define	LINUX_TP_STATUS_KERNEL		0x00
#define	LINUX_TP_STATUS_USER		0x01
#define	LINUX_TP_STATUS_LOSING		0x04
#define	LINUX_TP_STATUS_CSUMNOTREADY	0x08
#define	LINUX_TP_STATUS_BLK_TMO		0x20

/*
 * tp_status of the first version is an unsigned long.  With a 64-bit kernel
 * the ring has that layout also for 32-bit programs.
 */
struct linux_tpacket_hdr {
	unsigned long	tp_status;
	uint32_t	tp_len;
	uint32_t	tp_snaplen;
	uint16_t	tp_mac;
	uint16_t	tp_net;
	uint32_t	tp_sec;
	uint32_t	tp_usec;
#ifdef _LP64
	uint32_t	tp_pad;
#endif
};
#ifdef _LP64
__CTASSERT(sizeof(struct linux_tpacket_hdr) == 32);
#else
__CTASSERT(sizeof(struct linux_tpacket_hdr) == 24);
#endif

struct linux_tpacket2_hdr {
	uint32_t	tp_status;
	uint32_t	tp_len;
	uint32_t	tp_snaplen;
	uint16_t	tp_mac;
	uint16_t	tp_net;
	uint32_t	tp_sec;
	uint32_t	tp_nsec;
	uint16_t	tp_vlan_tci;
	uint16_t	tp_vlan_tpid;
	uint8_t		tp_padding[4];
};
__CTASSERT(sizeof(struct linux_tpacket2_hdr) == 32);

struct linux_tpacket3_hdr {
	uint32_t	tp_next_offset;
	uint32_t	tp_sec;
	uint32_t	tp_nsec;
	uint32_t	tp_snaplen;
	uint32_t	tp_len;
	uint32_t	tp_status;
	uint16_t	tp_mac;
	uint16_t	tp_net;
	uint32_t	tp_rxhash;
	uint32_t	tp_vlan_tci;
	uint16_t	tp_vlan_tpid;
	uint16_t	tp_vlan_padding;
	uint8_t		tp_padding[8];
};
__CTASSERT(sizeof(struct linux_tpacket3_hdr) == 48);

/* The head of a TPACKET_V3 block. */
struct linux_tpacket_block_desc {
	uint32_t	version;
	uint32_t	offset_to_priv;
	uint32_t	block_status;
	uint32_t	num_pkts;
	uint32_t	offset_to_first_pkt;
	uint32_t	blk_len;
	uint64_t	seq_num;
	uint32_t	ts_first_sec;
	uint32_t	ts_first_nsec;
	uint32_t	ts_last_sec;
	uint32_t	ts_last_nsec;
};
__CTASSERT(sizeof(struct linux_tpacket_block_desc) == 48);

/* The data of the LINUX_PACKET_AUXDATA control message. */
struct linux_tpacket_auxdata {
	uint32_t	tp_status;
	uint32_t	tp_len;
	uint32_t	tp_snaplen;
	uint16_t	tp_mac;
	uint16_t	tp_net;
	uint16_t	tp_vlan_tci;
	uint16_t	tp_vlan_tpid;
};
__CTASSERT(sizeof(struct linux_tpacket_auxdata) == 20);

/*
 * Control messages that a packet socket passes to the code that receives
 * for a Linux program, with level LINUX_SOL_PACKET; none is a NetBSD one.
 * Their data is already as Linux has it.
 */
#define	LINUX_PK_CMSG_LEN	0	/* uint32_t, not passed on */
#define	LINUX_PK_CMSG_AUXDATA	LINUX_PACKET_AUXDATA
#define	LINUX_PK_CMSG_TSNS	LINUX_SO_TIMESTAMPNS	/* s64, s64 */
#define	LINUX_PK_CMSG_TS_NEW	LINUX_SO_TIMESTAMP_NEW		/* s64, s64 */
#define	LINUX_PK_CMSG_TSNS_NEW	LINUX_SO_TIMESTAMPNS_NEW	/* s64, s64 */

#ifdef _KERNEL
struct lwp;
struct mbuf;
struct msghdr;
struct socket;

int	linux_packet_init(void);
int	linux_packet_fini(void);
int	linux_packet_socket(struct lwp *, int, int, register_t *);
bool	linux_packet_so_p(const struct socket *);
bool	linux_packet_fd_p(int);
int	linux_packet_setsockopt(struct lwp *, int, int, int, const void *,
	    int);
int	linux_packet_getsockopt(struct lwp *, int, int, int, void *, int *);
int	linux_packet_recvmsg_so(struct lwp *, int, struct socket *,
	    struct msghdr *, struct mbuf **, struct mbuf **, register_t *);
#endif /* _KERNEL */

#endif /* !_LINUX_PACKET_H_ */
