---------------------------- MODULE CalloutLock ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A callout with a mutex (callout_init_mtx; callout_schedule_locked,
 * callout_stop, callout_halt, callout_wait, callout_softclock and
 * callout_softclock_locked in sys/kern/kern_timeout.c).
 *
 * The function of such a callout runs with the mutex held, and
 * whoever schedules or stops the callout holds the mutex too.  Between
 * taking the callout off the wheel and calling the function the soft
 * interrupt has to take the mutex, and may wait for it: for the
 * thread that holds the mutex meanwhile.  That thread must still be
 * able to stop the callout, or to give it a new time, and be sure the
 * function is not called for the old one.
 *
 * So each CPU says what its soft interrupt is doing with the callout
 * it has taken (cc_exec): waiting for the mutex, cancelled, or past
 * the point where it can be cancelled.  It is written with the mutex
 * held, by the soft interrupt and by those who stop or schedule.
 *
 * A cancelled soft interrupt no longer counts as having the callout
 * (cc_active is cleared), so the callout may be destroyed, or its
 * memory given back, as soon as the one who stopped it gives up the
 * mutex.  The soft interrupt has still to take the mutex once, to
 * find that out.  The CPU remembers for which callout (cc_leaving),
 * so that callout_halt() can wait for that too: after it, the mutex
 * itself may go.  And a soft interrupt that called the function stops
 * counting before it gives the mutex up, not after, and is
 * remembered in the same way until it has.
 *
 * The lock may be a recursive mutex (callout_init_recmutex).  The soft
 * interrupt is never its holder when it comes for it, so it waits
 * until the holder has left every level; and callout_halt(), which
 * gives the lock up to let the soft interrupt through, is for a
 * holder that entered once.
 *
 * Checked, for threads on two CPUs that schedule, stop and halt the
 * callout in any order, each with the mutex held -- entered twice,
 * for a recursive mutex, when they schedule or stop -- and a function
 * that may schedule the callout again:
 * - the function is called only when a schedule is outstanding: not
 *   after a stop or a halt that had the mutex, and once for each time
 *   set, also when the time was set anew while the soft interrupt
 *   waited (owed, in NoAssert);
 * - it is called with the mutex held, and never twice at once;
 * - callout_stop() tells whether the function was called for the
 *   time that was set;
 * - when the one who stopped the callout gives up the mutex, the
 *   callout is not active on its CPU: callout_destroy() may follow
 *   (unless the function gives up the mutex itself and still runs);
 * - when callout_halt() returns no soft interrupt has the callout or
 *   has still to take the mutex for it, so the mutex may be freed too;
 * - every thread finishes, and a time that was set and not stopped
 *   leads to a call (Returns, Fires).
 *
 * Labels.  Thread: L takes the mutex, Lr enters it again, U leaves
 * every level.  Soft interrupt of each CPU: S1 the callout taken, cc_active
 * and cc_exec set; S2 mutex_enter; S3 the look at cc_exec; S4 the
 * function, S4s what it does; S5 its end, cc_active cleared and the
 * mutex given up; S6 cc_leaving cleared.  Thread: L/U take and
 * release the mutex; the operations are one step each, as they are
 * under the callout lock, but for callout_halt: H1, and
 * callout_wait_locked's loop Hc: H2 the mutex given up, H3 asleep until
 * the soft interrupt is done, H5 the mutex taken back, H4 stopped
 * again.
 *
 * CalloutLock.cfg is the code, CalloutLock_unlocked.cfg the same for
 * a function that releases the mutex itself (CALLOUT_RETURNUNLOCKED),
 * CalloutLock_recursive.cfg for a recursive mutex.
 * Kept outside the tree, to fail: a waiting soft interrupt not
 * cancelled by a stop or a new time (Variant = "nocancel"), not by a
 * halt (Variant = "haltnocancel"), the soft interrupt not looking
 * (Variant = "nolook"), a callout moved to another CPU while a
 * cancelled soft interrupt has still to take the mutex (Variant =
 * "move"), a halt from within a recursed section that gives up one
 * level (Variant = "haltrecursed": it never returns), a cancelled
 * soft interrupt that still counts as having the callout (Variant =
 * "keepactive"), one that is not remembered at all (Variant =
 * "norecord"), a soft interrupt that stops counting only after it has
 * given the mutex up (Variant = "lateclear").
 *
 * With Barrier set (CalloutLock_barrier.cfg) a thread may stop the
 * callout for good -- nobody gives it a new time after that -- and,
 * having given up the mutex, call callout_lock_barrier(): when that
 * returns no soft interrupt has the mutex to take or to give up, so
 * the mutex may be destroyed, though the callout was never halted.
 * To fail: a barrier that does not wait (Variant = "nobarrier").
 *
 * The holder of the mutex must not sleep with a timeout: the timer of
 * the sleep is another callout of its CPU, behind the one whose soft
 * interrupt waits for the mutex.  Variant = "napheld" has a thread do
 * it, and it never returns (label N1; the soft interrupt serves such
 * a timer at S1 when it is not held up).
 *
 * Not modelled: the wheel and its times, the kernel lock, callouts
 * without a mutex (kern/CalloutMove.tla), a halt by someone who does
 * not hold the mutex (it only waits).
 *)
