/*	$NetBSD: if_urevar.h,v 1.5 2019/08/09 06:46:35 mrg Exp $	*/

/*	$OpenBSD: if_urereg.h,v 1.16 2026/11/06 09:12:07 kirill Exp $	*/
/*-
 * Copyright (c) 2015-2016 Kevin Lo <kevlo@FreeBSD.org>
 * All rights reserved.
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
 *
 * $FreeBSD$
 */

struct ure_intrpkt {
	uint8_t	ure_tsr;
	uint8_t	ure_rsr;
	uint8_t	ure_gep_msr;
	uint8_t	ure_waksr;
	uint8_t	ure_txok_cnt;
	uint8_t	ure_rxlost_cnt;
	uint8_t	ure_crcerr_cnt;
	uint8_t	ure_col_cnt;
} __packed;

struct ure_rxpkt {
	uint32_t ure_pktlen;
#define	URE_RXPKT_LEN_MASK	0x7fff
	uint32_t ure_csum;
#define URE_RXPKT_IPV4_CS	__BIT(19)
#define URE_RXPKT_IPV6_CS	__BIT(20)
#define URE_RXPKT_TCP_CS	__BIT(22)
#define URE_RXPKT_UDP_CS	__BIT(23)
	uint32_t ure_misc;
#define URE_RXPKT_RX_VLAN_TAG	__BIT(16)
#define URE_RXPKT_TCP_F		__BIT(21)
#define URE_RXPKT_UDP_F		__BIT(22)
#define URE_RXPKT_IP_F		__BIT(23)
	uint32_t ure_rsvd2;
	uint32_t ure_rsvd3;
	uint32_t ure_rsvd4;
} __packed;

struct ure_txpkt {
	uint32_t ure_pktlen;
#define	URE_TXPKT_TX_FS		__BIT(31)
#define	URE_TXPKT_TX_LS		__BIT(30)
#define	URE_TXPKT_LEN_MASK	0xffff
	uint32_t ure_csum;
#define URE_L4_OFFSET_MAX	0x7ff
#define URE_L4_OFFSET_SHIFT	17
#define URE_TXPKT_IPV6_CS	__BIT(28)
#define URE_TXPKT_IPV4_CS	__BIT(29)
#define URE_TXPKT_TCP_CS	__BIT(30)
#define URE_TXPKT_UDP_CS	__BIT(31)
} __packed;

#ifndef URE_TX_LIST_CNT
#define URE_TX_LIST_CNT		4
#endif
#ifndef URE_RX_LIST_CNT
#define URE_RX_LIST_CNT		4
#endif

/* ure_softc::sc_flags */
#define	URE_FLAG_PHY_RESET	0x0002
#define	URE_FLAG_8152		0x0010	/* RTL8152 */
#define	URE_FLAG_8153B		0x0020	/* RTL8153B */
#define	URE_FLAG_8156		0x0040	/* RTL8156 */
#define	URE_FLAG_8156B		0x0080	/* RTL8156B, RTL8153D */
#define	URE_FLAG_8157		0x0100	/* RTL8157, not supported yet */
#define	URE_FLAG_8159		0x0200	/* RTL8159, not supported yet */
#define	URE_FLAG_CHIP_MASK	0x03f0

/* ure_softc::sc_chip */
#define	URE_CHIP_VER_4C00	0x01
#define	URE_CHIP_VER_4C10	0x02
#define	URE_CHIP_VER_5C00	0x04
#define	URE_CHIP_VER_5C10	0x08
#define	URE_CHIP_VER_5C20	0x10
#define	URE_CHIP_VER_5C30	0x20
#define	URE_CHIP_VER_6010	0x40
#define	URE_CHIP_VER_7420	0x80

/*
 * The 2.5 Gb/s chips (RTL8156, RTL8156B, RTL8153D) have no PHY that
 * mii(4) knows; the driver reads their link state from the MAC and
 * keeps its own media list.
 */
#define	URE_NOMII(sc)	\
	((sc)->sc_flags & (URE_FLAG_8156 | URE_FLAG_8156B))

struct ure_softc {
	struct usbnet		sc_un;		/* first: usbnet's softc */
	unsigned		sc_flags;
	unsigned		sc_chip;
	unsigned		sc_rxbufsz;
	unsigned		sc_txbufsz;
	kmutex_t		sc_medialock;	/* URE_NOMII media */
	struct ifmedia		sc_ifmedia;	/* URE_NOMII media */
	bool			sc_link;	/* URE_NOMII link */

	/*
	 * Control requests (ure_ctl): how many have failed, and that
	 * one went unanswered or failed for good, since when none is
	 * sent (until the device's reset); the tick has asked for that
	 * reset.
	 */
	volatile unsigned	sc_ctlerrs;
	volatile bool		sc_ctlfail;
	bool			sc_ctlfail_told;

	/*
	 * Power saving, applied at each init (hw.ureN.*): U1/U2 link
	 * power management on SuperSpeed, ALDPS, and EEE (-1: as the
	 * chip comes up).
	 */
	int			sc_pm_lpm;
	int			sc_pm_aldps;
	int			sc_pm_eee;
	struct sysctllog	*sc_sysctllog;
};
