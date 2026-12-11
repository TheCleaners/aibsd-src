----------------------------- MODULE Taskqueue -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A task queue with several threads (taskqueue_enqueue_locked,
 * taskqueue_run_locked, taskqueue_thread_loop, taskqueue_cancel_locked,
 * taskqueue_drain, taskqueue_block, taskqueue_unblock and
 * taskqueue_free in sys/kern/subr_taskqueue.c).
 *
 * Everything happens under the queue's lock but the task's function,
 * so each step here is one stretch of code with the lock held.  The
 * waits are condition variables as they are: a thread that sleeps
 * goes on only when someone wakes it, a signal wakes one sleeper and
 * is lost if there is none.
 *
 * Checked, for clients that enqueue, cancel and drain tasks and block
 * and unblock the queue in any order, and one that frees the queue
 * when they are done:
 * - a task is on the queue exactly when its pending count is not
 *   zero, and once only (OnQueue);
 * - every accepted enqueue is accounted for: it is still pending, a
 *   run of the task was told of it, or a cancel was (Accounted);
 * - a drain returns only when the task is neither queued nor running
 *   (NoAssert);
 * - a task is never left on the queue with every thread asleep,
 *   unless the queue is blocked: that is all a block holds back
 *   (NoStrand);
 * - everybody finishes: no drain and no thread sleeps for ever, and
 *   freeing the queue returns with every task run (Finishes, AllRun).
 *
 * A block keeps an enqueue from waking a thread and nothing else: a
 * thread that is awake goes on taking tasks.  Taskqueue_blockdrain.cfg
 * checks what callers build on that: one client enqueues a task,
 * blocks the queue, drains the task and unblocks, while the other
 * does anything but enqueue that task.  The drain returns, because
 * the task's thread was woken before the block.
 *
 * Labels.  Thread: W1 taskqueue_run_locked's loop and the thread
 * loop's decision to sleep or to end, W2 the function, W3 back under
 * the lock, Ws asleep.  Client: C1 picks what to do; D1/D2
 * taskqueue_drain's loop and its sleep; B2 unblock after a block; P1
 * to P3 the block, drain, unblock sequence.
 * Closer: F1 to F3 taskqueue_free.
 *
 * Taskqueue.cfg is the code.  Kept outside the tree, to fail: the run
 * loop stopping at a block (Variant = "strictblock", which fails
 * Taskqueue_blockdrain.cfg), unblock not notifying (Variant =
 * "quietunblock"), a cancel not waking those
 * who drain the task (Variant = "quietcancel"), the finished task waking
 * drainers only if someone was waiting before it started (Variant =
 * "stalewaiters").
 *
 * Not modelled: priorities, timeout tasks, the barrier of drain_all
 * and quiesce, softint-backed queues, the pending count's cap.
 *)
EXTENDS Naturals, Sequences, FiniteSets, TLC

CONSTANTS Tasks, Workers, Clients, Ops, Variant, Pattern

\* The client and the task of the block, drain, unblock sequence.
PC == CHOOSE c \in Clients : TRUE
PT == CHOOSE t \in Tasks : TRUE

None == "none"

