/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * When a USB network interface that receives nothing is taken for
 * deaf, and what is done then (usbnet_stall_gap and
 * usbnet_stall_verdict in sys/dev/usb/usbnet.c, copied here, with
 * their constants).
 *
 * Checked by running: the interface's tick, once a second, over
 * networks made up here -- quiet ones of every kind, and devices gone
 * deaf -- with the bookkeeping of usbnet_stall_check and
 * usbnet_rx_seen around the two functions, and the stack's part
 * (nd_probe_now) played: asked, the neighbours in use are probed, and
 * each answers within a second -- a frame received -- or is counted
 * lost three seconds on; with none in use nothing comes of it.
 *
 * - On a network where nobody stops answering, nothing is ever done
 *   to pipe or device, whatever is sent and however long nothing
 *   arrives: no neighbour was lost.  Twelve hours each of: nothing
 *   received at all since attach; traffic at every rhythm from a
 *   fraction of a millisecond to minutes, then silence; frames
 *   trickling in; each with neighbours in use that answer the probe,
 *   and with none.  The stack is asked at intervals that double up to
 *   a minute while nothing but its answers arrives: some sixty times
 *   an hour at most, not every tick.
 * - A device gone deaf under traffic: the stack is asked once the
 *   silence is long enough, the neighbour is lost, and the receive
 *   pipe is started anew, no sooner than 2 s after the last frame nor
 *   later than 8 s plus the probes' time -- a minute more where the
 *   frames had come two seconds apart and more, which is no traffic
 *   to go by; and the same within ten
 *   seconds of the first frames sent by one that went deaf while the
 *   interface was idle for five minutes, whatever the traffic before
 *   was like.  Then, the silence lasting,
 *   the device is reset if it can be reset in place, again and again
 *   at intervals that double; if it cannot, that is said once and
 *   nothing more is done.  Nothing but these.
 * - A frame arriving starts all of it over.
 * - The average of the gaps is 0 only before the first frames that
 *   came less than two seconds apart: traffic faster than the clock's
 *   millisecond is not taken for none.  Gaps of two seconds and more
 *   are idleness and leave it as it is.
 * - Longer silence never undoes a verdict.
 *
 * run-models compiles and runs it: "ok"; with -DNO_BARRIER the lost
 * neighbour is not asked for, and the quiet networks get their
 * receive pipes restarted and their devices reset: it fails.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef _Bool bool;
#define	true	1
#define	false	0
#define	MIN(a, b)	((a) < (b) ? (a) : (b))
#define	MAX(a, b)	((a) > (b) ? (a) : (b))

#define	USBNET_STALL_MIN_MS	2000	/* never less */
#define	USBNET_STALL_MAX_MS	8000	/* nor more, before backing off */
#define	USBNET_STALL_NOHIST_MS	3000	/* no rhythm known yet */
#define	USBNET_STALL_GAPS	4	/* times the usual gap */
#define	USBNET_STALL_ACTIVE_MS	2000	/* a gap under this is traffic */
#define	USBNET_STALL_TX		4	/* transfers sent unanswered */
#define	USBNET_STALL_BACKOFF	10	/* doublings at most (x1024) */
#define	USBNET_STALL_PROBE_MS	60000	/* between two askings at most */
#define	USBNET_STALL_ASKED_MS	5000	/* an asking's answers come within */
#define	USBNET_STALL_NONE	0
#define	USBNET_STALL_RESTART	1	/* the receive pipe anew */
#define	USBNET_STALL_RESET	2	/* the device, in place */
#define	USBNET_STALL_SAY	3	/* nothing left to try */
#define	USBNET_STALL_PROBE	4	/* ask whether the neighbours are there */

static unsigned
usbnet_stall_gap(unsigned avg_ms, uint64_t gap_ms)
{

	/*
	 * A longer gap is idleness, not the rhythm of the traffic: it
	 * says nothing of how soon a frame is due while frames go out,
	 * and is left out altogether.
	 */
	if (gap_ms >= USBNET_STALL_ACTIVE_MS)
		return avg_ms;
	if (avg_ms != 0)
		gap_ms = (7 * (uint64_t)avg_ms + gap_ms) / 8;
	return MAX(1, (unsigned)gap_ms);
}

