------------------------------ MODULE TickIdle ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Design model, K9: idle CPUs without a tick, and the tick count kept
 * without one.
 *
 * Each CPU runs hardclock from a clock interrupt event at multiples of
 * the period T while it is busy ("ticking").  An idle CPU may stop
 * it: it sets the event for when it is next needed, the earliest tick
 * callout on its wheel, and goes without ticks until then or until
 * something else wakes it; on waking it catches up the ticks it
 * skipped.
 *
 * The tick count (getticks) is kept by whichever CPUs tick: each sets
 * it to the larger of itself and the count of its expiration.  When no
 * CPU ticks, a read computes the count from the time instead.  A CPU's
 * callout wheel counts ticks of its own (cc_ticks); a tick callout is
 * due n ticks after that count when it is scheduled, so scheduling
 * onto an idle CPU first brings its wheel up to the time, and pulls its
 * wake earlier when the new callout is due before it.  The timecounter
 * must be wound within B of the last winding whatever the CPUs do: the
 * last CPU to stop ticking sets its wake no later than that.  B is a
 * quarter of the time the counter takes to wrap at the width it is read
 * with, years for a 64-bit counter, or a second while NTP or adjtime(2)
 * must see each second (clockintr_windup_bound); the time of a counter
 * delta is exact however long (tests/models/kern/TcScale), so nothing
 * else bounds it.  The coarse clocks (time_uptime and the like) are
 * reads too: they catch up first while no CPU ticks.
 *
 * The time (now) runs by itself: it is read from a counter that does
 * not count these ticks.  The interrupt timecounter would, and is
 * retired when the count goes by time (tc_retire); with it the count
 * would follow the time and the time the count, and neither move.
 *
 * Interrupts come late, but by less than a period (a CPU with
 * interrupts held off longer has the same trouble with or without a
 * tick).  Reads and schedules come from any CPU at any time, as from
 * an interrupt handler on an idle CPU.
 *
 * Checked:
 * - Monotone: no read returns less than an earlier read;
 * - NotAhead: no read returns more than the count from the time;
 * - NoEarly: a tick callout is never due earlier than n - 1 ticks after
 *   the count from the time when it was scheduled (one tick of lag, as
 *   with a periodic tick);
 * - Covered: an idle CPU's event is set no later than its earliest
 *   tick callout;
 * - WindupBound: while no CPU ticks, some CPU's event is set within B
 *   of the last winding.
 *
 * Variants (each must fail):
 *   "stalebase" schedule onto an idle CPU without catching its wheel
 *               up (NoEarly);
 *   "nopull"    no earlier wake for a callout due before it (Covered);
 *   "nobound"   the last CPU stops ticking without the bound
 *               (WindupBound);
 *   "countinc"  each hardclock adds the ticks it ran for to the count
 *               instead of raising it to its own (NotAhead).
 *)
EXTENDS Integers, FiniteSets

CONSTANTS CPUs, T, MaxT, MaxN, K, B, Variant

VARIABLES now, tick, hexp, cct, co, cnt, last, lastw, nsched,
          mono, ahead, early

vars == <<now, tick, hexp, cct, co, cnt, last, lastw, nsched,
          mono, ahead, early>>

Max(a, b) == IF a >= b THEN a ELSE b
Min(a, b) == IF a <= b THEN a ELSE b
SetMin(S) == CHOOSE x \in S : \A y \in S : x <= y

NTicking == Cardinality({c \in CPUs : tick[c]})

\* Due counts of the tick callouts pending on c.
Dues(c) == {x.due : x \in co[c]}

\* The count from the time.
Now == now \div T

\* The count a reader sees: the kept count while some CPU ticks, else
\* the count from the time (stored back, so the kept count never falls
\* behind a value returned).
Get == IF NTicking > 0 THEN cnt ELSE Max(cnt, Now)

TypeOK ==
    /\ now \in 0..MaxT
    /\ tick \in [CPUs -> BOOLEAN]
    /\ cct \in [CPUs -> Nat]
    /\ cnt \in Nat

Init ==
    /\ now = 0
    /\ tick = [c \in CPUs |-> TRUE]
    /\ hexp = [c \in CPUs |-> T]
    /\ cct = [c \in CPUs |-> 0]
    /\ co = [c \in CPUs |-> {}]
    /\ cnt = 0 /\ last = 0 /\ lastw = 0 /\ nsched = 0
    /\ mono = TRUE /\ ahead = FALSE /\ early = FALSE