Remove(q, t) == SelectSeq(q, LAMBDA x : x # t)
InQueue(q, t) == \E i \in 1..Len(q) : q[i] = t
Sum(f) == LET RECURSIVE S(_)
              S(D) == IF D = {} THEN 0
                      ELSE LET x == CHOOSE x \in D : TRUE
                           IN f[x] + S(D \ {x})
          IN S(DOMAIN f)

(* --fair algorithm Taskqueue
variables
    queue = << >>,                          \* tq_queue
    pending = [t \in Tasks |-> 0],          \* ta_pending
    running = [w \in Workers |-> None],     \* tb_running
    blocked = FALSE,                        \* TQ_FLAGS_BLOCKED
    active = TRUE,                          \* TQ_FLAGS_ACTIVE
    tcount = Cardinality(Workers),          \* tq_tcount
    asleep = [w \in Workers |-> FALSE],     \* on tq_work_cv
    dwait = [c \in Clients |-> FALSE],      \* on tq_done_cv
    waiters = 0,                            \* tq_waiters
    accepted = 0, ran = 0, cancelled = 0,
    left = Cardinality(Clients),            \* clients not done
    bad = FALSE;

define
    Sleepers == {w \in Workers : asleep[w]}
end define;

\* cv_signal(&tq_work_cv)
macro signal_work() begin
    if Sleepers # {} then
        with zz \in Sleepers do
            asleep[zz] := FALSE;
        end with;
    end if;
end macro;

\* taskqueue_enqueue
macro enqueue(tt) begin
    accepted := accepted + 1;
    if pending[tt] # 0 then
        pending[tt] := pending[tt] + 1;
    else
        queue := Append(queue, tt);
        pending[tt] := 1;
        if ~blocked then
            signal_work();
        end if;
    end if;
end macro;

\* taskqueue_unblock
macro unblock() begin
    blocked := FALSE;
    if Variant # "quietunblock" /\ queue # << >> then
        signal_work();
    end if;
end macro;

\* taskqueue_drain
procedure drain(dt = None)
begin
D1: if pending[dt] # 0 \/ \E w \in Workers : running[w] = dt then
        waiters := waiters + 1;
        dwait[self] := TRUE;
D2:     await ~dwait[self];
        waiters := waiters - 1;
        goto D1;
    else
        \* what taskqueue_drain() promises on return
        if InQueue(queue, dt) then
            bad := TRUE;
        end if;
        return;
    end if;
end procedure;

process worker \in Workers
variables task = None, npend = 0, stale = 0;
begin
W1: while TRUE do
        if (Variant # "strictblock" \/ ~blocked) /\ queue # << >> then
            task := Head(queue);
            queue := Tail(queue);
            npend := pending[task];
            pending[task] := 0;
            running[self] := task;
            stale := waiters;
W2:         ran := ran + npend;             \* the function
W3:         running[self] := None;
            if (Variant = "stalewaiters" /\ stale # 0) \/
               (Variant # "stalewaiters" /\ waiters # 0) then
                dwait := [c \in Clients |-> FALSE];
            end if;
        elsif ~active then
            tcount := tcount - 1;           \* wakes taskqueue_free
            goto Wend;
        else
            asleep[self] := TRUE;
Ws:         await ~asleep[self];
        end if;
    end while;
Wend: skip;
end process;

process client \in Clients
variables n = 0;
begin
C0: if Pattern /\ self = PC then
        enqueue(PT);
P1:     blocked := TRUE;                    \* taskqueue_block
P2:     call drain(PT);
P3:     unblock();
        goto C2;
    end if;
C1: while n < Ops do
        n := n + 1;
        either                              \* taskqueue_enqueue
            with tt \in IF Pattern THEN Tasks \ {PT} ELSE Tasks do
                enqueue(tt);
            end with;
        or                                  \* taskqueue_cancel
            with tt \in Tasks do
                if pending[tt] # 0 /\ waiters # 0 /\
                   Variant # "quietcancel" then
                    dwait := [c \in Clients |-> FALSE];
                end if;
                queue := Remove(queue, tt);
                cancelled := cancelled + pending[tt];
                pending[tt] := 0;
            end with;
        or                                  \* taskqueue_drain
            with tt \in Tasks do
                call drain(tt);
            end with;
        or                                  \* block, and unblock later
            blocked := TRUE;
B2:         unblock();
        end either;
    end while;
C2: left := left - 1;
end process;

process closer = "closer"
begin
F1: await left = 0;                         \* taskqueue_free
    active := FALSE;
    blocked := FALSE;
F2: asleep := [w \in Workers |-> FALSE];    \* cv_broadcast
F3: await tcount = 0;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "181c2a1a" /\ chksum(tla) = "533a45b")
VARIABLES queue, pending, running, blocked, active, tcount, asleep, dwait, 
          waiters, accepted, ran, cancelled, left, bad, pc, stack

(* define statement *)
Sleepers == {w \in Workers : asleep[w]}

VARIABLES dt, task, npend, stale, n

vars == << queue, pending, running, blocked, active, tcount, asleep, dwait, 
           waiters, accepted, ran, cancelled, left, bad, pc, stack, dt, task, 
           npend, stale, n >>

ProcSet == (Workers) \cup (Clients) \cup {"closer"}

Init == (* Global variables *)
        /\ queue = << >>
        /\ pending = [t \in Tasks |-> 0]
        /\ running = [w \in Workers |-> None]
        /\ blocked = FALSE
        /\ active = TRUE
        /\ tcount = Cardinality(Workers)
        /\ asleep = [w \in Workers |-> FALSE]
        /\ dwait = [c \in Clients |-> FALSE]
        /\ waiters = 0
        /\ accepted = 0
        /\ ran = 0
        /\ cancelled = 0
        /\ left = Cardinality(Clients)
        /\ bad = FALSE
        (* Procedure drain *)
        /\ dt = [ self \in ProcSet |-> None]
        (* Process worker *)
        /\ task = [self \in Workers |-> None]
        /\ npend = [self \in Workers |-> 0]
        /\ stale = [self \in Workers |-> 0]
        (* Process client *)
        /\ n = [self \in Clients |-> 0]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in Workers -> "W1"
                                        [] self \in Clients -> "C0"
                                        [] self = "closer" -> "F1"]

D1(self) == /\ pc[self] = "D1"
            /\ IF pending[dt[self]] # 0 \/ \E w \in Workers : running[w] = dt[self]
                  THEN /\ waiters' = waiters + 1
                       /\ dwait' = [dwait EXCEPT ![self] = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "D2"]
                       /\ UNCHANGED << bad, stack, dt >>
                  ELSE /\ IF InQueue(queue, dt[self])
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ dt' = [dt EXCEPT ![self] = Head(stack[self]).dt]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << dwait, waiters >>
            /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                            asleep, accepted, ran, cancelled, left, task, 
                            npend, stale, n >>

D2(self) == /\ pc[self] = "D2"
            /\ ~dwait[self]
            /\ waiters' = waiters - 1
            /\ pc' = [pc EXCEPT ![self] = "D1"]
            /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                            asleep, dwait, accepted, ran, cancelled, left, bad, 
                            stack, dt, task, npend, stale, n >>

drain(self) == D1(self) \/ D2(self)

W1(self) == /\ pc[self] = "W1"
            /\ IF (Variant # "strictblock" \/ ~blocked) /\ queue # << >>
                  THEN /\ task' = [task EXCEPT ![self] = Head(queue)]
                       /\ queue' = Tail(queue)
                       /\ npend' = [npend EXCEPT ![self] = pending[task'[self]]]
                       /\ pending' = [pending EXCEPT ![task'[self]] = 0]
                       /\ running' = [running EXCEPT ![self] = task'[self]]
                       /\ stale' = [stale EXCEPT ![self] = waiters]
                       /\ pc' = [pc EXCEPT ![self] = "W2"]
                       /\ UNCHANGED << tcount, asleep >>
                  ELSE /\ IF ~active
                             THEN /\ tcount' = tcount - 1
                                  /\ pc' = [pc EXCEPT ![self] = "Wend"]
                                  /\ UNCHANGED asleep
                             ELSE /\ asleep' = [asleep EXCEPT ![self] = TRUE]
                                  /\ pc' = [pc EXCEPT ![self] = "Ws"]
                                  /\ UNCHANGED tcount
                       /\ UNCHANGED << queue, pending, running, task, npend, 
                                       stale >>
            /\ UNCHANGED << blocked, active, dwait, waiters, accepted, ran, 
                            cancelled, left, bad, stack, dt, n >>

