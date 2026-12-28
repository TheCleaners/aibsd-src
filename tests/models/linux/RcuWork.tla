----------------------------- MODULE RcuWork ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Work that is queued after an RCU grace period, and cancelling or
 * disabling it meanwhile (queue_rcu_work, queue_rcu_work_cb,
 * cancel_work, cancel_work_wait in
 * sys/external/bsd/common/linux/linux_work.c).
 *
 * queue_rcu_work() claims the work item, puts it on the queue's list
 * of work waiting for a grace period (wq_rcu) and hands its RCU head
 * to call_rcu(); the callback moves the item to the list of work to
 * run.  A callback once handed over cannot be taken back, and it uses
 * the item: so an item waiting for a grace period cannot simply be
 * taken off its list and forgotten, and certainly not off the list of
 * work to run, where it is not.
 *
 * What the code does: the callback drops an item it finds disabled
 * instead of queueing it; a cancel that waits (cancel_work_sync,
 * disable_work_sync), which has disabled the item, waits for the
 * callback; a cancel that does not wait leaves such an item alone and
 * says it cancelled nothing.
 *
 * Checked:
 * - nothing the code relies on fails (NoAssert): an item is taken
 *   only off the list it is on; the callback finds its item claimed
 *   and waiting; one RCU head is never handed over twice; when a
 *   cancel that waits returns, the item is on no list, not running,
 *   and no callback for it is outstanding, so that it may be freed;
 *   a run never starts while a disable is in force whose cancel has
 *   been done;
 * - the lists and the claim agree (Shape);
 * - every cancel returns (Returns).
 *
 * The labels follow the code.  queue_rcu_work: Q1.
 * queue_rcu_work_cb: R1.  linux_workqueue_thread: W1 an item taken
 * off the list and released, W2 its function, which may queue it
 * again, has returned.  cancel_work_sync and disable_work_sync: C1
 * the disable count raised, C2 cancel_work_wait with the queue's
 * lock, C2w its wait for the callback, C3 its wait for a run in
 * progress, C4 the return, C5 the count lowered.  disable_work and
 * cancel_work: N1 the count raised or not, N2 cancel_work, N3 the
 * count lowered.
 *
 * RcuWork.cfg is the code (Mode = "wait").  Kept outside the tree,
 * to fail: an item waiting for a grace period taken off the list of
 * work to run and released (Mode = "wronglist"), a cancel that does
 * not wait for the callback (Mode = "nowait"), and a callback that
 * queues a disabled item (Mode = "nodrop").
 *
 * Not modelled: the order in which the count and the claim reach
 * other CPUs (linux/WorkDisable.tla and WorkDisableBarrier.c), more
 * than one item, the end of the queue, which waits for wq_rcu to
 * empty.
 *)
EXTENDS Naturals, TLC

CONSTANTS Rounds,       \* how often the item is queued, and cancelled
          Again,        \* the work function queues the item again
          Mode          \* "wait", "wronglist", "nowait" or "nodrop"

