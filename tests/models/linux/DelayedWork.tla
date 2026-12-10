---------------------------- MODULE DelayedWork ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A delayed work item between the threads that queue it, change its
 * delay, cancel it, flush it and disable it, the callout that brings
 * it to the queue, and the queue's worker
 * (sys/external/bsd/common/linux/linux_work.c).
 *
 * A delayed work item that is claimed is in one of four states
 * (dw_state): IDLE, on the queue or just taken off it by the worker;
 * SCHEDULED, its callout armed, or fired and waiting for the queue's
 * lock; RESCHEDULED, fired, and to be armed again by its own handler;
 * CANCELLED, fired, and to be let go by its handler.  Whoever finds
 * the callout fired cannot stop it and leaves word for it in the
 * state; whoever must wait for it (callout_halt) gives up the lock
 * meanwhile, and others then find the state as it was left.
 *
 * Checked:
 * - while some disable_delayed_work_sync() has returned and has not
 *   been enabled again, the work item is not on the queue, not
 *   running, and its callout is neither armed nor fired; a
 *   cancel_delayed_work_sync() is the same with the enable at once
 *   (Quiet);
 * - with the queue's lock free: on the queue only when IDLE and
 *   claimed; not IDLE only when claimed; the callout armed or fired
 *   only when not IDLE (Shape);
 * - none of the code's own assertions fails: the handler never finds
 *   an IDLE work item, a callout is set up only for an IDLE one and
 *   destroyed only when not armed, a work item taken off the queue by
 *   mod_delayed_work is on it (NoAssert).
 *
 * The labels follow the code.  queue_delayed_work, mod_delayed_work,
 * cancel_delayed_work (one of them each round, with or without a
 * delay): Q2 mutex_enter, Q3 acquire_work, Q4 the test of the disable
 * count and the switch on dw_state, Q6 mutex_exit.
 * disable_delayed_work_sync: D1 work_disable_raise, D2 work_queue()
 * in cancel_delayed_work_wait, D3 mutex_enter, D4 the switch on
 * dw_state, D4a after callout_halt, D5 wait_for_current_work, D6
 * mutex_exit, D6r the return, D7 enable_delayed_work.
 * flush_delayed_work: F1 work_queue(), F2 mutex_enter, F3 the switch,
 * F3a after callout_halt, F4 mutex_exit; the wait for the queue that
 * follows is left out.  callout_halt: H1 stops a callout that has not
 * fired, or gives up the lock, H2 waits for the handler to return.
 * The callout: T1 it fires, T2 linux_workqueue_timeout with the lock.
 * The worker (linux_workqueue_thread): W1 takes the work item off the
 * queue and gives up the claim, W2 runs it with the lock free, W3
 * marks it done and ends the batch.  A work function that queues its
 * own next run is a queuer that runs between W1 and W3.
 *
 * Not modelled: the delay itself (a callout that is armed may fire at
 * any time), the order in which stores reach other CPUs (see
 * WorkDisableBarrier.c), more than one queue, rcu work.
 *
 * DelayedWork.cfg is the code as it is (Flush = "leave", Wait =
 * "all").  The two it replaced fail Quiet: a flush that makes a
 * cancelled work item scheduled again (Flush = "revive"), and a
 * cancel that waits for a run in progress only if it found the work
 * item IDLE (Wait = "idle").
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Queuers,      \* threads that queue, change the delay, cancel
          Disablers,    \* threads that disable and enable again
          Flushers,     \* threads that flush
          Rounds,       \* how often each queuer acts
          Flush,        \* flush_delayed_work finds it CANCELLED:
                        \* "leave" or "revive"
          Wait          \* cancel_delayed_work_wait waits for a run:
                        \* "all" whatever the state, "idle" if IDLE

