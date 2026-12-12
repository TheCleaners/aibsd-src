----------------------------- MODULE ClockIntr -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Per-CPU clock interrupt queues (sys/kern/kern_clockintr.c).
 *
 * Each CPU has a queue of pending events ordered by expiry, a spin
 * mutex (cq_mtx), and a one-shot timer only it can program.  hw[c] is
 * the deadline the timer is set for, -1 for none; armed[c] is
 * cq_armed, what the code believes about it (-1 for 0).  Threads on
 * any CPU schedule and cancel events; an event stays on the queue of
 * the CPU it was bound to.  The timer's interrupt runs what is due and
 * rearms for the earliest left.  A callback may ask to run again
 * (clockrequest_advance); a cancel or schedule while it runs overrides
 * that (CQ_IGNORE_REQUEST).
 *
 * A schedule that makes an event the earliest on its queue, earlier
 * than the timer is armed for, reprograms the timer when it runs on
 * the queue's CPU and kicks that CPU (an IPI whose handler fires the
 * timer at once) when it runs elsewhere; unless the queue's CPU is
 * dispatching (CQ_DISPATCHING), which rearms for its earliest event at
 * the end anyway.
 *
 * Interrupts come late (time passes while one is pending) or
 * spuriously (any time, up to Spurious of them).
 *
 * Steps (labels) and the code:
 *   Begin, Lock    clockintr_schedule / clockintr_cancel: mutex_spin_enter
 *   Schedule       clockintr_schedule_locked, with
 *                  clockqueue_intrclock_reprogram / the ipi_trigger
 *   Cancel         clockintr_cancel_locked
 *   Enter          clockintr_dispatch: lock, CQ_DISPATCHING, cq_armed = 0
 *   Fire           the dispatch loop: head due -> pend_delete, unlock
 *   Callback       func(request, frame, arg)
 *   Return         lock, CQ_IGNORE_REQUEST / CR_RESCHEDULE handling
 *   Rearm          "rearm:" clockqueue_rearm for the head, clear
 *                  CQ_DISPATCHING, unlock
 *   HwFire         the timer's interrupt (lapic_clockintr)
 *   kick[c]        clockintr_kick: ic_trigger, so the next Enter
 *
 * Checked:
 * - Covered: a CPU at rest with pending events has its timer set no
 *   later than the earliest of them, or an interrupt or kick on its
 *   way.  Without a tick nothing else would wake it.
 * - ArmedCovers: then cq_armed is set and no later than the earliest
 *   (the KASSERT at the end of clockintr_dispatch).
 * - NoEarly: no event runs before its time.
 * - CancelSticks: a cancelled event stays off its queue until it is
 *   scheduled again, even when its callback asked to run again.
 *
 * Variants (Variant), each breaking one rule and failing a property:
 *   "code"        the code;
 *   "noipi"       a schedule from another CPU does not kick (Covered);
 *   "norecheck"   the dispatch runs the head without comparing its time
 *                 with the clock, as after a spurious interrupt (NoEarly);
 *   "noignore"    the callback's request to run again is honoured even
 *                 after a cancel (CancelSticks);
 *   "stalerearm"  the dispatch rearms for the earliest event as it was
 *                 when it last took one off the queue, before running
 *                 it without the lock: what another CPU scheduled
 *                 meanwhile, not kicking a dispatching CPU, is
 *                 forgotten (Covered).
 *)
EXTENDS Integers, FiniteSets, TLC

CONSTANTS CPUs, Events, Threads, MaxT, Rounds, Spurious, Variant, NONE

VARIABLES now, bind, q, exp, hw, armed, intr, kick, lock, running,
          ignore, req, hpc, snap, pc, op, tcpu, rounds, spur, early,
          cancelled

vars == <<now, bind, q, exp, hw, armed, intr, kick, lock, running, ignore,
          req, hpc, snap, pc, op, tcpu, rounds, spur, early, cancelled>>

