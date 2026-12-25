------------------------------ MODULE SchedPri ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The priority a CPU is said to run at (spc_curpriority) while the
 * priority of the LWP on it changes (sys/kern/kern_synch.c:
 * sched_changepri, sched_lendpri, sched_repri, nextlwp, mi_switch;
 * kern_runq.c: sched_resched_cpu; kern_sleepq.c: sleepq_remove).
 *
 * An LWP that wakes up preempts the LWP on the CPU if its priority is
 * higher than spc_curpriority.  nextlwp() sets that when it picks an
 * LWP; sched_repri() when the priority of the LWP changes later, by
 * sched_setscheduler(2), by age, or because it is lent one or gives one
 * back.  An LWP with a real-time priority must never wait for one with
 * a lower priority: the kernel does not divide the time of SCHED_FIFO,
 * so nothing else would end the wait.
 *
 * One CPU, the LWPs "a" and "b", the idle LWP, and a soft interrupt "s"
 * that borrows the CPU from the LWP it interrupts: it is LSONPROC and
 * may be lent a priority, but ci_onproc stays, and when it is done the
 * LWP below goes on without nextlwp().  Priorities 1 and 2 share time,
 * 3 and 4 are real-time, 5 and 6 those of the soft interrupt.
 *
 * Locks: "L" is spc_lwplock, the lock of an LWP that is LSONPROC; "Q"
 * spc_mutex, that of one on the run queue; "S" that of a sleep queue.
 *
 * Steps and the code:
 *   Switch    lwp_lock(l), spc_lock, mi_switch() up to and with
 *             nextlwp(): the old LWP goes on the queue, unless it sleeps
 *   Mid       ci_onproc = newl, and the locks dropped
 *   Sleep     sleepq_enqueue(); the lock of the sleep queue may then be
 *             dropped before mi_switch(), as turnstile_lendpri() does
 *   Wake      sleepq_remove(): on the run queue and sched_resched_cpu(),
 *             or, if the LWP has not switched away yet, LSONPROC again
 *   Change    lwp_changepri() or lwp_lendpri() by another CPU or by the
 *             LWP itself, up to spc_lock in sched_repri() if LSONPROC
 *   Repri     the rest of sched_repri()
 *   Borrow, Return  a soft interrupt starts and ends
 *
 * Checked, when neither lock is held and the CPU is not on its way into
 * mi_switch():
 * - Current: spc_curpriority is the priority of ci_onproc.
 * - Prompt: if an LWP with a real-time priority higher than that is on
 *   the run queue, ci_want_resched is set.
 *
 * Variants (Variant), each of which breaks the property named:
 *   "code"    the code;
 *   "stale"   spc_curpriority is set by nextlwp() alone, as it was
 *             before (Current; and Prompt);
 *   "soft"    sched_repri() does not ask if the LWP is ci_onproc
 *             (Current; and Prompt);
 *   "early"   it looks at ci_onproc before it has spc_mutex (Current);
 *   "class"   it looks at the run queue only if the LWP is real-time
 *             after the change (Prompt).
 *
 * Left out: that a soft interrupt may block and then runs as an LWP of
 * its own, more CPUs, and that LWPs that share time wait for the end of
 * the time slice, which sched_tick() sees to.
 *)
EXTENDS Naturals

CONSTANT Variant

Lwps == {"a", "b"}
Soft == "s"
Idle == "idle"
None == "none"
Rt == {3, 4}

Max(S) == IF S = {} THEN 0 ELSE CHOOSE x \in S : \A y \in S : y <= x

VARIABLES
    stat,	\* l_stat: "onproc", "run", "sleep"
    pri,	\* lwp_eprio() of each LWP and of the soft interrupt
    on,		\* ci_onproc
    cur,	\* spc_curpriority; 0 is PRI_IDLE
    want,	\* ci_want_resched
    soft,	\* a soft interrupt has borrowed the CPU
    L, Q,	\* locks: free or who has them
    cpc, new,	\* the CPU: "run", "asleep" or "mid"; the next LWP
    chg, seen	\* Change .. Repri: the LWP, and ci_onproc for "early"

vars == <<stat, pri, on, cur, want, soft, L, Q, cpc, new, chg, seen>>

Init ==
    /\ stat = [l \in Lwps |-> IF l = "a" THEN "onproc" ELSE "run"]
    /\ pri = [l \in Lwps \cup {Soft} |-> IF l = Soft THEN 5 ELSE 1]
    /\ on = "a" /\ cur = 1 /\ want = FALSE /\ soft = FALSE
    /\ L = None /\ Q = None
    /\ cpc = "run" /\ new = None /\ chg = None /\ seen = None

Queue(s) == {l \in Lwps : s[l] = "run"}
MaxQueued(s, p) == Max({p[l] : l \in Queue(s)})

