---------------------------- MODULE SharedMutex -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The process-shared and the robust mutex of libpthread
 * (pthread__mutex_futex_lock, pthread__mutex_futex_unlock in
 * lib/libpthread/pthread_mutex.c), with threads killed at any step and
 * the kernel cleaning up after them (release_futex and
 * futex_release_all_lwp in sys/kern/sys_futex.c).
 *
 * The word holds the owner, `wt' (FUTEX_WAITERS) and `died'
 * (FUTEX_OWNER_DIED).  A robust mutex has an entry on its owner's list
 * (linked), and the thread that takes it or gives it up names it as
 * pending meanwhile.
 *
 * Checked:
 * - one live thread at a time is inside (Exclusion);
 * - after a death inside, the next to lock is told, and it alone
 *   (Told: a thread inside after an owner's death was told, unless
 *   somebody before it was);
 * - every thread that is not killed finishes: a death never leaves the
 *   others asleep on a mutex nobody holds (Finishes).
 *
 * Robust = FALSE is a plain process-shared mutex, for which nothing is
 * cleaned up; nobody may be killed then: see below.
 *
 * Labels: L1 pending set, L2 the read, L3 the compare-and-swap that
 * takes the mutex, L4 the one that sets wt, L5 the futex's compare and
 * sleep, L6 the wakeup or a timeout; G1 the entry linked, G2 pending
 * cleared; U1 pending set, U2 the entry unlinked, U3 the swap, U4 the
 * wakeup, U5 pending cleared.  X1 the kernel for an entry on the list
 * that is not pending, X2 for the pending one, X3 its wakeup.  A killed
 * thread stops between any two steps; one asleep leaves the queue.
 *
 * SharedMutex.cfg is the robust mutex with two of three threads
 * mortal, _plain the plain one with a timeout.  Kept outside the tree,
 * to fail: the kernel waking for a pending futex only if the word names
 * no owner or a dead one, as it was (Variant = "ownerless", Finishes:
 * the word was released, taken by another without wt, and the wake is
 * still owed), no wakeup for a pending one at all ("nopending",
 * Finishes), a locker that slept and takes the mutex without wt
 * ("dropwt", Finishes), an unlock that does not name the mutex as
 * pending ("nopend", Finishes), and Robust = FALSE with a mortal thread
 * (Finishes): not only does the mutex of a dead owner stay locked, also
 * a waiter killed after the wakeup chose it takes that wakeup with it,
 * and there is no entry to say so.
 *
 * Not modelled: memory order, ENOTRECOVERABLE, recursion, and several
 * mutexes on one list.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Threads, Mortal, Timed, Ops, Robust, Variant

None == "none"