(* --algorithm DelayedWork
variables
    lock = "free",      \* wq->wq_lock
    hasq = FALSE,       \* work_queue(&dw->work) != NULL
    claimed = FALSE,    \* work_owner & 1
    disable = 0,        \* dw->work.work_disable
    st = "IDLE",        \* dw->dw_state
    onq = FALSE,        \* on wq->wq_dqueue
    current = FALSE,    \* wq->wq_current_work == &dw->work
    gen = 0,            \* wq->wq_gen
    armed = FALSE,      \* the callout is pending
    firing = FALSE,     \* the callout has fired, its handler not returned
    expired = [t \in Disablers \cup Flushers |-> FALSE],
                        \* what callout_halt returned to t
    sealed = 0,         \* ghost: disables returned and not yet enabled
    bad = FALSE;        \* ghost: an assertion of the code failed

macro acquire(me) begin await lock = "free"; lock := me; end macro;
macro release() begin lock := "free"; end macro;

\* callout_halt(&dw->dw_callout, &wq->wq_lock)
procedure halt()
begin
H1: if firing then
        armed := FALSE;
        release();
H2:     await ~firing /\ lock = "free";
        lock := self;
        expired[self] := TRUE;
    else
        armed := FALSE;
        expired[self] := FALSE;
    end if;
H3: return;
end procedure;

process queuer \in Queuers
variables n = 0, got = FALSE, fresh = FALSE, op = "queue", ticks = 0;
begin
Q0: while n < Rounds do
        n := n + 1;
        with o \in {"queue", "mod", "cancel"}, t \in {0, 1} do
            op := o;
            ticks := t;
        end with;
Q2:     acquire(self);
Q3:     if op # "cancel" then
            fresh := ~hasq;             \* work_queue() == NULL
            got := ~claimed;            \* acquire_work
            if got then
                claimed := TRUE;
                hasq := TRUE;
            end if;
        end if;
Q4:     if op = "cancel" then           \* cancel_delayed_work
            if hasq then
                if st = "IDLE" then
                    if claimed then
                        onq := FALSE;
                        claimed := FALSE;
                    end if;
                elsif st = "SCHED" then
                    if firing then      \* callout_stop: it has fired
                        st := "CANC";
                    else                \* cancel_delayed_work_done
                        armed := FALSE;
                        st := "IDLE";
                        claimed := FALSE;
                    end if;
                elsif st = "RESCHED" then
                    st := "CANC";
                end if;
            end if;
        elsif disable > 0 then
            if got then                 \* unclaim_work
                claimed := FALSE;
                if fresh then
                    hasq := FALSE;
                end if;
            end if;
        elsif got then                  \* newly claimed
            if st # "IDLE" then
                bad := TRUE;
            end if;
            if ticks = 0 then
                onq := TRUE;
            else                        \* dw_callout_init, _schedule
                st := "SCHED";
                armed := TRUE;
            end if;
        elsif op = "queue" then         \* queue_delayed_work, claimed
            if st = "CANC" then
                if ticks = 0 then
                    st := "SCHED";
                else
                    st := "RESCHED";
                end if;
            end if;
        else                            \* mod_delayed_work, claimed
            if st = "IDLE" then
                if ticks # 0 then
                    if ~onq then
                        bad := TRUE;
                    end if;
                    onq := FALSE;
                    st := "SCHED";
                    armed := TRUE;
                end if;
            elsif st = "SCHED" then
                if firing then          \* callout_stop: it has fired
                    if ticks # 0 then
                        st := "RESCHED";
                    end if;
                elsif ticks = 0 then    \* dw_callout_destroy, queue
                    armed := FALSE;
                    st := "IDLE";
                    onq := TRUE;
                else
                    armed := TRUE;      \* dw_callout_schedule
                end if;
            elsif st = "RESCHED" then
                if ticks = 0 then
                    st := "SCHED";
                end if;
            else                        \* CANCELLED
                if ticks = 0 then
                    st := "SCHED";
                else
                    st := "RESCHED";
                end if;
            end if;
        end if;
Q6:     release();
    end while;
end process;

process disabler \in Disablers
variables seen = FALSE, g = 0, was = "IDLE";
begin
D1: disable := disable + 1;
D2: seen := hasq;                       \* work_queue(&dw->work)
D3: if seen then
        acquire(self);
D4:     was := IF hasq THEN st ELSE "NONE";
        if was = "IDLE" then
            if claimed then
                onq := FALSE;
                claimed := FALSE;
            end if;
        elsif was = "SCHED" then
            st := "CANC";
            call halt();
D4a:        if ~expired[self] then      \* cancel_delayed_work_done
                if st # "CANC" \/ armed then
                    bad := TRUE;
                end if;
                st := "IDLE";
                claimed := FALSE;
            end if;
        elsif was = "RESCHED" then
            st := "CANC";
            call halt();
        elsif was = "CANC" then
            call halt();
        end if;
D5:     if was # "NONE" /\ (Wait = "all" \/ was = "IDLE") /\ current then
            g := gen;                   \* wait_for_current_work
            release();
D5w:        await lock = "free" /\ ~(current /\ gen = g);
            lock := self;
        end if;
D6:     release();
    end if;
D6r: sealed := sealed + 1;              \* the disable returns
D7: sealed := sealed - 1;               \* enable_delayed_work
    disable := disable - 1;
end process;

process flusher \in Flushers
variables fseen = FALSE;
begin
F1: fseen := hasq;                      \* work_queue(&dw->work)
F2: if fseen then
        acquire(self);
F3:     if hasq /\ (st \in {"SCHED", "RESCHED"} \/
            (st = "CANC" /\ Flush = "revive")) then
            st := "SCHED";
            call halt();
F3a:        if ~expired[self] then      \* stopped: queue it ourselves
                if st # "SCHED" \/ armed then
                    bad := TRUE;
                end if;
                st := "IDLE";
                onq := TRUE;
            end if;
        end if;
F4:     release();
    end if;
end process;

process timer = "timer"
begin
T0: while TRUE do
T1:     await armed /\ ~firing;
        armed := FALSE;
        firing := TRUE;
T2:     await lock = "free";            \* linux_workqueue_timeout
        if st = "IDLE" then
            bad := TRUE;
        elsif st = "SCHED" then         \* dw_callout_destroy, queue
            st := "IDLE";
            onq := TRUE;
        elsif st = "RESCHED" then       \* dw_callout_schedule
            armed := TRUE;
            st := "SCHED";
        else                            \* cancel_delayed_work_done
            st := "IDLE";
            claimed := FALSE;
        end if;
        firing := FALSE;
    end while;
end process;

process worker = "worker"
begin
W0: while TRUE do
W1:     await lock = "free" /\ onq;
        if st # "IDLE" \/ ~claimed then
            bad := TRUE;
        end if;
        onq := FALSE;
        current := TRUE;
        claimed := FALSE;               \* release_work
W2:     skip;                           \* the work function runs
W3:     await lock = "free";
        current := FALSE;
        gen := gen + 1;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES lock, hasq, claimed, disable, st, onq, current, gen, armed, firing, 
          expired, sealed, bad, pc, stack, n, got, fresh, op, ticks, seen, g, 
          was, fseen

vars == << lock, hasq, claimed, disable, st, onq, current, gen, armed, firing, 
           expired, sealed, bad, pc, stack, n, got, fresh, op, ticks, seen, g, 
           was, fseen >>

ProcSet == (Queuers) \cup (Disablers) \cup (Flushers) \cup {"timer"} \cup {"worker"}

Init == (* Global variables *)
        /\ lock = "free"
        /\ hasq = FALSE
        /\ claimed = FALSE
        /\ disable = 0
        /\ st = "IDLE"
        /\ onq = FALSE
        /\ current = FALSE
        /\ gen = 0
        /\ armed = FALSE
        /\ firing = FALSE
        /\ expired = [t \in Disablers \cup Flushers |-> FALSE]
        /\ sealed = 0
        /\ bad = FALSE
        (* Process queuer *)
        /\ n = [self \in Queuers |-> 0]
        /\ got = [self \in Queuers |-> FALSE]
        /\ fresh = [self \in Queuers |-> FALSE]
        /\ op = [self \in Queuers |-> "queue"]
        /\ ticks = [self \in Queuers |-> 0]
        (* Process disabler *)
        /\ seen = [self \in Disablers |-> FALSE]
        /\ g = [self \in Disablers |-> 0]
        /\ was = [self \in Disablers |-> "IDLE"]
        (* Process flusher *)
        /\ fseen = [self \in Flushers |-> FALSE]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in Queuers -> "Q0"
                                        [] self \in Disablers -> "D1"
                                        [] self \in Flushers -> "F1"
                                        [] self = "timer" -> "T0"
                                        [] self = "worker" -> "W0"]

