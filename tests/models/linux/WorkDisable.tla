---------------------------- MODULE WorkDisable ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Disabling a work item while others queue it
 * (sys/external/bsd/common/linux/linux_work.c).
 *
 * disable_work_sync() promises its caller that, from its return until
 * the matching enable_work(), the work item is neither on a queue nor
 * running: the caller is about to free what the work function uses.
 * It raises work_disable, takes the work item off the queue and waits
 * for a run in progress (cancel_work_wait).  cancel_work_sync() is
 * the same with the enable_work() at once: disabled while it waits,
 * so that the run it waits for cannot queue the work item again.
 * queue_work() refuses a work item whose work_disable is not zero.
 *
 * The two meet without a common lock when the work item has never
 * been queued: cancel_work_wait() finds no queue in work_owner and
 * returns without taking any lock.  So neither a test of work_disable
 * before the queue's lock is taken nor one made with the lock held is
 * enough.  What is enough is the order: queue_work() claims the work
 * item (acquire_work: work_owner names the queue) and only then reads
 * work_disable; the disabler raises work_disable and only then reads
 * work_owner.  One of the two sees the other: either queue_work()
 * gives the claim back, or the disabler finds the queue, waits for
 * its lock and takes the work item off.
 *
 * Checked, for threads that queue the work item, threads that disable
 * and enable it again, and the queue's worker:
 * - while some disable_work_sync() has returned and has not been
 *   enabled again, the work item is not on the queue and its function
 *   is not running (Quiet);
 * - with the queue's lock free, the work item is claimed exactly when
 *   it is on the queue (ClaimQueued).
 *
 * The labels follow the code.  queue_work: Q1 the test of work_disable
 * before the lock ("early" only), Q2 mutex_enter and, for "locked"
 * only, the test under the lock before the claim, Q3 acquire_work,
 * Q4 the test of work_disable with the work item claimed (the code as
 * it is, Check = "claimed") and unclaim_work, which also forgets the
 * queue of a work item that had none, Q5 TAILQ_INSERT_TAIL, Q6
 * mutex_exit.  disable_work_sync: D1 work_disable_raise, D2
 * work_queue() in cancel_work_wait, D3 mutex_enter, D4 off the queue
 * if it still names this queue and is claimed,
 * D5 wait_for_current_work, D6 mutex_exit, D6r the return, D7
 * enable_work.
 * The worker (linux_workqueue_thread): W1 takes the work item off the
 * queue and gives up the claim, W2 runs it with the lock free, W3
 * marks it done.
 * A queue may have several workers.  One is enough here: a work item is
 * run by one at a time (work_next, checked in WorkPool.tla), and this is
 * about one item.
 *
 * Not modelled: the order in which stores reach other CPUs.  Every
 * step here is seen by all at once; the code gets that for the two
 * stores and the two loads above from membar_sync() between each
 * store and the load that follows it.  Delayed work
 * (queue_delayed_work, mod_delayed_work, disable_delayed_work_sync)
 * follows the same order; its states are in DelayedWork.tla.
 *
 * WorkDisable.cfg is the code as it is (Check = "claimed").  "early"
 * and "locked" are the two insufficient orders, kept to show that the
 * model tells them apart: with either, Quiet fails.
 *)
EXTENDS Naturals, TLC

CONSTANTS Queuers,      \* threads that call queue_work
          Disablers,    \* threads that call disable_work_sync, enable_work
          Rounds,       \* how often each queuer tries
          Check         \* where queue_work reads work_disable:
                        \* "claimed" after acquire_work
                        \* "locked"  under the lock, before the claim
                        \* "early"   before the lock