EXTENDS Naturals, TLC

CONSTANTS CPUs,         \* two
          Barrier,      \* TRUE: stopping for good, and the barrier
          Threads,      \* one per CPU
          Home,         \* the CPU the callout starts on
          HomeThread,   \* the thread on that CPU; the other is on the other
          Rounds,
          RetUnlocked,  \* CALLOUT_RETURNUNLOCKED
          Recursive,    \* the lock is a recursive mutex
          Variant

None == "none"

CpuOf(t) == IF t = HomeThread THEN Home ELSE CHOOSE p \in CPUs : p # Home

(* --fair algorithm CalloutLock
variables
    ccpu = Home,                        \* c_cpu
    pending = FALSE,                    \* CALLOUT_PENDING
    fired = FALSE,                      \* CALLOUT_FIRED
    active = [p \in CPUs |-> FALSE],    \* cc_active == c
    exec = [p \in CPUs |-> "none"],     \* cc_exec
    leaving = [p \in CPUs |-> FALSE],   \* cc_leaving == c
    lkrec = [p \in CPUs |-> FALSE],     \* cc_exec_lock is the mutex
    closing = FALSE,                    \* stopped for good: no new time
    napping = [p \in CPUs |-> FALSE],   \* a sleep's timer is due there
    mtx = None,                         \* owner of the mutex
    depth = 0,                          \* times a thread has entered it
    inside = 0,                         \* calls in progress
    owed = FALSE,                       \* a time is set, no call yet
    ran = FALSE,                        \* called for the time set
    selfsched = 1,                      \* times the function may reschedule
    bad = FALSE;

\* callout_schedule_locked(), by the CPU me
macro schedule(me) begin
  if ~closing then
    if ~pending then
        if active[ccpu] /\ exec[ccpu] = "wait" /\ Variant # "nocancel" then
            exec[ccpu] := "cancelled";
            if Variant # "keepactive" then
                active[ccpu] := FALSE;
                leaving[ccpu] := Variant # "norecord";
            end if;
        end if;
        if me # ccpu /\ (~(active[ccpu] \/ leaving[ccpu]) \/
           Variant = "move") then
            ccpu := me;
        end if;
        pending := TRUE;
    end if;
    fired := FALSE;
    owed := TRUE;
    ran := FALSE;
  end if;
end macro;

\* What callout_stop() and callout_halt() do under the callout lock.
macro stop_locked(cancel) begin
    if pending then
        pending := FALSE;
        owed := FALSE;
    elsif active[ccpu] /\ exec[ccpu] = "wait" /\ cancel then
        exec[ccpu] := "cancelled";
        if Variant # "keepactive" then
            active[ccpu] := FALSE;
            leaving[ccpu] := Variant # "norecord";
        end if;
        owed := FALSE;
    end if;
    fired := FALSE;
    ran := FALSE;
end macro;

process softclock \in CPUs
begin
S0: while TRUE do
S1:     either
            \* the timer of somebody's sleep: another callout of this CPU
            await napping[self];
            napping[self] := FALSE;
            goto S0;
        or
            await pending /\ ccpu = self;
            pending := FALSE;
            fired := TRUE;
            active[self] := TRUE;
            exec[self] := "wait";
            lkrec[self] := TRUE;
        end either;