static int
usbnet_stall_verdict(uint64_t silent_ms, unsigned gap_ms, unsigned unanswered,
    unsigned backoff, unsigned lost, unsigned probes, uint64_t since_probe_ms,
    int step, bool can_reset)
{
	uint64_t limit;

	if (gap_ms == 0)
		limit = USBNET_STALL_NOHIST_MS;
	else
		limit = MIN(MAX((uint64_t)gap_ms * USBNET_STALL_GAPS,
		    USBNET_STALL_MIN_MS), USBNET_STALL_MAX_MS);
	limit <<= MIN(backoff, USBNET_STALL_BACKOFF);
	if (unanswered < USBNET_STALL_TX || silent_ms < limit)
		return USBNET_STALL_NONE;
#ifndef NO_BARRIER
	if (lost == 0) {
		if (probes != 0 && since_probe_ms <
		    MIN(limit << MIN(probes, USBNET_STALL_BACKOFF),
		    USBNET_STALL_PROBE_MS))
			return USBNET_STALL_NONE;
		return USBNET_STALL_PROBE;
	}
#endif
	switch (step) {
	case USBNET_STALL_NONE:
		return USBNET_STALL_RESTART;
	case USBNET_STALL_SAY:
		return USBNET_STALL_NONE;
	default:
		return can_reset ? USBNET_STALL_RESET : USBNET_STALL_SAY;
	}
}

static void
fail(const char *what, long a, long b)
{

	printf("FAILED: %s (%ld, %ld)\n", what, a, b);
	exit(1);
}

/* The softc's part. */
static struct {
	uint64_t now, rx_last;
	unsigned gap, tx_done, tx_mark, nud, nud_mark, backoff;
	int step;
} st;
static unsigned nrestart, nreset, nsay, nprobe, probes;
static uint64_t first_at, silent_from;
static int net;			/* what the probes find */
#define	NET_NONE	0	/* no neighbour in use */
#define	NET_ALIVE	1	/* they answer */
#define	NET_DEAF	2	/* they do, and we do not hear it */
static uint64_t answer_at, lost_at, probe_at;

static void
rx_seen(void)
{

	if (st.now - st.rx_last < USBNET_STALL_ACTIVE_MS &&
	    st.now - probe_at >= USBNET_STALL_ASKED_MS)
		probes = 0;
	st.gap = usbnet_stall_gap(st.gap, st.now - st.rx_last);
	st.rx_last = st.now;
	st.tx_mark = st.tx_done;
	st.nud_mark = st.nud;
	st.step = USBNET_STALL_NONE;
	st.backoff = 0;
	answer_at = lost_at = 0;
}

static void
tick(bool can_reset)
{
	int v;

	/* What became of the last probe. */
	if (answer_at != 0 && st.now >= answer_at)
		rx_seen();
	if (lost_at != 0 && st.now >= lost_at) {
		st.nud++;
		lost_at = 0;
	}

	v = usbnet_stall_verdict(st.now - st.rx_last, st.gap,
	    st.tx_done - st.tx_mark, st.backoff, st.nud - st.nud_mark,
	    probes, st.now - probe_at, st.step, can_reset);
	if (v == USBNET_STALL_NONE)
		return;
	if (v == USBNET_STALL_PROBE) {
		nprobe++;
		probes++;
		probe_at = st.now;
		if (net == NET_ALIVE)
			answer_at = st.now + 1000;
		else if (net == NET_DEAF && lost_at == 0)
			lost_at = st.now + 3000;
		return;
	}
	if (nrestart + nreset + nsay == 0)
		first_at = st.now;
	st.step = v;
	st.rx_last = st.now;
	st.tx_mark = st.tx_done;
	switch (v) {
	case USBNET_STALL_RESTART:
		nrestart++;
		break;
	case USBNET_STALL_RESET:
		if (!can_reset)
			fail("reset of a device without one", 0, 0);
		nreset++;
		st.backoff++;
		break;
	case USBNET_STALL_SAY:
		if (can_reset)
			fail("gave up on a device that can be reset", 0, 0);
		nsay++;
		break;
	default:
		fail("verdict", v, 0);
	}
}

static void
start(void)
{

	st.now = 1000;
	st.rx_last = 1000;
	st.gap = 0;
	st.tx_done = st.tx_mark = 0;
	st.nud = st.nud_mark = 0;
	st.backoff = 0;
	st.step = USBNET_STALL_NONE;
	nrestart = nreset = nsay = nprobe = probes = 0;
	first_at = 0;
	answer_at = lost_at = 0;
	probe_at = 0;
}

/*
 * Frames arrive every gap_us microseconds for a while (0: never), then
 * every late_s seconds (0: never again); txrate frames are sent each
 * second throughout.  secs seconds of ticks.
 */