(* --algorithm WorkDisable
variables
    lock = "free",      \* wq->wq_lock
    hasq = FALSE,       \* work_queue(work) != NULL: it was queued once
    claimed = FALSE,    \* work_owner & 1
    disable = 0,        \* work->work_disable
    queued = FALSE,     \* on wq->wq_queue
    current = FALSE,    \* some worker's wk_work == work
    gen = 0,            \* the run's number, wk_seq
    sealed = 0;         \* ghost: disables returned and not yet enabled

macro acquire(me) begin await lock = "free"; lock := me; end macro;
macro release() begin lock := "free"; end macro;

process queuer \in Queuers
variables n = 0, got = FALSE, fresh = FALSE;
begin
Q0: while n < Rounds do
        n := n + 1;
Q1:     if Check = "early" /\ disable > 0 then
            goto Q0;
        end if;
Q2:     acquire(self);
        if Check = "locked" /\ disable > 0 then
            goto Q6;
        end if;
Q3:     fresh := ~hasq;             \* work_queue(work) == NULL
        got := ~claimed;            \* acquire_work
        if got then
            claimed := TRUE;
            hasq := TRUE;
        end if;
Q4:     if got then
            if Check = "claimed" /\ disable > 0 then
                claimed := FALSE;   \* unclaim_work
                if fresh then
                    hasq := FALSE;
                end if;
            else
Q5:             queued := TRUE;     \* TAILQ_INSERT_TAIL
            end if;
        end if;
Q6:     release();
    end while;
end process;

process disabler \in Disablers
variables seen = FALSE, g = 0;
begin
D1: disable := disable + 1;
D2: seen := hasq;                   \* work_queue(work) in cancel_work_sync
D3: if seen then
        acquire(self);
D4:     if hasq /\ claimed then     \* work_queue(work) == wq, claimed
            queued := FALSE;        \* TAILQ_REMOVE, release_work
            claimed := FALSE;
        end if;
D5:     if hasq /\ current then     \* wait_for_current_work
            g := gen;
            release();
D5w:        await lock = "free" /\ ~(current /\ gen = g);
            lock := self;
        end if;
D6:     release();
    end if;
D6r: sealed := sealed + 1;          \* disable_work_sync returns
D7: sealed := sealed - 1;           \* enable_work
    disable := disable - 1;
end process;

process worker = "worker"
begin
W0: while TRUE do
W1:     await lock = "free" /\ queued;
        queued := FALSE;
        current := TRUE;
        claimed := FALSE;           \* release_work
W2:     skip;                       \* the work function runs, lock free
W3:     await lock = "free";
        current := FALSE;
        gen := gen + 1;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES lock, hasq, claimed, disable, queued, current, gen, sealed, pc, n, 
          got, fresh, seen, g

vars == << lock, hasq, claimed, disable, queued, current, gen, sealed, pc, n, 
           got, fresh, seen, g >>

ProcSet == (Queuers) \cup (Disablers) \cup {"worker"}

Init == (* Global variables *)
        /\ lock = "free"
        /\ hasq = FALSE
        /\ claimed = FALSE
        /\ disable = 0
        /\ queued = FALSE
        /\ current = FALSE
        /\ gen = 0
        /\ sealed = 0
        (* Process queuer *)
        /\ n = [self \in Queuers |-> 0]
        /\ got = [self \in Queuers |-> FALSE]
        /\ fresh = [self \in Queuers |-> FALSE]
        (* Process disabler *)
        /\ seen = [self \in Disablers |-> FALSE]
        /\ g = [self \in Disablers |-> 0]
        /\ pc = [self \in ProcSet |-> CASE self \in Queuers -> "Q0"
                                        [] self \in Disablers -> "D1"
                                        [] self = "worker" -> "W0"]

Q0(self) == /\ pc[self] = "Q0"
            /\ IF n[self] < Rounds
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "Q1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ n' = n
            /\ UNCHANGED << lock, hasq, claimed, disable, queued, current, gen, 
                            sealed, got, fresh, seen, g >>

Q1(self) == /\ pc[self] = "Q1"
            /\ IF Check = "early" /\ disable > 0
                  THEN /\ pc' = [pc EXCEPT ![self] = "Q0"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Q2"]
            /\ UNCHANGED << lock, hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, seen, g >>

Q2(self) == /\ pc[self] = "Q2"
            /\ lock = "free"
            /\ lock' = self
            /\ IF Check = "locked" /\ disable > 0
                  THEN /\ pc' = [pc EXCEPT ![self] = "Q6"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Q3"]
            /\ UNCHANGED << hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, seen, g >>

Q3(self) == /\ pc[self] = "Q3"
            /\ fresh' = [fresh EXCEPT ![self] = ~hasq]
            /\ got' = [got EXCEPT ![self] = ~claimed]
            /\ IF got'[self]
                  THEN /\ claimed' = TRUE
                       /\ hasq' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED << hasq, claimed >>
            /\ pc' = [pc EXCEPT ![self] = "Q4"]
            /\ UNCHANGED << lock, disable, queued, current, gen, sealed, n, 
                            seen, g >>

Q4(self) == /\ pc[self] = "Q4"
            /\ IF got[self]
                  THEN /\ IF Check = "claimed" /\ disable > 0
                             THEN /\ claimed' = FALSE
                                  /\ IF fresh[self]
                                        THEN /\ hasq' = FALSE
                                        ELSE /\ TRUE
                                             /\ hasq' = hasq
                                  /\ pc' = [pc EXCEPT ![self] = "Q6"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "Q5"]
                                  /\ UNCHANGED << hasq, claimed >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Q6"]
                       /\ UNCHANGED << hasq, claimed >>
            /\ UNCHANGED << lock, disable, queued, current, gen, sealed, n, 
                            got, fresh, seen, g >>

Q5(self) == /\ pc[self] = "Q5"
            /\ queued' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "Q6"]
            /\ UNCHANGED << lock, hasq, claimed, disable, current, gen, sealed, 
                            n, got, fresh, seen, g >>

Q6(self) == /\ pc[self] = "Q6"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "Q0"]
            /\ UNCHANGED << hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, seen, g >>

