/*	$NetBSD: bth5.h,v 1.2 2017/09/03 23:11:19 nat Exp $	*/
/*
 * Copyright (c) 2017 Nathanial Sloss <nathanialsloss@yahoo.com.au>
 * All rights reserved.
 *
 * Copyright (c) 2007 KIYOHARA Takashi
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _DEV_BLUETOOTH_BTH5_H_
#define _DEV_BLUETOOTH_BTH5_H_

/*
 * BT UART H5 (3-wire) serial protocol definitions.
 */

/* BTH5 packet header */
typedef struct {
	uint8_t flags;
#if BYTE_ORDER == BIG_ENDIAN
	uint8_t plen1 :4;		/* Payload Length (bits 0-3) */
	uint8_t ident :4;		/* Protocol Identifier */
#else
	uint8_t ident :4;		/* Protocol Identifier */
	uint8_t plen1 :4;		/* Payload Length (bits 0-3) */
#endif
	uint8_t plen2;			/* Payload Length (bits 4-11) */
	uint8_t csum;			/* Checksum */
	u_char payload[0];
} __packed bth5_hdr_t;

#define BTH5_FLAGS_SEQ_SHIFT	0
#define BTH5_FLAGS_SEQ_MASK	0x07
#define BTH5_FLAGS_SEQ(n) \
	(((n) & BTH5_FLAGS_SEQ_MASK) >> BTH5_FLAGS_SEQ_SHIFT)
#define BTH5_FLAGS_ACK_SHIFT	3
#define BTH5_FLAGS_ACK_MASK	0x38
#define BTH5_FLAGS_ACK(n) \
	(((n) & BTH5_FLAGS_ACK_MASK) >> BTH5_FLAGS_ACK_SHIFT)
#define BTH5_FLAGS_CRC_PRESENT	0x40
#define BTH5_FLAGS_PROTOCOL_TYPE 0x80
#define BTH5_FLAGS_PROTOCOL_REL	0x80

#define BTH5_CONFIG_ACK_MASK	0x07
#define BTH5_CONFIG_FLOW_MASK	(1 << 3)	/* out-of-frame XON/XOFF */
#define BTH5_CONFIG_DIC_MASK	(1 << 4)	/* CRC on every packet */

#define BTH5_SET_PLEN(hdrp, n)				\
	do {						\
		(hdrp)->plen1 = ((n) & 0x00f);		\
		(hdrp)->plen2 = ((n) >> 4);		\
	} while (0)
#define BTH5_GET_PLEN(hdrp)	((hdrp)->plen1 | ((hdrp)->plen2 << 4))

#define BTH5_GET_CSUM(hdrp)						\
	(0xff - (uint8_t)((hdrp)->flags + ((hdrp)->plen1 << 4) +	\
	(hdrp)->ident + (hdrp)->plen2))
#define BTH5_SET_CSUM(hdrp)	((hdrp)->csum = BTH5_GET_CSUM(hdrp))


#define BTH5_IDENT_ACKPKT	0	/* Used by MUX Layer */

/* definitions of SLIP Layer */
#define BTH5_SLIP_PKTSTART	0xc0
#define BTH5_SLIP_PKTEND	BTH5_SLIP_PKTSTART
#define BTH5_SLIP_XON		0x11
#define BTH5_SLIP_XOFF		0x13
#define BTH5_SLIP_ESCAPE	0xdb
#define BTH5_SLIP_ESCAPE_PKTEND	0xdc
#define BTH5_SLIP_ESCAPE_ESCAPE	0xdd
#define BTH5_SLIP_ESCAPE_XON	0xde
#define BTH5_SLIP_ESCAPE_XOFF	0xdf

/* header, longest payload, CRC */
#define BTH5_FRAME_MAX		(4 + 0xfff + 2)


/* definitions of Sequencing Layer */
#define BTH5_SEQ_TX_TIMEOUT	(hz / 4)	/* 250 msec */
#define BTH5_SEQ_TX_WINSIZE	7
#define BTH5_SEQ_TX_RETRY_LIMIT	20


/*
 *   Channel Allocation
 */
#define BTH5_CHANNEL_HCI_CMD	1	/* HCI Command and Event */
#define BTH5_CHANNEL_HCI_EVT	4	/* HCI Command and Event */
#define BTH5_CHANNEL_HCI_ACL	2	/* HCI ACL data */
#define BTH5_CHANNEL_HCI_SCO	3	/* HCI SCO data */
#define BTH5_CHANNEL_LE		15	/* Link Establishment */