H1(self) == /\ pc[self] = "H1"
            /\ IF firing
                  THEN /\ armed' = FALSE
                       /\ lock' = "free"
                       /\ pc' = [pc EXCEPT ![self] = "H2"]
                       /\ UNCHANGED expired
                  ELSE /\ armed' = FALSE
                       /\ expired' = [expired EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "H3"]
                       /\ lock' = lock
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            firing, sealed, bad, stack, n, got, fresh, op, 
                            ticks, seen, g, was, fseen >>

H2(self) == /\ pc[self] = "H2"
            /\ ~firing /\ lock = "free"
            /\ lock' = self
            /\ expired' = [expired EXCEPT ![self] = TRUE]
            /\ pc' = [pc EXCEPT ![self] = "H3"]
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, sealed, bad, stack, n, got, fresh, 
                            op, ticks, seen, g, was, fseen >>

H3(self) == /\ pc[self] = "H3"
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, 
                            gen, armed, firing, expired, sealed, bad, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

halt(self) == H1(self) \/ H2(self) \/ H3(self)

Q0(self) == /\ pc[self] = "Q0"
            /\ IF n[self] < Rounds
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ \E o \in {"queue", "mod", "cancel"}:
                            \E t \in {0, 1}:
                              /\ op' = [op EXCEPT ![self] = o]
                              /\ ticks' = [ticks EXCEPT ![self] = t]
                       /\ pc' = [pc EXCEPT ![self] = "Q2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << n, op, ticks >>
            /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, 
                            gen, armed, firing, expired, sealed, bad, stack, 
                            got, fresh, seen, g, was, fseen >>

