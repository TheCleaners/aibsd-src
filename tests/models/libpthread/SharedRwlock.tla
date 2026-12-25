---------------------------- MODULE SharedRwlock ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The process-shared rwlock of libpthread (pthread__rws_rdlock,
 * pthread__rws_wrlock, pthread__rws_unlock in
 * lib/libpthread/pthread_rwlock.c): one word that holds everything --
 * the writer inside (wr) or the number of readers (rd), the number of
 * writers waiting (ww), and whether anybody may sleep (wt) -- and that
 * every waiter sleeps on.
 *
 * Checked, for threads that take the lock to read or to write in any
 * order, waits that time out and waits a signal interrupts:
 * - a writer is alone inside (Exclusion);
 * - no reader gets in while a writer that was counted sleeps
 *   (WriterFirst);
 * - nobody sleeps while the lock would be given to it, unless a thread
 *   on its way will wake it: every thread finishes (Finishes);
 * - when all are done the word is 0, so destroy does not refuse
 *   (Clean).
 *
 * A futex wait compares the word and queues the thread in one step, as
 * the kernel does under the queue's lock (futex_func_wait); a wake
 * takes all sleepers off the queue in one step.  A thread waits without
 * a time limit unless it is in Timed; one in Timed may give up whenever
 * it sleeps.  A signal is a wait that ends with nothing changed; each
 * thread has Signals of them in all, since any number would hide a lost
 * wakeup.
 *
 * Labels: L1 the read of the word, L2 the choice and the
 * compare-and-swap that takes the lock, L3 the one that counts the
 * writer and sets wt, L4 the futex's compare and sleep, L5 the wakeup;
 * T1 to T3 a writer that gives up: the read, the compare-and-swap, the
 * wakeup; U1 the read in unlock, U2 the compare-and-swap, U3 the
 * wakeup.  MaxWW is what RWS_WWAIT can count.
 *
 * SharedRwlock.cfg is the code, _signals the same with other threads
 * and signals, _full with a count of writers that is full with one.
 * Kept outside the tree, to fail: an unlock that forgets the waiting
 * writers (Variant = "forget", WriterFirst), a writer that takes the
 * lock and drops wt ("dropwt", Finishes), one that gives up and stays
 * counted ("leave", Finishes) or does not wake the readers ("quiet",
 * Finishes), one that takes the lock and stays counted ("stay",
 * Finishes), and a reader that ignores a writer inside ("barge",
 * Exclusion).
 *
 * Not modelled: memory order (SharedRwlock.genmc.c), the try functions,
 * EDEADLK, the limit on readers, and a thread killed while it waits: a
 * writer killed then stays counted, and readers wait for it for ever.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Threads, Writers, Readers, Timed, Ops, Signals, MaxWW, Variant