\* The old LWP is locked by L, or by S if it is asleep; the idle LWP by L.
Switch ==
    /\ ~soft /\ Q = None
    /\ \/ cpc = "run" /\ L = None
       \/ cpc = "asleep" /\ (stat[on] = "sleep" \/ L = None)
    /\ LET yields == on # Idle /\ stat[on] = "onproc"
           s == IF yields THEN [stat EXCEPT ![on] = "run"] ELSE stat
           top == MaxQueued(s, pri)
       IN \E n \in IF Queue(s) = {} THEN {Idle}
                   ELSE {l \in Queue(s) : pri[l] = top} :
            /\ new' = n
            /\ stat' = IF n = Idle THEN s ELSE [s EXCEPT ![n] = "onproc"]
            /\ cur' = top
            /\ L' = IF yields \/ on = Idle THEN "cpu" ELSE L
    /\ want' = FALSE
    /\ Q' = "cpu"
    /\ cpc' = "mid"
    /\ UNCHANGED <<pri, on, soft, chg, seen>>

Mid ==
    /\ cpc = "mid"
    /\ on' = new
    /\ new' = None
    /\ Q' = None
    /\ L' = IF L = "cpu" THEN None ELSE L
    /\ cpc' = "run"
    /\ UNCHANGED <<stat, pri, cur, want, soft, chg, seen>>

Sleep ==
    /\ cpc = "run" /\ ~soft /\ on # Idle /\ L = None
    /\ stat' = [stat EXCEPT ![on] = "sleep"]
    /\ cpc' = "asleep"
    /\ UNCHANGED <<pri, on, cur, want, soft, L, Q, new, chg, seen>>

Wake(l) ==
    /\ stat[l] = "sleep"
    /\ IF on = l /\ cpc = "asleep"
       THEN /\ stat' = [stat EXCEPT ![l] = "onproc"]
            /\ UNCHANGED want
       ELSE /\ Q = None
            /\ stat' = [stat EXCEPT ![l] = "run"]
            /\ want' = (want \/ pri[l] > cur)
    /\ UNCHANGED <<pri, on, cur, soft, L, Q, cpc, new, chg, seen>>

Pris(l) == IF l = Soft THEN {5, 6} ELSE 1..4

Change(l) ==
    /\ chg = None
    /\ \E p \in Pris(l) \ {pri[l]} :
        /\ pri' = [pri EXCEPT ![l] = p]
        /\ \/ /\ IF l = Soft THEN soft ELSE stat[l] = "onproc"
              /\ L = None
              /\ L' = "chg" /\ chg' = l /\ seen' = on
              /\ UNCHANGED want
           \/ /\ l # Soft /\ stat[l] = "run"
              /\ Q = None
              /\ want' = (want \/ p > cur)
              /\ UNCHANGED <<L, chg, seen>>
           \/ /\ l # Soft /\ stat[l] = "sleep"
              /\ UNCHANGED <<L, chg, seen, want>>
    /\ UNCHANGED <<stat, on, cur, soft, Q, cpc, new>>

Repri ==
    /\ chg # None /\ Q = None
    /\ LET is == IF Variant = "soft" THEN TRUE
                 ELSE (IF Variant = "early" THEN seen ELSE on) = chg
           c == IF is /\ Variant # "stale" THEN pri[chg] ELSE cur
           top == MaxQueued(stat, pri)
           look == pri[chg] >= 3 \/ (top >= 3 /\ Variant # "class")
       IN /\ cur' = c
          /\ want' = (want \/ (look /\ top > c))
    /\ L' = None /\ chg' = None /\ seen' = None
    /\ UNCHANGED <<stat, pri, on, soft, Q, cpc, new>>

\* Interrupts are blocked while the CPU holds one of the locks.
Borrow ==
    /\ cpc = "run" /\ ~soft
    /\ soft' = TRUE
    /\ pri' = [pri EXCEPT ![Soft] = 5]
    /\ UNCHANGED <<stat, on, cur, want, L, Q, cpc, new, chg, seen>>

\* What lent it a priority has to be let go first.
Return ==
    /\ soft /\ chg # Soft
    /\ soft' = FALSE
    /\ UNCHANGED <<stat, pri, on, cur, want, L, Q, cpc, new, chg, seen>>

Next ==
    \/ Switch \/ Mid \/ Sleep \/ Repri \/ Borrow \/ Return
    \/ \E l \in Lwps : Wake(l)
    \/ \E l \in Lwps \cup {Soft} : Change(l)

Spec == Init /\ [][Next]_vars

Quiet == L = None /\ Q = None /\ cpc = "run"
OnPri == IF on = Idle THEN 0 ELSE pri[on]

Current == Quiet => cur = OnPri

Prompt ==
    Quiet => \A l \in Queue(stat) :
        (pri[l] \in Rt /\ pri[l] > OnPri) => want
=============================================================================
