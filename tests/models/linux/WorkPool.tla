----------------------------- MODULE WorkPool -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The workers of a Linux work queue
 * (sys/external/bsd/common/linux/linux_work.c).
 *
 * A work function may wait for other work on its own queue, as long as
 * the queue may run several at a time (max_active).  So there must be
 * a worker for whatever is queued.  Who queues work may not sleep and
 * cannot make one: it wakes an idle worker, and if there is none asks
 * the manager, a thread, which makes one.  A worker that has been
 * woken and has not run yet still counts as idle (wq_nidle), so a
 * second piece of work queued meanwhile wakes nobody: the worker looks
 * at what it leaves on the queue when it has taken its own.  A worker
 * that was idle for long leaves, unless it is the only one.
 *
 * flush_workqueue() waits until neither the queue nor a worker has
 * work with a number up to the latest when it was called.
 *
 * Checked, for work that queues other work and waits for it, work that
 * is queued again while it runs, a cancel and a flush at any time:
 * - no work item is run by two workers at a time (Once);
 * - never more than Max workers, and never none (Count);
 * - when a flush returns all that was queued before has been run or
 *   cancelled (Flushed);
 * - all the work queued is run or cancelled in the end, and the flush
 *   returns (Ends).
 *
 * The labels follow the code; the queue's lock is held through each
 * step.  linux_workqueue_thread: W1 work_next() and what follows, W2
 * the cv_timedwait(), W3 the function starts (and queues Dep[item]),
 * W4 it has waited, W5 it is done.  linux_workqueue_manager and
 * manager_look: M1, M2; there it may decide to wait for a tick once,
 * for the same work, when enough workers are awake.  queue_work: Q1.
 * cancel_work: C1.  flush_workqueue: F1 to F3.
 *
 * WorkPool.cfg is the code.  To fail (Variant):
 *   "single"    one worker, whatever max_active says: Ends
 *   "leave"     a worker does not look at what it leaves: Ends
 *   "twice"     work_next() does not skip what is running: Once
 *   "quiet"     a cancel does not wake who waits for the queue: Ends
 *   "last"      the only worker leaves too: Count
 *   "postpone"  the manager waits as long as workers are awake, and
 *               they always seem to be: Ends
 *
 * Not modelled: the two lists of a queue (one here, in the order of
 * the numbers, as work_next() sees them); that there is no memory for
 * a worker (the manager tries again); destroy_workqueue(); the
 * numbers' use by flush_work().
 *)
EXTENDS Naturals, Sequences, FiniteSets, TLC

CONSTANTS Workers, First,       \* all there can be; the one from the start
          Max,                  \* max_active
          Items, Dep,           \* Dep[i]: what i queues and waits for
          NoItem,
          Queued,               \* what the queuer queues, in order
          CancelOf,             \* what the canceller cancels, or NoItem
          Variant,
          a, b                  \* for the two below

DepChain == [i \in Items |-> IF i = a THEN b ELSE NoItem]
QueuedTwice == <<a, b, a>>

ASSUME First \in Workers /\ Max <= Cardinality(Workers)