Q2(self) == /\ pc[self] = "Q2"
            /\ lock = "free"
            /\ lock' = self
            /\ pc' = [pc EXCEPT ![self] = "Q3"]
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

Q3(self) == /\ pc[self] = "Q3"
            /\ IF op[self] # "cancel"
                  THEN /\ fresh' = [fresh EXCEPT ![self] = ~hasq]
                       /\ got' = [got EXCEPT ![self] = ~claimed]
                       /\ IF got'[self]
                             THEN /\ claimed' = TRUE
                                  /\ hasq' = TRUE
                             ELSE /\ TRUE
                                  /\ UNCHANGED << hasq, claimed >>
                  ELSE /\ TRUE
                       /\ UNCHANGED << hasq, claimed, got, fresh >>
            /\ pc' = [pc EXCEPT ![self] = "Q4"]
            /\ UNCHANGED << lock, disable, st, onq, current, gen, armed, 
                            firing, expired, sealed, bad, stack, n, op, ticks, 
                            seen, g, was, fseen >>

Q4(self) == /\ pc[self] = "Q4"
            /\ IF op[self] = "cancel"
                  THEN /\ IF hasq
                             THEN /\ IF st = "IDLE"
                                        THEN /\ IF claimed
                                                   THEN /\ onq' = FALSE
                                                        /\ claimed' = FALSE
                                                   ELSE /\ TRUE
                                                        /\ UNCHANGED << claimed, 
                                                                        onq >>
                                             /\ UNCHANGED << st, armed >>
                                        ELSE /\ IF st = "SCHED"
                                                   THEN /\ IF firing
                                                              THEN /\ st' = "CANC"
                                                                   /\ UNCHANGED << claimed, 
                                                                                   armed >>
                                                              ELSE /\ armed' = FALSE
                                                                   /\ st' = "IDLE"
                                                                   /\ claimed' = FALSE
                                                   ELSE /\ IF st = "RESCHED"
                                                              THEN /\ st' = "CANC"
                                                              ELSE /\ TRUE
                                                                   /\ st' = st
                                                        /\ UNCHANGED << claimed, 
                                                                        armed >>
                                             /\ onq' = onq
                             ELSE /\ TRUE
                                  /\ UNCHANGED << claimed, st, onq, armed >>
                       /\ UNCHANGED << hasq, bad >>
                  ELSE /\ IF disable > 0
                             THEN /\ IF got[self]
                                        THEN /\ claimed' = FALSE
                                             /\ IF fresh[self]
                                                   THEN /\ hasq' = FALSE
                                                   ELSE /\ TRUE
                                                        /\ hasq' = hasq
                                        ELSE /\ TRUE
                                             /\ UNCHANGED << hasq, claimed >>
                                  /\ UNCHANGED << st, onq, armed, bad >>
                             ELSE /\ IF got[self]
                                        THEN /\ IF st # "IDLE"
                                                   THEN /\ bad' = TRUE
                                                   ELSE /\ TRUE
                                                        /\ bad' = bad
                                             /\ IF ticks[self] = 0
                                                   THEN /\ onq' = TRUE
                                                        /\ UNCHANGED << st, 
                                                                        armed >>
                                                   ELSE /\ st' = "SCHED"
                                                        /\ armed' = TRUE
                                                        /\ onq' = onq
                                        ELSE /\ IF op[self] = "queue"
                                                   THEN /\ IF st = "CANC"
                                                              THEN /\ IF ticks[self] = 0
                                                                         THEN /\ st' = "SCHED"
                                                                         ELSE /\ st' = "RESCHED"
                                                              ELSE /\ TRUE
                                                                   /\ st' = st
                                                        /\ UNCHANGED << onq, 
                                                                        armed, 
                                                                        bad >>
                                                   ELSE /\ IF st = "IDLE"
                                                              THEN /\ IF ticks[self] # 0
                                                                         THEN /\ IF ~onq
                                                                                    THEN /\ bad' = TRUE
                                                                                    ELSE /\ TRUE
                                                                                         /\ bad' = bad
                                                                              /\ onq' = FALSE
                                                                              /\ st' = "SCHED"
                                                                              /\ armed' = TRUE
                                                                         ELSE /\ TRUE
                                                                              /\ UNCHANGED << st, 
                                                                                              onq, 
                                                                                              armed, 
                                                                                              bad >>
                                                              ELSE /\ IF st = "SCHED"
                                                                         THEN /\ IF firing
                                                                                    THEN /\ IF ticks[self] # 0
                                                                                               THEN /\ st' = "RESCHED"
                                                                                               ELSE /\ TRUE
                                                                                                    /\ st' = st
                                                                                         /\ UNCHANGED << onq, 
                                                                                                         armed >>
                                                                                    ELSE /\ IF ticks[self] = 0
                                                                                               THEN /\ armed' = FALSE
                                                                                                    /\ st' = "IDLE"
                                                                                                    /\ onq' = TRUE
                                                                                               ELSE /\ armed' = TRUE
                                                                                                    /\ UNCHANGED << st, 
                                                                                                                    onq >>
                                                                         ELSE /\ IF st = "RESCHED"
                                                                                    THEN /\ IF ticks[self] = 0
                                                                                               THEN /\ st' = "SCHED"
                                                                                               ELSE /\ TRUE
                                                                                                    /\ st' = st
                                                                                    ELSE /\ IF ticks[self] = 0
                                                                                               THEN /\ st' = "SCHED"
                                                                                               ELSE /\ st' = "RESCHED"
                                                                              /\ UNCHANGED << onq, 
                                                                                              armed >>
                                                                   /\ bad' = bad
                                  /\ UNCHANGED << hasq, claimed >>
            /\ pc' = [pc EXCEPT ![self] = "Q6"]
            /\ UNCHANGED << lock, disable, current, gen, firing, expired, 
                            sealed, stack, n, got, fresh, op, ticks, seen, g, 
                            was, fseen >>