S2:     await mtx = None;
        mtx := self;
S3:     if exec[self] = "cancelled" /\ Variant # "nolook" then
            mtx := None;
        else
            exec[self] := "running";
S4:         inside := inside + 1;
            if inside > 1 \/ ~owed \/ mtx # self then
                bad := TRUE;
            end if;
            owed := FALSE;
            ran := TRUE;
S4s:        either
                skip;
            or
                await selfsched > 0;
                selfsched := selfsched - 1;
                schedule(self);
            end either;
            if RetUnlocked then
                mtx := None;
            end if;
S5:         inside := inside - 1;
            if ~RetUnlocked then
                \* no longer active before the lock is given up
                if Variant # "lateclear" then
                    active[self] := FALSE;
                    leaving[self] := TRUE;
                end if;
                mtx := None;
            end if;
        end if;
S6:     active[self] := FALSE;
        leaving[self] := FALSE;
        lkrec[self] := FALSE;
        exec[self] := "none";
    end while;
end process;

process thread \in Threads
variables n = 0, ret = FALSE, stopped = FALSE, closed = FALSE,
          todo = {};
begin
T0: while n < Rounds do
        n := n + 1;
        stopped := FALSE;
L:      await mtx = None;
        mtx := self;
        depth := 1;
Lr:     if Recursive then               \* perhaps from a recursed section
            either
                skip;
            or
                depth := 2;
            end either;
        end if;
T1:     either                          \* callout_schedule
            schedule(CpuOf(self));
        or                              \* callout_stop
            if ~pending /\ active[ccpu] /\ exec[ccpu] = "wait" /\
               Variant # "nocancel" then
                ret := FALSE;           \* cancelled before the call
            else
                ret := fired;
            end if;
T1r:        if ret # ran then
                bad := TRUE;            \* wrong answer
            end if;
            stop_locked(Variant # "nocancel");
            stopped := TRUE;
        or                              \* callout_stop for good
            await Barrier /\ ~closing;
            stop_locked(TRUE);
            closing := TRUE;
            closed := TRUE;
            stopped := TRUE;
        or                              \* a sleep with the mutex held
            await Variant = "napheld";
            napping[CpuOf(self)] := TRUE;
N1:         await ~napping[CpuOf(self)];
        or                              \* callout_halt, mutex as interlock
            await depth = 1 \/ Variant = "haltrecursed";
H1:         stop_locked(Variant \notin {"nocancel", "haltnocancel"});
Hc:         if active[ccpu] \/ leaving[ccpu] then    \* callout_wait_locked
H2:             depth := depth - 1;
                if depth = 0 then
                    mtx := None;
                end if;                 \* else one level only: still held
H3:             await ~(active[ccpu] \/ leaving[ccpu]);  \* until it is done
H5:             await mtx = None \/ mtx = self;
                mtx := self;
                depth := depth + 1;
H4:             stop_locked(Variant \notin {"nocancel", "haltnocancel"});
                goto Hc;
            elsif \E p \in CPUs : active[p] \/ leaving[p] \/
                                   exec[p] = "cancelled" then
                \* halted, and a soft interrupt has still to take the
                \* lock: the lock could not be destroyed now
                bad := TRUE;
            end if;
        end either;
U:      depth := depth - 1;
        if depth > 0 then
            goto U;
        else
            \* After callout_stop() the callout may be destroyed as soon
            \* as the lock is given up: callout_destroy() asserts that
            \* it is not active.  (Where the function gives up the lock
            \* itself it may still be running: callout_halt() is needed.)
            if stopped /\ active[ccpu] /\
               ~(RetUnlocked /\ exec[ccpu] = "running") then
                bad := TRUE;
            end if;
            mtx := None;
        end if;
        \* callout_lock_barrier(), then the mutex is destroyed: no soft
        \* interrupt may have it to take or to give up
B0:     if closed then
            closed := FALSE;
            todo := CPUs;
B1:         while todo # {} do
                with p \in todo do
                    await ~lkrec[p] \/ Variant = "nobarrier";
                    todo := todo \ {p};
                end with;
            end while;
B2:         if pending \/ \E p \in CPUs : lkrec[p] \/ mtx \in CPUs then
                bad := TRUE;
            end if;
            closing := FALSE;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "e68925f4" /\ chksum(tla) = "3b0f64f3")