static unsigned idle_s;	/* idle (nothing sent or received) before */
static unsigned maxprobe_h;	/* most askings in any one hour */

static void
run(unsigned gap_us, unsigned late_s, unsigned txrate, unsigned secs,
    int kind, bool can_reset)
{
	unsigned hour_probes = 0;
	const bool deaf_loses = kind == NET_DEAF;
	uint64_t us = 0, t;
	unsigned s;

	start();
	/* Under traffic the neighbours answer; the kind is for after. */
	net = NET_ALIVE;
	if (gap_us != 0) {
		/* 200 frames, or 20 minutes of them. */
		for (t = 0; t < 200 && us < 1200ULL * 1000000; t++) {
			const uint64_t was = st.now;

			us += gap_us;
			st.now = 1000 + us / 1000;
			/* The ticks in between. */
			for (s = was / 1000 + 1; s <= st.now / 1000; s++) {
				const uint64_t keep = st.now;

				st.now = (uint64_t)s * 1000;
				st.tx_done += txrate;
				tick(can_reset);
				st.now = keep;
			}
			rx_seen();
			if (st.gap == 0 && gap_us < USBNET_STALL_ACTIVE_MS *
			    1000 && t > 0)
				fail("average gap 0 after a frame", gap_us, t);
		}
		if (nrestart + nreset + nsay != 0 && !deaf_loses)
			fail("action under traffic", gap_us, txrate);
		nrestart = nreset = nsay = nprobe = 0;
	}
	/* Idle: nothing sent, nothing arrives, the ticks go on. */
	st.now = (st.now / 1000 + 1) * 1000;
	for (s = 0; s < idle_s; s++) {
		st.now += 1000;
		tick(can_reset);
	}
	if (idle_s != 0 && nrestart + nreset + nsay + nprobe != 0)
		fail("something done while idle", nprobe, nrestart);
	net = kind;
	silent_from = st.now;
	for (s = 1; s <= secs; s++) {
		const unsigned before = nprobe;

		st.now += 1000;
		st.tx_done += txrate;
		if (late_s != 0 && s % late_s == 0)
			rx_seen();
		tick(can_reset);
		hour_probes += nprobe - before;
		if (s % 3600 == 0) {
			if (hour_probes > maxprobe_h)
				maxprobe_h = hour_probes;
			hour_probes = 0;
		}
	}
}

