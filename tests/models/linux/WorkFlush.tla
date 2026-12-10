---------------------------- MODULE WorkFlush -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Waiting for all the work on a queue (flush_workqueue and
 * linux_workqueue_thread in sys/external/bsd/common/linux/linux_work.c).
 *
 * A workqueue has two lists: work to run (wq_queue) and delayed work
 * whose delay is over (wq_dqueue).  Its worker runs them in batches:
 * it puts a marker at the end of the first list and runs what is in
 * front of it, does the same with the second, and then counts the
 * batch (wq_gen).  It gives up the queue's lock only while a work
 * function runs.  flush_workqueue() notes the count the worker must
 * reach -- one more, or two more if a batch is in progress
 * (wq_inbatch) -- and waits for it, or for a worker with nothing to
 * do.
 *
 * Checked, for work put on either list at any time and a work item
 * that may put itself back:
 * - when a flush returns, every piece of work that was on a list or
 *   running when it was called has run to its end (Flushed, as the
 *   assertion at F3);
 * - every flush returns (Returns).
 *
 * The labels follow the code.  linux_workqueue_thread: W1 the wait
 * for work and the start of a batch, W2 the marker on a list, W3 the
 * next work item taken off it and the lock given up, W4 the function
 * has returned and the lock is taken again, W5 the batch counted.
 * The model lets others in at W2, W3 and W5 as well, where the code
 * keeps the lock: it is the harsher for it.  flush_workqueue: F1 the
 * count to wait for, F2 the wait, F3 the return.  queue_work and the
 * callout of a delayed work item: Q1.
 *
 * WorkFlush.cfg is the code (Mode = "gen").  Kept outside the tree,
 * to fail: a work item put on the first list as a marker and waited
 * for (Mode = "marker"), and a wait for one more batch whether or not
 * one is in progress (Mode = "one").
 *
 * Not modelled: delayed work still waiting for its delay and RCU work
 * waiting for a grace period (neither is on a list yet), cancelling,
 * a flush from the worker itself, the end of the queue.
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Imm,          \* work items for the first list
          Del,          \* delayed work items, for the second
          Again,        \* items that put themselves back, once
          Rounds,       \* how often each is queued, and flushes
          Mode          \* "gen", "marker" or "one"

Marker == "marker"
Fw == "fw"
None == "none"
Items == Imm \cup Del \cup {Fw}
ListOf(i) == IF i \in Del THEN 2 ELSE 1
In(s, i) == \E k \in 1..Len(s) : s[k] = i