queuer(self) == Q0(self) \/ Q1(self) \/ Q2(self) \/ Q3(self) \/ Q4(self)
                   \/ Q5(self) \/ Q6(self)

D1(self) == /\ pc[self] = "D1"
            /\ disable' = disable + 1
            /\ pc' = [pc EXCEPT ![self] = "D2"]
            /\ UNCHANGED << lock, hasq, claimed, queued, current, gen, sealed, 
                            n, got, fresh, seen, g >>

D2(self) == /\ pc[self] = "D2"
            /\ seen' = [seen EXCEPT ![self] = hasq]
            /\ pc' = [pc EXCEPT ![self] = "D3"]
            /\ UNCHANGED << lock, hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, g >>

D3(self) == /\ pc[self] = "D3"
            /\ IF seen[self]
                  THEN /\ lock = "free"
                       /\ lock' = self
                       /\ pc' = [pc EXCEPT ![self] = "D4"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D6r"]
                       /\ lock' = lock
            /\ UNCHANGED << hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, seen, g >>

D4(self) == /\ pc[self] = "D4"
            /\ IF hasq /\ claimed
                  THEN /\ queued' = FALSE
                       /\ claimed' = FALSE
                  ELSE /\ TRUE
                       /\ UNCHANGED << claimed, queued >>
            /\ pc' = [pc EXCEPT ![self] = "D5"]
            /\ UNCHANGED << lock, hasq, disable, current, gen, sealed, n, got, 
                            fresh, seen, g >>

D5(self) == /\ pc[self] = "D5"
            /\ IF hasq /\ current
                  THEN /\ g' = [g EXCEPT ![self] = gen]
                       /\ lock' = "free"
                       /\ pc' = [pc EXCEPT ![self] = "D5w"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D6"]
                       /\ UNCHANGED << lock, g >>
            /\ UNCHANGED << hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, seen >>

D5w(self) == /\ pc[self] = "D5w"
             /\ lock = "free" /\ ~(current /\ gen = g[self])
             /\ lock' = self
             /\ pc' = [pc EXCEPT ![self] = "D6"]
             /\ UNCHANGED << hasq, claimed, disable, queued, current, gen, 
                             sealed, n, got, fresh, seen, g >>

D6(self) == /\ pc[self] = "D6"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "D6r"]
            /\ UNCHANGED << hasq, claimed, disable, queued, current, gen, 
                            sealed, n, got, fresh, seen, g >>

D6r(self) == /\ pc[self] = "D6r"
             /\ sealed' = sealed + 1
             /\ pc' = [pc EXCEPT ![self] = "D7"]
             /\ UNCHANGED << lock, hasq, claimed, disable, queued, current, 
                             gen, n, got, fresh, seen, g >>

D7(self) == /\ pc[self] = "D7"
            /\ sealed' = sealed - 1
            /\ disable' = disable - 1
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, hasq, claimed, queued, current, gen, n, got, 
                            fresh, seen, g >>

disabler(self) == D1(self) \/ D2(self) \/ D3(self) \/ D4(self) \/ D5(self)
                     \/ D5w(self) \/ D6(self) \/ D6r(self) \/ D7(self)

W0 == /\ pc["worker"] = "W0"
      /\ pc' = [pc EXCEPT !["worker"] = "W1"]
      /\ UNCHANGED << lock, hasq, claimed, disable, queued, current, gen, 
                      sealed, n, got, fresh, seen, g >>

W1 == /\ pc["worker"] = "W1"
      /\ lock = "free" /\ queued
      /\ queued' = FALSE
      /\ current' = TRUE
      /\ claimed' = FALSE
      /\ pc' = [pc EXCEPT !["worker"] = "W2"]
      /\ UNCHANGED << lock, hasq, disable, gen, sealed, n, got, fresh, seen, g >>

W2 == /\ pc["worker"] = "W2"
      /\ TRUE
      /\ pc' = [pc EXCEPT !["worker"] = "W3"]
      /\ UNCHANGED << lock, hasq, claimed, disable, queued, current, gen, 
                      sealed, n, got, fresh, seen, g >>

W3 == /\ pc["worker"] = "W3"
      /\ lock = "free"
      /\ current' = FALSE
      /\ gen' = gen + 1
      /\ pc' = [pc EXCEPT !["worker"] = "W0"]
      /\ UNCHANGED << lock, hasq, claimed, disable, queued, sealed, n, got, 
                      fresh, seen, g >>

worker == W0 \/ W1 \/ W2 \/ W3

Next == worker
           \/ (\E self \in Queuers: queuer(self))
           \/ (\E self \in Disablers: disabler(self))

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

Quiet == sealed > 0 => ~queued /\ ~current

ClaimQueued == lock = "free" => (claimed = queued)

=============================================================================