\* Time passes; no interrupt is a period or more late.
Advance ==
    /\ now < MaxT
    /\ \A c \in CPUs : now + 1 < hexp[c] + T
    /\ now' = now + 1
    /\ UNCHANGED <<tick, hexp, cct, co, cnt, last, lastw, nsched,
                   mono, ahead, early>>

\* The kept count after c's hardclock ran up to count k.
Keep(c, k) ==
    IF Variant = "countinc" THEN cnt + (k - cct[c]) ELSE Max(cnt, k)

\* c's wheel runs everything due by count k (its own hardclock or a
\* catch-up).
RunWheel(c, k) == {x \in co[c] : x.due > k}

\* A ticking CPU's hardclock.
Fire(c) ==
    /\ tick[c] /\ now >= hexp[c]
    /\ LET k == hexp[c] \div T IN
       /\ cnt' = Keep(c, k)
       /\ lastw' = IF cnt' > cnt THEN now ELSE lastw
       /\ cct' = [cct EXCEPT ![c] = k]
       /\ co' = [co EXCEPT ![c] = RunWheel(c, k)]
       /\ hexp' = [hexp EXCEPT ![c] = (k + 1) * T]
    /\ UNCHANGED <<now, tick, last, nsched, mono, ahead, early>>

\* An idle CPU wakes: its own event, or anything else.  It catches up
\* to the count from the time and ticks again from the next boundary.
Wake(c) ==
    /\ ~tick[c]
    /\ LET k == Now IN
       /\ tick' = [tick EXCEPT ![c] = TRUE]
       /\ cnt' = Keep(c, k)
       /\ lastw' = now
       /\ cct' = [cct EXCEPT ![c] = k]
       /\ co' = [co EXCEPT ![c] = RunWheel(c, k)]
       /\ hexp' = [hexp EXCEPT ![c] = (k + 1) * T]
    /\ UNCHANGED <<now, last, nsched, mono, ahead, early>>

\* A busy CPU goes idle and stops its tick if nothing needs it before
\* the next period.
Sleep(c) ==
    /\ tick[c] /\ now < hexp[c]
    /\ LET due == IF Dues(c) = {} THEN MaxT + T
                  ELSE SetMin(Dues(c)) * T
           lastone == NTicking = 1
           wake == IF lastone /\ Variant # "nobound"
                   THEN Min(due, lastw + B) ELSE due
       IN
       /\ wake > hexp[c]
       /\ tick' = [tick EXCEPT ![c] = FALSE]
       /\ hexp' = [hexp EXCEPT ![c] = wake]
    /\ UNCHANGED <<now, cct, co, cnt, last, lastw, nsched,
                   mono, ahead, early>>

\* getticks() from any CPU.
Read ==
    LET v == Get IN
    /\ mono' = (mono /\ v >= last)
    /\ ahead' = (ahead \/ v > Now)
    /\ last' = v
    /\ cnt' = Max(cnt, v)
    /\ UNCHANGED <<now, tick, hexp, cct, co, lastw, nsched, early>>

\* callout_schedule(n ticks) onto CPU d, from any CPU.
Sched(d, n) ==
    /\ nsched < K
    /\ LET catchup == ~tick[d] /\ Variant # "stalebase"
           base == IF catchup THEN Max(cct[d], Now) ELSE cct[d]
           due == base + n
           rest == IF catchup THEN RunWheel(d, base) ELSE co[d]
       IN
       /\ early' = (early \/ due < Now - 1 + n)
       /\ cct' = [cct EXCEPT ![d] = base]
       /\ co' = [co EXCEPT ![d] = rest \union {[due |-> due, id |-> nsched]}]
       /\ hexp' = IF ~tick[d] /\ Variant # "nopull" /\ due * T < hexp[d]
                  THEN [hexp EXCEPT ![d] = due * T]
                  ELSE hexp
       /\ nsched' = nsched + 1
    /\ UNCHANGED <<now, tick, cnt, last, lastw, mono, ahead>>

Next ==
    \/ Advance
    \/ Read
    \/ \E c \in CPUs : Fire(c) \/ Wake(c) \/ Sleep(c)
    \/ \E d \in CPUs, n \in 1..MaxN : Sched(d, n)

Spec == Init /\ [][Next]_vars

Monotone == mono
NotAhead == ~ahead
NoEarly == ~early
Covered ==
    \A c \in CPUs : (~tick[c] /\ Dues(c) # {}) =>
        hexp[c] <= SetMin(Dues(c)) * T
WindupBound ==
    NTicking = 0 => \E c \in CPUs : hexp[c] <= lastw + B
=============================================================================
