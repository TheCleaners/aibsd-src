/*	$NetBSD$	*/

/*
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
 * THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 */

/*
 * Read-ahead for the audio input.
 *
 * The sender runs on a clock: every packet is due when the audio
 * before it has played.  A read that blocks (a slow disk, a network
 * file system) would hold the sender up with it, and once the hold
 * outlasts the sink's buffer the listener hears a gap.  So a thread
 * reads the input into a ring buffer and the sender only copies out
 * of it.
 *
 * The ring starts at about a second of CD audio and doubles each
 * time the sender finds it empty before the end of the input (after
 * the start), so it grows to cover the longest stall the input
 * actually shows.
 *
 * The thread works through the files in order, so the sender sees
 * one continuous stream.  With "follow" set, the end of the last
 * file is not the end: the thread keeps reading from it, as for
 * pad(4).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "readahead.h"

#define RA_INITIAL	(176 * 1024)	/* about 1 s of 44.1 kHz stereo */
#define RA_MAX		(16 * 1024 * 1024)
#define RA_CHUNK	(16 * 1024)	/* bytes per read(2) */
#define RA_FOLLOW_MS	10		/* poll interval in follow mode */

static struct {
	pthread_mutex_t	 mtx;
	pthread_cond_t	 cv;		/* data added, space freed, stop */
	pthread_t	 thread;
	bool		 running;

	uint8_t		*buf;
	size_t		 cap;		/* ring size */
	size_t		 head;		/* next byte to hand out */
	size_t		 len;		/* bytes held */
	bool		 eof;		/* input exhausted */
	bool		 grow;		/* the sender ran dry: grow */
	bool		 primed;	/* the input has kept up once */
	bool		 stop;

	int		 fd;
	char		**next;		/* files still to open */
	int		 nnext;
	bool		 follow;
} ra = {
	.mtx = PTHREAD_MUTEX_INITIALIZER,
	.cv = PTHREAD_COND_INITIALIZER,
	.fd = -1,
};

/*
 * Make the ring twice as big.  Called by the thread with the lock
 * held; the contents move to the front of the new ring.
 */
static void
ra_grow(void)
{
	uint8_t *nbuf;
	size_t ncap, first;

	ncap = ra.cap * 2;
	if (ncap > RA_MAX)
		return;
	nbuf = malloc(ncap);
	if (nbuf == NULL)
		return;
	first = ra.cap - ra.head;
	if (first > ra.len)
		first = ra.len;
	memcpy(nbuf, ra.buf + ra.head, first);
	memcpy(nbuf + first, ra.buf, ra.len - first);
	free(ra.buf);
	ra.buf = nbuf;
	ra.cap = ncap;
	ra.head = 0;
	syslog(LOG_NOTICE, "input stalled: reading %zu KB ahead",
	    ncap / 1024);
}

/*
 * The input ran out: move on to the next file that opens, or report
 * the end.  Returns false at the end of the input.
 */
static bool
ra_next_file(void)
{

	while (ra.nnext > 0) {
		if (ra.fd > STDERR_FILENO)
			close(ra.fd);
		ra.fd = open(ra.next[0], O_RDONLY);
		if (ra.fd == -1)
			syslog(LOG_WARNING, "error opening file %s: %m",
			    ra.next[0]);
		ra.next++;
		ra.nnext--;
		if (ra.fd != -1)
			return true;
	}
	return false;
}