VARIABLES ccpu, pending, fired, active, exec, leaving, lkrec, closing, 
          napping, mtx, depth, inside, owed, ran, selfsched, bad, pc, n, ret, 
          stopped, closed, todo

vars == << ccpu, pending, fired, active, exec, leaving, lkrec, closing, 
           napping, mtx, depth, inside, owed, ran, selfsched, bad, pc, n, ret, 
           stopped, closed, todo >>

ProcSet == (CPUs) \cup (Threads)

Init == (* Global variables *)
        /\ ccpu = Home
        /\ pending = FALSE
        /\ fired = FALSE
        /\ active = [p \in CPUs |-> FALSE]
        /\ exec = [p \in CPUs |-> "none"]
        /\ leaving = [p \in CPUs |-> FALSE]
        /\ lkrec = [p \in CPUs |-> FALSE]
        /\ closing = FALSE
        /\ napping = [p \in CPUs |-> FALSE]
        /\ mtx = None
        /\ depth = 0
        /\ inside = 0
        /\ owed = FALSE
        /\ ran = FALSE
        /\ selfsched = 1
        /\ bad = FALSE
        (* Process thread *)
        /\ n = [self \in Threads |-> 0]
        /\ ret = [self \in Threads |-> FALSE]
        /\ stopped = [self \in Threads |-> FALSE]
        /\ closed = [self \in Threads |-> FALSE]
        /\ todo = [self \in Threads |-> {}]
        /\ pc = [self \in ProcSet |-> CASE self \in CPUs -> "S0"
                                        [] self \in Threads -> "T0"]

S0(self) == /\ pc[self] = "S0"
            /\ pc' = [pc EXCEPT ![self] = "S1"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

S1(self) == /\ pc[self] = "S1"
            /\ \/ /\ napping[self]
                  /\ napping' = [napping EXCEPT ![self] = FALSE]
                  /\ pc' = [pc EXCEPT ![self] = "S0"]
                  /\ UNCHANGED <<pending, fired, active, exec, lkrec>>
               \/ /\ pending /\ ccpu = self
                  /\ pending' = FALSE
                  /\ fired' = TRUE
                  /\ active' = [active EXCEPT ![self] = TRUE]
                  /\ exec' = [exec EXCEPT ![self] = "wait"]
                  /\ lkrec' = [lkrec EXCEPT ![self] = TRUE]
                  /\ pc' = [pc EXCEPT ![self] = "S2"]
                  /\ UNCHANGED napping
            /\ UNCHANGED << ccpu, leaving, closing, mtx, depth, inside, owed, 
                            ran, selfsched, bad, n, ret, stopped, closed, todo >>

S2(self) == /\ pc[self] = "S2"
            /\ mtx = None
            /\ mtx' = self
            /\ pc' = [pc EXCEPT ![self] = "S3"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

S3(self) == /\ pc[self] = "S3"
            /\ IF exec[self] = "cancelled" /\ Variant # "nolook"
                  THEN /\ mtx' = None
                       /\ pc' = [pc EXCEPT ![self] = "S6"]
                       /\ exec' = exec
                  ELSE /\ exec' = [exec EXCEPT ![self] = "running"]
                       /\ pc' = [pc EXCEPT ![self] = "S4"]
                       /\ mtx' = mtx
            /\ UNCHANGED << ccpu, pending, fired, active, leaving, lkrec, 
                            closing, napping, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

S4(self) == /\ pc[self] = "S4"
            /\ inside' = inside + 1
            /\ IF inside' > 1 \/ ~owed \/ mtx # self
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ owed' = FALSE
            /\ ran' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "S4s"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, selfsched, n, ret, 
                            stopped, closed, todo >>

