---------------------------- MODULE PszDeferKick ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The wakeup and barrier side of pserialize_defer (psz_defer_kick,
 * psz_defer_wake, psz_defer_thread, pserialize_defer_barrier and
 * pserialize_defer_start in sys/kern/subr_pserialize.c), which
 * PszDefer.tla leaves out.  No readers and no grace period here
 * (PszDefer covers them).
 *
 * Steps:
 *   Push      the CAS in pserialize_defer (head == NULL -> kick)
 *   Kick      psz_defer_kick: swap kicked, schedule softint if 0 and
 *             the reclaimer has started
 *   Si        psz_defer_wake: lock, cv_broadcast
 *   RTop      reclaimer loop head under the lock (sleep or running)
 *   RClear    kicked = 0, membar_sync
 *   RTake(c)  one CPU's take in percpu_foreach (not atomic across CPUs)
 *   RRun      grace period and callbacks
 *   RBottom   lock, running = FALSE, gen++, broadcast
 *   BCall     barrier: under the lock target, want, broadcast
 *   BWait     cv_wait until gen >= target
 *   Start     pserialize_defer_start: softint, kicked = 1, thread
 *
 * Checked, with callbacks pushed before and after the start and
 * barriers at any time after it:
 * - a barrier that returned has seen every callback queued before it
 *   run (BarrierOk);
 * - every queued callback runs, barrier or not (Done);
 * - every barrier returns (BarrierReturns).
 *
 * PszDeferKick.cfg and PszDeferKick_boot.cfg are the code.  Kept
 * outside the tree, to fail: no kick at all (Mode = "nokick"), the
 * kick cleared after the take ("clearafter"), and a barrier target of
 * gen + 1 even while a batch is taken ("plus1").
 *
 * Sequentially consistent: the membar_sync before the kick and after
 * the clear stand for the ordering this needs on weaker machines.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS CPUS, OBJS, BARRIERS, Mode, StartEarly

VARIABLES q, ps, pcpu, kicked, sipend, started, r, running, gen, want,
          tk, batch, ran, bpc, btarget, bbefore

vars == <<q, ps, pcpu, kicked, sipend, started, r, running, gen, want,
          tk, batch, ran, bpc, btarget, bbefore>>

Init == /\ q = [c \in CPUS |-> {}]
        /\ ps = [o \in OBJS |-> "idle"]
        /\ pcpu = [o \in OBJS |-> CHOOSE c \in CPUS : TRUE]
        /\ kicked = FALSE
        /\ sipend = FALSE
        /\ started = StartEarly
        /\ r = IF StartEarly THEN "top" ELSE "none"
        /\ running = FALSE
        /\ gen = 0
        /\ want = 0
        /\ tk = {}
        /\ batch = {}
        /\ ran = {}
        /\ bpc = [b \in BARRIERS |-> "idle"]
        /\ btarget = [b \in BARRIERS |-> 0]
        /\ bbefore = [b \in BARRIERS |-> {}]

Queued == {o \in OBJS : ps[o] # "idle"}

Push(o, c) == /\ ps[o] = "idle"
              /\ q' = [q EXCEPT ![c] = @ \cup {o}]
              /\ pcpu' = [pcpu EXCEPT ![o] = c]
              /\ ps' = [ps EXCEPT ![o] =
                        IF q[c] = {} /\ Mode # "nokick" THEN "kick"
                        ELSE "done"]
              /\ UNCHANGED <<kicked, sipend, started, r, running, gen, want,
                             tk, batch, ran, bpc, btarget, bbefore>>

Kick(o) == /\ ps[o] = "kick"
           /\ kicked' = TRUE
           /\ sipend' = (sipend \/ (~kicked /\ started))
           /\ ps' = [ps EXCEPT ![o] = "done"]
           /\ UNCHANGED <<q, pcpu, started, r, running, gen, want, tk, batch,
                          ran, bpc, btarget, bbefore>>

\* cv_broadcast wakes the reclaimer and every barrier waiter.
Wake == IF r = "sleep" THEN "top" ELSE r

Si == /\ sipend
      /\ sipend' = FALSE
      /\ r' = Wake
      /\ UNCHANGED <<q, ps, pcpu, kicked, started, running, gen, want, tk,
                     batch, ran, bpc, btarget, bbefore>>

RTop == /\ r = "top"
        /\ IF kicked \/ want > gen
           THEN /\ running' = TRUE
                /\ r' = IF Mode = "clearafter" THEN "take0" ELSE "clear"
                /\ tk' = CPUS
           ELSE /\ r' = "sleep"
                /\ UNCHANGED <<running, tk>>
        /\ UNCHANGED <<q, ps, pcpu, kicked, sipend, started, gen, want, batch,
                       ran, bpc, btarget, bbefore>>

