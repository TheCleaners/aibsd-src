/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The ring of packets that shmif(4) interfaces share, with a reader that
 * falls behind: it may lose packets, but what it gets are packets, each one
 * once and in order.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>

#include <atf-c.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "shmifvar.h"

#define	MARK	0x5a5a5a5aU
#define	MAXPKT	1514

struct reader {
	uint32_t next;
	uint64_t gen;
	uint32_t seq;		/* the next one that is new */
	unsigned overruns;
};

static uint8_t payload[MAXPKT];

static uint32_t
rnd(uint32_t n)
{

	return (uint32_t)random() % n;
}

static void
put(struct shmif_mem *bus, uint32_t seq)
{
	struct shmif_pkthdr sp;
	uint32_t off;
	bool wrap = false;

	memset(&sp, 0, sizeof(sp));
	sp.sp_len = 14 + rnd(MAXPKT - 14 + 1);
	sp.sp_sec = MARK;
	sp.sp_usec = seq;

	bus->shm_last = shmif_nextpktoff(bus, bus->shm_last);
	off = shmif_buswrite(bus, bus->shm_last, &sp, sizeof(sp), &wrap);
	shmif_buswrite(bus, off, payload, sp.sp_len, &wrap);
	if (wrap)
		bus->shm_gen++;
}

static void
attach(struct shmif_mem *bus, struct reader *r)
{

	r->next = bus->shm_last;
	r->gen = shmif_pktgen(bus, r->next);
	r->seq = 0;
}

/* as in shmif_rcv */
static bool
get(struct shmif_mem *bus, struct reader *r)
{
	static uint8_t buf[MAXPKT];
	struct shmif_pkthdr sp;
	uint32_t off;
	bool wrap = false;

	ATF_REQUIRE(r->gen <= bus->shm_gen);
	if (r->gen == bus->shm_gen &&
	    shmif_nextpktoff(bus, bus->shm_last) == r->next)
		return false;

	if (shmif_stillvalid(bus, r->gen, r->next)) {
		off = r->next;
	} else {
		off = bus->shm_first;
		r->gen = shmif_pktgen(bus, off);
		r->overruns++;
	}

	off = shmif_busread(bus, &sp, off, sizeof(sp), &wrap);
	ATF_REQUIRE_EQ_MSG(sp.sp_sec, MARK, "not the header of a packet");
	ATF_REQUIRE(sp.sp_len <= MAXPKT);
	ATF_REQUIRE_MSG(sp.sp_usec >= r->seq, "packet %u again, after %u",
	    sp.sp_usec, r->seq - 1);
	r->seq = sp.sp_usec + 1;
	r->next = shmif_busread(bus, buf, off, sp.sp_len, &wrap);
	if (wrap)
		r->gen++;
	return true;
}

ATF_TC(slow_reader);
ATF_TC_HEAD(slow_reader, tc)
{

	atf_tc_set_md_var(tc, "descr", "a reader that is overrun, and one that "
	    "attaches at any time, only ever see whole packets, once");
}
ATF_TC_BODY(slow_reader, tc)
{
	struct shmif_mem *bus;
	struct reader r = { .overruns = 0 };
	uint32_t seq;
	unsigned run, i, n;

	srandom(1);
	memset(payload, 0xff, sizeof(payload));
	ATF_REQUIRE((bus = malloc(BUSMEM_SIZE)) != NULL);

	for (run = 0; run < 100; run++) {
		memset(bus, 0, BUSMEM_SIZE);
		bus->shm_first = BUSMEM_DATASIZE;	/* as in initbackend */
		seq = 0;

		for (n = 1 + rnd(3000); n > 0; n--)
			put(bus, seq++);
		attach(bus, &r);

		for (i = 0; i < 4000; i++) {
			/* a ring is about 1300 packets */
			n = rnd(50) == 0 ? rnd(1500) : rnd(4);
			while (n-- > 0)
				put(bus, seq++);
			n = rnd(12);
			while (n-- > 0 && get(bus, &r))
				continue;
		}
		while (get(bus, &r))
			continue;
		ATF_REQUIRE_EQ(r.seq, seq);
	}
	ATF_CHECK(r.overruns > 100);
	free(bus);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, slow_reader);

	return atf_no_error();
}