S4s(self) == /\ pc[self] = "S4s"
             /\ \/ /\ TRUE
                   /\ UNCHANGED <<ccpu, pending, fired, active, exec, leaving, owed, ran, selfsched>>
                \/ /\ selfsched > 0
                   /\ selfsched' = selfsched - 1
                   /\ IF ~closing
                         THEN /\ IF ~pending
                                    THEN /\ IF active[ccpu] /\ exec[ccpu] = "wait" /\ Variant # "nocancel"
                                               THEN /\ exec' = [exec EXCEPT ![ccpu] = "cancelled"]
                                                    /\ IF Variant # "keepactive"
                                                          THEN /\ active' = [active EXCEPT ![ccpu] = FALSE]
                                                               /\ leaving' = [leaving EXCEPT ![ccpu] = Variant # "norecord"]
                                                          ELSE /\ TRUE
                                                               /\ UNCHANGED << active, 
                                                                               leaving >>
                                               ELSE /\ TRUE
                                                    /\ UNCHANGED << active, 
                                                                    exec, 
                                                                    leaving >>
                                         /\ IF self # ccpu /\ (~(active'[ccpu] \/ leaving'[ccpu]) \/
                                               Variant = "move")
                                               THEN /\ ccpu' = self
                                               ELSE /\ TRUE
                                                    /\ ccpu' = ccpu
                                         /\ pending' = TRUE
                                    ELSE /\ TRUE
                                         /\ UNCHANGED << ccpu, pending, active, 
                                                         exec, leaving >>
                              /\ fired' = FALSE
                              /\ owed' = TRUE
                              /\ ran' = FALSE
                         ELSE /\ TRUE
                              /\ UNCHANGED << ccpu, pending, fired, active, 
                                              exec, leaving, owed, ran >>
             /\ IF RetUnlocked
                   THEN /\ mtx' = None
                   ELSE /\ TRUE
                        /\ mtx' = mtx
             /\ pc' = [pc EXCEPT ![self] = "S5"]
             /\ UNCHANGED << lkrec, closing, napping, depth, inside, bad, n, 
                             ret, stopped, closed, todo >>

S5(self) == /\ pc[self] = "S5"
            /\ inside' = inside - 1
            /\ IF ~RetUnlocked
                  THEN /\ IF Variant # "lateclear"
                             THEN /\ active' = [active EXCEPT ![self] = FALSE]
                                  /\ leaving' = [leaving EXCEPT ![self] = TRUE]
                             ELSE /\ TRUE
                                  /\ UNCHANGED << active, leaving >>
                       /\ mtx' = None
                  ELSE /\ TRUE
                       /\ UNCHANGED << active, leaving, mtx >>
            /\ pc' = [pc EXCEPT ![self] = "S6"]
            /\ UNCHANGED << ccpu, pending, fired, exec, lkrec, closing, 
                            napping, depth, owed, ran, selfsched, bad, n, ret, 
                            stopped, closed, todo >>

S6(self) == /\ pc[self] = "S6"
            /\ active' = [active EXCEPT ![self] = FALSE]
            /\ leaving' = [leaving EXCEPT ![self] = FALSE]
            /\ lkrec' = [lkrec EXCEPT ![self] = FALSE]
            /\ exec' = [exec EXCEPT ![self] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "S0"]
            /\ UNCHANGED << ccpu, pending, fired, closing, napping, mtx, depth, 
                            inside, owed, ran, selfsched, bad, n, ret, stopped, 
                            closed, todo >>

softclock(self) == S0(self) \/ S1(self) \/ S2(self) \/ S3(self) \/ S4(self)
                      \/ S4s(self) \/ S5(self) \/ S6(self)

T0(self) == /\ pc[self] = "T0"
            /\ IF n[self] < Rounds
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ stopped' = [stopped EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "L"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << n, stopped >>
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, bad, ret, closed, todo >>

L(self) == /\ pc[self] = "L"
           /\ mtx = None
           /\ mtx' = self
           /\ depth' = 1
           /\ pc' = [pc EXCEPT ![self] = "Lr"]
           /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                           closing, napping, inside, owed, ran, selfsched, bad, 
                           n, ret, stopped, closed, todo >>