RClear == /\ r = "clear"
          /\ kicked' = FALSE
          /\ r' = "take"
          /\ UNCHANGED <<q, ps, pcpu, sipend, started, running, gen, want, tk,
                         batch, ran, bpc, btarget, bbefore>>

RTake(c) == /\ r \in {"take", "take0"} /\ c \in tk
            /\ batch' = batch \cup q[c]
            /\ q' = [q EXCEPT ![c] = {}]
            /\ tk' = tk \ {c}
            /\ r' = IF tk' # {} THEN r
                    ELSE IF r = "take0" THEN "clear0" ELSE "run"
            /\ UNCHANGED <<ps, pcpu, kicked, sipend, started, running, gen,
                           want, ran, bpc, btarget, bbefore>>

RClear0 == /\ r = "clear0"
           /\ kicked' = FALSE
           /\ r' = "run"
           /\ UNCHANGED <<q, ps, pcpu, sipend, started, running, gen, want, tk,
                          batch, ran, bpc, btarget, bbefore>>

RRun == /\ r = "run"
        /\ ran' = ran \cup batch
        /\ batch' = {}
        /\ r' = "bottom"
        /\ UNCHANGED <<q, ps, pcpu, kicked, sipend, started, running, gen,
                       want, tk, bpc, btarget, bbefore>>

RBottom == /\ r = "bottom"
           /\ running' = FALSE
           /\ gen' = gen + 1
           /\ r' = "top"
           /\ UNCHANGED <<q, ps, pcpu, kicked, sipend, started, want, tk,
                          batch, ran, bpc, btarget, bbefore>>

Start == /\ ~started
         /\ kicked' = TRUE
         /\ started' = TRUE
         /\ r' = "top"
         /\ UNCHANGED <<q, ps, pcpu, sipend, running, gen, want, tk, batch,
                        ran, bpc, btarget, bbefore>>

\* The barrier: callbacks whose CAS is done count as queued before it.
\* It is only called once the reclaimer has started (it panics before).
BCall(b) == /\ bpc[b] = "idle" /\ started
            /\ bbefore' = [bbefore EXCEPT ![b] = Queued]
            /\ LET t == IF Mode = "plus1" THEN gen + 1
                         ELSE gen + (IF running THEN 2 ELSE 1)
               IN /\ btarget' = [btarget EXCEPT ![b] = t]
                  /\ want' = IF want < t THEN t ELSE want
            /\ r' = Wake
            /\ bpc' = [bpc EXCEPT ![b] = "wait"]
            /\ UNCHANGED <<q, ps, pcpu, kicked, sipend, started, running, gen,
                           tk, batch, ran>>

BWait(b) == /\ bpc[b] = "wait" /\ gen >= btarget[b]
            /\ bpc' = [bpc EXCEPT ![b] = "ret"]
            /\ UNCHANGED <<q, ps, pcpu, kicked, sipend, started, r, running,
                           gen, want, tk, batch, ran, btarget, bbefore>>

Next == \/ \E o \in OBJS, c \in CPUS : Push(o, c)
        \/ \E o \in OBJS : Kick(o)
        \/ Si \/ RTop \/ RClear \/ RClear0 \/ RRun \/ RBottom \/ Start
        \/ \E c \in CPUS : RTake(c)
        \/ \E b \in BARRIERS : BCall(b) \/ BWait(b)

Fairness == /\ \A o \in OBJS : WF_vars(Kick(o))
            /\ WF_vars(Si) /\ WF_vars(RTop) /\ WF_vars(RClear)
            /\ WF_vars(RClear0) /\ WF_vars(RRun) /\ WF_vars(RBottom)
            /\ WF_vars(Start)
            /\ \A c \in CPUS : WF_vars(RTake(c))
            /\ \A b \in BARRIERS : WF_vars(BWait(b))

Spec == Init /\ [][Next]_vars /\ Fairness

\* A barrier that returned has seen every callback queued before it run.
BarrierOk == \A b \in BARRIERS : bpc[b] = "ret" => bbefore[b] \subseteq ran

\* Every queued callback runs, barrier or not.
Done == \A o \in OBJS : (ps[o] # "idle") ~> (o \in ran)

\* Every barrier returns.
BarrierReturns == \A b \in BARRIERS : (bpc[b] # "idle") ~> (bpc[b] = "ret")
=============================================================================
