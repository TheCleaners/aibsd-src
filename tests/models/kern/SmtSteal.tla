------------------------------- MODULE SmtSteal -------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Where CPU-bound LWPs run on CPUs with SMT (kern_runq.c): no hardware
 * thread idles for ever while LWPs wait, a core does not run two while
 * another core's first thread idles, and LWPs stop moving.
 *
 * Each core has a first SMT thread (1st class) and a second.  Each CPU
 * runs at most one LWP and queues others.  The LWPs never sleep: they
 * move only at the yield that ends each time slice, or when an idle CPU
 * takes one waiting behind a running LWP.  Being alike, they are
 * counted, not named.  An idle CPU may stop its clock (tickless idle);
 * it then goes round its idle loop only when something wakes it.
 *
 * - sched_preempted(): an LWP that yields on a second thread goes to an
 *   idle first thread, its own core's first, else any; one that yields
 *   on a first thread stays.
 * - sched_idle(): an idle CPU takes a waiting LWP from a sibling, then
 *   from any CPU (a second thread half as often as a first, a timing
 *   the model leaves out).  Only LWPs waiting behind a running one: an
 *   LWP just handed to a CPU is cache-hot to these gentle catches, and
 *   its new CPU runs it at once.
 * - sched_kick_idle(): at each sched_tick() a CPU with LWPs waiting
 *   wakes an idle CPU.
 *
 * Dispatch, yield and the wake are weakly fair; each idle CPU's take is
 * strongly fair (it looks again each time round its idle loop, and a
 * waiting LWP is out of its queue only for the instant of a switch).
 * From every placement of N LWPs (queues up to MaxQ0 deep at the start):
 * - WorkConserving: eventually no CPU idles while an LWP waits;
 * - Spread: eventually no core runs two LWPs while another core's first
 *   thread idles;
 * - Settles: eventually no LWP moves.
 *
 * Fails (checked by hand, Variant or Wake changed in a .cfg):
 *   Variant "old"      a second thread takes only from its own core, as
 *                      before: WorkConserving, once every first thread
 *                      is busy, a core runs two LWPs with more waiting
 *                      and another core's second thread idles (2 cores
 *                      with 4 LWPs, 3 with 5);
 *   Variant "guard"    a second thread takes from other cores only while
 *                      no first thread is idle: WorkConserving with
 *                      tickless idle, when the wake keeps finding the
 *                      second thread and the first sleeps on;
 *   Variant "nopush"   a second thread keeps its LWP at a yield: Spread;
 *   Variant "pingpong" a first thread hands its LWP to an idle second
 *                      thread even with none waiting: Settles (and
 *                      Spread);
 *   Wake "none"        tickless idle without sched_kick_idle():
 *                      WorkConserving.
 * Holds as well: Variant "firstpush" (a first thread with LWPs waiting
 * hands the running one to an idle second thread: the same result from
 * the busy side, at the cost of a search at every yield) and Wake "tick"
 * (idle CPUs that keep their clock).
 *)
EXTENDS Integers, FiniteSets

CONSTANTS Cores, N, Variant,
          MaxQ0,  \* deepest initial queue (N = all)
          Wake    \* "kick" (code), "tick", "none"

CPUs == Cores \X {0, 1}
First(c) == c[2] = 0
Sib(c) == <<c[1], 1 - c[2]>>

VARIABLES run, q, mig, asleep  \* asleep: idle with its tick stopped

vars == <<run, q, mig, asleep>>

RECURSIVE SumF(_, _)
SumF(f, S) == IF S = {} THEN 0
              ELSE LET x == CHOOSE x \in S : TRUE IN f[x] + SumF(f, S \ {x})

Idle(c) == run[c] = 0 /\ q[c] = 0
IdleFirst == {c \in CPUs : First(c) /\ Idle(c)}

TypeOK ==
    /\ run \in [CPUs -> 0..1]
    /\ q \in [CPUs -> 0..N]
    /\ SumF(run, CPUs) + SumF(q, CPUs) = N
    /\ asleep \in [CPUs -> BOOLEAN]
    /\ \A c \in CPUs : asleep[c] => Idle(c)
    /\ Wake = "tick" => \A c \in CPUs : ~asleep[c]

\* Every placement of N LWPs; a CPU with a queue runs one of them.
Init ==
    /\ run \in [CPUs -> 0..1]
    /\ q \in [CPUs -> 0..MaxQ0]
    /\ \A c \in CPUs : q[c] > 0 => run[c] = 1
    /\ SumF(run, CPUs) + SumF(q, CPUs) = N
    /\ asleep \in [CPUs -> BOOLEAN]
    /\ \A c \in CPUs : asleep[c] => Idle(c)
    /\ Wake = "tick" => \A c \in CPUs : ~asleep[c]
    /\ mig = FALSE