W2(self) == /\ pc[self] = "W2"
            /\ ran' = ran + npend[self]
            /\ pc' = [pc EXCEPT ![self] = "W3"]
            /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                            asleep, dwait, waiters, accepted, cancelled, left, 
                            bad, stack, dt, task, npend, stale, n >>

W3(self) == /\ pc[self] = "W3"
            /\ running' = [running EXCEPT ![self] = None]
            /\ IF (Variant = "stalewaiters" /\ stale[self] # 0) \/
                  (Variant # "stalewaiters" /\ waiters # 0)
                  THEN /\ dwait' = [c \in Clients |-> FALSE]
                  ELSE /\ TRUE
                       /\ dwait' = dwait
            /\ pc' = [pc EXCEPT ![self] = "W1"]
            /\ UNCHANGED << queue, pending, blocked, active, tcount, asleep, 
                            waiters, accepted, ran, cancelled, left, bad, 
                            stack, dt, task, npend, stale, n >>

Ws(self) == /\ pc[self] = "Ws"
            /\ ~asleep[self]
            /\ pc' = [pc EXCEPT ![self] = "W1"]
            /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                            asleep, dwait, waiters, accepted, ran, cancelled, 
                            left, bad, stack, dt, task, npend, stale, n >>

Wend(self) == /\ pc[self] = "Wend"
              /\ TRUE
              /\ pc' = [pc EXCEPT ![self] = "Done"]
              /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                              asleep, dwait, waiters, accepted, ran, cancelled, 
                              left, bad, stack, dt, task, npend, stale, n >>

worker(self) == W1(self) \/ W2(self) \/ W3(self) \/ Ws(self) \/ Wend(self)

C0(self) == /\ pc[self] = "C0"
            /\ IF Pattern /\ self = PC
                  THEN /\ accepted' = accepted + 1
                       /\ IF pending[PT] # 0
                             THEN /\ pending' = [pending EXCEPT ![PT] = pending[PT] + 1]
                                  /\ UNCHANGED << queue, asleep >>
                             ELSE /\ queue' = Append(queue, PT)
                                  /\ pending' = [pending EXCEPT ![PT] = 1]
                                  /\ IF ~blocked
                                        THEN /\ IF Sleepers # {}
                                                   THEN /\ \E zz \in Sleepers:
                                                             asleep' = [asleep EXCEPT ![zz] = FALSE]
                                                   ELSE /\ TRUE
                                                        /\ UNCHANGED asleep
                                        ELSE /\ TRUE
                                             /\ UNCHANGED asleep
                       /\ pc' = [pc EXCEPT ![self] = "P1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "C1"]
                       /\ UNCHANGED << queue, pending, asleep, accepted >>
            /\ UNCHANGED << running, blocked, active, tcount, dwait, waiters, 
                            ran, cancelled, left, bad, stack, dt, task, npend, 
                            stale, n >>

P1(self) == /\ pc[self] = "P1"
            /\ blocked' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "P2"]
            /\ UNCHANGED << queue, pending, running, active, tcount, asleep, 
                            dwait, waiters, accepted, ran, cancelled, left, 
                            bad, stack, dt, task, npend, stale, n >>

P2(self) == /\ pc[self] = "P2"
            /\ /\ dt' = [dt EXCEPT ![self] = PT]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "drain",
                                                        pc        |->  "P3",
                                                        dt        |->  dt[self] ] >>
                                                    \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "D1"]
            /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                            asleep, dwait, waiters, accepted, ran, cancelled, 
                            left, bad, task, npend, stale, n >>