(* --fair algorithm SharedRwlock
variables
    st = [wr |-> FALSE, rd |-> 0, ww |-> 0, wt |-> FALSE],
    sleepers = {},
    inside = [t \in Threads |-> "no"],
    mode = [t \in Threads |-> "none"],
    c = [t \in Threads |-> 0],          \* `counted'
    barged = FALSE;

process thread \in Threads
variables n = 0, v = st, sigs = Signals;
begin
L0: while n < Ops do
        n := n + 1;
        either await self \in Readers; mode[self] := "R";
        or     await self \in Writers; mode[self] := "W";
        end either;
L1:     v := st;
L2:     if mode[self] = "R" /\ (~v.wr \/ Variant = "barge") /\ v.ww = 0 then
            if st = v then
                st.rd := v.rd + 1;
                inside[self] := "R";
                if \E t \in sleepers: c[t] = 1 then
                    barged := TRUE;
                end if;
                goto CS;
            else
                goto L1;
            end if;
        elsif mode[self] = "W" /\ ~v.wr /\ v.rd = 0 then
            if st = v then
                st.wr := TRUE ||
                st.ww := IF Variant = "stay" THEN v.ww ELSE v.ww - c[self] ||
                st.wt := v.wt /\ Variant # "dropwt";
                c[self] := 0;
                inside[self] := "W";
                goto CS;
            else
                goto L1;
            end if;
        end if;
L3:     if ~v.wt \/ (mode[self] = "W" /\ c[self] = 0 /\ v.ww < MaxWW) then
            if st # v then
                goto L1;
            else
                if mode[self] = "W" /\ c[self] = 0 /\ v.ww < MaxWW then
                    c[self] := 1;
                    v.ww := v.ww + 1 || v.wt := TRUE;
                else
                    v.wt := TRUE;
                end if;
                st := v;
            end if;
        end if;
L4:     if st = v then
            sleepers := sleepers \union {self};
        else
            goto L1;
        end if;
L5:     either
            await self \notin sleepers;
            goto L1;
        or
            await self \in sleepers /\ sigs > 0;
            sigs := sigs - 1;
            sleepers := sleepers \ {self};
            goto L1;
        or
            await self \in sleepers /\ self \in Timed;
            sleepers := sleepers \ {self};
            if c[self] = 0 \/ Variant = "leave" then
                c[self] := 0;
                goto L0;
            end if;
        end either;
T1:     v := st;
T2:     if st # v then
            goto T1;
        else
            st.ww := v.ww - 1 || st.wt := v.wt /\ v.ww # 1;
            c[self] := 0;
            if ~v.wt \/ v.ww # 1 \/ Variant = "quiet" then
                goto L0;
            end if;
        end if;
T3:     sleepers := {};
        goto L0;
CS:     inside[self] := "no";
U1:     v := st;
U2:     if st # v then
            goto U1;
        elsif ~v.wr /\ v.rd > 1 then
            st.rd := v.rd - 1;
            goto L0;
        else
            st := [wr |-> FALSE, rd |-> 0, wt |-> FALSE,
                   ww |-> IF Variant = "forget" THEN 0 ELSE v.ww];
        end if;
U3:     if v.wt then
            sleepers := {};
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES st, sleepers, inside, mode, c, barged, pc, n, v, sigs

vars == << st, sleepers, inside, mode, c, barged, pc, n, v, sigs >>

ProcSet == (Threads)

Init == (* Global variables *)
        /\ st = [wr |-> FALSE, rd |-> 0, ww |-> 0, wt |-> FALSE]
        /\ sleepers = {}
        /\ inside = [t \in Threads |-> "no"]
        /\ mode = [t \in Threads |-> "none"]
        /\ c = [t \in Threads |-> 0]
        /\ barged = FALSE
        (* Process thread *)
        /\ n = [self \in Threads |-> 0]
        /\ v = [self \in Threads |-> st]
        /\ sigs = [self \in Threads |-> Signals]
        /\ pc = [self \in ProcSet |-> "L0"]

L0(self) == /\ pc[self] = "L0"
            /\ IF n[self] < Ops
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ \/ /\ self \in Readers
                             /\ mode' = [mode EXCEPT ![self] = "R"]
                          \/ /\ self \in Writers
                             /\ mode' = [mode EXCEPT ![self] = "W"]
                       /\ pc' = [pc EXCEPT ![self] = "L1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << mode, n >>
            /\ UNCHANGED << st, sleepers, inside, c, barged, v, sigs >>

L1(self) == /\ pc[self] = "L1"
            /\ v' = [v EXCEPT ![self] = st]
            /\ pc' = [pc EXCEPT ![self] = "L2"]
            /\ UNCHANGED << st, sleepers, inside, mode, c, barged, n, sigs >>

L2(self) == /\ pc[self] = "L2"
            /\ IF mode[self] = "R" /\ (~v[self].wr \/ Variant = "barge") /\ v[self].ww = 0
                  THEN /\ IF st = v[self]
                             THEN /\ st' = [st EXCEPT !.rd = v[self].rd + 1]
                                  /\ inside' = [inside EXCEPT ![self] = "R"]
                                  /\ IF \E t \in sleepers: c[t] = 1
                                        THEN /\ barged' = TRUE
                                        ELSE /\ TRUE
                                             /\ UNCHANGED barged
                                  /\ pc' = [pc EXCEPT ![self] = "CS"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "L1"]
                                  /\ UNCHANGED << st, inside, barged >>
                       /\ c' = c
                  ELSE /\ IF mode[self] = "W" /\ ~v[self].wr /\ v[self].rd = 0
                             THEN /\ IF st = v[self]
                                        THEN /\ st' = [st EXCEPT !.wr = TRUE,
                                                                 !.ww = IF Variant = "stay" THEN v[self].ww ELSE v[self].ww - c[self],
                                                                 !.wt = v[self].wt /\ Variant # "dropwt"]
                                             /\ c' = [c EXCEPT ![self] = 0]
                                             /\ inside' = [inside EXCEPT ![self] = "W"]
                                             /\ pc' = [pc EXCEPT ![self] = "CS"]
                                        ELSE /\ pc' = [pc EXCEPT ![self] = "L1"]
                                             /\ UNCHANGED << st, inside, c >>
                             ELSE /\ pc' = [pc EXCEPT ![self] = "L3"]
                                  /\ UNCHANGED << st, inside, c >>
                       /\ UNCHANGED barged
            /\ UNCHANGED << sleepers, mode, n, v, sigs >>

L3(self) == /\ pc[self] = "L3"
            /\ IF ~v[self].wt \/ (mode[self] = "W" /\ c[self] = 0 /\ v[self].ww < MaxWW)
                  THEN /\ IF st # v[self]
                             THEN /\ pc' = [pc EXCEPT ![self] = "L1"]
                                  /\ UNCHANGED << st, c, v >>
                             ELSE /\ IF mode[self] = "W" /\ c[self] = 0 /\ v[self].ww < MaxWW
                                        THEN /\ c' = [c EXCEPT ![self] = 1]
                                             /\ v' = [v EXCEPT ![self].ww = v[self].ww + 1,
                                                               ![self].wt = TRUE]
                                        ELSE /\ v' = [v EXCEPT ![self].wt = TRUE]
                                             /\ c' = c
                                  /\ st' = v'[self]
                                  /\ pc' = [pc EXCEPT ![self] = "L4"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "L4"]
                       /\ UNCHANGED << st, c, v >>
            /\ UNCHANGED << sleepers, inside, mode, barged, n, sigs >>

L4(self) == /\ pc[self] = "L4"
            /\ IF st = v[self]
                  THEN /\ sleepers' = (sleepers \union {self})
                       /\ pc' = [pc EXCEPT ![self] = "L5"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "L1"]
                       /\ UNCHANGED sleepers
            /\ UNCHANGED << st, inside, mode, c, barged, n, v, sigs >>

L5(self) == /\ pc[self] = "L5"
            /\ \/ /\ self \notin sleepers
                  /\ pc' = [pc EXCEPT ![self] = "L1"]
                  /\ UNCHANGED <<sleepers, c, sigs>>
               \/ /\ self \in sleepers /\ sigs[self] > 0
                  /\ sigs' = [sigs EXCEPT ![self] = sigs[self] - 1]
                  /\ sleepers' = sleepers \ {self}
                  /\ pc' = [pc EXCEPT ![self] = "L1"]
                  /\ c' = c
               \/ /\ self \in sleepers /\ self \in Timed
                  /\ sleepers' = sleepers \ {self}
                  /\ IF c[self] = 0 \/ Variant = "leave"
                        THEN /\ c' = [c EXCEPT ![self] = 0]
                             /\ pc' = [pc EXCEPT ![self] = "L0"]
                        ELSE /\ pc' = [pc EXCEPT ![self] = "T1"]
                             /\ c' = c
                  /\ sigs' = sigs
            /\ UNCHANGED << st, inside, mode, barged, n, v >>

T1(self) == /\ pc[self] = "T1"
            /\ v' = [v EXCEPT ![self] = st]
            /\ pc' = [pc EXCEPT ![self] = "T2"]
            /\ UNCHANGED << st, sleepers, inside, mode, c, barged, n, sigs >>

T2(self) == /\ pc[self] = "T2"
            /\ IF st # v[self]
                  THEN /\ pc' = [pc EXCEPT ![self] = "T1"]
                       /\ UNCHANGED << st, c >>
                  ELSE /\ st' = [st EXCEPT !.ww = v[self].ww - 1,
                                           !.wt = v[self].wt /\ v[self].ww # 1]
                       /\ c' = [c EXCEPT ![self] = 0]
                       /\ IF ~v[self].wt \/ v[self].ww # 1 \/ Variant = "quiet"
                             THEN /\ pc' = [pc EXCEPT ![self] = "L0"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "T3"]
            /\ UNCHANGED << sleepers, inside, mode, barged, n, v, sigs >>

T3(self) == /\ pc[self] = "T3"
            /\ sleepers' = {}
            /\ pc' = [pc EXCEPT ![self] = "L0"]
            /\ UNCHANGED << st, inside, mode, c, barged, n, v, sigs >>

CS(self) == /\ pc[self] = "CS"
            /\ inside' = [inside EXCEPT ![self] = "no"]
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << st, sleepers, mode, c, barged, n, v, sigs >>

U1(self) == /\ pc[self] = "U1"
            /\ v' = [v EXCEPT ![self] = st]
            /\ pc' = [pc EXCEPT ![self] = "U2"]
            /\ UNCHANGED << st, sleepers, inside, mode, c, barged, n, sigs >>

U2(self) == /\ pc[self] = "U2"
            /\ IF st # v[self]
                  THEN /\ pc' = [pc EXCEPT ![self] = "U1"]
                       /\ st' = st
                  ELSE /\ IF ~v[self].wr /\ v[self].rd > 1
                             THEN /\ st' = [st EXCEPT !.rd = v[self].rd - 1]
                                  /\ pc' = [pc EXCEPT ![self] = "L0"]
                             ELSE /\ st' = [wr |-> FALSE, rd |-> 0, wt |-> FALSE,
                                            ww |-> IF Variant = "forget" THEN 0 ELSE v[self].ww]
                                  /\ pc' = [pc EXCEPT ![self] = "U3"]
            /\ UNCHANGED << sleepers, inside, mode, c, barged, n, v, sigs >>

U3(self) == /\ pc[self] = "U3"
            /\ IF v[self].wt
                  THEN /\ sleepers' = {}
                  ELSE /\ TRUE
                       /\ UNCHANGED sleepers
            /\ pc' = [pc EXCEPT ![self] = "L0"]
            /\ UNCHANGED << st, inside, mode, c, barged, n, v, sigs >>

thread(self) == L0(self) \/ L1(self) \/ L2(self) \/ L3(self) \/ L4(self)
                   \/ L5(self) \/ T1(self) \/ T2(self) \/ T3(self)
                   \/ CS(self) \/ U1(self) \/ U2(self) \/ U3(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Threads: thread(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

Exclusion == \A t, u \in Threads:
    t # u /\ inside[t] = "W" => inside[u] = "no"

WriterFirst == ~barged

AllDone == \A t \in Threads: pc[t] = "Done"

Clean == AllDone => sleepers = {} /\
    st = [wr |-> FALSE, rd |-> 0, ww |-> 0, wt |-> FALSE]

Finishes == <>AllDone

=============================================================================
