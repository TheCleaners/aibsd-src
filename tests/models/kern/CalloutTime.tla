---------------------------- MODULE CalloutTime -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Callouts scheduled for a time (callout_schedule_ns and
 * callout_softclock in sys/kern/kern_timeout.c).
 *
 * Each CPU keeps its time callouts in a tree ordered by deadline
 * (store) and has one clockintr(9) event (ev, the time it is scheduled
 * for, Inf for none) that should fire by the earliest deadline plus
 * slack.  armed is cc_armed, what the CPU's callout code last asked
 * the event for; it may be stale once the event has fired.
 *
 * A thread on any CPU schedules a callout on the callout's CPU, which
 * the callout may change while it is not pending.  If the new deadline
 * plus slack is earlier than armed, the schedule moves the event
 * (clockintr_schedule, with the kick to another CPU that
 * tests/models/kern/ClockIntr.tla checks).  A callout already on the
 * todo list that is moved to a later time is left there, as tick
 * callouts are.
 *
 * The event's callback only schedules the soft interrupt (softpend).
 * The soft interrupt takes what is due off the head of the tree onto
 * the todo list, runs the todo list callout by callout with the lock given up
 * between them (so schedules and stops interleave), puts back on the
 * tree what is not due after all, and at the end, under the lock,
 * schedules the event for the tree's earliest deadline plus slack.
 *
 * Realtime callouts (callout_schedule_clock with CLOCK_REALTIME): the
 * realtime clock is now + gbase, gbase the boot time, which a step of
 * the clock (Step, tc_setclock) changes.  A realtime callout has a
 * deadline rtdl on that clock and is keyed on its CPU's tree by
 * rtdl - base, base the CPU's cc_rtbase, 0 if that is negative (due).
 * A CPU is rebased (Rebase, callout_rebase) after a step: its base
 * becomes gbase, its realtime callouts on the tree and the todo list
 * move by the change (a key of 0 stays 0), and its event is set by the
 * tree's head.  A realtime schedule rebases the CPU it takes first.
 * Clocks is {FALSE} for uptime callouts only, {FALSE, TRUE} with
 * realtime ones; the clock starts at MaxB \div 2 so that a step goes
 * either way.
 *
 * Checked:
 * - a callout's function never runs before its deadline (NoEarly);
 * - a realtime callout never runs before the realtime clock reads its
 *   deadline, unless that had passed when it was scheduled or its CPU
 *   is not yet rebased after a step, a step concurrent with it
 *   (RtNoEarly);
 * - a pending realtime callout not yet due is keyed by its CPU's base
 *   (KeyedByBase);
 * - when no soft interrupt is pending or running on a CPU, its event
 *   is due by every deadline plus slack on its tree (Covered), and
 *   armed is the event's time (ArmedTrue).
 *
 * Variants (Variant), each breaking one rule and failing a property:
 * - "noarm": a schedule never moves the event (Covered);
 * - "stalemin": the soft interrupt takes the tree's minimum when it
 *   starts and schedules the event for that at the end, missing
 *   callouts scheduled while it ran (Covered);
 * - "norecheck": the soft interrupt runs what it takes off the todo
 *   list without looking at its time again (NoEarly);
 * - "norebase": a realtime schedule keys the callout by its CPU's base
 *   without rebasing the CPU first: after a step back, a deadline
 *   between the new and the old boot time is taken as passed
 *   (RtNoEarly);
 * - "noshift": a rebase takes the new base without moving the keys
 *   (KeyedByBase);
 * - "norearm": a rebase leaves the event where it was, later than the
 *   keys a step forward brought nearer (Covered).
 *
 * Not modelled: the execution protocol of a running callout, its lock
 * and callout_halt() (CalloutLock.tla, CalloutMove.tla); tick
 * callouts and the wheel; the timer and the kick (ClockIntr.tla).
 *)
EXTENDS Integers, FiniteSets

CONSTANTS CPUs, Callouts, MaxT, MaxD, Slack, Rounds, Clocks, MaxB, Steps,
          Variant

Inf == MaxT + MaxD + Slack + 2 * MaxB + 1

VARIABLES now, home, store, todo, dl, sl, armed, ev, softpend, sc, snap,
          rounds, early, gbase, base, rt, rtdl, duesched, steps, rtearly

vars == <<now, home, store, todo, dl, sl, armed, ev, softpend, sc, snap,
          rounds, early, gbase, base, rt, rtdl, duesched, steps, rtearly>>

KeyD(c, D) == D[c] + sl[c]
Key(c) == KeyD(c, dl)
MinKeyD(S, D) == IF S = {} THEN Inf
                 ELSE CHOOSE k \in {KeyD(c, D) : c \in S} :
                          \A c \in S : k <= KeyD(c, D)
MinKey(S) == MinKeyD(S, dl)
Pending(c) == \E p \in CPUs : c \in store[p] \cup todo[p]