Q6(self) == /\ pc[self] = "Q6"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "Q0"]
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

queuer(self) == Q0(self) \/ Q2(self) \/ Q3(self) \/ Q4(self) \/ Q6(self)

D1(self) == /\ pc[self] = "D1"
            /\ disable' = disable + 1
            /\ pc' = [pc EXCEPT ![self] = "D2"]
            /\ UNCHANGED << lock, hasq, claimed, st, onq, current, gen, armed, 
                            firing, expired, sealed, bad, stack, n, got, fresh, 
                            op, ticks, seen, g, was, fseen >>

D2(self) == /\ pc[self] = "D2"
            /\ seen' = [seen EXCEPT ![self] = hasq]
            /\ pc' = [pc EXCEPT ![self] = "D3"]
            /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, 
                            gen, armed, firing, expired, sealed, bad, stack, n, 
                            got, fresh, op, ticks, g, was, fseen >>

D3(self) == /\ pc[self] = "D3"
            /\ IF seen[self]
                  THEN /\ lock = "free"
                       /\ lock' = self
                       /\ pc' = [pc EXCEPT ![self] = "D4"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D6r"]
                       /\ lock' = lock
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

D4(self) == /\ pc[self] = "D4"
            /\ was' = [was EXCEPT ![self] = IF hasq THEN st ELSE "NONE"]
            /\ IF was'[self] = "IDLE"
                  THEN /\ IF claimed
                             THEN /\ onq' = FALSE
                                  /\ claimed' = FALSE
                             ELSE /\ TRUE
                                  /\ UNCHANGED << claimed, onq >>
                       /\ pc' = [pc EXCEPT ![self] = "D5"]
                       /\ UNCHANGED << st, stack >>
                  ELSE /\ IF was'[self] = "SCHED"
                             THEN /\ st' = "CANC"
                                  /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "halt",
                                                                           pc        |->  "D4a" ] >>
                                                                       \o stack[self]]
                                  /\ pc' = [pc EXCEPT ![self] = "H1"]
                             ELSE /\ IF was'[self] = "RESCHED"
                                        THEN /\ st' = "CANC"
                                             /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "halt",
                                                                                      pc        |->  "D5" ] >>
                                                                                  \o stack[self]]
                                             /\ pc' = [pc EXCEPT ![self] = "H1"]
                                        ELSE /\ IF was'[self] = "CANC"
                                                   THEN /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "halt",
                                                                                                 pc        |->  "D5" ] >>
                                                                                             \o stack[self]]
                                                        /\ pc' = [pc EXCEPT ![self] = "H1"]
                                                   ELSE /\ pc' = [pc EXCEPT ![self] = "D5"]
                                                        /\ stack' = stack
                                             /\ st' = st
                       /\ UNCHANGED << claimed, onq >>
            /\ UNCHANGED << lock, hasq, disable, current, gen, armed, firing, 
                            expired, sealed, bad, n, got, fresh, op, ticks, 
                            seen, g, fseen >>