static void *
ra_main(void *arg)
{
	uint8_t chunk[RA_CHUNK];
	size_t want, tail, first;
	ssize_t n;

	for (;;) {
		pthread_mutex_lock(&ra.mtx);
		if (ra.grow) {
			ra.grow = false;
			ra_grow();
		}
		while (ra.len == ra.cap && !ra.stop)
			pthread_cond_wait(&ra.cv, &ra.mtx);
		if (ra.stop) {
			pthread_mutex_unlock(&ra.mtx);
			break;
		}
		want = ra.cap - ra.len;
		pthread_mutex_unlock(&ra.mtx);

		if (want > sizeof(chunk))
			want = sizeof(chunk);
		n = ra.fd == -1 ? 0 : read(ra.fd, chunk, want);
		if (n == -1) {
			if (errno == EINTR)
				continue;
			syslog(LOG_WARNING, "audio input: %m");
			n = 0;
		}
		if (n == 0) {
			if (ra_next_file())
				continue;
			if (ra.follow && ra.fd != -1) {
				const struct timespec ts = {
				    0, RA_FOLLOW_MS * 1000000 };

				nanosleep(&ts, NULL);
				continue;
			}
			pthread_mutex_lock(&ra.mtx);
			ra.eof = true;
			pthread_cond_broadcast(&ra.cv);
			pthread_mutex_unlock(&ra.mtx);
			break;
		}

		pthread_mutex_lock(&ra.mtx);
		tail = (ra.head + ra.len) % ra.cap;
		first = ra.cap - tail;
		if (first > (size_t)n)
			first = (size_t)n;
		memcpy(ra.buf + tail, chunk, first);
		memcpy(ra.buf, chunk + first, (size_t)n - first);
		ra.len += (size_t)n;
		pthread_cond_broadcast(&ra.cv);
		pthread_mutex_unlock(&ra.mtx);
	}

	if (ra.fd > STDERR_FILENO)
		close(ra.fd);
	ra.fd = -1;
	return NULL;
}

/*
 * Start reading: from fd first, then from each of the nnext files.
 */
int
ra_start(int fd, char **next, int nnext, bool follow)
{
	int error;

	if (ra.running)
		return 0;
	ra.buf = malloc(RA_INITIAL);
	if (ra.buf == NULL)
		return ENOMEM;
	ra.cap = RA_INITIAL;
	ra.head = ra.len = 0;
	ra.eof = ra.grow = ra.stop = ra.primed = false;
	ra.fd = fd;
	ra.next = next;
	ra.nnext = nnext;
	ra.follow = follow;

	error = pthread_create(&ra.thread, NULL, ra_main, NULL);
	if (error != 0) {
		free(ra.buf);
		ra.buf = NULL;
		return error;
	}
	ra.running = true;
	return 0;
}

bool
ra_running(void)
{

	return ra.running;
}

/*
 * Wait up to wait_ms for at least need bytes, or the end of the
 * input.  Returns false if neither came: the input is stalled, and
 * the ring grows so the next stall of this length is covered.
 */
bool
ra_wait(size_t need, int wait_ms)
{
	struct timespec until;
	bool ready;

	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_nsec += (long)wait_ms * 1000000;
	until.tv_sec += until.tv_nsec / 1000000000;
	until.tv_nsec %= 1000000000;

	pthread_mutex_lock(&ra.mtx);
	if (ra.len < need && !ra.eof && !ra.grow && ra.primed) {
		ra.grow = true;		/* ran dry before the end */
		pthread_cond_broadcast(&ra.cv);
	}
	while (ra.len < need && !ra.eof)
		if (pthread_cond_timedwait(&ra.cv, &ra.mtx, &until) ==
		    ETIMEDOUT)
			break;
	ready = ra.len >= need || ra.eof;
	if (ready)
		ra.primed = true;
	pthread_mutex_unlock(&ra.mtx);
	return ready;
}

/*
 * Copy out up to nbytes.  Fewer only at the end of the input.
 */
size_t
ra_read(void *buf, size_t nbytes)
{
	size_t n, first;

	pthread_mutex_lock(&ra.mtx);
	n = nbytes < ra.len ? nbytes : ra.len;
	first = ra.cap - ra.head;
	if (first > n)
		first = n;
	memcpy(buf, ra.buf + ra.head, first);
	memcpy((uint8_t *)buf + first, ra.buf, n - first);
	ra.head = (ra.head + n) % ra.cap;
	ra.len -= n;
	pthread_cond_broadcast(&ra.cv);
	pthread_mutex_unlock(&ra.mtx);
	return n;
}

void
ra_stop(void)
{

	if (!ra.running)
		return;
	pthread_mutex_lock(&ra.mtx);
	ra.stop = true;
	pthread_cond_broadcast(&ra.cv);
	pthread_mutex_unlock(&ra.mtx);
	pthread_join(ra.thread, NULL);
	free(ra.buf);
	ra.buf = NULL;
	ra.running = false;
}