(* --fair algorithm WorkPool
variables
    q = <<>>,                           \* wq_queue: <<item, number>>
    seq = 0,                            \* wq_seq
    fin = {},                           \* numbers run or cancelled
    alive = {First},                    \* wq_workers
    run = [w \in Workers |-> NoItem],   \* wk_work
    rseq = [w \in Workers |-> 0],       \* wk_seq
    nidle = 0,                          \* wq_nidle
    sleeping = {},                      \* on wq_cv
    asked = FALSE,                      \* wq_asked
    stuck = 0,                          \* wq_stuck
    fsleep = FALSE,                     \* the flusher on wq_donecv
    bad = FALSE;

define
    Limit == IF Variant = "single" THEN 1 ELSE Max
    OnQ(i) == \E k \in 1..Len(q) : q[k][1] = i
    Can(k) == Variant = "twice" \/ \A w \in Workers : run[w] # q[k][1]
    Ready == {k \in 1..Len(q) : Can(k)}
    Next1 == CHOOSE k \in Ready : \A j \in Ready : k <= j
    Drop(k) == SubSeq(q, 1, k - 1) \o SubSeq(q, k + 1, Len(q))
    Clear(s) == /\ \A k \in 1..Len(q) : q[k][2] > s
                /\ \A w \in Workers : run[w] = NoItem \/ rseq[w] > s
end define;

macro wake() begin                      \* worker_wake
    if nidle > 0 then
        if sleeping # {} then
            with s \in sleeping do
                sleeping := sleeping \ {s};
            end with;
        end if;
    elsif Cardinality(alive) < Limit then
        asked := TRUE;
    end if;
end macro;

macro enqueue(i) begin                  \* acquire_work, work_enqueue
    if ~OnQ(i) then
        seq := seq + 1;
        q := Append(q, <<i, seq>>);
        wake();
    end if;
end macro;

process worker \in Workers
variables idled = FALSE, timeo = FALSE, want = 0;
begin
W0: await self \in alive;
    idled := FALSE;
W1: if Ready = {} then
        if idled /\ (Cardinality(alive) > 1 \/ Variant = "last") then
            alive := alive \ {self};
            goto W0;
        else
            nidle := nidle + 1;
            sleeping := sleeping \cup {self};
            timeo := Cardinality(alive) > 1 \/ Variant = "last";
        end if;
    else
        with k = Next1, i = q[k][1] do
            idled := FALSE;
            run[self] := i;
            rseq[self] := q[k][2];
            q := Drop(k);
            if Variant # "leave" /\ \E j \in 1..Len(q) :
                \A w \in Workers : run[w] # q[j][1] then
                wake();
            end if;
        end with;
        goto W3;
    end if;
W2: either
        await self \notin sleeping;
        idled := FALSE;
    or
        await self \in sleeping /\ timeo;
        sleeping := sleeping \ {self};
        idled := TRUE;
    end either;
    nidle := nidle - 1;
    goto W1;
W3: if Dep[run[self]] # NoItem then
        want := IF OnQ(Dep[run[self]])
            THEN q[CHOOSE k \in 1..Len(q) : q[k][1] = Dep[run[self]]][2]
            ELSE seq + 1;
        enqueue(Dep[run[self]]);
W4:     await want \in fin;
    end if;
W5: fin := fin \cup {rseq[self]};
    run[self] := NoItem;
    fsleep := FALSE;
    goto W1;
end process;

process manager = "manager"
begin
M0: while TRUE do
M1:     await asked;
        asked := FALSE;
M2:     if nidle = 0 /\ Cardinality(alive) < Limit /\ Ready # {} then
            if Variant = "postpone" then
                asked := TRUE;
            else
                either
                    await q[Next1][2] # stuck;
                    stuck := q[Next1][2];
                    asked := TRUE;
                or
                    with w \in {x \in Workers \ alive : pc[x] = "W0"} do
                        alive := alive \cup {w};
                    end with;
                end either;
            end if;
        end if;
    end while;
end process;

process queuer = "queuer"
variables n = 1;
begin
Q1: while n <= Len(Queued) do
        enqueue(Queued[n]);
        n := n + 1;
    end while;
end process;

process canceller = "canceller"
begin
C1: if CancelOf # NoItem /\ OnQ(CancelOf) then
        with k \in {x \in 1..Len(q) : q[x][1] = CancelOf} do
            fin := fin \cup {q[k][2]};
            q := Drop(k);
        end with;
        if Variant # "quiet" then
            fsleep := FALSE;
        end if;
    end if;
end process;

process flusher = "flusher"
variables snap = 0;
begin
F1: snap := seq;
F2: if ~Clear(snap) then
        fsleep := TRUE;
F2w:    await ~fsleep;
        goto F2;
    end if;
F3: bad := ~((1..snap) \subseteq fin);
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES q, seq, fin, alive, run, rseq, nidle, sleeping, asked, stuck, 
          fsleep, bad, pc

(* define statement *)
Limit == IF Variant = "single" THEN 1 ELSE Max
OnQ(i) == \E k \in 1..Len(q) : q[k][1] = i
Can(k) == Variant = "twice" \/ \A w \in Workers : run[w] # q[k][1]
Ready == {k \in 1..Len(q) : Can(k)}
Next1 == CHOOSE k \in Ready : \A j \in Ready : k <= j
Drop(k) == SubSeq(q, 1, k - 1) \o SubSeq(q, k + 1, Len(q))
Clear(s) == /\ \A k \in 1..Len(q) : q[k][2] > s
            /\ \A w \in Workers : run[w] = NoItem \/ rseq[w] > s

VARIABLES idled, timeo, want, n, snap

vars == << q, seq, fin, alive, run, rseq, nidle, sleeping, asked, stuck, 
           fsleep, bad, pc, idled, timeo, want, n, snap >>

ProcSet == (Workers) \cup {"manager"} \cup {"queuer"} \cup {"canceller"} \cup {"flusher"}

Init == (* Global variables *)
        /\ q = <<>>
        /\ seq = 0
        /\ fin = {}
        /\ alive = {First}
        /\ run = [w \in Workers |-> NoItem]
        /\ rseq = [w \in Workers |-> 0]
        /\ nidle = 0
        /\ sleeping = {}
        /\ asked = FALSE
        /\ stuck = 0
        /\ fsleep = FALSE
        /\ bad = FALSE
        (* Process worker *)
        /\ idled = [self \in Workers |-> FALSE]
        /\ timeo = [self \in Workers |-> FALSE]
        /\ want = [self \in Workers |-> 0]
        (* Process queuer *)
        /\ n = 1
        (* Process flusher *)
        /\ snap = 0
        /\ pc = [self \in ProcSet |-> CASE self \in Workers -> "W0"
                                        [] self = "manager" -> "M0"
                                        [] self = "queuer" -> "Q1"
                                        [] self = "canceller" -> "C1"
                                        [] self = "flusher" -> "F1"]

W0(self) == /\ pc[self] = "W0"
            /\ self \in alive
            /\ idled' = [idled EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "W1"]
            /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, 
                            asked, stuck, fsleep, bad, timeo, want, n, snap >>

W1(self) == /\ pc[self] = "W1"
            /\ IF Ready = {}
                  THEN /\ IF idled[self] /\ (Cardinality(alive) > 1 \/ Variant = "last")
                             THEN /\ alive' = alive \ {self}
                                  /\ pc' = [pc EXCEPT ![self] = "W0"]
                                  /\ UNCHANGED << nidle, sleeping, timeo >>
                             ELSE /\ nidle' = nidle + 1
                                  /\ sleeping' = (sleeping \cup {self})
                                  /\ timeo' = [timeo EXCEPT ![self] = Cardinality(alive) > 1 \/ Variant = "last"]
                                  /\ pc' = [pc EXCEPT ![self] = "W2"]
                                  /\ alive' = alive
                       /\ UNCHANGED << q, run, rseq, asked, idled >>
                  ELSE /\ LET k == Next1 IN
                            LET i == q[k][1] IN
                              /\ idled' = [idled EXCEPT ![self] = FALSE]
                              /\ run' = [run EXCEPT ![self] = i]
                              /\ rseq' = [rseq EXCEPT ![self] = q[k][2]]
                              /\ q' = Drop(k)
                              /\ IF Variant # "leave" /\ \E j \in 1..Len(q') :
                                     \A w \in Workers : run'[w] # q'[j][1]
                                    THEN /\ IF nidle > 0
                                               THEN /\ IF sleeping # {}
                                                          THEN /\ \E s \in sleeping:
                                                                    sleeping' = sleeping \ {s}
                                                          ELSE /\ TRUE
                                                               /\ UNCHANGED sleeping
                                                    /\ asked' = asked
                                               ELSE /\ IF Cardinality(alive) < Limit
                                                          THEN /\ asked' = TRUE
                                                          ELSE /\ TRUE
                                                               /\ asked' = asked
                                                    /\ UNCHANGED sleeping
                                    ELSE /\ TRUE
                                         /\ UNCHANGED << sleeping, asked >>
                       /\ pc' = [pc EXCEPT ![self] = "W3"]
                       /\ UNCHANGED << alive, nidle, timeo >>
            /\ UNCHANGED << seq, fin, stuck, fsleep, bad, want, n, snap >>

W2(self) == /\ pc[self] = "W2"
            /\ \/ /\ self \notin sleeping
                  /\ idled' = [idled EXCEPT ![self] = FALSE]
                  /\ UNCHANGED sleeping
               \/ /\ self \in sleeping /\ timeo[self]
                  /\ sleeping' = sleeping \ {self}
                  /\ idled' = [idled EXCEPT ![self] = TRUE]
            /\ nidle' = nidle - 1
            /\ pc' = [pc EXCEPT ![self] = "W1"]
            /\ UNCHANGED << q, seq, fin, alive, run, rseq, asked, stuck, 
                            fsleep, bad, timeo, want, n, snap >>

W3(self) == /\ pc[self] = "W3"
            /\ IF Dep[run[self]] # NoItem
                  THEN /\ want' = [want EXCEPT ![self] =     IF OnQ(Dep[run[self]])
                                                         THEN q[CHOOSE k \in 1..Len(q) : q[k][1] = Dep[run[self]]][2]
                                                         ELSE seq + 1]
                       /\ IF ~OnQ((Dep[run[self]]))
                             THEN /\ seq' = seq + 1
                                  /\ q' = Append(q, <<(Dep[run[self]]), seq'>>)
                                  /\ IF nidle > 0
                                        THEN /\ IF sleeping # {}
                                                   THEN /\ \E s \in sleeping:
                                                             sleeping' = sleeping \ {s}
                                                   ELSE /\ TRUE
                                                        /\ UNCHANGED sleeping
                                             /\ asked' = asked
                                        ELSE /\ IF Cardinality(alive) < Limit
                                                   THEN /\ asked' = TRUE
                                                   ELSE /\ TRUE
                                                        /\ asked' = asked
                                             /\ UNCHANGED sleeping
                             ELSE /\ TRUE
                                  /\ UNCHANGED << q, seq, sleeping, asked >>
                       /\ pc' = [pc EXCEPT ![self] = "W4"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "W5"]
                       /\ UNCHANGED << q, seq, sleeping, asked, want >>
            /\ UNCHANGED << fin, alive, run, rseq, nidle, stuck, fsleep, bad, 
                            idled, timeo, n, snap >>