D4a(self) == /\ pc[self] = "D4a"
             /\ IF ~expired[self]
                   THEN /\ IF st # "CANC" \/ armed
                              THEN /\ bad' = TRUE
                              ELSE /\ TRUE
                                   /\ bad' = bad
                        /\ st' = "IDLE"
                        /\ claimed' = FALSE
                   ELSE /\ TRUE
                        /\ UNCHANGED << claimed, st, bad >>
             /\ pc' = [pc EXCEPT ![self] = "D5"]
             /\ UNCHANGED << lock, hasq, disable, onq, current, gen, armed, 
                             firing, expired, sealed, stack, n, got, fresh, op, 
                             ticks, seen, g, was, fseen >>

D5(self) == /\ pc[self] = "D5"
            /\ IF was[self] # "NONE" /\ (Wait = "all" \/ was[self] = "IDLE") /\ current
                  THEN /\ g' = [g EXCEPT ![self] = gen]
                       /\ lock' = "free"
                       /\ pc' = [pc EXCEPT ![self] = "D5w"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D6"]
                       /\ UNCHANGED << lock, g >>
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, was, fseen >>

D5w(self) == /\ pc[self] = "D5w"
             /\ lock = "free" /\ ~(current /\ gen = g[self])
             /\ lock' = self
             /\ pc' = [pc EXCEPT ![self] = "D6"]
             /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                             armed, firing, expired, sealed, bad, stack, n, 
                             got, fresh, op, ticks, seen, g, was, fseen >>