int
main(void)
{
	static const unsigned gaps_us[] = { 0, 30, 400, 999, 1000, 1500,
	    20000, 250000, 1000000, 3000000, 10000000, 45000000, 200000000 };
	static const unsigned rates[] = { 0, 1, 7, 8, 9, 100, 80000 };
	static const unsigned lates[] = { 0, 1, 7, 29, 61, 600, 4000 };
	const unsigned ngap = sizeof(gaps_us) / sizeof(gaps_us[0]);
	const unsigned nrate = sizeof(rates) / sizeof(rates[0]);
	const unsigned nlate = sizeof(lates) / sizeof(lates[0]);
	unsigned g, r, l, i;
	int cr, k;

	/* Quiet networks: nobody stops answering. */
	for (g = 0; g < ngap; g++)
	for (r = 0; r < nrate; r++)
	for (l = 0; l < nlate; l++)
	for (k = NET_NONE; k <= NET_ALIVE; k++)
	for (cr = 0; cr < 2; cr++) {
		run(gaps_us[g], lates[l], rates[r], 12 * 3600, k, cr);
		if (nrestart + nreset + nsay != 0)
			fail("action on a quiet network", g * 100 + r, l);
	}
	/*
	 * Asked at doubling intervals up to a minute: with nobody in
	 * use, and with neighbours that answer every time -- unless
	 * frames less than two seconds apart keep ending the silence.
	 */
	if (maxprobe_h > 3600 / (USBNET_STALL_PROBE_MS / 1000) + 8)
		fail("asked too often in an hour", maxprobe_h, 0);
#ifdef SHOW
	printf("most askings in one hour on a quiet network: %u\n",
	    maxprobe_h);
#endif

	/* Deaf devices: frames sent, none arrives, a neighbour lost. */
	for (g = 1; g < ngap; g++)
	for (r = 3; r < nrate; r++)
	for (cr = 0; cr < 2; cr++) {
		uint64_t after;

		run(gaps_us[g], 0, rates[r], 12 * 3600, NET_DEAF, cr);
		if (nprobe != 1)
			fail("asked, for a deaf device", nprobe, g);
#ifdef SHOW
		if (r == 3 && cr)
			printf("deaf under traffic, gap %u us: first step "
			    "after %lu ms, %u resets in 12 h\n", gaps_us[g],
			    (unsigned long)(first_at - silent_from), nreset);
#endif
		if (nrestart != 1)
			fail("receive pipe restarts", nrestart, g);
		after = first_at - silent_from;
		/*
		 * Frames that came two seconds apart and more were no
		 * traffic to go by: the stack was asked between them
		 * already, and is asked again within a minute.
		 */
		if (after < USBNET_STALL_MIN_MS ||
		    after > (gaps_us[g] < USBNET_STALL_ACTIVE_MS * 1000 ?
		    0 : USBNET_STALL_PROBE_MS) + USBNET_STALL_MAX_MS + 5000)
			fail("first step after ms", (long)after, g);
		if (gaps_us[g] < 400000 && after > USBNET_STALL_MIN_MS + 5000)
			fail("fast traffic: first step after ms", (long)after,
			    g);
		if (cr) {
			/* 12 h at doubling intervals, 2-8 s to 34-136 min */
			if (nsay != 0 || nreset < 5 || nreset > 34)
				fail("resets", nreset, g);
		} else if (nreset != 0 || nsay != 1)
			fail("device without a reset", nreset, nsay);
	}

	/*
	 * Idle, then deaf: whatever the traffic was like before five
	 * idle minutes, a device that hears nothing when frames are
	 * sent again is found out as fast as under traffic.
	 */
	idle_s = 300;
	for (g = 0; g < ngap; g++)
	for (r = 3; r < nrate; r++) {
		uint64_t after;

		run(gaps_us[g], 0, rates[r], 3600, NET_DEAF, true);
		if (nprobe != 1 || nrestart != 1)
			fail("idle, then deaf: asked, restarts", nprobe,
			    nrestart);
		after = first_at - silent_from;
		if (after > 10000)
			fail("idle, then deaf: first step after ms",
			    (long)after, g);
#ifdef SHOW
		if (r == 3)
			printf("idle then deaf, gap %u us: first step after "
			    "%lu ms\n", gaps_us[g], (unsigned long)after);
#endif
	}
	idle_s = 0;

	/* A frame starts it over. */
	run(20000, 0, 100, 3600, NET_DEAF, true);
	if (st.step == USBNET_STALL_NONE || st.backoff == 0)
		fail("no steps taken", st.step, st.backoff);
	rx_seen();
	if (st.step != USBNET_STALL_NONE || st.backoff != 0 ||
	    usbnet_stall_verdict(0, st.gap, 0, 0, 0, 0, 0, st.step, true) !=
	    USBNET_STALL_NONE)
		fail("a frame does not start it over", st.step, st.backoff);

	/* Longer silence never undoes a verdict; random arguments. */
	srandom(1);
	for (i = 0; i < 2000000; i++) {
		const uint64_t s1 = (uint64_t)random() % 4000000;
		const uint64_t s2 = s1 + (uint64_t)random() % 4000000;
		const unsigned gp = random() % 3 == 0 ? 0 : random() % 70000;
		const unsigned un = random() % 20, bo = random() % 14;
		const unsigned lo = random() % 3, pr = random() % 14;
		const int stp = random() % 4;
		const bool c = random() % 2;
		const uint64_t sp = (uint64_t)random() << (random() % 12);
		const int v1 = usbnet_stall_verdict(s1, gp, un, bo, lo, pr, sp,
		    stp, c);
		const int v2 = usbnet_stall_verdict(s2, gp, un, bo, lo, pr, sp,
		    stp, c);

		if (v1 == USBNET_STALL_PROBE ? lo != 0 :
		    v1 != USBNET_STALL_NONE && lo == 0)
			fail("asks with a neighbour lost, or acts with none",
			    v1, lo);

		if (v1 != USBNET_STALL_NONE && v2 != v1)
			fail("verdict undone by more silence", v1, v2);
		if (v1 == USBNET_STALL_RESET && !c)
			fail("reset without one", 0, 0);
		if (v1 != USBNET_STALL_NONE && v1 != USBNET_STALL_PROBE &&
		    stp == USBNET_STALL_NONE && v1 != USBNET_STALL_RESTART)
			fail("first step is not the restart", v1, 0);
		if (v1 != USBNET_STALL_NONE &&
		    (s1 < USBNET_STALL_MIN_MS || un < USBNET_STALL_TX))
			fail("verdict too early", (long)s1, un);
	}

	printf("ok\n");
	return 0;
}