(* --fair algorithm SharedMutex
variables
    word = [own |-> None, wt |-> FALSE, died |-> FALSE],
    sleepers = {},
    alive = [t \in Threads |-> TRUE],
    inside = {},
    linked = [t \in Threads |-> FALSE],
    pending = [t \in Threads |-> FALSE],
    told = [t \in Threads |-> FALSE],
    lost = FALSE;                       \* died inside, nobody told yet

process thread \in Threads
variables n = 0, v = word, wt = FALSE;
begin
L0: while n < Ops do
        n := n + 1;
        wt := FALSE;
L1:     pending[self] := Robust;
L2:     v := word;
L3:     if v.own = None \/ v.died then
            if word = v then
                word := [own |-> self, wt |-> v.wt \/ wt, died |-> FALSE];
                told[self] := v.died;
                inside := inside \union {self};
                goto G1;
            else
                goto L2;
            end if;
        end if;
L4:     if ~v.wt then
            if word = v then
                word.wt := TRUE;
                v.wt := TRUE;
            else
                goto L2;
            end if;
        end if;
L5:     wt := Variant # "dropwt";
        if word = v then
            sleepers := sleepers \union {self};
        else
            goto L2;
        end if;
L6:     either
            await self \notin sleepers;
            goto L2;
        or
            await self \in sleepers /\ self \in Timed;
            sleepers := sleepers \ {self};
L7:         pending[self] := FALSE;
            goto L0;
        end either;
G1:     linked[self] := Robust;
        if told[self] then
            lost := FALSE;              \* pthread_mutex_consistent()
        end if;
G2:     pending[self] := FALSE;
U1:     pending[self] := Robust /\ Variant # "nopend";
U2:     linked[self] := FALSE;
U3:     v := word;
        word := [own |-> None, wt |-> FALSE, died |-> FALSE];
        inside := inside \ {self};
        told[self] := FALSE;
U4:     if v.wt /\ sleepers # {} then
            with t \in sleepers do
                sleepers := sleepers \ {t};
            end with;
        end if;
U5:     pending[self] := FALSE;
    end while;
end process;

\* The kernel at the death of a thread.
process exit \in {<<"exit", t>>: t \in Mortal}
variables wake = FALSE;
begin
X0: await ~alive[self[2]];
X1: if linked[self[2]] /\ ~pending[self[2]] /\ word.own = self[2] then
        wake := word.wt;
        word.died := TRUE;
        goto X3;
    end if;
X2: if pending[self[2]] then
        if word.own = self[2] /\ ~word.died then
            wake := word.wt;
            word.died := TRUE;
        elsif Variant = "ownerless" then
            wake := word.own = None \/ word.died;
        else
            wake := Variant # "nopending";
        end if;
    end if;
X3: if wake /\ sleepers # {} then
        with t \in sleepers do
            sleepers := sleepers \ {t};
        end with;
    end if;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES word, sleepers, alive, inside, linked, pending, told, lost, pc, n, 
          v, wt, wake

vars == << word, sleepers, alive, inside, linked, pending, told, lost, pc, n, 
           v, wt, wake >>

ProcSet == (Threads) \cup ({<<"exit", t>>: t \in Mortal})

Init == (* Global variables *)
        /\ word = [own |-> None, wt |-> FALSE, died |-> FALSE]
        /\ sleepers = {}
        /\ alive = [t \in Threads |-> TRUE]
        /\ inside = {}
        /\ linked = [t \in Threads |-> FALSE]
        /\ pending = [t \in Threads |-> FALSE]
        /\ told = [t \in Threads |-> FALSE]
        /\ lost = FALSE
        (* Process thread *)
        /\ n = [self \in Threads |-> 0]
        /\ v = [self \in Threads |-> word]
        /\ wt = [self \in Threads |-> FALSE]
        (* Process exit *)
        /\ wake = [self \in {<<"exit", t>>: t \in Mortal} |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self \in Threads -> "L0"
                                        [] self \in {<<"exit", t>>: t \in Mortal} -> "X0"]

L0(self) == /\ pc[self] = "L0"
            /\ IF n[self] < Ops
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ wt' = [wt EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "L1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << n, wt >>
            /\ UNCHANGED << word, sleepers, alive, inside, linked, pending, 
                            told, lost, v, wake >>

L1(self) == /\ pc[self] = "L1"
            /\ pending' = [pending EXCEPT ![self] = Robust]
            /\ pc' = [pc EXCEPT ![self] = "L2"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, told, lost, 
                            n, v, wt, wake >>

L2(self) == /\ pc[self] = "L2"
            /\ v' = [v EXCEPT ![self] = word]
            /\ pc' = [pc EXCEPT ![self] = "L3"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, pending, 
                            told, lost, n, wt, wake >>

L3(self) == /\ pc[self] = "L3"
            /\ IF v[self].own = None \/ v[self].died
                  THEN /\ IF word = v[self]
                             THEN /\ word' = [own |-> self, wt |-> v[self].wt \/ wt[self], died |-> FALSE]
                                  /\ told' = [told EXCEPT ![self] = v[self].died]
                                  /\ inside' = (inside \union {self})
                                  /\ pc' = [pc EXCEPT ![self] = "G1"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "L2"]
                                  /\ UNCHANGED << word, inside, told >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "L4"]
                       /\ UNCHANGED << word, inside, told >>
            /\ UNCHANGED << sleepers, alive, linked, pending, lost, n, v, wt, 
                            wake >>