Lr(self) == /\ pc[self] = "Lr"
            /\ IF Recursive
                  THEN /\ \/ /\ TRUE
                             /\ depth' = depth
                          \/ /\ depth' = 2
                  ELSE /\ TRUE
                       /\ depth' = depth
            /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

T1(self) == /\ pc[self] = "T1"
            /\ \/ /\ IF ~closing
                        THEN /\ IF ~pending
                                   THEN /\ IF active[ccpu] /\ exec[ccpu] = "wait" /\ Variant # "nocancel"
                                              THEN /\ exec' = [exec EXCEPT ![ccpu] = "cancelled"]
                                                   /\ IF Variant # "keepactive"
                                                         THEN /\ active' = [active EXCEPT ![ccpu] = FALSE]
                                                              /\ leaving' = [leaving EXCEPT ![ccpu] = Variant # "norecord"]
                                                         ELSE /\ TRUE
                                                              /\ UNCHANGED << active, 
                                                                              leaving >>
                                              ELSE /\ TRUE
                                                   /\ UNCHANGED << active, 
                                                                   exec, 
                                                                   leaving >>
                                        /\ IF (CpuOf(self)) # ccpu /\ (~(active'[ccpu] \/ leaving'[ccpu]) \/
                                              Variant = "move")
                                              THEN /\ ccpu' = CpuOf(self)
                                              ELSE /\ TRUE
                                                   /\ ccpu' = ccpu
                                        /\ pending' = TRUE
                                   ELSE /\ TRUE
                                        /\ UNCHANGED << ccpu, pending, active, 
                                                        exec, leaving >>
                             /\ fired' = FALSE
                             /\ owed' = TRUE
                             /\ ran' = FALSE
                        ELSE /\ TRUE
                             /\ UNCHANGED << ccpu, pending, fired, active, 
                                             exec, leaving, owed, ran >>
                  /\ pc' = [pc EXCEPT ![self] = "U"]
                  /\ UNCHANGED <<closing, napping, ret, stopped, closed>>
               \/ /\ IF ~pending /\ active[ccpu] /\ exec[ccpu] = "wait" /\
                        Variant # "nocancel"
                        THEN /\ ret' = [ret EXCEPT ![self] = FALSE]
                        ELSE /\ ret' = [ret EXCEPT ![self] = fired]
                  /\ pc' = [pc EXCEPT ![self] = "T1r"]
                  /\ UNCHANGED <<ccpu, pending, fired, active, exec, leaving, closing, napping, owed, ran, stopped, closed>>
               \/ /\ Barrier /\ ~closing
                  /\ IF pending
                        THEN /\ pending' = FALSE
                             /\ owed' = FALSE
                             /\ UNCHANGED << active, exec, leaving >>
                        ELSE /\ IF active[ccpu] /\ exec[ccpu] = "wait" /\ TRUE
                                   THEN /\ exec' = [exec EXCEPT ![ccpu] = "cancelled"]
                                        /\ IF Variant # "keepactive"
                                              THEN /\ active' = [active EXCEPT ![ccpu] = FALSE]
                                                   /\ leaving' = [leaving EXCEPT ![ccpu] = Variant # "norecord"]
                                              ELSE /\ TRUE
                                                   /\ UNCHANGED << active, 
                                                                   leaving >>
                                        /\ owed' = FALSE
                                   ELSE /\ TRUE
                                        /\ UNCHANGED << active, exec, leaving, 
                                                        owed >>
                             /\ UNCHANGED pending
                  /\ fired' = FALSE
                  /\ ran' = FALSE
                  /\ closing' = TRUE
                  /\ closed' = [closed EXCEPT ![self] = TRUE]
                  /\ stopped' = [stopped EXCEPT ![self] = TRUE]
                  /\ pc' = [pc EXCEPT ![self] = "U"]
                  /\ UNCHANGED <<ccpu, napping, ret>>
               \/ /\ Variant = "napheld"
                  /\ napping' = [napping EXCEPT ![CpuOf(self)] = TRUE]
                  /\ pc' = [pc EXCEPT ![self] = "N1"]
                  /\ UNCHANGED <<ccpu, pending, fired, active, exec, leaving, closing, owed, ran, ret, stopped, closed>>
               \/ /\ depth = 1 \/ Variant = "haltrecursed"
                  /\ pc' = [pc EXCEPT ![self] = "H1"]
                  /\ UNCHANGED <<ccpu, pending, fired, active, exec, leaving, closing, napping, owed, ran, ret, stopped, closed>>
            /\ UNCHANGED << lkrec, mtx, depth, inside, selfsched, bad, n, todo >>

