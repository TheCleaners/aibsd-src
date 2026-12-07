/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _MEDIA_CEC_H_
#define _MEDIA_CEC_H_

/*
 * HDMI CEC (Consumer Electronics Control).  Not supported: drivers'
 * CEC support (CONFIG_*_CEC) is off.  The message type is here because
 * drivers keep one in their state regardless.
 */

#include <sys/types.h>

#define	CEC_MAX_MSG_SIZE	16

struct cec_adapter;
struct cec_notifier;

struct cec_msg {
	uint64_t	tx_ts;
	uint64_t	rx_ts;
	uint32_t	len;
	uint32_t	timeout;
	uint32_t	sequence;
	uint32_t	flags;
	uint8_t		msg[CEC_MAX_MSG_SIZE];
	uint8_t		reply;
	uint8_t		rx_status;
	uint8_t		tx_status;
	uint8_t		tx_arb_lost_cnt;
	uint8_t		tx_nack_cnt;
	uint8_t		tx_low_drive_cnt;
	uint8_t		tx_error_cnt;
};

#endif	/* _MEDIA_CEC_H_ */
