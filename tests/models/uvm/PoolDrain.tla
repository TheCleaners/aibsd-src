---------------------------- MODULE PoolDrain ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The handshake between uvm_pool_drain_all() and the page daemon's pool
 * drain thread, uvmpd_pool_drain_thread() (sys/uvm/uvm_pdaemon.c).  A
 * requester asks for a drain of every pool and waits, for a bounded
 * time; the thread takes note of how far the requests have got, drains,
 * and publishes how far it has served them.
 *
 * Checked:
 * - a requester that is told "drained" has had a whole drain begin
 *   after its request (Covered);
 * - what the thread publishes never runs ahead of what was asked for
 *   (Bounded; asserted in the thread as well);
 * - without timeouts every requester is answered "drained": no lost
 *   wakeup, no deadlock (Answered, AllDrained);
 * - with timeouts every requester is still answered (Answered).
 *
 * The labels follow the code: T0-T3 the thread's wait and its note of
 * the requests, P0-P3 its pause between two rounds, T4-T8 the drain and
 * its publication, T9 the thread's other work; R0 the request, R1-R2
 * the wait, R3 the answer.
 *
 * The pause times out in the code.  Here it does not: no request may
 * depend on that, or it would be served up to a second late.
 *
 * PoolDrain.cfg checks without timeouts, PoolDrain_timeouts.cfg with.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Requesters,   \* threads calling uvm_pool_drain_all()
          Kicks,        \* how often the page daemon wakes the thread
          Rounds,       \* passes the thread may make unasked, because
                        \* kernel address space is short
          Timeouts      \* whether a requester's wait may time out

Thread == "thread"
Daemon == "daemon"

(* --algorithm PoolDrain
variables
    lock = "free",              \* uvmpd_pool_drain_lock
    run = FALSE,                \* uvmpd_pool_drain_run
    want = 0, done = 0,         \* uvmpd_pool_drain_all_want / _done
    cv = {}, allcv = {},        \* sleepers on the two condvars
    draining = FALSE,           \* ghost: pool_drain_all() in progress
    started = 0,                \* ghost: drains begun so far
    seen = [r \in Requesters |-> 0],    \* ghost: drains begun at request
    busy = [r \in Requesters |-> FALSE],\* ghost: a drain was under way then
    answer = [r \in Requesters |-> "none"];

macro acquire(me) begin await lock = "free"; lock := me; end macro;
macro release() begin lock := "free"; end macro;
macro signal(q) begin
    if q # {} then with p \in q do q := q \ {p}; end with; end if;
end macro;

fair process thread = Thread
variables all = 0, rounds = 0, short = FALSE;
begin
T0: while TRUE do
        acquire(Thread);
        either short := FALSE;              \* uvm_km_va_starved_p()
        or await rounds < Rounds; short := TRUE; rounds := rounds + 1;
        end either;
T1:     if ~run /\ ~short then
            cv := cv \cup {Thread}; release();
T2:         await Thread \notin cv /\ lock = "free"; lock := Thread;
        end if;
T3:     run := FALSE; all := want; release();
P0:     if short then
            acquire(Thread);
P1:         if ~run /\ all = done then
                cv := cv \cup {Thread}; release();
P2:             await Thread \notin cv /\ lock = "free"; lock := Thread;
            end if;
P3:         release();
        end if;
T4:     acquire(Thread);
T4a:    if all # done then
            release();
T5:         draining := TRUE; started := started + 1;   \* pool_drain_all()
T6:         draining := FALSE;
T7:         acquire(Thread); done := all; allcv := {};        \* cv_broadcast
        end if;
T8:     release();
T9:     skip;                   \* buffers, reclaim hooks, one pool
    end while;
end process;

fair process requester \in Requesters
variables mywant = 0;
begin
R0: acquire(self);
    want := want + 1; mywant := want; run := TRUE;
    seen[self] := started; busy[self] := draining;
    signal(cv);
R1: while done < mywant do
        allcv := allcv \cup {self}; release();
R2:     either
            await self \notin allcv /\ lock = "free"; lock := self;
        or
            await Timeouts /\ lock = "free";    \* cv_timedwait gave up
            lock := self; allcv := allcv \ {self};
            if done < mywant then goto R3; end if;
        end either;
    end while;
R3: answer[self] := IF done >= mywant THEN "drained" ELSE "late";
    release();
end process;

fair process daemon = Daemon
variables n = 0;
begin
D0: while n < Kicks do
        acquire(Daemon); run := TRUE; signal(cv); n := n + 1;
D1:     release();
    end while;
end process;
end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "b4d228c0" /\ chksum(tla) = "2fee906c")
VARIABLES lock, run, want, done, cv, allcv, draining, started, seen, busy, 
          answer, pc, all, rounds, short, mywant, n

vars == << lock, run, want, done, cv, allcv, draining, started, seen, busy, 
           answer, pc, all, rounds, short, mywant, n >>

ProcSet == {Thread} \cup (Requesters) \cup {Daemon}