L4(self) == /\ pc[self] = "L4"
            /\ IF ~v[self].wt
                  THEN /\ IF word = v[self]
                             THEN /\ word' = [word EXCEPT !.wt = TRUE]
                                  /\ v' = [v EXCEPT ![self].wt = TRUE]
                                  /\ pc' = [pc EXCEPT ![self] = "L5"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "L2"]
                                  /\ UNCHANGED << word, v >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "L5"]
                       /\ UNCHANGED << word, v >>
            /\ UNCHANGED << sleepers, alive, inside, linked, pending, told, 
                            lost, n, wt, wake >>

L5(self) == /\ pc[self] = "L5"
            /\ wt' = [wt EXCEPT ![self] = Variant # "dropwt"]
            /\ IF word = v[self]
                  THEN /\ sleepers' = (sleepers \union {self})
                       /\ pc' = [pc EXCEPT ![self] = "L6"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "L2"]
                       /\ UNCHANGED sleepers
            /\ UNCHANGED << word, alive, inside, linked, pending, told, lost, 
                            n, v, wake >>

L6(self) == /\ pc[self] = "L6"
            /\ \/ /\ self \notin sleepers
                  /\ pc' = [pc EXCEPT ![self] = "L2"]
                  /\ UNCHANGED sleepers
               \/ /\ self \in sleepers /\ self \in Timed
                  /\ sleepers' = sleepers \ {self}
                  /\ pc' = [pc EXCEPT ![self] = "L7"]
            /\ UNCHANGED << word, alive, inside, linked, pending, told, lost, 
                            n, v, wt, wake >>

L7(self) == /\ pc[self] = "L7"
            /\ pending' = [pending EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "L0"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, told, lost, 
                            n, v, wt, wake >>

G1(self) == /\ pc[self] = "G1"
            /\ linked' = [linked EXCEPT ![self] = Robust]
            /\ IF told[self]
                  THEN /\ lost' = FALSE
                  ELSE /\ TRUE
                       /\ lost' = lost
            /\ pc' = [pc EXCEPT ![self] = "G2"]
            /\ UNCHANGED << word, sleepers, alive, inside, pending, told, n, v, 
                            wt, wake >>

G2(self) == /\ pc[self] = "G2"
            /\ pending' = [pending EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, told, lost, 
                            n, v, wt, wake >>

U1(self) == /\ pc[self] = "U1"
            /\ pending' = [pending EXCEPT ![self] = Robust /\ Variant # "nopend"]
            /\ pc' = [pc EXCEPT ![self] = "U2"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, told, lost, 
                            n, v, wt, wake >>

U2(self) == /\ pc[self] = "U2"
            /\ linked' = [linked EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "U3"]
            /\ UNCHANGED << word, sleepers, alive, inside, pending, told, lost, 
                            n, v, wt, wake >>

U3(self) == /\ pc[self] = "U3"
            /\ v' = [v EXCEPT ![self] = word]
            /\ word' = [own |-> None, wt |-> FALSE, died |-> FALSE]
            /\ inside' = inside \ {self}
            /\ told' = [told EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "U4"]
            /\ UNCHANGED << sleepers, alive, linked, pending, lost, n, wt, 
                            wake >>

U4(self) == /\ pc[self] = "U4"
            /\ IF v[self].wt /\ sleepers # {}
                  THEN /\ \E t \in sleepers:
                            sleepers' = sleepers \ {t}
                  ELSE /\ TRUE
                       /\ UNCHANGED sleepers
            /\ pc' = [pc EXCEPT ![self] = "U5"]
            /\ UNCHANGED << word, alive, inside, linked, pending, told, lost, 
                            n, v, wt, wake >>