Pend(c) == {e \in Events : q[e] = c}
MinExp(c) == CHOOSE x \in {exp[e] : e \in Pend(c)} :
                 \A e \in Pend(c) : x <= exp[e]
Head(c) == CHOOSE e \in Pend(c) : exp[e] = MinExp(c)
Dispatching(c) == hpc[c] # "h0"

Init ==
    /\ now = 0
    /\ bind \in [Events -> CPUs]
    /\ q = [e \in Events |-> NONE]
    /\ exp = [e \in Events |-> 0]
    /\ hw = [c \in CPUs |-> -1]
    /\ armed = [c \in CPUs |-> -1]
    /\ intr = [c \in CPUs |-> FALSE]
    /\ kick = [c \in CPUs |-> FALSE]
    /\ lock = [c \in CPUs |-> NONE]
    /\ running = [c \in CPUs |-> NONE]
    /\ ignore = [c \in CPUs |-> FALSE]
    /\ req = [c \in CPUs |-> -1]
    /\ hpc = [c \in CPUs |-> "h0"]
    /\ snap = [c \in CPUs |-> -1]
    /\ pc = [t \in Threads |-> "idle"]
    /\ op = [t \in Threads |-> <<NONE, "none", 0>>]
    /\ tcpu = [t \in Threads |-> NONE]
    /\ rounds = [t \in Threads |-> Rounds]
    /\ spur = 0
    /\ early = FALSE
    /\ cancelled = [e \in Events |-> FALSE]

(* ---------------- threads: schedule and cancel ---------------- *)

Begin(t) ==
    /\ pc[t] = "idle" /\ rounds[t] > 0
    /\ \E e \in Events, k \in {"sched", "cancel"}, x \in now..MaxT,
          c \in CPUs :
         /\ op' = [op EXCEPT ![t] = <<e, k, x>>]
         /\ tcpu' = [tcpu EXCEPT ![t] = c]
    /\ pc' = [pc EXCEPT ![t] = "lock"]
    /\ rounds' = [rounds EXCEPT ![t] = @ - 1]
    /\ UNCHANGED <<now, bind, q, exp, hw, armed, intr, kick, lock, running,
                   ignore, req, hpc, snap, spur, early, cancelled>>

Lock(t) ==
    LET c == bind[op[t][1]] IN
    /\ pc[t] = "lock" /\ lock[c] = NONE
    /\ lock' = [lock EXCEPT ![c] = t]
    /\ pc' = [pc EXCEPT ![t] = op[t][2]]
    /\ UNCHANGED <<now, bind, q, exp, hw, armed, intr, kick, running, ignore,
                   req, hpc, snap, op, tcpu, rounds, spur, early, cancelled>>

Schedule(t) ==
    LET e == op[t][1]  x == op[t][3]  c == bind[e]
        newq == [q EXCEPT ![e] = c]
        newexp == [exp EXCEPT ![e] = x]
        isHead == \A f \in Events : newq[f] = c => newexp[f] >= x
        cover == isHead /\ ~Dispatching(c) /\ (armed[c] = -1 \/ x < armed[c])
    IN
    /\ pc[t] = "sched"
    /\ q' = newq /\ exp' = newexp
    /\ cancelled' = [cancelled EXCEPT ![e] = FALSE]
    /\ ignore' = IF running[c] = e THEN [ignore EXCEPT ![c] = TRUE] ELSE ignore
    /\ IF ~cover THEN UNCHANGED <<hw, armed, kick>>
       ELSE IF tcpu[t] = c
       THEN /\ hw' = [hw EXCEPT ![c] = x]           \* clockqueue_rearm
            /\ armed' = [armed EXCEPT ![c] = x]
            /\ UNCHANGED kick
       ELSE /\ armed' = [armed EXCEPT ![c] = x]     \* taken as armed
            /\ kick' = IF Variant = "noipi" THEN kick
                       ELSE [kick EXCEPT ![c] = TRUE]
            /\ UNCHANGED hw
    /\ lock' = [lock EXCEPT ![c] = NONE]
    /\ pc' = [pc EXCEPT ![t] = "idle"]
    /\ UNCHANGED <<now, bind, intr, running, req, hpc, snap, op, tcpu, rounds,
                   spur, early>>