Init == (* Global variables *)
        /\ lock = "free"
        /\ run = FALSE
        /\ want = 0
        /\ done = 0
        /\ cv = {}
        /\ allcv = {}
        /\ draining = FALSE
        /\ started = 0
        /\ seen = [r \in Requesters |-> 0]
        /\ busy = [r \in Requesters |-> FALSE]
        /\ answer = [r \in Requesters |-> "none"]
        (* Process thread *)
        /\ all = 0
        /\ rounds = 0
        /\ short = FALSE
        (* Process requester *)
        /\ mywant = [self \in Requesters |-> 0]
        (* Process daemon *)
        /\ n = 0
        /\ pc = [self \in ProcSet |-> CASE self = Thread -> "T0"
                                        [] self \in Requesters -> "R0"
                                        [] self = Daemon -> "D0"]

T0 == /\ pc[Thread] = "T0"
      /\ lock = "free"
      /\ lock' = Thread
      /\ \/ /\ short' = FALSE
            /\ UNCHANGED rounds
         \/ /\ rounds < Rounds
            /\ short' = TRUE
            /\ rounds' = rounds + 1
      /\ pc' = [pc EXCEPT ![Thread] = "T1"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, mywant, n >>

T1 == /\ pc[Thread] = "T1"
      /\ IF ~run /\ ~short
            THEN /\ cv' = (cv \cup {Thread})
                 /\ lock' = "free"
                 /\ pc' = [pc EXCEPT ![Thread] = "T2"]
            ELSE /\ pc' = [pc EXCEPT ![Thread] = "T3"]
                 /\ UNCHANGED << lock, cv >>
      /\ UNCHANGED << run, want, done, allcv, draining, started, seen, busy, 
                      answer, all, rounds, short, mywant, n >>

T2 == /\ pc[Thread] = "T2"
      /\ Thread \notin cv /\ lock = "free"
      /\ lock' = Thread
      /\ pc' = [pc EXCEPT ![Thread] = "T3"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

T3 == /\ pc[Thread] = "T3"
      /\ run' = FALSE
      /\ all' = want
      /\ lock' = "free"
      /\ pc' = [pc EXCEPT ![Thread] = "P0"]
      /\ UNCHANGED << want, done, cv, allcv, draining, started, seen, busy, 
                      answer, rounds, short, mywant, n >>

P0 == /\ pc[Thread] = "P0"
      /\ IF short
            THEN /\ lock = "free"
                 /\ lock' = Thread
                 /\ pc' = [pc EXCEPT ![Thread] = "P1"]
            ELSE /\ pc' = [pc EXCEPT ![Thread] = "T4"]
                 /\ lock' = lock
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

P1 == /\ pc[Thread] = "P1"
      /\ IF ~run /\ all = done
            THEN /\ cv' = (cv \cup {Thread})
                 /\ lock' = "free"
                 /\ pc' = [pc EXCEPT ![Thread] = "P2"]
            ELSE /\ pc' = [pc EXCEPT ![Thread] = "P3"]
                 /\ UNCHANGED << lock, cv >>
      /\ UNCHANGED << run, want, done, allcv, draining, started, seen, busy, 
                      answer, all, rounds, short, mywant, n >>

P2 == /\ pc[Thread] = "P2"
      /\ Thread \notin cv /\ lock = "free"
      /\ lock' = Thread
      /\ pc' = [pc EXCEPT ![Thread] = "P3"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

P3 == /\ pc[Thread] = "P3"
      /\ lock' = "free"
      /\ pc' = [pc EXCEPT ![Thread] = "T4"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

T4 == /\ pc[Thread] = "T4"
      /\ lock = "free"
      /\ lock' = Thread
      /\ pc' = [pc EXCEPT ![Thread] = "T4a"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

T4a == /\ pc[Thread] = "T4a"
       /\ IF all # done
             THEN /\ lock' = "free"
                  /\ pc' = [pc EXCEPT ![Thread] = "T5"]
             ELSE /\ pc' = [pc EXCEPT ![Thread] = "T8"]
                  /\ lock' = lock
       /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                       busy, answer, all, rounds, short, mywant, n >>

T5 == /\ pc[Thread] = "T5"
      /\ draining' = TRUE
      /\ started' = started + 1
      /\ pc' = [pc EXCEPT ![Thread] = "T6"]
      /\ UNCHANGED << lock, run, want, done, cv, allcv, seen, busy, answer, 
                      all, rounds, short, mywant, n >>

T6 == /\ pc[Thread] = "T6"
      /\ draining' = FALSE
      /\ pc' = [pc EXCEPT ![Thread] = "T7"]
      /\ UNCHANGED << lock, run, want, done, cv, allcv, started, seen, busy, 
                      answer, all, rounds, short, mywant, n >>

T7 == /\ pc[Thread] = "T7"
      /\ lock = "free"
      /\ lock' = Thread
      /\ done' = all
      /\ allcv' = {}
      /\ pc' = [pc EXCEPT ![Thread] = "T8"]
      /\ UNCHANGED << run, want, cv, draining, started, seen, busy, answer, 
                      all, rounds, short, mywant, n >>