\* An idle-but-for-its-queue CPU runs the next queued LWP.
Dispatch(c) ==
    /\ run[c] = 0 /\ q[c] > 0
    /\ run' = [run EXCEPT ![c] = 1]
    /\ q' = [q EXCEPT ![c] = @ - 1]
    /\ mig' = FALSE
    /\ UNCHANGED asleep

\* End of a time slice (4.4BSD forces a yield each round-robin period,
\* queue or not).  sched_preempted() moves the LWP only off a second
\* thread: to its own core's first thread if idle, else to any idle
\* first thread.  Otherwise the yield only rotates this CPU's queue,
\* which changes no count here, so it is not an action.
Preempt(c) ==
    /\ run[c] = 1
    /\ LET to == IF ~First(c)
                 THEN IF Variant = "nopush" THEN {}
                      ELSE IF Idle(Sib(c)) THEN {Sib(c)} ELSE IdleFirst
                 ELSE IF Variant = "firstpush" /\ q[c] > 0
                      THEN {d \in CPUs : ~First(d) /\ Idle(d)}
                 ELSE IF Variant = "pingpong"
                      THEN {d \in CPUs : ~First(d) /\ Idle(d)}
                 ELSE {}
       IN \E t \in to :
          /\ run' = [run EXCEPT ![c] = 0]
          /\ q' = [q EXCEPT ![t] = @ + 1]
          /\ mig' = TRUE
          /\ asleep' = [asleep EXCEPT ![t] = FALSE]  \* the move wakes it

\* Where idle CPU c may take a queued LWP from (sched_idle).  Only LWPs
\* waiting behind a running one: an LWP just handed to an idle CPU is
\* cache-hot (lwp_cache_hot(); idle CPUs catch gently) and its new CPU
\* dispatches it at once.
Waits(d) == run[d] = 1 /\ q[d] > 0
Sources(c) ==
    LET sib == IF Waits(Sib(c)) THEN {Sib(c)} ELSE {}
        any == {d \in CPUs : d # c /\ Waits(d)}
    IN IF sib # {} THEN sib
       ELSE IF First(c) THEN any
       ELSE IF Variant = "old" THEN {}
       ELSE IF Variant = "guard" /\ IdleFirst # {} THEN {}
       ELSE any

Steal(c) ==
    /\ Idle(c)
    /\ ~asleep[c]
    /\ \E d \in Sources(c) :
       /\ q' = [q EXCEPT ![d] = @ - 1, ![c] = 1]
       /\ UNCHANGED <<run, asleep>>
       /\ mig' = TRUE

\* An idle CPU stops its tick: it runs its idle loop (and so steals) only
\* when something wakes it.
Sleep(c) ==
    /\ Wake # "tick"
    /\ Idle(c) /\ ~asleep[c]
    /\ asleep' = [asleep EXCEPT ![c] = TRUE]
    /\ UNCHANGED <<run, q, mig>>

\* At its sched_tick, a busy CPU with LWPs waiting wakes a sleeping idle
\* CPU (sched_resched_cpu: IPI; the idle loop then runs sched_idle()).
Kick(d) ==
    /\ Wake = "kick"
    /\ Waits(d)
    /\ \E c \in CPUs : asleep[c] /\ asleep' = [asleep EXCEPT ![c] = FALSE]
    /\ UNCHANGED <<run, q, mig>>

\* Time passes without a move (so that "no more moves" can be observed).
Quiet ==
    /\ mig
    /\ mig' = FALSE
    /\ UNCHANGED <<run, q, asleep>>

Next ==
    \/ Quiet
    \/ \E c \in CPUs : Dispatch(c) \/ Preempt(c) \/ Steal(c) \/ Sleep(c)
                       \/ Kick(c)

Fairness ==
    /\ WF_vars(Quiet)
    /\ \A c \in CPUs : WF_vars(Dispatch(c)) /\ WF_vars(Preempt(c))
                       /\ SF_vars(Steal(c)) /\ WF_vars(Kick(c))

Spec == Init /\ [][Next]_vars /\ Fairness

\* An LWP waits while another runs on its CPU.
Waiting == \E d \in CPUs : Waits(d)
WorkConserving == <>[](~(Waiting /\ \E c \in CPUs : Idle(c)))
Spread == <>[](~(\E k1, k2 \in Cores :
                   /\ k1 # k2
                   /\ run[<<k1, 0>>] = 1 /\ run[<<k1, 1>>] = 1
                   /\ Idle(<<k2, 0>>)))
Settles == <>[](~mig)
=============================================================================