T1r(self) == /\ pc[self] = "T1r"
             /\ IF ret[self] # ran
                   THEN /\ bad' = TRUE
                   ELSE /\ TRUE
                        /\ bad' = bad
             /\ IF pending
                   THEN /\ pending' = FALSE
                        /\ owed' = FALSE
                        /\ UNCHANGED << active, exec, leaving >>
                   ELSE /\ IF active[ccpu] /\ exec[ccpu] = "wait" /\ (Variant # "nocancel")
                              THEN /\ exec' = [exec EXCEPT ![ccpu] = "cancelled"]
                                   /\ IF Variant # "keepactive"
                                         THEN /\ active' = [active EXCEPT ![ccpu] = FALSE]
                                              /\ leaving' = [leaving EXCEPT ![ccpu] = Variant # "norecord"]
                                         ELSE /\ TRUE
                                              /\ UNCHANGED << active, leaving >>
                                   /\ owed' = FALSE
                              ELSE /\ TRUE
                                   /\ UNCHANGED << active, exec, leaving, owed >>
                        /\ UNCHANGED pending
             /\ fired' = FALSE
             /\ ran' = FALSE
             /\ stopped' = [stopped EXCEPT ![self] = TRUE]
             /\ pc' = [pc EXCEPT ![self] = "U"]
             /\ UNCHANGED << ccpu, lkrec, closing, napping, mtx, depth, inside, 
                             selfsched, n, ret, closed, todo >>

N1(self) == /\ pc[self] = "N1"
            /\ ~napping[CpuOf(self)]
            /\ pc' = [pc EXCEPT ![self] = "U"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

H1(self) == /\ pc[self] = "H1"
            /\ IF pending
                  THEN /\ pending' = FALSE
                       /\ owed' = FALSE
                       /\ UNCHANGED << active, exec, leaving >>
                  ELSE /\ IF active[ccpu] /\ exec[ccpu] = "wait" /\ (Variant \notin {"nocancel", "haltnocancel"})
                             THEN /\ exec' = [exec EXCEPT ![ccpu] = "cancelled"]
                                  /\ IF Variant # "keepactive"
                                        THEN /\ active' = [active EXCEPT ![ccpu] = FALSE]
                                             /\ leaving' = [leaving EXCEPT ![ccpu] = Variant # "norecord"]
                                        ELSE /\ TRUE
                                             /\ UNCHANGED << active, leaving >>
                                  /\ owed' = FALSE
                             ELSE /\ TRUE
                                  /\ UNCHANGED << active, exec, leaving, owed >>
                       /\ UNCHANGED pending
            /\ fired' = FALSE
            /\ ran' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "Hc"]
            /\ UNCHANGED << ccpu, lkrec, closing, napping, mtx, depth, inside, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

Hc(self) == /\ pc[self] = "Hc"
            /\ IF active[ccpu] \/ leaving[ccpu]
                  THEN /\ pc' = [pc EXCEPT ![self] = "H2"]
                       /\ bad' = bad
                  ELSE /\ IF \E p \in CPUs : active[p] \/ leaving[p] \/
                                              exec[p] = "cancelled"
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ pc' = [pc EXCEPT ![self] = "U"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, n, ret, stopped, closed, todo >>

H2(self) == /\ pc[self] = "H2"
            /\ depth' = depth - 1
            /\ IF depth' = 0
                  THEN /\ mtx' = None
                  ELSE /\ TRUE
                       /\ mtx' = mtx
            /\ pc' = [pc EXCEPT ![self] = "H3"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, inside, owed, ran, selfsched, 
                            bad, n, ret, stopped, closed, todo >>

H3(self) == /\ pc[self] = "H3"
            /\ ~(active[ccpu] \/ leaving[ccpu])
            /\ pc' = [pc EXCEPT ![self] = "H5"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

H5(self) == /\ pc[self] = "H5"
            /\ mtx = None \/ mtx = self
            /\ mtx' = self
            /\ depth' = depth + 1
            /\ pc' = [pc EXCEPT ![self] = "H4"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, inside, owed, ran, selfsched, 
                            bad, n, ret, stopped, closed, todo >>

H4(self) == /\ pc[self] = "H4"
            /\ IF pending
                  THEN /\ pending' = FALSE
                       /\ owed' = FALSE
                       /\ UNCHANGED << active, exec, leaving >>
                  ELSE /\ IF active[ccpu] /\ exec[ccpu] = "wait" /\ (Variant \notin {"nocancel", "haltnocancel"})
                             THEN /\ exec' = [exec EXCEPT ![ccpu] = "cancelled"]
                                  /\ IF Variant # "keepactive"
                                        THEN /\ active' = [active EXCEPT ![ccpu] = FALSE]
                                             /\ leaving' = [leaving EXCEPT ![ccpu] = Variant # "norecord"]
                                        ELSE /\ TRUE
                                             /\ UNCHANGED << active, leaving >>
                                  /\ owed' = FALSE
                             ELSE /\ TRUE
                                  /\ UNCHANGED << active, exec, leaving, owed >>
                       /\ UNCHANGED pending
            /\ fired' = FALSE
            /\ ran' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "Hc"]
            /\ UNCHANGED << ccpu, lkrec, closing, napping, mtx, depth, inside, 
                            selfsched, bad, n, ret, stopped, closed, todo >>

U(self) == /\ pc[self] = "U"
           /\ depth' = depth - 1
           /\ IF depth' > 0
                 THEN /\ pc' = [pc EXCEPT ![self] = "U"]
                      /\ UNCHANGED << mtx, bad >>
                 ELSE /\ IF stopped[self] /\ active[ccpu] /\
                            ~(RetUnlocked /\ exec[ccpu] = "running")
                            THEN /\ bad' = TRUE
                            ELSE /\ TRUE
                                 /\ bad' = bad
                      /\ mtx' = None
                      /\ pc' = [pc EXCEPT ![self] = "B0"]
           /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                           closing, napping, inside, owed, ran, selfsched, n, 
                           ret, stopped, closed, todo >>

B0(self) == /\ pc[self] = "B0"
            /\ IF closed[self]
                  THEN /\ closed' = [closed EXCEPT ![self] = FALSE]
                       /\ todo' = [todo EXCEPT ![self] = CPUs]
                       /\ pc' = [pc EXCEPT ![self] = "B1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "T0"]
                       /\ UNCHANGED << closed, todo >>
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped >>

B1(self) == /\ pc[self] = "B1"
            /\ IF todo[self] # {}
                  THEN /\ \E p \in todo[self]:
                            /\ ~lkrec[p] \/ Variant = "nobarrier"
                            /\ todo' = [todo EXCEPT ![self] = todo[self] \ {p}]
                       /\ pc' = [pc EXCEPT ![self] = "B1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "B2"]
                       /\ todo' = todo
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            closing, napping, mtx, depth, inside, owed, ran, 
                            selfsched, bad, n, ret, stopped, closed >>

B2(self) == /\ pc[self] = "B2"
            /\ IF pending \/ \E p \in CPUs : lkrec[p] \/ mtx \in CPUs
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ closing' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "T0"]
            /\ UNCHANGED << ccpu, pending, fired, active, exec, leaving, lkrec, 
                            napping, mtx, depth, inside, owed, ran, selfsched, 
                            n, ret, stopped, closed, todo >>

thread(self) == T0(self) \/ L(self) \/ Lr(self) \/ T1(self) \/ T1r(self)
                   \/ N1(self) \/ H1(self) \/ Hc(self) \/ H2(self)
                   \/ H3(self) \/ H5(self) \/ H4(self) \/ U(self)
                   \/ B0(self) \/ B1(self) \/ B2(self)

Next == (\E self \in CPUs: softclock(self))
           \/ (\E self \in Threads: thread(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION 

NoAssert == ~bad

Returns == <>(\A th \in Threads : pc[th] = "Done")

Fires == owed ~> ~owed

=============================================================================