P3(self) == /\ pc[self] = "P3"
            /\ blocked' = FALSE
            /\ IF Variant # "quietunblock" /\ queue # << >>
                  THEN /\ IF Sleepers # {}
                             THEN /\ \E zz \in Sleepers:
                                       asleep' = [asleep EXCEPT ![zz] = FALSE]
                             ELSE /\ TRUE
                                  /\ UNCHANGED asleep
                  ELSE /\ TRUE
                       /\ UNCHANGED asleep
            /\ pc' = [pc EXCEPT ![self] = "C2"]
            /\ UNCHANGED << queue, pending, running, active, tcount, dwait, 
                            waiters, accepted, ran, cancelled, left, bad, 
                            stack, dt, task, npend, stale, n >>

C1(self) == /\ pc[self] = "C1"
            /\ IF n[self] < Ops
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ \/ /\ \E tt \in IF Pattern THEN Tasks \ {PT} ELSE Tasks:
                                  /\ accepted' = accepted + 1
                                  /\ IF pending[tt] # 0
                                        THEN /\ pending' = [pending EXCEPT ![tt] = pending[tt] + 1]
                                             /\ UNCHANGED << queue, asleep >>
                                        ELSE /\ queue' = Append(queue, tt)
                                             /\ pending' = [pending EXCEPT ![tt] = 1]
                                             /\ IF ~blocked
                                                   THEN /\ IF Sleepers # {}
                                                              THEN /\ \E zz \in Sleepers:
                                                                        asleep' = [asleep EXCEPT ![zz] = FALSE]
                                                              ELSE /\ TRUE
                                                                   /\ UNCHANGED asleep
                                                   ELSE /\ TRUE
                                                        /\ UNCHANGED asleep
                             /\ pc' = [pc EXCEPT ![self] = "C1"]
                             /\ UNCHANGED <<blocked, dwait, cancelled, stack, dt>>
                          \/ /\ \E tt \in Tasks:
                                  /\ IF pending[tt] # 0 /\ waiters # 0 /\
                                        Variant # "quietcancel"
                                        THEN /\ dwait' = [c \in Clients |-> FALSE]
                                        ELSE /\ TRUE
                                             /\ dwait' = dwait
                                  /\ queue' = Remove(queue, tt)
                                  /\ cancelled' = cancelled + pending[tt]
                                  /\ pending' = [pending EXCEPT ![tt] = 0]
                             /\ pc' = [pc EXCEPT ![self] = "C1"]
                             /\ UNCHANGED <<blocked, asleep, accepted, stack, dt>>
                          \/ /\ \E tt \in Tasks:
                                  /\ /\ dt' = [dt EXCEPT ![self] = tt]
                                     /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "drain",
                                                                              pc        |->  "C1",
                                                                              dt        |->  dt[self] ] >>
                                                                          \o stack[self]]
                                  /\ pc' = [pc EXCEPT ![self] = "D1"]
                             /\ UNCHANGED <<queue, pending, blocked, asleep, dwait, accepted, cancelled>>
                          \/ /\ blocked' = TRUE
                             /\ pc' = [pc EXCEPT ![self] = "B2"]
                             /\ UNCHANGED <<queue, pending, asleep, dwait, accepted, cancelled, stack, dt>>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "C2"]
                       /\ UNCHANGED << queue, pending, blocked, asleep, dwait, 
                                       accepted, cancelled, stack, dt, n >>
            /\ UNCHANGED << running, active, tcount, waiters, ran, left, bad, 
                            task, npend, stale >>