D6(self) == /\ pc[self] = "D6"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "D6r"]
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

D6r(self) == /\ pc[self] = "D6r"
             /\ sealed' = sealed + 1
             /\ pc' = [pc EXCEPT ![self] = "D7"]
             /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, 
                             gen, armed, firing, expired, bad, stack, n, got, 
                             fresh, op, ticks, seen, g, was, fseen >>

D7(self) == /\ pc[self] = "D7"
            /\ sealed' = sealed - 1
            /\ disable' = disable - 1
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, hasq, claimed, st, onq, current, gen, armed, 
                            firing, expired, bad, stack, n, got, fresh, op, 
                            ticks, seen, g, was, fseen >>

disabler(self) == D1(self) \/ D2(self) \/ D3(self) \/ D4(self) \/ D4a(self)
                     \/ D5(self) \/ D5w(self) \/ D6(self) \/ D6r(self)
                     \/ D7(self)

F1(self) == /\ pc[self] = "F1"
            /\ fseen' = [fseen EXCEPT ![self] = hasq]
            /\ pc' = [pc EXCEPT ![self] = "F2"]
            /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, 
                            gen, armed, firing, expired, sealed, bad, stack, n, 
                            got, fresh, op, ticks, seen, g, was >>

F2(self) == /\ pc[self] = "F2"
            /\ IF fseen[self]
                  THEN /\ lock = "free"
                       /\ lock' = self
                       /\ pc' = [pc EXCEPT ![self] = "F3"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ lock' = lock
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

F3(self) == /\ pc[self] = "F3"
            /\ IF hasq /\ (st \in {"SCHED", "RESCHED"} \/
                   (st = "CANC" /\ Flush = "revive"))
                  THEN /\ st' = "SCHED"
                       /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "halt",
                                                                pc        |->  "F3a" ] >>
                                                            \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "H1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "F4"]
                       /\ UNCHANGED << st, stack >>
            /\ UNCHANGED << lock, hasq, claimed, disable, onq, current, gen, 
                            armed, firing, expired, sealed, bad, n, got, fresh, 
                            op, ticks, seen, g, was, fseen >>

F3a(self) == /\ pc[self] = "F3a"
             /\ IF ~expired[self]
                   THEN /\ IF st # "SCHED" \/ armed
                              THEN /\ bad' = TRUE
                              ELSE /\ TRUE
                                   /\ bad' = bad
                        /\ st' = "IDLE"
                        /\ onq' = TRUE
                   ELSE /\ TRUE
                        /\ UNCHANGED << st, onq, bad >>
             /\ pc' = [pc EXCEPT ![self] = "F4"]
             /\ UNCHANGED << lock, hasq, claimed, disable, current, gen, armed, 
                             firing, expired, sealed, stack, n, got, fresh, op, 
                             ticks, seen, g, was, fseen >>

F4(self) == /\ pc[self] = "F4"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << hasq, claimed, disable, st, onq, current, gen, 
                            armed, firing, expired, sealed, bad, stack, n, got, 
                            fresh, op, ticks, seen, g, was, fseen >>

flusher(self) == F1(self) \/ F2(self) \/ F3(self) \/ F3a(self) \/ F4(self)