Cancel(t) ==
    LET e == op[t][1]  c == bind[e] IN
    /\ pc[t] = "cancel"
    /\ q' = [q EXCEPT ![e] = NONE]
    /\ cancelled' = [cancelled EXCEPT ![e] = TRUE]
    /\ ignore' = IF running[c] = e THEN [ignore EXCEPT ![c] = TRUE] ELSE ignore
    /\ lock' = [lock EXCEPT ![c] = NONE]
    /\ pc' = [pc EXCEPT ![t] = "idle"]
    /\ UNCHANGED <<now, bind, exp, hw, armed, intr, kick, running, req, hpc,
                   snap, op, tcpu, rounds, spur, early>>

(* ---------------- the dispatch on each CPU ---------------- *)

\* An interrupt or a kick (whose handler fires the timer at once: the
\* deadline it was set for is gone).
Enter(c) ==
    /\ hpc[c] = "h0" /\ (intr[c] \/ kick[c]) /\ lock[c] = NONE
    /\ lock' = [lock EXCEPT ![c] = "H"]
    /\ hw' = IF kick[c] THEN [hw EXCEPT ![c] = -1] ELSE hw
    /\ intr' = [intr EXCEPT ![c] = FALSE]
    /\ kick' = [kick EXCEPT ![c] = FALSE]
    /\ armed' = [armed EXCEPT ![c] = -1]
    /\ snap' = [snap EXCEPT ![c] = IF Pend(c) = {} THEN -1 ELSE MinExp(c)]
    /\ hpc' = [hpc EXCEPT ![c] = "h1"]
    /\ UNCHANGED <<now, bind, q, exp, running, ignore, req, pc, op, tcpu,
                   rounds, spur, early, cancelled>>

\* Nothing due: rearm for the earliest left (none: leave the timer).
Rearm(c) ==
    LET target == IF Pend(c) = {} THEN -1
                  ELSE IF Variant = "stalerearm" THEN snap[c]
                  ELSE MinExp(c)
    IN
    /\ hpc[c] = "h1"
    /\ IF Pend(c) = {} THEN TRUE
       ELSE Variant # "norecheck" /\ MinExp(c) > now
    /\ IF target = -1 THEN UNCHANGED hw
       ELSE hw' = [hw EXCEPT ![c] = target]
    /\ armed' = [armed EXCEPT ![c] = target]
    /\ lock' = [lock EXCEPT ![c] = NONE]
    /\ hpc' = [hpc EXCEPT ![c] = "h0"]
    /\ UNCHANGED <<now, bind, q, exp, intr, kick, running, ignore, req, snap,
                   pc, op, tcpu, rounds, spur, early, cancelled>>

\* Run the earliest; the lock is given up meanwhile.
Fire(c) ==
    /\ hpc[c] = "h1" /\ Pend(c) # {}
    /\ (Variant = "norecheck" \/ MinExp(c) <= now)
    /\ LET e == Head(c) IN
       /\ early' = (early \/ exp[e] > now)
       /\ q' = [q EXCEPT ![e] = NONE]
       /\ running' = [running EXCEPT ![c] = e]
       /\ snap' = [snap EXCEPT ![c] =
             IF Pend(c) \ {e} = {} THEN -1
             ELSE CHOOSE x \in {exp[f] : f \in Pend(c) \ {e}} :
                      \A f \in Pend(c) \ {e} : x <= exp[f]]
    /\ lock' = [lock EXCEPT ![c] = NONE]
    /\ hpc' = [hpc EXCEPT ![c] = "h2"]
    /\ UNCHANGED <<now, bind, exp, hw, armed, intr, kick, ignore, req,
                   pc, op, tcpu, rounds, spur, cancelled>>