(* --fair algorithm WorkFlush
variables
    q = <<<<>>, <<>>>>,                 \* wq_queue, wq_dqueue
    gen = 0,                            \* wq_gen
    inbatch = FALSE,                    \* wq_inbatch
    enq = [i \in Items |-> 0],          \* times put on a list
    done = [i \in Items |-> 0],         \* times run to the end
    bad = FALSE;

process worker = "worker"
variables qi = 1, w = None, self2 = [i \in Items |-> FALSE];
begin
W0: while TRUE do
W1:     await q[1] # <<>> \/ q[2] # <<>>;
        inbatch := TRUE;
        qi := 1;
W2:     while qi <= 2 do
            if q[qi] = <<>> then
                qi := qi + 1;
            else
                q[qi] := Append(q[qi], Marker);
W3:             while Head(q[qi]) # Marker do
                    w := Head(q[qi]);
                    q[qi] := Tail(q[qi]);
W4:                 if w \in Again /\ ~self2[w] /\ ~In(q[ListOf(w)], w) then
                        q[ListOf(w)] := Append(q[ListOf(w)], w);
                        enq[w] := enq[w] + 1;
                        self2[w] := TRUE;
                    end if;
                    done[w] := done[w] + 1;
                    w := None;
                end while;
                q[qi] := Tail(q[qi]);
                qi := qi + 1;
            end if;
        end while;
W5:     inbatch := FALSE;
        gen := gen + 1;
    end while;
end process;

process queuer \in Imm \cup Del
variables n = 0;
begin
Q0: while n < Rounds do
Q1:     if ~In(q[ListOf(self)], self) then
            q[ListOf(self)] := Append(q[ListOf(self)], self);
            enq[self] := enq[self] + 1;
        end if;
        n := n + 1;
    end while;
end process;

process flusher = "flusher"
variables f = 0, snap = [i \in Items |-> 0], target = 0, fwn = 0;
begin
F0: while f < Rounds do
F1:     snap := enq;
        f := f + 1;
        if Mode = "marker" then
            q[1] := Append(q[1], Fw);
            fwn := done[Fw] + 1;
        else
            target := gen + (IF inbatch /\ Mode = "gen" THEN 2 ELSE 1);
        end if;
F2:     if Mode = "marker" then
            await done[Fw] >= fwn;
        else
            await gen >= target \/
                (~inbatch /\ q[1] = <<>> /\ q[2] = <<>>);
        end if;
F3:     if \E i \in Imm \cup Del : done[i] < snap[i] then
            bad := TRUE;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES q, gen, inbatch, enq, done, bad, pc, qi, w, self2, n, f, snap, 
          target, fwn

vars == << q, gen, inbatch, enq, done, bad, pc, qi, w, self2, n, f, snap, 
           target, fwn >>

ProcSet == {"worker"} \cup (Imm \cup Del) \cup {"flusher"}

Init == (* Global variables *)
        /\ q = <<<<>>, <<>>>>
        /\ gen = 0
        /\ inbatch = FALSE
        /\ enq = [i \in Items |-> 0]
        /\ done = [i \in Items |-> 0]
        /\ bad = FALSE
        (* Process worker *)
        /\ qi = 1
        /\ w = None
        /\ self2 = [i \in Items |-> FALSE]
        (* Process queuer *)
        /\ n = [self \in Imm \cup Del |-> 0]
        (* Process flusher *)
        /\ f = 0
        /\ snap = [i \in Items |-> 0]
        /\ target = 0
        /\ fwn = 0
        /\ pc = [self \in ProcSet |-> CASE self = "worker" -> "W0"
                                        [] self \in Imm \cup Del -> "Q0"
                                        [] self = "flusher" -> "F0"]

W0 == /\ pc["worker"] = "W0"
      /\ pc' = [pc EXCEPT !["worker"] = "W1"]
      /\ UNCHANGED << q, gen, inbatch, enq, done, bad, qi, w, self2, n, f, 
                      snap, target, fwn >>

W1 == /\ pc["worker"] = "W1"
      /\ q[1] # <<>> \/ q[2] # <<>>
      /\ inbatch' = TRUE
      /\ qi' = 1
      /\ pc' = [pc EXCEPT !["worker"] = "W2"]
      /\ UNCHANGED << q, gen, enq, done, bad, w, self2, n, f, snap, target, 
                      fwn >>

W2 == /\ pc["worker"] = "W2"
      /\ IF qi <= 2
            THEN /\ IF q[qi] = <<>>
                       THEN /\ qi' = qi + 1
                            /\ pc' = [pc EXCEPT !["worker"] = "W2"]
                            /\ q' = q
                       ELSE /\ q' = [q EXCEPT ![qi] = Append(q[qi], Marker)]
                            /\ pc' = [pc EXCEPT !["worker"] = "W3"]
                            /\ qi' = qi
            ELSE /\ pc' = [pc EXCEPT !["worker"] = "W5"]
                 /\ UNCHANGED << q, qi >>
      /\ UNCHANGED << gen, inbatch, enq, done, bad, w, self2, n, f, snap, 
                      target, fwn >>

W3 == /\ pc["worker"] = "W3"
      /\ IF Head(q[qi]) # Marker
            THEN /\ w' = Head(q[qi])
                 /\ q' = [q EXCEPT ![qi] = Tail(q[qi])]
                 /\ pc' = [pc EXCEPT !["worker"] = "W4"]
                 /\ qi' = qi
            ELSE /\ q' = [q EXCEPT ![qi] = Tail(q[qi])]
                 /\ qi' = qi + 1
                 /\ pc' = [pc EXCEPT !["worker"] = "W2"]
                 /\ w' = w
      /\ UNCHANGED << gen, inbatch, enq, done, bad, self2, n, f, snap, target, 
                      fwn >>

W4 == /\ pc["worker"] = "W4"
      /\ IF w \in Again /\ ~self2[w] /\ ~In(q[ListOf(w)], w)
            THEN /\ q' = [q EXCEPT ![ListOf(w)] = Append(q[ListOf(w)], w)]
                 /\ enq' = [enq EXCEPT ![w] = enq[w] + 1]
                 /\ self2' = [self2 EXCEPT ![w] = TRUE]
            ELSE /\ TRUE
                 /\ UNCHANGED << q, enq, self2 >>
      /\ done' = [done EXCEPT ![w] = done[w] + 1]
      /\ w' = None
      /\ pc' = [pc EXCEPT !["worker"] = "W3"]
      /\ UNCHANGED << gen, inbatch, bad, qi, n, f, snap, target, fwn >>

W5 == /\ pc["worker"] = "W5"
      /\ inbatch' = FALSE
      /\ gen' = gen + 1
      /\ pc' = [pc EXCEPT !["worker"] = "W0"]
      /\ UNCHANGED << q, enq, done, bad, qi, w, self2, n, f, snap, target, fwn >>

worker == W0 \/ W1 \/ W2 \/ W3 \/ W4 \/ W5

Q0(self) == /\ pc[self] = "Q0"
            /\ IF n[self] < Rounds
                  THEN /\ pc' = [pc EXCEPT ![self] = "Q1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << q, gen, inbatch, enq, done, bad, qi, w, self2, n, 
                            f, snap, target, fwn >>

Q1(self) == /\ pc[self] = "Q1"
            /\ IF ~In(q[ListOf(self)], self)
                  THEN /\ q' = [q EXCEPT ![ListOf(self)] = Append(q[ListOf(self)], self)]
                       /\ enq' = [enq EXCEPT ![self] = enq[self] + 1]
                  ELSE /\ TRUE
                       /\ UNCHANGED << q, enq >>
            /\ n' = [n EXCEPT ![self] = n[self] + 1]
            /\ pc' = [pc EXCEPT ![self] = "Q0"]
            /\ UNCHANGED << gen, inbatch, done, bad, qi, w, self2, f, snap, 
                            target, fwn >>

queuer(self) == Q0(self) \/ Q1(self)

F0 == /\ pc["flusher"] = "F0"
      /\ IF f < Rounds
            THEN /\ pc' = [pc EXCEPT !["flusher"] = "F1"]
            ELSE /\ pc' = [pc EXCEPT !["flusher"] = "Done"]
      /\ UNCHANGED << q, gen, inbatch, enq, done, bad, qi, w, self2, n, f, 
                      snap, target, fwn >>

F1 == /\ pc["flusher"] = "F1"
      /\ snap' = enq
      /\ f' = f + 1
      /\ IF Mode = "marker"
            THEN /\ q' = [q EXCEPT ![1] = Append(q[1], Fw)]
                 /\ fwn' = done[Fw] + 1
                 /\ UNCHANGED target
            ELSE /\ target' = gen + (IF inbatch /\ Mode = "gen" THEN 2 ELSE 1)
                 /\ UNCHANGED << q, fwn >>
      /\ pc' = [pc EXCEPT !["flusher"] = "F2"]
      /\ UNCHANGED << gen, inbatch, enq, done, bad, qi, w, self2, n >>

F2 == /\ pc["flusher"] = "F2"
      /\ IF Mode = "marker"
            THEN /\ done[Fw] >= fwn
            ELSE /\   gen >= target \/
                    (~inbatch /\ q[1] = <<>> /\ q[2] = <<>>)
      /\ pc' = [pc EXCEPT !["flusher"] = "F3"]
      /\ UNCHANGED << q, gen, inbatch, enq, done, bad, qi, w, self2, n, f, 
                      snap, target, fwn >>

F3 == /\ pc["flusher"] = "F3"
      /\ IF \E i \in Imm \cup Del : done[i] < snap[i]
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["flusher"] = "F0"]
      /\ UNCHANGED << q, gen, inbatch, enq, done, qi, w, self2, n, f, snap, 
                      target, fwn >>

flusher == F0 \/ F1 \/ F2 \/ F3

Next == worker \/ flusher
           \/ (\E self \in Imm \cup Del: queuer(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

Flushed == ~bad

Returns == <>(pc["flusher"] = "Done")

=============================================================================