(* --fair algorithm RcuWork
variables
    claimed = FALSE,    \* the low bit of work_owner
    list = "none",      \* "rcu" (wq_rcu), "queue" (wq_queue) or "none"
    cb = 0,             \* callbacks handed to call_rcu, not yet run
    running = FALSE,    \* a worker's wk_work is the item
    dis = 0,            \* work_disable
    held = 0,           \* disables in force whose cancel has been done
    bad = FALSE;

macro queue_rcu()
begin
    if ~claimed then
        if dis > 0 then
            skip;                       \* claimed and given up again
        else
            if cb > 0 then
                bad := TRUE;            \* one head, two call_rcu
            end if;
            claimed := TRUE;
            list := "rcu";
            cb := cb + 1;
        end if;
    end if;
end macro;

process queuer = "queuer"
variables n = 0;
begin
Q0: while n < Rounds do
Q1:     queue_rcu();
        n := n + 1;
    end while;
end process;

process rcu = "rcu"
begin
R0: while TRUE do
R1:     await cb > 0;
        if ~claimed \/ list # "rcu" then
            bad := TRUE;                \* KASSERT, TAILQ_REMOVE
        end if;
        if dis > 0 /\ Mode # "nodrop" then
            list := "none";
            claimed := FALSE;
        else
            list := "queue";
        end if;
        cb := cb - 1;
    end while;
end process;

process worker = "worker"
variables again = 0;
begin
W0: while TRUE do
W1:     await list = "queue";
        if held > 0 then
            bad := TRUE;                \* a run while disabled
        end if;
        list := "none";
        claimed := FALSE;
        running := TRUE;
W2:     if Again /\ again < 1 then
            again := again + 1;
            queue_rcu();
        end if;
        running := FALSE;
    end while;
end process;

process canceller = "canceller"
variables m = 0, kind = "sync", raise = TRUE;
begin
C0: while m < Rounds do
        m := m + 1;
        with k \in {"sync", "nosync"}, r \in BOOLEAN do
            kind := k;
            raise := r;
        end with;
        if kind = "sync" then
C1:         dis := dis + 1;
C2:         if claimed /\ list = "queue" then
                list := "none";
                claimed := FALSE;
            elsif claimed /\ list = "rcu" then
                if Mode = "wronglist" then
                    bad := TRUE;        \* off a list it is not on
                    claimed := FALSE;
                elsif Mode # "nowait" then
C2w:                await list # "rcu";
                    goto C2;
                end if;
            end if;
C3:         await ~running;
            held := held + 1;
C4:         if claimed \/ list # "none" \/ running \/ cb > 0 then
                bad := TRUE;            \* not safe to free
            end if;
C5:         dis := dis - 1;
            held := held - 1;
        else
N1:         if raise then
                dis := dis + 1;
            end if;
N2:         if claimed /\ list = "queue" then
                list := "none";
                claimed := FALSE;
            elsif claimed /\ list = "rcu" /\ Mode = "wronglist" then
                bad := TRUE;
                claimed := FALSE;
            end if;
            if raise then
                held := held + 1;
            end if;
N3:         if raise then
                dis := dis - 1;
                held := held - 1;
            end if;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES claimed, list, cb, running, dis, held, bad, pc, n, again, m, kind, 
          raise

vars == << claimed, list, cb, running, dis, held, bad, pc, n, again, m, kind, 
           raise >>

ProcSet == {"queuer"} \cup {"rcu"} \cup {"worker"} \cup {"canceller"}

Init == (* Global variables *)
        /\ claimed = FALSE
        /\ list = "none"
        /\ cb = 0
        /\ running = FALSE
        /\ dis = 0
        /\ held = 0
        /\ bad = FALSE
        (* Process queuer *)
        /\ n = 0
        (* Process worker *)
        /\ again = 0
        (* Process canceller *)
        /\ m = 0
        /\ kind = "sync"
        /\ raise = TRUE
        /\ pc = [self \in ProcSet |-> CASE self = "queuer" -> "Q0"
                                        [] self = "rcu" -> "R0"
                                        [] self = "worker" -> "W0"
                                        [] self = "canceller" -> "C0"]

Q0 == /\ pc["queuer"] = "Q0"
      /\ IF n < Rounds
            THEN /\ pc' = [pc EXCEPT !["queuer"] = "Q1"]
            ELSE /\ pc' = [pc EXCEPT !["queuer"] = "Done"]
      /\ UNCHANGED << claimed, list, cb, running, dis, held, bad, n, again, m, 
                      kind, raise >>

Q1 == /\ pc["queuer"] = "Q1"
      /\ IF ~claimed
            THEN /\ IF dis > 0
                       THEN /\ TRUE
                            /\ UNCHANGED << claimed, list, cb, bad >>
                       ELSE /\ IF cb > 0
                                  THEN /\ bad' = TRUE
                                  ELSE /\ TRUE
                                       /\ bad' = bad
                            /\ claimed' = TRUE
                            /\ list' = "rcu"
                            /\ cb' = cb + 1
            ELSE /\ TRUE
                 /\ UNCHANGED << claimed, list, cb, bad >>
      /\ n' = n + 1
      /\ pc' = [pc EXCEPT !["queuer"] = "Q0"]
      /\ UNCHANGED << running, dis, held, again, m, kind, raise >>

queuer == Q0 \/ Q1

R0 == /\ pc["rcu"] = "R0"
      /\ pc' = [pc EXCEPT !["rcu"] = "R1"]
      /\ UNCHANGED << claimed, list, cb, running, dis, held, bad, n, again, m, 
                      kind, raise >>

R1 == /\ pc["rcu"] = "R1"
      /\ cb > 0
      /\ IF ~claimed \/ list # "rcu"
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ IF dis > 0 /\ Mode # "nodrop"
            THEN /\ list' = "none"
                 /\ claimed' = FALSE
            ELSE /\ list' = "queue"
                 /\ UNCHANGED claimed
      /\ cb' = cb - 1
      /\ pc' = [pc EXCEPT !["rcu"] = "R0"]
      /\ UNCHANGED << running, dis, held, n, again, m, kind, raise >>

rcu == R0 \/ R1

W0 == /\ pc["worker"] = "W0"
      /\ pc' = [pc EXCEPT !["worker"] = "W1"]
      /\ UNCHANGED << claimed, list, cb, running, dis, held, bad, n, again, m, 
                      kind, raise >>

W1 == /\ pc["worker"] = "W1"
      /\ list = "queue"
      /\ IF held > 0
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ list' = "none"
      /\ claimed' = FALSE
      /\ running' = TRUE
      /\ pc' = [pc EXCEPT !["worker"] = "W2"]
      /\ UNCHANGED << cb, dis, held, n, again, m, kind, raise >>

W2 == /\ pc["worker"] = "W2"
      /\ IF Again /\ again < 1
            THEN /\ again' = again + 1
                 /\ IF ~claimed
                       THEN /\ IF dis > 0
                                  THEN /\ TRUE
                                       /\ UNCHANGED << claimed, list, cb, bad >>
                                  ELSE /\ IF cb > 0
                                             THEN /\ bad' = TRUE
                                             ELSE /\ TRUE
                                                  /\ bad' = bad
                                       /\ claimed' = TRUE
                                       /\ list' = "rcu"
                                       /\ cb' = cb + 1
                       ELSE /\ TRUE
                            /\ UNCHANGED << claimed, list, cb, bad >>
            ELSE /\ TRUE
                 /\ UNCHANGED << claimed, list, cb, bad, again >>
      /\ running' = FALSE
      /\ pc' = [pc EXCEPT !["worker"] = "W0"]
      /\ UNCHANGED << dis, held, n, m, kind, raise >>

worker == W0 \/ W1 \/ W2

C0 == /\ pc["canceller"] = "C0"
      /\ IF m < Rounds
            THEN /\ m' = m + 1
                 /\ \E k \in {"sync", "nosync"}:
                      \E r \in BOOLEAN:
                        /\ kind' = k
                        /\ raise' = r
                 /\ IF kind' = "sync"
                       THEN /\ pc' = [pc EXCEPT !["canceller"] = "C1"]
                       ELSE /\ pc' = [pc EXCEPT !["canceller"] = "N1"]
            ELSE /\ pc' = [pc EXCEPT !["canceller"] = "Done"]
                 /\ UNCHANGED << m, kind, raise >>
      /\ UNCHANGED << claimed, list, cb, running, dis, held, bad, n, again >>

C1 == /\ pc["canceller"] = "C1"
      /\ dis' = dis + 1
      /\ pc' = [pc EXCEPT !["canceller"] = "C2"]
      /\ UNCHANGED << claimed, list, cb, running, held, bad, n, again, m, kind, 
                      raise >>

C2 == /\ pc["canceller"] = "C2"
      /\ IF claimed /\ list = "queue"
            THEN /\ list' = "none"
                 /\ claimed' = FALSE
                 /\ pc' = [pc EXCEPT !["canceller"] = "C3"]
                 /\ bad' = bad
            ELSE /\ IF claimed /\ list = "rcu"
                       THEN /\ IF Mode = "wronglist"
                                  THEN /\ bad' = TRUE
                                       /\ claimed' = FALSE
                                       /\ pc' = [pc EXCEPT !["canceller"] = "C3"]
                                  ELSE /\ IF Mode # "nowait"
                                             THEN /\ pc' = [pc EXCEPT !["canceller"] = "C2w"]
                                             ELSE /\ pc' = [pc EXCEPT !["canceller"] = "C3"]
                                       /\ UNCHANGED << claimed, bad >>
                       ELSE /\ pc' = [pc EXCEPT !["canceller"] = "C3"]
                            /\ UNCHANGED << claimed, bad >>
                 /\ list' = list
      /\ UNCHANGED << cb, running, dis, held, n, again, m, kind, raise >>

C2w == /\ pc["canceller"] = "C2w"
       /\ list # "rcu"
       /\ pc' = [pc EXCEPT !["canceller"] = "C2"]
       /\ UNCHANGED << claimed, list, cb, running, dis, held, bad, n, again, m, 
                       kind, raise >>

C3 == /\ pc["canceller"] = "C3"
      /\ ~running
      /\ held' = held + 1
      /\ pc' = [pc EXCEPT !["canceller"] = "C4"]
      /\ UNCHANGED << claimed, list, cb, running, dis, bad, n, again, m, kind, 
                      raise >>

C4 == /\ pc["canceller"] = "C4"
      /\ IF claimed \/ list # "none" \/ running \/ cb > 0
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["canceller"] = "C5"]
      /\ UNCHANGED << claimed, list, cb, running, dis, held, n, again, m, kind, 
                      raise >>

