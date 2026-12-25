/*	$NetBSD: net.c,v 1.36 2019/03/31 20:08:45 christos Exp $	*/

/*
 * Copyright (c) 1992 Regents of the University of California.
 * All rights reserved.
 *
 * This software was developed by the Computer Systems Engineering group
 * at Lawrence Berkeley Laboratory under DARPA contract BG 91-66 and
 * contributed to Berkeley.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the University of
 *	California, Lawrence Berkeley Laboratory and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * @(#) Header: net.c,v 1.9 93/08/06 19:32:15 leres Exp  (LBL)
 */

#include <sys/param.h>
#include <sys/socket.h>

#ifdef _STANDALONE
#include <lib/libkern/libkern.h>
#else
#include <string.h>
#endif

#include <net/if.h>
#include <net/if_ether.h>

#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>

#ifdef _STANDALONE
#include "stand.h"
#define delay()
#else
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#define panic printf
#define delay() usleep(100000)
#endif

#include "net.h"

int
netaddr_equal(const struct netaddr *a, const struct netaddr *b)
{

	if (NA_IS6(a) || NA_IS6(b))
		return NA_IS6(a) && NA_IS6(b) &&
		    memcmp(&a->na_in6, &b->na_in6, sizeof(a->na_in6)) == 0;
	return a->na_in.s_addr == b->na_in.s_addr;
}

/*
 * Send a packet and wait for a reply, with exponential backoff.
 *
 * The send routine must return the actual number of bytes written,
 * or -1 on error.
 *
 * The receive routine can indicate success by returning the number of
 * bytes read; it can return 0 to indicate EOF; it can return -1 with a
 * non-zero errno to indicate failure; finally, it can return -1 with a
 * zero errno to indicate it isn't done yet.
 */
#ifdef LIBSA_NET_MSEC
#define NET_TIME()	getmsecs()
#define NET_MINTMO	100			/* ms, before any round trip */
#define NET_RTOMIN	20			/* ms */
#define NET_MAXTMO	(MAXTMO * 1000)		/* ms */

/*
 * The time to wait for a reply before sending again, from the round trips
 * seen so far on this descriptor, as TCP does it (RFC 6298): the smoothed
 * round trip plus four times its mean deviation.
 */
static saseconds_t
net_rto(struct iodesc *d)
{
	saseconds_t rto;

	if (d->rtt_srtt == 0)
		return NET_MINTMO;
	rto = (d->rtt_srtt >> 3) + d->rtt_var;
	if (rto < NET_RTOMIN)
		rto = NET_RTOMIN;
	if (rto > NET_MAXTMO / 2)
		rto = NET_MAXTMO / 2;
	return rto;
}

static void
net_rtt_sample(struct iodesc *d, saseconds_t rtt)
{
	int delta;

	if (d->rtt_srtt == 0) {
		d->rtt_srtt = rtt << 3;
		d->rtt_var = rtt << 1;
		return;
	}
	delta = (int)rtt - (int)(d->rtt_srtt >> 3);
	d->rtt_srtt += delta;		/* srtt += delta / 8 */
	if (delta < 0)
		delta = -delta;
	d->rtt_var += delta - (d->rtt_var >> 2);	/* var += (|d| - var) / 4 */
}
#else
#define NET_TIME()	getsecs()
#define NET_MINTMO	MINTMO
#define NET_MAXTMO	MAXTMO
#define net_rto(d)	NET_MINTMO
#define net_rtt_sample(d, rtt)	((void)(rtt))
#endif

static saseconds_t net_maxtmo = NET_MAXTMO;

/*
 * Give up earlier than usual: sendrecv() stops once the wait before the
 * next resend, which doubles each time, would be msec or longer; so it
 * takes about msec in all.  0 is the usual limit again.  For questions
 * that may well have no answer.
 */
void
net_settimeout(u_int msec)
{

	if (msec == 0)
		net_maxtmo = NET_MAXTMO;
	else
#ifdef LIBSA_NET_MSEC
		net_maxtmo = msec;
#else
		net_maxtmo = MAX((msec + 999) / 1000, NET_MINTMO * 2);
#endif
}

ssize_t
sendrecv(struct iodesc *d,
	ssize_t (*sproc)(struct iodesc *, void *, size_t),
	void *sbuf, size_t ssize,
	ssize_t (*rproc)(struct iodesc *, void *, size_t, saseconds_t),
	void *rbuf, size_t rsize)
{
	ssize_t cc;
	satime_t t, tlast, tsent;
	saseconds_t tmo, tleft;
	/* sproc may set another limit, for questions of its own */
	const saseconds_t maxtmo = net_maxtmo;
	int sends;

#ifdef NET_DEBUG
	if (debug)
		printf("%s: called\n", __func__);
#endif

	tmo = net_rto(d);
	if (tmo >= maxtmo)
		tmo = maxtmo / 2;
	tlast = 0;
	tleft = 0;
	sends = 0;
	t = tsent = NET_TIME();
	for (;;) {
		if (tleft <= 0) {
			if (tmo >= maxtmo) {
				errno = ETIMEDOUT;
				return -1;
			}
			cc = (*sproc)(d, sbuf, ssize);
			if (sends++ > 0)
				d->resends++;

			tleft = tmo;
			tmo <<= 1;
			if (tmo > maxtmo)
				tmo = maxtmo;

			if (cc == -1) {
				/* Error on transmit; wait before retrying */
				while ((NET_TIME() - t) < tmo)
					delay();
				tleft = 0;
				continue;
			}
			if ((size_t)cc < ssize)
				panic("%s: short write! (%zd < %zu)", __func__,
				    cc, ssize);

			tlast = t;
		}

		/* Try to get a packet and process it. */
		cc = (*rproc)(d, rbuf, rsize, tleft);
		/* Return on data, EOF or real error. */
		if (cc != -1 || errno != 0) {
			/* a round trip, if it was not sent again (Karn) */
			if (cc != -1 && sends == 1)
				net_rtt_sample(d, NET_TIME() - tsent);
			return cc;
		}

		/* Timed out or didn't get the packet we're waiting for */
		t = NET_TIME();
		tleft -= t - tlast;
		tlast = t;
	}
}
