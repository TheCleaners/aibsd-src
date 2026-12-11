----------------------------- MODULE Recmutex ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A recursive mutex (recmutex_enter, recmutex_exit, recmutex_acquired,
 * recmutex_release, recmutex_cv_wait and recmutex_sleep in
 * sys/kern/kern_recmutex.c): a mutex, the thread that holds it and how
 * often that thread entered.
 *
 * A thread finds out whether it holds the mutex by comparing the
 * owner with itself, without the mutex.  That read is a step of its
 * own here, so everything the others can do falls between the read
 * and its use.  Taking the mutex and writing the owner are two steps,
 * as are clearing the owner and giving the mutex up.
 *
 * Checked, for threads that enter, enter again, leave and wait in any
 * order:
 * - what the owner test says is true: a thread that reads itself
 *   holds the mutex, and one that holds it reads itself (NoAssert);
 * - one thread at a time is inside, and it holds the mutex inside
 *   (Exclusion);
 * - the owner holds the mutex inside, and the depth is the number of
 *   times the owner entered and has not left (OwnerHolds, Depth);
 * - a wait gives the mutex up and returns with it entered once, so a
 *   wait from a section entered once loses nothing (Depth);
 * - everyone finishes (Finishes).
 *
 * `inside' is the number of times a thread has entered and not left,
 * as its call chain sees it; the code has no such variable.
 *
 * Labels: E1 the read of the owner, E2 its use and mutex_enter(), E3
 * recmutex_acquired(); X1 recmutex_exit() up to the store of the
 * owner, X2 mutex_exit(); W1 recmutex_release(), W2 the wait itself,
 * which gives the mutex up and sleeps in one step, W3 taking the mutex
 * again, W4 recmutex_acquired().
 *
 * Recmutex.cfg is the code.  Kept outside the tree, to fail: the
 * mutex given up before the owner is cleared (Variant = "lateclear"),
 * the owner written before the mutex is taken (Variant =
 * "earlyowner"), a wait that leaves the owner standing (Variant =
 * "waitkeep"), and a wait from a section entered twice (Variant =
 * "waitdeep"), which the code refuses with an assertion.
 *
 * Not modelled: recmutex_tryenter, which is recmutex_enter without
 * the wait for the mutex; signals and timeouts of the waits beyond
 * that a wait may end at any time.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Threads, Ops, MaxDepth, Variant

None == "none"

(* --fair algorithm Recmutex
variables
    mtx = None,                         \* who holds rm_mutex
    owner = None,                       \* rm_owner
    depth = 0,                          \* rm_depth
    inside = [t \in Threads |-> 0],
    bad = FALSE;

process thread \in Threads
variables n = 0, o = None;
begin
T1: while n < Ops \/ inside[self] > 0 do
        n := n + 1;
        either
            \* recmutex_enter
            await n <= Ops /\ inside[self] < MaxDepth;
E1:         o := owner;
E2:         if o = self then
                if inside[self] = 0 \/ mtx # self \/ depth = 0 then
                    bad := TRUE;
                end if;
                depth := depth + 1;
                inside[self] := inside[self] + 1;
            else
                if inside[self] # 0 then
                    bad := TRUE;
                end if;
                if Variant = "earlyowner" then
                    owner := self;
                end if;
E2a:            await mtx = None;
                mtx := self;
E3:             if Variant # "earlyowner" /\
                   (owner # None \/ depth # 0) then
                    bad := TRUE;
                end if;
                owner := self;
                depth := 1;
                inside[self] := 1;
            end if;
        or
            \* recmutex_exit
            await inside[self] > 0;
X1:         if owner # self \/ mtx # self \/ depth = 0 then
                bad := TRUE;
            end if;
            depth := depth - 1;
            inside[self] := inside[self] - 1;
            if depth = 0 then
                if Variant = "lateclear" then
                    mtx := None;
X1a:                owner := None;
                else
                    owner := None;
X2:                 mtx := None;
                end if;
            end if;
        or
            \* recmutex_cv_wait, recmutex_sleep
            await n <= Ops /\ (inside[self] = 1 \/
                (Variant = "waitdeep" /\ inside[self] = 2));
W1:         if owner # self then
                bad := TRUE;
            end if;
            if Variant # "waitkeep" then
                depth := 0;
                owner := None;
            end if;
W2:         mtx := None;
W3:         await mtx = None;
            mtx := self;
W4:         if Variant # "waitkeep" /\ (owner # None \/ depth # 0) then
                bad := TRUE;
            end if;
            owner := self;
            depth := 1;
        end either;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "ec9153cb" /\ chksum(tla) = "a389fccc")
VARIABLES mtx, owner, depth, inside, bad, pc, n, o

vars == << mtx, owner, depth, inside, bad, pc, n, o >>

ProcSet == (Threads)

Init == (* Global variables *)
        /\ mtx = None
        /\ owner = None
        /\ depth = 0
        /\ inside = [t \in Threads |-> 0]
        /\ bad = FALSE
        (* Process thread *)
        /\ n = [self \in Threads |-> 0]
        /\ o = [self \in Threads |-> None]
        /\ pc = [self \in ProcSet |-> "T1"]

T1(self) == /\ pc[self] = "T1"
            /\ IF n[self] < Ops \/ inside[self] > 0
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ \/ /\ n'[self] <= Ops /\ inside[self] < MaxDepth
                             /\ pc' = [pc EXCEPT ![self] = "E1"]
                          \/ /\ inside[self] > 0
                             /\ pc' = [pc EXCEPT ![self] = "X1"]
                          \/ /\   n'[self] <= Ops /\ (inside[self] = 1 \/
                                (Variant = "waitdeep" /\ inside[self] = 2))
                             /\ pc' = [pc EXCEPT ![self] = "W1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ n' = n
            /\ UNCHANGED << mtx, owner, depth, inside, bad, o >>

E1(self) == /\ pc[self] = "E1"
            /\ o' = [o EXCEPT ![self] = owner]
            /\ pc' = [pc EXCEPT ![self] = "E2"]
            /\ UNCHANGED << mtx, owner, depth, inside, bad, n >>

E2(self) == /\ pc[self] = "E2"
            /\ IF o[self] = self
                  THEN /\ IF inside[self] = 0 \/ mtx # self \/ depth = 0
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ depth' = depth + 1
                       /\ inside' = [inside EXCEPT ![self] = inside[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "T1"]
                       /\ owner' = owner
                  ELSE /\ IF inside[self] # 0
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ IF Variant = "earlyowner"
                             THEN /\ owner' = self
                             ELSE /\ TRUE
                                  /\ owner' = owner
                       /\ pc' = [pc EXCEPT ![self] = "E2a"]
                       /\ UNCHANGED << depth, inside >>
            /\ UNCHANGED << mtx, n, o >>

E2a(self) == /\ pc[self] = "E2a"
             /\ mtx = None
             /\ mtx' = self
             /\ pc' = [pc EXCEPT ![self] = "E3"]
             /\ UNCHANGED << owner, depth, inside, bad, n, o >>

E3(self) == /\ pc[self] = "E3"
            /\ IF Variant # "earlyowner" /\
                  (owner # None \/ depth # 0)
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ owner' = self
            /\ depth' = 1
            /\ inside' = [inside EXCEPT ![self] = 1]
            /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << mtx, n, o >>

X1(self) == /\ pc[self] = "X1"
            /\ IF owner # self \/ mtx # self \/ depth = 0
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ depth' = depth - 1
            /\ inside' = [inside EXCEPT ![self] = inside[self] - 1]
            /\ IF depth' = 0
                  THEN /\ IF Variant = "lateclear"
                             THEN /\ mtx' = None
                                  /\ pc' = [pc EXCEPT ![self] = "X1a"]
                                  /\ owner' = owner
                             ELSE /\ owner' = None
                                  /\ pc' = [pc EXCEPT ![self] = "X2"]
                                  /\ mtx' = mtx
                  ELSE /\ pc' = [pc EXCEPT ![self] = "T1"]
                       /\ UNCHANGED << mtx, owner >>
            /\ UNCHANGED << n, o >>

X1a(self) == /\ pc[self] = "X1a"
             /\ owner' = None
             /\ pc' = [pc EXCEPT ![self] = "T1"]
             /\ UNCHANGED << mtx, depth, inside, bad, n, o >>

X2(self) == /\ pc[self] = "X2"
            /\ mtx' = None
            /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << owner, depth, inside, bad, n, o >>

W1(self) == /\ pc[self] = "W1"
            /\ IF owner # self
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF Variant # "waitkeep"
                  THEN /\ depth' = 0
                       /\ owner' = None
                  ELSE /\ TRUE
                       /\ UNCHANGED << owner, depth >>
            /\ pc' = [pc EXCEPT ![self] = "W2"]
            /\ UNCHANGED << mtx, inside, n, o >>

W2(self) == /\ pc[self] = "W2"
            /\ mtx' = None
            /\ pc' = [pc EXCEPT ![self] = "W3"]
            /\ UNCHANGED << owner, depth, inside, bad, n, o >>

W3(self) == /\ pc[self] = "W3"
            /\ mtx = None
            /\ mtx' = self
            /\ pc' = [pc EXCEPT ![self] = "W4"]
            /\ UNCHANGED << owner, depth, inside, bad, n, o >>

W4(self) == /\ pc[self] = "W4"
            /\ IF Variant # "waitkeep" /\ (owner # None \/ depth # 0)
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ owner' = self
            /\ depth' = 1
            /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << mtx, inside, n, o >>

thread(self) == T1(self) \/ E1(self) \/ E2(self) \/ E2a(self) \/ E3(self)
                   \/ X1(self) \/ X1a(self) \/ X2(self) \/ W1(self)
                   \/ W2(self) \/ W3(self) \/ W4(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Threads: thread(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 

NoAssert == ~bad

\* A thread is inside from when it has taken the mutex to when it
\* gives it up; while it waits it is not.
Waiting(t) == pc[t] \in {"W3"}
Exclusion == \A t \in Threads :
                 (inside[t] > 0 /\ ~Waiting(t)) =>
                     /\ mtx = t
                     /\ \A u \in Threads \ {t} : inside[u] = 0 \/ Waiting(u)

OwnerHolds == owner # None => mtx = owner

Depth == /\ owner = None => depth = 0
         /\ owner # None /\ pc[owner] # "X1a" => depth = inside[owner]

Finishes == <>(\A t \in Threads : pc[t] = "Done")

=============================================================================