C5 == /\ pc["canceller"] = "C5"
      /\ dis' = dis - 1
      /\ held' = held - 1
      /\ pc' = [pc EXCEPT !["canceller"] = "C0"]
      /\ UNCHANGED << claimed, list, cb, running, bad, n, again, m, kind, 
                      raise >>

N1 == /\ pc["canceller"] = "N1"
      /\ IF raise
            THEN /\ dis' = dis + 1
            ELSE /\ TRUE
                 /\ dis' = dis
      /\ pc' = [pc EXCEPT !["canceller"] = "N2"]
      /\ UNCHANGED << claimed, list, cb, running, held, bad, n, again, m, kind, 
                      raise >>

N2 == /\ pc["canceller"] = "N2"
      /\ IF claimed /\ list = "queue"
            THEN /\ list' = "none"
                 /\ claimed' = FALSE
                 /\ bad' = bad
            ELSE /\ IF claimed /\ list = "rcu" /\ Mode = "wronglist"
                       THEN /\ bad' = TRUE
                            /\ claimed' = FALSE
                       ELSE /\ TRUE
                            /\ UNCHANGED << claimed, bad >>
                 /\ list' = list
      /\ IF raise
            THEN /\ held' = held + 1
            ELSE /\ TRUE
                 /\ held' = held
      /\ pc' = [pc EXCEPT !["canceller"] = "N3"]
      /\ UNCHANGED << cb, running, dis, n, again, m, kind, raise >>

N3 == /\ pc["canceller"] = "N3"
      /\ IF raise
            THEN /\ dis' = dis - 1
                 /\ held' = held - 1
            ELSE /\ TRUE
                 /\ UNCHANGED << dis, held >>
      /\ pc' = [pc EXCEPT !["canceller"] = "C0"]
      /\ UNCHANGED << claimed, list, cb, running, bad, n, again, m, kind, 
                      raise >>

canceller == C0 \/ C1 \/ C2 \/ C2w \/ C3 \/ C4 \/ C5 \/ N1 \/ N2 \/ N3

Next == queuer \/ rcu \/ worker \/ canceller

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

NoAssert == ~bad

Shape == /\ cb \in {0, 1}
         /\ (list = "rcu") => (claimed /\ cb = 1)
         /\ (list = "queue") => claimed
         /\ (cb = 1) => (list = "rcu" \/ Mode = "wronglist")

Returns == <>(pc["canceller"] = "Done")

=============================================================================