B2(self) == /\ pc[self] = "B2"
            /\ blocked' = FALSE
            /\ IF Variant # "quietunblock" /\ queue # << >>
                  THEN /\ IF Sleepers # {}
                             THEN /\ \E zz \in Sleepers:
                                       asleep' = [asleep EXCEPT ![zz] = FALSE]
                             ELSE /\ TRUE
                                  /\ UNCHANGED asleep
                  ELSE /\ TRUE
                       /\ UNCHANGED asleep
            /\ pc' = [pc EXCEPT ![self] = "C1"]
            /\ UNCHANGED << queue, pending, running, active, tcount, dwait, 
                            waiters, accepted, ran, cancelled, left, bad, 
                            stack, dt, task, npend, stale, n >>

C2(self) == /\ pc[self] = "C2"
            /\ left' = left - 1
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << queue, pending, running, blocked, active, tcount, 
                            asleep, dwait, waiters, accepted, ran, cancelled, 
                            bad, stack, dt, task, npend, stale, n >>

client(self) == C0(self) \/ P1(self) \/ P2(self) \/ P3(self) \/ C1(self)
                   \/ B2(self) \/ C2(self)

F1 == /\ pc["closer"] = "F1"
      /\ left = 0
      /\ active' = FALSE
      /\ blocked' = FALSE
      /\ pc' = [pc EXCEPT !["closer"] = "F2"]
      /\ UNCHANGED << queue, pending, running, tcount, asleep, dwait, waiters, 
                      accepted, ran, cancelled, left, bad, stack, dt, task, 
                      npend, stale, n >>

F2 == /\ pc["closer"] = "F2"
      /\ asleep' = [w \in Workers |-> FALSE]
      /\ pc' = [pc EXCEPT !["closer"] = "F3"]
      /\ UNCHANGED << queue, pending, running, blocked, active, tcount, dwait, 
                      waiters, accepted, ran, cancelled, left, bad, stack, dt, 
                      task, npend, stale, n >>

F3 == /\ pc["closer"] = "F3"
      /\ tcount = 0
      /\ pc' = [pc EXCEPT !["closer"] = "Done"]
      /\ UNCHANGED << queue, pending, running, blocked, active, tcount, asleep, 
                      dwait, waiters, accepted, ran, cancelled, left, bad, 
                      stack, dt, task, npend, stale, n >>

closer == F1 \/ F2 \/ F3

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == closer
           \/ (\E self \in ProcSet: drain(self))
           \/ (\E self \in Workers: worker(self))
           \/ (\E self \in Clients: client(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 

NoAssert == ~bad

\* The threads that the wakeup of an enqueue has reached or will not
\* be needed for: awake ones.  The closer wakes all in the end.
NoStrand == (queue # << >> /\ \A w \in Workers : pc[w] = "Ws" /\ asleep[w])
                => (blocked \/ ~active)

OnQueue == /\ \A tt \in Tasks : InQueue(queue, tt) <=> pending[tt] # 0
           /\ \A i, j \in 1..Len(queue) : queue[i] = queue[j] => i = j

InFlight == LET f == [w \in Workers |->
                         IF pc[w] = "W2" THEN npend[w] ELSE 0]
            IN Sum(f)

Accounted == accepted = Sum(pending) + InFlight + ran + cancelled

Finishes == <>(\A p \in ProcSet : pc[p] = "Done")

AllRun == [](pc["closer"] = "Done" =>
               queue = << >> /\ accepted = ran + cancelled)

=============================================================================
