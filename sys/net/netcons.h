/*	$NetBSD$	*/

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

#ifndef _NET_NETCONS_H_
#define _NET_NETCONS_H_

/*
 * Network console: console output sent as UDP on the local segment,
 * and authenticated commands (reset, enter ddb, ddb input) received,
 * through a network driver's polled hooks, so that both work when soft
 * interrupts, the network stack or the scheduler do not.  See
 * netcons(4).
 */

#define	NETCONS_PORT		6666	/* UDP port, both directions */
#define	NETCONS_SRCPORT		6665	/* UDP source port of output */
#define	NETCONS_MAXFRAME	1514	/* largest frame passed to a driver */

struct ifnet;

struct netcons_ops {
	/*
	 * Queue one complete Ethernet frame (without CRC) for
	 * transmission.  Called in any context, at any IPL, possibly
	 * with the driver's own locks held by this CPU: never sleep or
	 * spin on a lock; return EBUSY when the driver is busy and
	 * ENETDOWN or ENOBUFS when the frame cannot go now.  When
	 * netcons_forcing() is true (ddb, panic: the other CPUs are
	 * stopped), go ahead without the lock instead of returning EBUSY.
	 * The frame is copied before returning.
	 */
	int	(*nco_send)(void *, const void *, size_t);

	/*
	 * Process the receive and transmit rings, without interrupts:
	 * received frames go to netcons_input as usual, finished
	 * transmissions free their buffers.  Same rules as nco_send.
	 */
	void	(*nco_poll)(void *);
};

void	netcons_register(struct ifnet *, const struct netcons_ops *, void *);
void	netcons_deregister(struct ifnet *);
bool	netcons_forcing(void);

/*
 * The driver offers every received frame (Ethernet header first, in one
 * buffer) to netcons_input before passing it on; true means it was a
 * network console command and is consumed.  It may be called with the
 * driver's locks held: what cannot be done there is left to
 * netcons_intr, which the driver calls at the end of its interrupt
 * handler with no locks held.
 */
bool	netcons_input(struct ifnet *, const void *, size_t);
void	netcons_intr(void);

#endif	/* _NET_NETCONS_H_ */