W4(self) == /\ pc[self] = "W4"
            /\ want[self] \in fin
            /\ pc' = [pc EXCEPT ![self] = "W5"]
            /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, 
                            asked, stuck, fsleep, bad, idled, timeo, want, n, 
                            snap >>

W5(self) == /\ pc[self] = "W5"
            /\ fin' = (fin \cup {rseq[self]})
            /\ run' = [run EXCEPT ![self] = NoItem]
            /\ fsleep' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "W1"]
            /\ UNCHANGED << q, seq, alive, rseq, nidle, sleeping, asked, stuck, 
                            bad, idled, timeo, want, n, snap >>

worker(self) == W0(self) \/ W1(self) \/ W2(self) \/ W3(self) \/ W4(self)
                   \/ W5(self)

M0 == /\ pc["manager"] = "M0"
      /\ pc' = [pc EXCEPT !["manager"] = "M1"]
      /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, asked, 
                      stuck, fsleep, bad, idled, timeo, want, n, snap >>

M1 == /\ pc["manager"] = "M1"
      /\ asked
      /\ asked' = FALSE
      /\ pc' = [pc EXCEPT !["manager"] = "M2"]
      /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, stuck, 
                      fsleep, bad, idled, timeo, want, n, snap >>

M2 == /\ pc["manager"] = "M2"
      /\ IF nidle = 0 /\ Cardinality(alive) < Limit /\ Ready # {}
            THEN /\ IF Variant = "postpone"
                       THEN /\ asked' = TRUE
                            /\ UNCHANGED << alive, stuck >>
                       ELSE /\ \/ /\ q[Next1][2] # stuck
                                  /\ stuck' = q[Next1][2]
                                  /\ asked' = TRUE
                                  /\ alive' = alive
                               \/ /\ \E w \in {x \in Workers \ alive : pc[x] = "W0"}:
                                       alive' = (alive \cup {w})
                                  /\ UNCHANGED <<asked, stuck>>
            ELSE /\ TRUE
                 /\ UNCHANGED << alive, asked, stuck >>
      /\ pc' = [pc EXCEPT !["manager"] = "M0"]
      /\ UNCHANGED << q, seq, fin, run, rseq, nidle, sleeping, fsleep, bad, 
                      idled, timeo, want, n, snap >>