Clamp(x) == IF x < 0 THEN 0 ELSE x
(* callout_shift: moved by -delta, a key of 0 (due) stays 0. *)
Shift(t, delta) == IF t = 0 THEN 0 ELSE Clamp(t - delta)
(* The keys of p's realtime callouts once p is rebased. *)
RebasedDl(p) ==
    [c \in Callouts |->
        IF rt[c] /\ c \in store[p] \cup todo[p] /\ Variant # "noshift"
        THEN Shift(dl[c], gbase - base[p]) ELSE dl[c]]

Init ==
    /\ now = 0
    /\ home \in [Callouts -> CPUs]
    /\ store = [p \in CPUs |-> {}]
    /\ todo = [p \in CPUs |-> {}]
    /\ dl = [c \in Callouts |-> 0]
    /\ sl = [c \in Callouts |-> 0]
    /\ armed = [p \in CPUs |-> Inf]
    /\ ev = [p \in CPUs |-> Inf]
    /\ softpend = [p \in CPUs |-> FALSE]
    /\ sc = [p \in CPUs |-> "idle"]
    /\ snap = [p \in CPUs |-> Inf]
    /\ rounds = 0
    /\ early = FALSE
    /\ gbase = MaxB \div 2
    /\ base = [p \in CPUs |-> MaxB \div 2]
    /\ rt = [c \in Callouts |-> FALSE]
    /\ rtdl = [c \in Callouts |-> 0]
    /\ duesched = [c \in Callouts |-> FALSE]
    /\ steps = 0
    /\ rtearly = FALSE

(*
 * callout_schedule_ns(c, now + d, s), or callout_schedule_clock(c,
 * CLOCK_REALTIME, rtnow + d, s) if r, from a thread on CPU t.  A
 * realtime schedule rebases the CPU it takes (q), then keys the callout
 * by q's base.
 *)
Schedule(t, c, d, s, r) ==
    /\ rounds < Rounds
    /\ rounds' = rounds + 1
    /\ now + d <= MaxT + MaxD
    /\ \E q \in (IF Pending(c) THEN {home[c]} ELSE {home[c], t}) :
        LET rebase == r /\ Variant # "norebase" /\ base[q] # gbase
            d0 == IF rebase THEN RebasedDl(q) ELSE dl
            b == IF rebase THEN gbase ELSE base[q]
            R == now + gbase + d
            nd == IF r THEN Clamp(R - b) ELSE now + d
            k == nd + s
            ontodo == c \in todo[q]
            lazy == ontodo /\ nd >= d0[c]
            (* The event as the rebase left it. *)
            arm0 == IF rebase /\ Variant # "norearm"
                    THEN MinKeyD(store[q], d0) ELSE armed[q]
            ev0 == IF rebase /\ Variant # "norearm"
                   THEN MinKeyD(store[q], d0) ELSE ev[q]
            arm == ~lazy /\ Variant # "noarm" /\ k < arm0
        IN /\ home' = [home EXCEPT ![c] = q]
           /\ dl' = [d0 EXCEPT ![c] = nd]
           /\ sl' = [sl EXCEPT ![c] = s]
           /\ base' = IF rebase THEN [base EXCEPT ![q] = gbase] ELSE base
           /\ rt' = [rt EXCEPT ![c] = r]
           /\ rtdl' = [rtdl EXCEPT ![c] = R]
           /\ duesched' = [duesched EXCEPT ![c] = r /\ R <= now + gbase]
           /\ todo' = IF lazy THEN todo
                      ELSE [p \in CPUs |-> todo[p] \ {c}]
           /\ store' = IF lazy THEN store
                       ELSE [p \in CPUs |-> IF p = q THEN store[p] \cup {c}
                                            ELSE store[p] \ {c}]
           /\ armed' = [armed EXCEPT ![q] = IF arm THEN k ELSE arm0]
           /\ ev' = [ev EXCEPT ![q] = IF arm THEN k ELSE ev0]
    /\ UNCHANGED <<now, softpend, sc, snap, early, gbase, steps, rtearly>>

(* tc_setclock: the realtime clock is stepped to now + g. *)
Step(g) ==
    /\ steps < Steps
    /\ steps' = steps + 1
    /\ g # gbase
    /\ gbase' = g
    /\ UNCHANGED <<now, home, store, todo, dl, sl, armed, ev, softpend, sc,
                   snap, rounds, early, base, rt, rtdl, duesched, rtearly>>

(* callout_realtime_stepped rebases p (callout_rebase). *)
Rebase(p) ==
    /\ base[p] # gbase
    /\ LET nd == RebasedDl(p)
           m == MinKeyD(store[p], nd)
       IN /\ dl' = nd
          /\ armed' = IF Variant = "norearm" THEN armed
                      ELSE [armed EXCEPT ![p] = m]
          /\ ev' = IF Variant = "norearm" THEN ev ELSE [ev EXCEPT ![p] = m]
    /\ base' = [base EXCEPT ![p] = gbase]
    /\ UNCHANGED <<now, home, store, todo, sl, softpend, sc, snap, rounds,
                   early, gbase, rt, rtdl, duesched, steps, rtearly>>

(* callout_stop(c): off the tree or the todo list; the event stays. *)
Stop(c) ==
    /\ rounds < Rounds
    /\ rounds' = rounds + 1
    /\ Pending(c)
    /\ store' = [p \in CPUs |-> store[p] \ {c}]
    /\ todo' = [p \in CPUs |-> todo[p] \ {c}]
    /\ UNCHANGED <<now, home, dl, sl, armed, ev, softpend, sc, snap, early,
                   gbase, base, rt, rtdl, duesched, steps, rtearly>>

(* The clockintr event fires: its callback schedules the softint. *)
Fire(p) ==
    /\ ev[p] <= now
    /\ ev' = [ev EXCEPT ![p] = Inf]
    /\ softpend' = [softpend EXCEPT ![p] = TRUE]
    /\ UNCHANGED <<now, home, store, todo, dl, sl, armed, sc, snap, rounds,
                   early, gbase, base, rt, rtdl, duesched, steps, rtearly>>

(*
 * callout_softclock starts: it takes callouts off the tree in the
 * tree's order (deadline plus slack) while they are due, so it stops
 * at the first that is not; everything after that one is due later
 * than now, by slack at least.
 *)
Start(p) ==
    /\ softpend[p] /\ sc[p] = "idle"
    /\ LET due == {c \in store[p] :
                     \A c2 \in store[p] : Key(c2) <= Key(c) => dl[c2] <= now}
       IN /\ store' = [store EXCEPT ![p] = store[p] \ due]
          /\ todo' = [todo EXCEPT ![p] = todo[p] \cup due]
          /\ snap' = [snap EXCEPT ![p] = MinKey(store[p] \ due)]
    /\ softpend' = [softpend EXCEPT ![p] = FALSE]
    /\ sc' = [sc EXCEPT ![p] = "run"]
    /\ UNCHANGED <<now, home, dl, sl, armed, ev, rounds, early,
                   gbase, base, rt, rtdl, duesched, steps, rtearly>>

(* It takes one callout off the todo list and runs it, or puts it back. *)
Run(p, c) ==
    /\ sc[p] = "run" /\ c \in todo[p]
    /\ todo' = [todo EXCEPT ![p] = todo[p] \ {c}]
    /\ IF dl[c] > now /\ Variant # "norecheck"
       THEN /\ store' = [store EXCEPT ![p] = store[p] \cup {c}]
            /\ early' = early
            /\ rtearly' = rtearly
       ELSE /\ store' = store
            /\ early' = (early \/ dl[c] > now)
            /\ rtearly' = (rtearly \/
                    (rt[c] /\ ~duesched[c] /\ base[p] = gbase /\
                     rtdl[c] > now + gbase))
    /\ UNCHANGED <<now, home, dl, sl, armed, ev, softpend, sc, snap, rounds,
                   gbase, base, rt, rtdl, duesched, steps>>

