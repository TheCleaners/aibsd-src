----------------------------- MODULE SharedCond -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The process-shared condition variable of libpthread
 * (pthread__cond_shared_wait, pthread_cond_signal,
 * pthread_cond_broadcast, pthread_cond_destroy in
 * lib/libpthread/pthread_cond.c): a sequence word that a signal
 * advances and waiters sleep on, and a count of the waiters.
 *
 * Mode "destroy": waiters wait for `ready'; one thread sets it,
 * broadcasts, unlocks the mutex and destroys the condition variable at
 * once, as in the example of POSIX's pthread_cond_destroy.
 * Mode "signal": waiters each take one item; one thread adds an item at
 * a time and signals, with or without the mutex.  There is one item
 * less than waiters, so that no later signal hides a lost one.
 *
 * Checked:
 * - nothing touches the condition variable after destroy (NotAfter);
 * - no signal is lost, also not to a waiter that is cancelled or times
 *   out: in the end every waiter has returned, or there is no item left
 *   for it, and destroy returns (Finishes).
 *
 * The mutex is one step to take and one to give up.  Labels: C1 the
 * read of the sequence and the count, with the mutex held, C2 the
 * unlock, C3 the futex's compare and sleep, C4 the wakeup, the timeout
 * or the cancellation; C5 the look whether a wakeup must be passed on,
 * C6 that wakeup; C7 the count taken back, C8 the wakeup of destroy; C9
 * the mutex taken again; S1 to S3 signal and broadcast: the look at the
 * count, the sequence, the wakeup; D1 to D6 destroy.
 *
 * SharedCond.cfg is destroy, _signal signals with the mutex held,
 * _nolock without.  Kept outside the tree, to fail: destroy that does
 * not wait, as it was (Variant = "nodrain", NotAfter), a waiter that
 * counts itself out before it looks whether to pass a wakeup on
 * ("early", NotAfter), one that does not pass it on ("nopass",
 * Finishes), and a last one out that does not wake destroy ("nowake",
 * Finishes).
 *
 * Not modelled: a waiter killed inside, and destroy giving up when
 * nobody has left for a second, which is for that case; robust mutexes;
 * a sequence that comes round to the same value.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Waiters, Timed, Cancelled, Mode, Locked, Variant

Items == Cardinality(Waiters) - 1

(* --fair algorithm SharedCond
variables
    mtx = "free", seq = 0, count = 0, leaving = FALSE,
    sleepers = {}, dsleep = FALSE,
    ready = FALSE, items = 0,
    dead = FALSE, after = FALSE;

macro touch() begin
    if dead then after := TRUE; end if;
end macro;

process waiter \in Waiters
variables s = 0, out = FALSE, pass = FALSE;
begin
A0: await mtx = "free"; mtx := self;
A1: while ~out /\ ~(ready \/ items > 0) do
C1:     s := seq;
        count := count + 1;
        touch();
C2:     mtx := "free";
C3:     if seq = s then
            sleepers := sleepers \union {self};
        end if;
C4:     either
            await self \notin sleepers;
            out := self \in Cancelled;
        or
            await self \in Timed \cup Cancelled /\ self \in sleepers;
            sleepers := sleepers \ {self};
            out := TRUE;
        end either;
        if Variant = "early" then
            count := count - 1;
        end if;
C5:     if out then
            pass := seq # s /\ (count > 1 \/ Variant = "early");
            touch();
        end if;
C6:     if pass /\ Variant # "nopass" /\ sleepers # {} then
            with t \in sleepers do
                sleepers := sleepers \ {t};
            end with;
        end if;
C7:     if Variant # "early" then
            count := count - 1;
            touch();
        end if;
        if ~leaving \/ count # 0 \/ Variant = "nowake" then
            goto C9;
        end if;
C8:     dsleep := FALSE;
C9:     await mtx = "free"; mtx := self;
    end while;
A2: if ~out /\ Mode = "signal" then
        items := items - 1;
    end if;
A3: mtx := "free";
end process;

process other = "other"
variables k = 0, d = 0;
begin
B0: while k < (IF Mode = "destroy" THEN 1 ELSE Items) do
        k := k + 1;
B1:     await mtx = "free"; mtx := "other";
B2:     if Mode = "destroy" then ready := TRUE; else items := items + 1; end if;
        if ~Locked then
            mtx := "free";
        end if;
S1:     if count = 0 then
            goto B3;
        end if;
S2:     seq := seq + 1;
S3:     if Mode = "destroy" then
            sleepers := {};
        elsif sleepers # {} then
            with t \in sleepers do
                sleepers := sleepers \ {t};
            end with;
        end if;
B3:     if Locked then
            mtx := "free";
        end if;
    end while;
D0: if Mode # "destroy" then
        goto Done;
    end if;
D1: if Variant = "nodrain" then
        goto D6;
    end if;
D2: leaving := TRUE;
    d := count;
    if d = 0 then
        goto D6;
    end if;
D3: seq := seq + 1;
D3a: sleepers := {};
D4: d := count;
    if d = 0 then
        goto D6;
    end if;
D5: if count = d then
        dsleep := TRUE;
    end if;
D5a: await ~dsleep;
    goto D4;
D6: dead := TRUE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES mtx, seq, count, leaving, sleepers, dsleep, ready, items, dead, 
          after, pc, s, out, pass, k, d

vars == << mtx, seq, count, leaving, sleepers, dsleep, ready, items, dead, 
           after, pc, s, out, pass, k, d >>

ProcSet == (Waiters) \cup {"other"}

Init == (* Global variables *)
        /\ mtx = "free"
        /\ seq = 0
        /\ count = 0
        /\ leaving = FALSE
        /\ sleepers = {}
        /\ dsleep = FALSE
        /\ ready = FALSE
        /\ items = 0
        /\ dead = FALSE
        /\ after = FALSE
        (* Process waiter *)
        /\ s = [self \in Waiters |-> 0]
        /\ out = [self \in Waiters |-> FALSE]
        /\ pass = [self \in Waiters |-> FALSE]
        (* Process other *)
        /\ k = 0
        /\ d = 0
        /\ pc = [self \in ProcSet |-> CASE self \in Waiters -> "A0"
                                        [] self = "other" -> "B0"]

A0(self) == /\ pc[self] = "A0"
            /\ mtx = "free"
            /\ mtx' = self
            /\ pc' = [pc EXCEPT ![self] = "A1"]
            /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, ready, 
                            items, dead, after, s, out, pass, k, d >>

A1(self) == /\ pc[self] = "A1"
            /\ IF ~out[self] /\ ~(ready \/ items > 0)
                  THEN /\ pc' = [pc EXCEPT ![self] = "C1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "A2"]
            /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, 
                            items, dead, after, s, out, pass, k, d >>

C1(self) == /\ pc[self] = "C1"
            /\ s' = [s EXCEPT ![self] = seq]
            /\ count' = count + 1
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ pc' = [pc EXCEPT ![self] = "C2"]
            /\ UNCHANGED << mtx, seq, leaving, sleepers, dsleep, ready, items, 
                            dead, out, pass, k, d >>

C2(self) == /\ pc[self] = "C2"
            /\ mtx' = "free"
            /\ pc' = [pc EXCEPT ![self] = "C3"]
            /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, ready, 
                            items, dead, after, s, out, pass, k, d >>

C3(self) == /\ pc[self] = "C3"
            /\ IF seq = s[self]
                  THEN /\ sleepers' = (sleepers \union {self})
                  ELSE /\ TRUE
                       /\ UNCHANGED sleepers
            /\ pc' = [pc EXCEPT ![self] = "C4"]
            /\ UNCHANGED << mtx, seq, count, leaving, dsleep, ready, items, 
                            dead, after, s, out, pass, k, d >>

C4(self) == /\ pc[self] = "C4"
            /\ \/ /\ self \notin sleepers
                  /\ out' = [out EXCEPT ![self] = self \in Cancelled]
                  /\ UNCHANGED sleepers
               \/ /\ self \in Timed \cup Cancelled /\ self \in sleepers
                  /\ sleepers' = sleepers \ {self}
                  /\ out' = [out EXCEPT ![self] = TRUE]
            /\ IF Variant = "early"
                  THEN /\ count' = count - 1
                  ELSE /\ TRUE
                       /\ count' = count
            /\ pc' = [pc EXCEPT ![self] = "C5"]
            /\ UNCHANGED << mtx, seq, leaving, dsleep, ready, items, dead, 
                            after, s, pass, k, d >>

C5(self) == /\ pc[self] = "C5"
            /\ IF out[self]
                  THEN /\ pass' = [pass EXCEPT ![self] = seq # s[self] /\ (count > 1 \/ Variant = "early")]
                       /\ IF dead
                             THEN /\ after' = TRUE
                             ELSE /\ TRUE
                                  /\ after' = after
                  ELSE /\ TRUE
                       /\ UNCHANGED << after, pass >>
            /\ pc' = [pc EXCEPT ![self] = "C6"]
            /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, 
                            items, dead, s, out, k, d >>

C6(self) == /\ pc[self] = "C6"
            /\ IF pass[self] /\ Variant # "nopass" /\ sleepers # {}
                  THEN /\ \E t \in sleepers:
                            sleepers' = sleepers \ {t}
                  ELSE /\ TRUE
                       /\ UNCHANGED sleepers
            /\ pc' = [pc EXCEPT ![self] = "C7"]
            /\ UNCHANGED << mtx, seq, count, leaving, dsleep, ready, items, 
                            dead, after, s, out, pass, k, d >>

C7(self) == /\ pc[self] = "C7"
            /\ IF Variant # "early"
                  THEN /\ count' = count - 1
                       /\ IF dead
                             THEN /\ after' = TRUE
                             ELSE /\ TRUE
                                  /\ after' = after
                  ELSE /\ TRUE
                       /\ UNCHANGED << count, after >>
            /\ IF ~leaving \/ count' # 0 \/ Variant = "nowake"
                  THEN /\ pc' = [pc EXCEPT ![self] = "C9"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "C8"]
            /\ UNCHANGED << mtx, seq, leaving, sleepers, dsleep, ready, items, 
                            dead, s, out, pass, k, d >>

C8(self) == /\ pc[self] = "C8"
            /\ dsleep' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "C9"]
            /\ UNCHANGED << mtx, seq, count, leaving, sleepers, ready, items, 
                            dead, after, s, out, pass, k, d >>

C9(self) == /\ pc[self] = "C9"
            /\ mtx = "free"
            /\ mtx' = self
            /\ pc' = [pc EXCEPT ![self] = "A1"]
            /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, ready, 
                            items, dead, after, s, out, pass, k, d >>

A2(self) == /\ pc[self] = "A2"
            /\ IF ~out[self] /\ Mode = "signal"
                  THEN /\ items' = items - 1
                  ELSE /\ TRUE
                       /\ items' = items
            /\ pc' = [pc EXCEPT ![self] = "A3"]
            /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, 
                            dead, after, s, out, pass, k, d >>

A3(self) == /\ pc[self] = "A3"
            /\ mtx' = "free"
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, ready, 
                            items, dead, after, s, out, pass, k, d >>

waiter(self) == A0(self) \/ A1(self) \/ C1(self) \/ C2(self) \/ C3(self)
                   \/ C4(self) \/ C5(self) \/ C6(self) \/ C7(self)
                   \/ C8(self) \/ C9(self) \/ A2(self) \/ A3(self)

B0 == /\ pc["other"] = "B0"
      /\ IF k < (IF Mode = "destroy" THEN 1 ELSE Items)
            THEN /\ k' = k + 1
                 /\ pc' = [pc EXCEPT !["other"] = "B1"]
            ELSE /\ pc' = [pc EXCEPT !["other"] = "D0"]
                 /\ k' = k
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, d >>

B1 == /\ pc["other"] = "B1"
      /\ mtx = "free"
      /\ mtx' = "other"
      /\ pc' = [pc EXCEPT !["other"] = "B2"]
      /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

B2 == /\ pc["other"] = "B2"
      /\ IF Mode = "destroy"
            THEN /\ ready' = TRUE
                 /\ items' = items
            ELSE /\ items' = items + 1
                 /\ ready' = ready
      /\ IF ~Locked
            THEN /\ mtx' = "free"
            ELSE /\ TRUE
                 /\ mtx' = mtx
      /\ pc' = [pc EXCEPT !["other"] = "S1"]
      /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, dead, after, s, 
                      out, pass, k, d >>

S1 == /\ pc["other"] = "S1"
      /\ IF count = 0
            THEN /\ pc' = [pc EXCEPT !["other"] = "B3"]
            ELSE /\ pc' = [pc EXCEPT !["other"] = "S2"]
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

S2 == /\ pc["other"] = "S2"
      /\ seq' = seq + 1
      /\ pc' = [pc EXCEPT !["other"] = "S3"]
      /\ UNCHANGED << mtx, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

S3 == /\ pc["other"] = "S3"
      /\ IF Mode = "destroy"
            THEN /\ sleepers' = {}
            ELSE /\ IF sleepers # {}
                       THEN /\ \E t \in sleepers:
                                 sleepers' = sleepers \ {t}
                       ELSE /\ TRUE
                            /\ UNCHANGED sleepers
      /\ pc' = [pc EXCEPT !["other"] = "B3"]
      /\ UNCHANGED << mtx, seq, count, leaving, dsleep, ready, items, dead, 
                      after, s, out, pass, k, d >>

B3 == /\ pc["other"] = "B3"
      /\ IF Locked
            THEN /\ mtx' = "free"
            ELSE /\ TRUE
                 /\ mtx' = mtx
      /\ pc' = [pc EXCEPT !["other"] = "B0"]
      /\ UNCHANGED << seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

D0 == /\ pc["other"] = "D0"
      /\ IF Mode # "destroy"
            THEN /\ pc' = [pc EXCEPT !["other"] = "Done"]
            ELSE /\ pc' = [pc EXCEPT !["other"] = "D1"]
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

D1 == /\ pc["other"] = "D1"
      /\ IF Variant = "nodrain"
            THEN /\ pc' = [pc EXCEPT !["other"] = "D6"]
            ELSE /\ pc' = [pc EXCEPT !["other"] = "D2"]
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

D2 == /\ pc["other"] = "D2"
      /\ leaving' = TRUE
      /\ d' = count
      /\ IF d' = 0
            THEN /\ pc' = [pc EXCEPT !["other"] = "D6"]
            ELSE /\ pc' = [pc EXCEPT !["other"] = "D3"]
      /\ UNCHANGED << mtx, seq, count, sleepers, dsleep, ready, items, dead, 
                      after, s, out, pass, k >>

D3 == /\ pc["other"] = "D3"
      /\ seq' = seq + 1
      /\ pc' = [pc EXCEPT !["other"] = "D3a"]
      /\ UNCHANGED << mtx, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k, d >>

D3a == /\ pc["other"] = "D3a"
       /\ sleepers' = {}
       /\ pc' = [pc EXCEPT !["other"] = "D4"]
       /\ UNCHANGED << mtx, seq, count, leaving, dsleep, ready, items, dead, 
                       after, s, out, pass, k, d >>

D4 == /\ pc["other"] = "D4"
      /\ d' = count
      /\ IF d' = 0
            THEN /\ pc' = [pc EXCEPT !["other"] = "D6"]
            ELSE /\ pc' = [pc EXCEPT !["other"] = "D5"]
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, items, 
                      dead, after, s, out, pass, k >>

D5 == /\ pc["other"] = "D5"
      /\ IF count = d
            THEN /\ dsleep' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED dsleep
      /\ pc' = [pc EXCEPT !["other"] = "D5a"]
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, ready, items, dead, 
                      after, s, out, pass, k, d >>

D5a == /\ pc["other"] = "D5a"
       /\ ~dsleep
       /\ pc' = [pc EXCEPT !["other"] = "D4"]
       /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, 
                       items, dead, after, s, out, pass, k, d >>

D6 == /\ pc["other"] = "D6"
      /\ dead' = TRUE
      /\ pc' = [pc EXCEPT !["other"] = "Done"]
      /\ UNCHANGED << mtx, seq, count, leaving, sleepers, dsleep, ready, items, 
                      after, s, out, pass, k, d >>

other == B0 \/ B1 \/ B2 \/ S1 \/ S2 \/ S3 \/ B3 \/ D0 \/ D1 \/ D2 \/ D3
            \/ D3a \/ D4 \/ D5 \/ D5a \/ D6

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == other
           \/ (\E self \in Waiters: waiter(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

NotAfter == ~after

Finishes == <>[](/\ pc["other"] = "Done"
                 /\ \A w \in Waiters: pc[w] = "Done" \/
                        (Mode = "signal" /\ items = 0))

=============================================================================