/*
 *   Link Establishment Protocol
 */
typedef enum {
	le_state_shy,
	le_state_curious,
	le_state_garrulous
} bth5_le_state_t;

#define BTH5_LE_SYNC		{ 0x01, 0x7e };
#define BTH5_LE_SYNCRESP	{ 0x02, 0x7d };
/*
 * Our configuration: a window of 7, and out-of-frame flow control and
 * CRCs, which a three-wire link has no other way to get; the peer's
 * response says which it takes.
 */
#define BTH5_LE_CONF		{ 0x03, 0xfc, 0x1f };
#define BTH5_LE_CONFRESP	{ 0x04, 0x7b, 0x07 };
/*
 * Low power: a peer going to sleep says SLEEP; a sender wakes a
 * sleeping peer with WAKEUP until it answers WOKEN.
 */
#define BTH5_LE_WAKEUP		{ 0x05, 0xfa };
#define BTH5_LE_WOKEN		{ 0x06, 0xf9 };
#define BTH5_LE_SLEEP		{ 0x07, 0x78 };
#define BTH5_WAKE_FIRST		mstohz(10)	/* then doubling */
#define BTH5_WAKE_MAX		mstohz(320)

/*
 * With out-of-frame flow control a pause stops only bytes not yet
 * given to the UART; keep that little, a FIFO's worth or two.
 */
#define BTH5_OOF_OUTQ		64

#define BTH5_LE_TSHY_TIMEOUT	hz	/* XXXX: 1sec ? */
#define BTH5_LE_TCONF_TIMEOUT	hz	/* XXXX: 1sec ? */
#define BTH5_LE_ROUNDS		10	/* unanswered, then dead */

/*
 * Flight recorder: the last BTH5_REC_N packets and link events, read as
 * hw.bthfiveN.rec (a struct bth5_recbuf).  It freezes when the
 * controller is declared dead, so that what led up to it stays, and the
 * next unit offers it as hw.bthfiveN.rec_prev; writing 0 to
 * hw.bthfiveN.rec_frozen clears and restarts a unit's own recording.
 */
#define BTH5_REC_N		4096

#define BTH5_REC_TX		1	/* packet handed to SLIP */
#define BTH5_REC_RX		2	/* packet passed integrity checks */
#define BTH5_REC_RXBAD		3	/* arg: BTH5_REC_BAD_* */
#define BTH5_REC_RXOOS		4	/* out of sequence; arg: expected */
#define BTH5_REC_SLIPBAD	5	/* SLIP discard; arg: the byte */
#define BTH5_REC_XOFF		6
#define BTH5_REC_XON		7
#define BTH5_REC_XOFFEND	8	/* pause ended without XON */
#define BTH5_REC_RETX		9	/* len: packets; arg: retries so far */
#define BTH5_REC_RETRYLIMIT	10
#define BTH5_REC_LE		11	/* arg: new link-establishment state */
#define BTH5_REC_DEAD		12	/* host declared the controller dead */
#define BTH5_REC_PEERSLEEP	13	/* peer said SLEEP */
#define BTH5_REC_PEERAWAKE	14	/* peer woke (WOKEN or any traffic) */
#define BTH5_REC_TXDROP		15	/* reliable packet dropped; arg: why */
#define BTH5_REC_REQUEUE	16	/* len: commands, arg: ACL packets */
#define BTH5_REC_DISABLE	17	/* unit disabled, queues drained */
#define BTH5_REC_COUNTERS	18	/* data: rx_bad, rx_oos, tx_timeouts, xoff */

#define BTH5_REC_BAD_SHORT	1
#define BTH5_REC_BAD_PLEN	2
#define BTH5_REC_BAD_CSUM	3
#define BTH5_REC_BAD_CRC	4

struct bth5_rec {
	uint32_t	r_us;		/* uptime, microseconds */
	uint8_t		r_ev;		/* BTH5_REC_* */
	uint8_t		r_flags;	/* packet header flags byte */
	uint8_t		r_ident;	/* packet protocol identifier */
	uint8_t		r_pad;
	uint16_t	r_len;		/* payload length */
	uint16_t	r_arg;
	uint8_t		r_data[8];	/* first payload bytes */
};

struct bth5_recbuf {
	uint32_t	rb_head;	/* records written; next is head % N */
	uint32_t	rb_frozen;
	struct bth5_rec	rb_ent[BTH5_REC_N];
};

#endif	/* !_DEV_BLUETOOTH_BTH5_H_ */
