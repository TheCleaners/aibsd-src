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
 * Checked:
 * - a callout's function never runs before its deadline (NoEarly);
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
 *   list without looking at its time again (NoEarly).
 *
 * Not modelled: the execution protocol of a running callout, its lock
 * and callout_halt() (CalloutLock.tla, CalloutMove.tla); tick
 * callouts and the wheel; the timer and the kick (ClockIntr.tla).
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS CPUs, Callouts, MaxT, MaxD, Slack, Rounds, Variant

Inf == MaxT + MaxD + Slack + 1

VARIABLES now, home, store, todo, dl, sl, armed, ev, softpend, sc, snap,
          rounds, early

vars == <<now, home, store, todo, dl, sl, armed, ev, softpend, sc, snap,
          rounds, early>>

Key(c) == dl[c] + sl[c]
MinKey(S) == IF S = {} THEN Inf
             ELSE CHOOSE k \in {Key(c) : c \in S} : \A c \in S : k <= Key(c)
Pending(c) == \E p \in CPUs : c \in store[p] \cup todo[p]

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

(* callout_schedule_ns(c, now + d, s) from a thread on CPU t. *)
Schedule(t, c, d, s) ==
    /\ rounds < Rounds
    /\ rounds' = rounds + 1
    /\ now + d <= MaxT + MaxD
    /\ \E q \in (IF Pending(c) THEN {home[c]} ELSE {home[c], t}) :
        LET k == now + d + s
            ontodo == c \in todo[q]
            lazy == ontodo /\ now + d >= dl[c]
            arm == ~lazy /\ Variant # "noarm" /\ k < armed[q]
        IN /\ home' = [home EXCEPT ![c] = q]
           /\ dl' = [dl EXCEPT ![c] = now + d]
           /\ sl' = [sl EXCEPT ![c] = s]
           /\ todo' = IF lazy THEN todo
                      ELSE [p \in CPUs |-> todo[p] \ {c}]
           /\ store' = IF lazy THEN store
                       ELSE [p \in CPUs |-> IF p = q THEN store[p] \cup {c}
                                            ELSE store[p] \ {c}]
           /\ armed' = IF arm THEN [armed EXCEPT ![q] = k] ELSE armed
           /\ ev' = IF arm THEN [ev EXCEPT ![q] = k] ELSE ev
    /\ UNCHANGED <<now, softpend, sc, snap, early>>

(* callout_stop(c): off the tree or the todo list; the event stays. *)
Stop(c) ==
    /\ rounds < Rounds
    /\ rounds' = rounds + 1
    /\ Pending(c)
    /\ store' = [p \in CPUs |-> store[p] \ {c}]
    /\ todo' = [p \in CPUs |-> todo[p] \ {c}]
    /\ UNCHANGED <<now, home, dl, sl, armed, ev, softpend, sc, snap, early>>

(* The clockintr event fires: its callback schedules the softint. *)
Fire(p) ==
    /\ ev[p] <= now
    /\ ev' = [ev EXCEPT ![p] = Inf]
    /\ softpend' = [softpend EXCEPT ![p] = TRUE]
    /\ UNCHANGED <<now, home, store, todo, dl, sl, armed, sc, snap, rounds,
                   early>>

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
    /\ UNCHANGED <<now, home, dl, sl, armed, ev, rounds, early>>

(* It takes one callout off the todo list and runs it, or puts it back. *)
Run(p, c) ==
    /\ sc[p] = "run" /\ c \in todo[p]
    /\ todo' = [todo EXCEPT ![p] = todo[p] \ {c}]
    /\ IF dl[c] > now /\ Variant # "norecheck"
       THEN /\ store' = [store EXCEPT ![p] = store[p] \cup {c}]
            /\ early' = early
       ELSE /\ store' = store
            /\ early' = (early \/ dl[c] > now)
    /\ UNCHANGED <<now, home, dl, sl, armed, ev, softpend, sc, snap, rounds>>

(* The todo list is empty: schedule the event for the tree's minimum. *)
End(p) ==
    /\ sc[p] = "run" /\ todo[p] = {}
    /\ LET m == IF Variant = "stalemin" THEN snap[p] ELSE MinKey(store[p])
       IN /\ armed' = [armed EXCEPT ![p] = m]
          /\ ev' = [ev EXCEPT ![p] = m]
    /\ sc' = [sc EXCEPT ![p] = "idle"]
    /\ UNCHANGED <<now, home, store, todo, dl, sl, softpend, snap, rounds,
                   early>>

Tick ==
    /\ now < MaxT
    /\ now' = now + 1
    /\ UNCHANGED <<home, store, todo, dl, sl, armed, ev, softpend, sc, snap,
                   rounds, early>>

Next ==
    \/ Tick
    \/ \E t \in CPUs, c \in Callouts, d \in 0..MaxD, s \in 0..Slack :
        Schedule(t, c, d, s)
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

Quiet(p) == sc[p] = "idle" /\ ~softpend[p]

Covered == \A p \in CPUs : Quiet(p) => \A c \in store[p] : ev[p] <= Key(c)

ArmedTrue == \A p \in CPUs : Quiet(p) => ev[p] = armed[p]

=============================================================================