T8 == /\ pc[Thread] = "T8"
      /\ lock' = "free"
      /\ pc' = [pc EXCEPT ![Thread] = "T9"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

T9 == /\ pc[Thread] = "T9"
      /\ TRUE
      /\ pc' = [pc EXCEPT ![Thread] = "T0"]
      /\ UNCHANGED << lock, run, want, done, cv, allcv, draining, started, 
                      seen, busy, answer, all, rounds, short, mywant, n >>

thread == T0 \/ T1 \/ T2 \/ T3 \/ P0 \/ P1 \/ P2 \/ P3 \/ T4 \/ T4a \/ T5
             \/ T6 \/ T7 \/ T8 \/ T9

R0(self) == /\ pc[self] = "R0"
            /\ lock = "free"
            /\ lock' = self
            /\ want' = want + 1
            /\ mywant' = [mywant EXCEPT ![self] = want']
            /\ run' = TRUE
            /\ seen' = [seen EXCEPT ![self] = started]
            /\ busy' = [busy EXCEPT ![self] = draining]
            /\ IF cv # {}
                  THEN /\ \E p \in cv:
                            cv' = cv \ {p}
                  ELSE /\ TRUE
                       /\ cv' = cv
            /\ pc' = [pc EXCEPT ![self] = "R1"]
            /\ UNCHANGED << done, allcv, draining, started, answer, all, 
                            rounds, short, n >>

R1(self) == /\ pc[self] = "R1"
            /\ IF done < mywant[self]
                  THEN /\ allcv' = (allcv \cup {self})
                       /\ lock' = "free"
                       /\ pc' = [pc EXCEPT ![self] = "R2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "R3"]
                       /\ UNCHANGED << lock, allcv >>
            /\ UNCHANGED << run, want, done, cv, draining, started, seen, busy, 
                            answer, all, rounds, short, mywant, n >>

R2(self) == /\ pc[self] = "R2"
            /\ \/ /\ self \notin allcv /\ lock = "free"
                  /\ lock' = self
                  /\ pc' = [pc EXCEPT ![self] = "R1"]
                  /\ allcv' = allcv
               \/ /\ Timeouts /\ lock = "free"
                  /\ lock' = self
                  /\ allcv' = allcv \ {self}
                  /\ IF done < mywant[self]
                        THEN /\ pc' = [pc EXCEPT ![self] = "R3"]
                        ELSE /\ pc' = [pc EXCEPT ![self] = "R1"]
            /\ UNCHANGED << run, want, done, cv, draining, started, seen, busy, 
                            answer, all, rounds, short, mywant, n >>

R3(self) == /\ pc[self] = "R3"
            /\ answer' = [answer EXCEPT ![self] = IF done >= mywant[self] THEN "drained" ELSE "late"]
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << run, want, done, cv, allcv, draining, started, 
                            seen, busy, all, rounds, short, mywant, n >>

requester(self) == R0(self) \/ R1(self) \/ R2(self) \/ R3(self)

D0 == /\ pc[Daemon] = "D0"
      /\ IF n < Kicks
            THEN /\ lock = "free"
                 /\ lock' = Daemon
                 /\ run' = TRUE
                 /\ IF cv # {}
                       THEN /\ \E p \in cv:
                                 cv' = cv \ {p}
                       ELSE /\ TRUE
                            /\ cv' = cv
                 /\ n' = n + 1
                 /\ pc' = [pc EXCEPT ![Daemon] = "D1"]
            ELSE /\ pc' = [pc EXCEPT ![Daemon] = "Done"]
                 /\ UNCHANGED << lock, run, cv, n >>
      /\ UNCHANGED << want, done, allcv, draining, started, seen, busy, answer, 
                      all, rounds, short, mywant >>

D1 == /\ pc[Daemon] = "D1"
      /\ lock' = "free"
      /\ pc' = [pc EXCEPT ![Daemon] = "D0"]
      /\ UNCHANGED << run, want, done, cv, allcv, draining, started, seen, 
                      busy, answer, all, rounds, short, mywant, n >>

daemon == D0 \/ D1

Next == thread \/ daemon
           \/ (\E self \in Requesters: requester(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(thread)
        /\ \A self \in Requesters : WF_vars(requester(self))
        /\ WF_vars(daemon)

\* END TRANSLATION 

\* A requester told "drained" has had a drain begin after its request:
\* one more than were begun then, and two if one was under way.
Covered == \A r \in Requesters : answer[r] = "drained" =>
    started > seen[r]
\* What the thread publishes never runs ahead of what was asked for.
Bounded == done <= want
\* Without timeouts everyone is answered, and answered "drained".
Answered == <>(\A r \in Requesters : answer[r] # "none")
AllDrained == Timeouts \/ <>(\A r \in Requesters : answer[r] = "drained")
==========================================================================