manager == M0 \/ M1 \/ M2

Q1 == /\ pc["queuer"] = "Q1"
      /\ IF n <= Len(Queued)
            THEN /\ IF ~OnQ((Queued[n]))
                       THEN /\ seq' = seq + 1
                            /\ q' = Append(q, <<(Queued[n]), seq'>>)
                            /\ IF nidle > 0
                                  THEN /\ IF sleeping # {}
                                             THEN /\ \E s \in sleeping:
                                                       sleeping' = sleeping \ {s}
                                             ELSE /\ TRUE
                                                  /\ UNCHANGED sleeping
                                       /\ asked' = asked
                                  ELSE /\ IF Cardinality(alive) < Limit
                                             THEN /\ asked' = TRUE
                                             ELSE /\ TRUE
                                                  /\ asked' = asked
                                       /\ UNCHANGED sleeping
                       ELSE /\ TRUE
                            /\ UNCHANGED << q, seq, sleeping, asked >>
                 /\ n' = n + 1
                 /\ pc' = [pc EXCEPT !["queuer"] = "Q1"]
            ELSE /\ pc' = [pc EXCEPT !["queuer"] = "Done"]
                 /\ UNCHANGED << q, seq, sleeping, asked, n >>
      /\ UNCHANGED << fin, alive, run, rseq, nidle, stuck, fsleep, bad, idled, 
                      timeo, want, snap >>