U5(self) == /\ pc[self] = "U5"
            /\ pending' = [pending EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "L0"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, told, lost, 
                            n, v, wt, wake >>

thread(self) == L0(self) \/ L1(self) \/ L2(self) \/ L3(self) \/ L4(self)
                   \/ L5(self) \/ L6(self) \/ L7(self) \/ G1(self)
                   \/ G2(self) \/ U1(self) \/ U2(self) \/ U3(self)
                   \/ U4(self) \/ U5(self)

X0(self) == /\ pc[self] = "X0"
            /\ ~alive[self[2]]
            /\ pc' = [pc EXCEPT ![self] = "X1"]
            /\ UNCHANGED << word, sleepers, alive, inside, linked, pending, 
                            told, lost, n, v, wt, wake >>

X1(self) == /\ pc[self] = "X1"
            /\ IF linked[self[2]] /\ ~pending[self[2]] /\ word.own = self[2]
                  THEN /\ wake' = [wake EXCEPT ![self] = word.wt]
                       /\ word' = [word EXCEPT !.died = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "X3"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "X2"]
                       /\ UNCHANGED << word, wake >>
            /\ UNCHANGED << sleepers, alive, inside, linked, pending, told, 
                            lost, n, v, wt >>

X2(self) == /\ pc[self] = "X2"
            /\ IF pending[self[2]]
                  THEN /\ IF word.own = self[2] /\ ~word.died
                             THEN /\ wake' = [wake EXCEPT ![self] = word.wt]
                                  /\ word' = [word EXCEPT !.died = TRUE]
                             ELSE /\ IF Variant = "ownerless"
                                        THEN /\ wake' = [wake EXCEPT ![self] = word.own = None \/ word.died]
                                        ELSE /\ wake' = [wake EXCEPT ![self] = Variant # "nopending"]
                                  /\ word' = word
                  ELSE /\ TRUE
                       /\ UNCHANGED << word, wake >>
            /\ pc' = [pc EXCEPT ![self] = "X3"]
            /\ UNCHANGED << sleepers, alive, inside, linked, pending, told, 
                            lost, n, v, wt >>

X3(self) == /\ pc[self] = "X3"
            /\ IF wake[self] /\ sleepers # {}
                  THEN /\ \E t \in sleepers:
                            sleepers' = sleepers \ {t}
                  ELSE /\ TRUE
                       /\ UNCHANGED sleepers
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << word, alive, inside, linked, pending, told, lost, 
                            n, v, wt, wake >>

exit(self) == X0(self) \/ X1(self) \/ X2(self) \/ X3(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Threads: thread(self))
           \/ (\E self \in {<<"exit", t>>: t \in Mortal}: exit(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

Kill(t) ==
    /\ alive[t] /\ pc[t] # "Done"
    /\ alive' = [alive EXCEPT ![t] = FALSE]
    /\ sleepers' = sleepers \ {t}
    /\ inside' = inside \ {t}
    /\ lost' = (lost \/ (t \in inside /\ word.own = t))
    /\ UNCHANGED <<word, linked, pending, told, pc, n, v, wt, wake>>

Step(t) == alive[t] /\ thread(t)

NextKill == \/ \E t \in Threads: Step(t)
            \/ \E t \in Mortal: Kill(t) \/ exit(<<"exit", t>>)

SpecKill == /\ Init
            /\ [][NextKill]_vars
            /\ \A t \in Threads: WF_vars(Step(t))
            /\ \A t \in Mortal: WF_vars(exit(<<"exit", t>>))

Exclusion == Cardinality(inside) <= 1

Told == \A t \in inside: lost => told[t]

Finishes == \A t \in Threads: <>(pc[t] = "Done" \/ ~alive[t])

=============================================================================