Callback(c) ==
    /\ hpc[c] = "h2"
    /\ \E r \in {-1} \cup ((now + 1)..MaxT) : req' = [req EXCEPT ![c] = r]
    /\ hpc' = [hpc EXCEPT ![c] = "h3"]
    /\ UNCHANGED <<now, bind, q, exp, hw, armed, intr, kick, lock, running,
                   ignore, snap, pc, op, tcpu, rounds, spur, early, cancelled>>

Return(c) ==
    LET e == running[c]
        again == req[c] # -1 /\ (Variant = "noignore" \/ ~ignore[c])
    IN
    /\ hpc[c] = "h3" /\ lock[c] = NONE
    /\ lock' = [lock EXCEPT ![c] = "H"]
    /\ running' = [running EXCEPT ![c] = NONE]
    /\ ignore' = [ignore EXCEPT ![c] = FALSE]
    /\ q' = IF again THEN [q EXCEPT ![e] = c] ELSE q
    /\ exp' = IF again THEN [exp EXCEPT ![e] = req[c]] ELSE exp
    /\ req' = [req EXCEPT ![c] = -1]
    /\ hpc' = [hpc EXCEPT ![c] = "h1"]
    /\ UNCHANGED <<now, bind, hw, armed, intr, kick, snap, pc, op, tcpu,
                   rounds, spur, early, cancelled>>

(* ---------------- hardware and time ---------------- *)

HwFire(c) ==
    /\ hw[c] # -1 /\ now >= hw[c]
    /\ intr' = [intr EXCEPT ![c] = TRUE]
    /\ hw' = [hw EXCEPT ![c] = -1]
    /\ UNCHANGED <<now, bind, q, exp, armed, kick, lock, running, ignore, req,
                   hpc, snap, pc, op, tcpu, rounds, spur, early, cancelled>>

SpuriousIntr(c) ==
    /\ spur < Spurious /\ ~intr[c]
    /\ intr' = [intr EXCEPT ![c] = TRUE]
    /\ spur' = spur + 1
    /\ UNCHANGED <<now, bind, q, exp, hw, armed, kick, lock, running, ignore,
                   req, hpc, snap, pc, op, tcpu, rounds, early, cancelled>>

\* Time passes; a timer fires when due (its dispatch may come late).
Tick ==
    /\ now < MaxT
    /\ \A c \in CPUs : hw[c] = -1 \/ hw[c] > now
    /\ now' = now + 1
    /\ UNCHANGED <<bind, q, exp, hw, armed, intr, kick, lock, running, ignore,
                   req, hpc, snap, pc, op, tcpu, rounds, spur, early,
                   cancelled>>

Next ==
    \/ \E t \in Threads : Begin(t) \/ Lock(t) \/ Schedule(t) \/ Cancel(t)
    \/ \E c \in CPUs : Enter(c) \/ Rearm(c) \/ Fire(c) \/ Callback(c)
                       \/ Return(c) \/ HwFire(c) \/ SpuriousIntr(c)
    \/ Tick

Spec == Init /\ [][Next]_vars

(* ---------------- properties ---------------- *)

AtRest(c) == lock[c] = NONE /\ hpc[c] = "h0" /\ Pend(c) # {}

Covered ==
    \A c \in CPUs :
        AtRest(c) => \/ hw[c] # -1 /\ hw[c] <= MinExp(c)
                     \/ intr[c] \/ kick[c]

ArmedCovers ==
    \A c \in CPUs : AtRest(c) => armed[c] # -1 /\ armed[c] <= MinExp(c)

NoEarly == ~early

CancelSticks ==
    \A e \in Events : cancelled[e] => q[e] = NONE
=============================================================================