T0 == /\ pc["timer"] = "T0"
      /\ pc' = [pc EXCEPT !["timer"] = "T1"]
      /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, gen, 
                      armed, firing, expired, sealed, bad, stack, n, got, 
                      fresh, op, ticks, seen, g, was, fseen >>

T1 == /\ pc["timer"] = "T1"
      /\ armed /\ ~firing
      /\ armed' = FALSE
      /\ firing' = TRUE
      /\ pc' = [pc EXCEPT !["timer"] = "T2"]
      /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, gen, 
                      expired, sealed, bad, stack, n, got, fresh, op, ticks, 
                      seen, g, was, fseen >>

T2 == /\ pc["timer"] = "T2"
      /\ lock = "free"
      /\ IF st = "IDLE"
            THEN /\ bad' = TRUE
                 /\ UNCHANGED << claimed, st, onq, armed >>
            ELSE /\ IF st = "SCHED"
                       THEN /\ st' = "IDLE"
                            /\ onq' = TRUE
                            /\ UNCHANGED << claimed, armed >>
                       ELSE /\ IF st = "RESCHED"
                                  THEN /\ armed' = TRUE
                                       /\ st' = "SCHED"
                                       /\ UNCHANGED claimed
                                  ELSE /\ st' = "IDLE"
                                       /\ claimed' = FALSE
                                       /\ armed' = armed
                            /\ onq' = onq
                 /\ bad' = bad
      /\ firing' = FALSE
      /\ pc' = [pc EXCEPT !["timer"] = "T0"]
      /\ UNCHANGED << lock, hasq, disable, current, gen, expired, sealed, 
                      stack, n, got, fresh, op, ticks, seen, g, was, fseen >>

timer == T0 \/ T1 \/ T2

W0 == /\ pc["worker"] = "W0"
      /\ pc' = [pc EXCEPT !["worker"] = "W1"]
      /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, gen, 
                      armed, firing, expired, sealed, bad, stack, n, got, 
                      fresh, op, ticks, seen, g, was, fseen >>

W1 == /\ pc["worker"] = "W1"
      /\ lock = "free" /\ onq
      /\ IF st # "IDLE" \/ ~claimed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ onq' = FALSE
      /\ current' = TRUE
      /\ claimed' = FALSE
      /\ pc' = [pc EXCEPT !["worker"] = "W2"]
      /\ UNCHANGED << lock, hasq, disable, st, gen, armed, firing, expired, 
                      sealed, stack, n, got, fresh, op, ticks, seen, g, was, 
                      fseen >>

W2 == /\ pc["worker"] = "W2"
      /\ TRUE
      /\ pc' = [pc EXCEPT !["worker"] = "W3"]
      /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, current, gen, 
                      armed, firing, expired, sealed, bad, stack, n, got, 
                      fresh, op, ticks, seen, g, was, fseen >>

W3 == /\ pc["worker"] = "W3"
      /\ lock = "free"
      /\ current' = FALSE
      /\ gen' = gen + 1
      /\ pc' = [pc EXCEPT !["worker"] = "W0"]
      /\ UNCHANGED << lock, hasq, claimed, disable, st, onq, armed, firing, 
                      expired, sealed, bad, stack, n, got, fresh, op, ticks, 
                      seen, g, was, fseen >>

worker == W0 \/ W1 \/ W2 \/ W3

Next == timer \/ worker
           \/ (\E self \in ProcSet: halt(self))
           \/ (\E self \in Queuers: queuer(self))
           \/ (\E self \in Disablers: disabler(self))
           \/ (\E self \in Flushers: flusher(self))

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

Quiet == sealed > 0 => ~onq /\ ~current /\ ~armed /\ ~firing

Shape == lock = "free" =>
            /\ (onq => st = "IDLE" /\ claimed)
            /\ (st # "IDLE" => claimed)
            /\ (armed \/ firing => st # "IDLE")

NoAssert == ~bad

=============================================================================