queuer == Q1

C1 == /\ pc["canceller"] = "C1"
      /\ IF CancelOf # NoItem /\ OnQ(CancelOf)
            THEN /\ \E k \in {x \in 1..Len(q) : q[x][1] = CancelOf}:
                      /\ fin' = (fin \cup {q[k][2]})
                      /\ q' = Drop(k)
                 /\ IF Variant # "quiet"
                       THEN /\ fsleep' = FALSE
                       ELSE /\ TRUE
                            /\ UNCHANGED fsleep
            ELSE /\ TRUE
                 /\ UNCHANGED << q, fin, fsleep >>
      /\ pc' = [pc EXCEPT !["canceller"] = "Done"]
      /\ UNCHANGED << seq, alive, run, rseq, nidle, sleeping, asked, stuck, 
                      bad, idled, timeo, want, n, snap >>

canceller == C1

F1 == /\ pc["flusher"] = "F1"
      /\ snap' = seq
      /\ pc' = [pc EXCEPT !["flusher"] = "F2"]
      /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, asked, 
                      stuck, fsleep, bad, idled, timeo, want, n >>

F2 == /\ pc["flusher"] = "F2"
      /\ IF ~Clear(snap)
            THEN /\ fsleep' = TRUE
                 /\ pc' = [pc EXCEPT !["flusher"] = "F2w"]
            ELSE /\ pc' = [pc EXCEPT !["flusher"] = "F3"]
                 /\ UNCHANGED fsleep
      /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, asked, 
                      stuck, bad, idled, timeo, want, n, snap >>

F2w == /\ pc["flusher"] = "F2w"
       /\ ~fsleep
       /\ pc' = [pc EXCEPT !["flusher"] = "F2"]
       /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, asked, 
                       stuck, fsleep, bad, idled, timeo, want, n, snap >>

F3 == /\ pc["flusher"] = "F3"
      /\ bad' = ~((1..snap) \subseteq fin)
      /\ pc' = [pc EXCEPT !["flusher"] = "Done"]
      /\ UNCHANGED << q, seq, fin, alive, run, rseq, nidle, sleeping, asked, 
                      stuck, fsleep, idled, timeo, want, n, snap >>

flusher == F1 \/ F2 \/ F2w \/ F3

Next == manager \/ queuer \/ canceller \/ flusher
           \/ (\E self \in Workers: worker(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

Once == \A v, w \in Workers :
    v # w /\ run[v] # NoItem => run[v] # run[w]
Count == Cardinality(alive) \in 1..Limit
Flushed == ~bad
Ends == <>[](pc["flusher"] = "Done" /\ pc["queuer"] = "Done" /\
    (1..seq) \subseteq fin)

=============================================================================