(* The todo list is empty: schedule the event for the tree's minimum. *)
End(p) ==
    /\ sc[p] = "run" /\ todo[p] = {}
    /\ LET m == IF Variant = "stalemin" THEN snap[p] ELSE MinKey(store[p])
       IN /\ armed' = [armed EXCEPT ![p] = m]
          /\ ev' = [ev EXCEPT ![p] = m]
    /\ sc' = [sc EXCEPT ![p] = "idle"]
    /\ UNCHANGED <<now, home, store, todo, dl, sl, softpend, snap, rounds,
                   early, gbase, base, rt, rtdl, duesched, steps, rtearly>>

Tick ==
    /\ now < MaxT
    /\ now' = now + 1
    /\ UNCHANGED <<home, store, todo, dl, sl, armed, ev, softpend, sc, snap,
                   rounds, early, gbase, base, rt, rtdl, duesched, steps,
                   rtearly>>

Next ==
    \/ Tick
    \/ \E t \in CPUs, c \in Callouts, d \in 0..MaxD, s \in 0..Slack,
          r \in Clocks :
        Schedule(t, c, d, s, r)
    \/ \E g \in 0..MaxB : Step(g)
    \/ \E p \in CPUs : Rebase(p)
    \/ \E c \in Callouts : Stop(c)
    \/ \E p \in CPUs : Fire(p) \/ Start(p) \/ End(p)
    \/ \E p \in CPUs, c \in Callouts : Run(p, c)

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ now \in 0..MaxT
    /\ \A p \in CPUs : store[p] \subseteq Callouts /\ todo[p] \subseteq Callouts
    /\ \A c \in Callouts : Cardinality({p \in CPUs :
                               c \in store[p] \cup todo[p]}) <= 1

NoEarly == ~early

RtNoEarly == ~rtearly

KeyedByBase ==
    \A c \in Callouts :
        (rt[c] /\ Pending(c) /\ dl[c] # 0) => dl[c] = rtdl[c] - base[home[c]]

Quiet(p) == sc[p] = "idle" /\ ~softpend[p]

Covered == \A p \in CPUs : Quiet(p) => \A c \in store[p] : ev[p] <= Key(c)

ArmedTrue == \A p \in CPUs : Quiet(p) => ev[p] = armed[p]

=============================================================================
