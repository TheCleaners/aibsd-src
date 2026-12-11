---------------------------- MODULE EntropyCold ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The global entropy pool while `cold' goes from set to clear, with
 * threads running (entropy_cold_enter, entropy_cold_exit,
 * entropy_enter_early, rnd_add_data_1, rnd_add_data_cold,
 * entropy_enter, entropy_enter_intr, entropy_extract and
 * entropy_request in sys/kern/kern_entropy.c).
 *
 * While cold, samples go straight into the global pool.  The code
 * was written for a boot CPU that is alone but for its interrupts,
 * and kept those out by raising the interrupt level.  In a rump
 * kernel threads run while cold and raising the level does nothing,
 * so here it does nothing either: what keeps threads apart is the
 * lock alone.
 *
 * Three threads, each with an interrupt level of its own that is
 * raised while it is at the pool.  The lock is asked for only at the
 * low level: who asks at the raised level would wait there.
 *
 * Three threads.  The clock samples as an interrupt handler would
 * (rnd_add_data_cold with intr_p): it must not wait, so it tries the
 * lock and drops the sample if it is taken; the sample and its count
 * for the source go in under one hold of the lock.  The extractor takes bytes out
 * (entropy_extract) and asks a source for more through its callback,
 * which enters a sample as a thread does (entropy_enter) and waits
 * for the lock.  It holds the list of sources while it asks, and
 * gives up the lock and the level around the callback.  The third is
 * the thread that boots: it asks the sources too (entropy_bootrequest),
 * waiting for the list if the extractor has it (rnd_lock_sources,
 * rnd_unlock_sources), and then clears `cold'.
 *
 * Each function reads `cold' once; the read is a step of its own, so
 * the clearing can fall anywhere after it.
 *
 * Checked:
 * - one thread at a time is in the pool (Exclusion);
 * - nobody releases the lock without holding it, and nothing that the
 *   code asserts fails (NoAssert);
 * - a sample is either dropped whole or entered and credited to its
 *   source: the two counts agree whenever nobody is in the pool
 *   (Accounted);
 * - the lock is not asked for at the raised level (LowLevel);
 * - everyone finishes (Finishes): the thread that boots is woken when
 *   the list of sources is given up, cold or not.
 *
 * Labels.  Clock: K1 the read of cold, K2 the try, K3/K4 in the pool,
 * K5 release.  Extractor: X1 the read, X2 the lock, X3/X4 in the pool,
 * XS the list of sources, X5 the lock given up for the callback, C1
 * to C4 the callback's sample, X6 the lock taken again and the list
 * given up, X7/X8 the pool again and release.  Boot: B1 the lock, B2
 * the wait for the list, B3 to B6 its callback, B7 the list given up,
 * I1 cold cleared.
 *
 * EntropyCold.cfg is the code.  Kept outside the tree, to fail: the
 * code as it was, with no lock while cold, a second test of `cold'
 * to decide what to release and an assertion that it is still cold
 * (Variant = "old"), and the same without the assertion (Variant =
 * "oldnoassert"); the lock held across the callback (Variant =
 * "heldcallback"); the source credited in a second critical section
 * of its own that the clock only tries for (Variant = "latecredit");
 * the list of sources given up without a wake-up while cold (Variant
 * = "coldsignal"); the level kept raised around the callback (Variant
 * = "highcallback").
 *
 * Not modelled: hardware interrupt handlers, which do not exist in a
 * rump kernel and on hardware meet only the thread they interrupted,
 * at a raised level; the time before the lock exists, when one
 * thread runs; the per-CPU pools of the warm path, which stand as
 * one step here.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Samples, Variant

None == "none"
Old == Variant \in {"old", "oldnoassert"}

(* --fair algorithm EntropyCold
variables
    cold = TRUE,
    lock = None,                    \* who holds E->lock
    level = [p \in {"clock", "extractor", "boot"} |-> 0],
    sourcelock = None,              \* who holds the list of sources
    waiting = {},                   \* asleep on sourcelock_cv
    inpool = {},                    \* who is at the global pool
    entered = 0,                    \* samples in the global pool
    credited = 0,                   \* samples credited to their source
    warm = 0,                       \* samples to the per-CPU pools
    dropped = 0,
    high = FALSE,                   \* the lock asked for at a raised level
    bad = FALSE;

define
    Total == entered + warm + dropped
end define;

\* mutex_enter(&E->lock)
macro take() begin
    await lock = None;
    lock := self;
    if level[self] # 0 then
        high := TRUE;
    end if;
end macro;

\* mutex_exit(&E->lock)
macro unlock() begin
    if lock # self then
        bad := TRUE;                \* released without holding it
    else
        lock := None;
    end if;
end macro;

\* rnd_unlock_sources
macro unlocksources() begin
    sourcelock := None;
    if Variant # "coldsignal" \/ ~cold then
        waiting := {};              \* cv_signal
    end if;
end macro;

process clock \in {"clock"}
variables k = 0, kc = FALSE, got = FALSE;
begin
K1: while k < Samples do
        k := k + 1;
        kc := cold;                             \* the one read
K2:     if kc then
            if Old then
                if ~cold /\ Variant = "old" then
                    bad := TRUE;                \* KASSERT(cold)
                end if;
                got := FALSE;
            elsif lock = None then
                lock := self;                   \* mutex_tryenter
                got := TRUE;
            else
                dropped := dropped + 1;
                goto K1;
            end if;
K3:         inpool := inpool \cup {self};
            level[self] := 1;
K4:         entered := entered + 1;
            inpool := inpool \ {self};
            level[self] := 0;
            if Variant # "latecredit" then
                credited := credited + 1;
            end if;
K5:         if got then
                unlock();
            end if;
            if Variant = "latecredit" then
K6:             if lock = None then
                    credited := credited + 1;
                end if;
            end if;
        else
            warm := warm + 1;
        end if;
    end while;
end process;

process extractor \in {"extractor"}
variables xc = FALSE, cc = FALSE, took = FALSE, asked = FALSE;
begin
X1: xc := cold;                                 \* the one read
X2: if Old /\ xc then
        took := FALSE;                          \* splhigh() alone
    else
        take();
        took := TRUE;
    end if;
    level[self] := IF xc THEN 1 ELSE 0;
X3: inpool := inpool \cup {self};
X4: inpool := inpool \ {self};
    \* entropy_request: not waiting for the list of sources
XS: if sourcelock = None then
        sourcelock := self;
        asked := TRUE;
    else
        goto X7;
    end if;
    \* the lock, and the level, are not held around the callback
X5: if Old then
        if ~cold then
            unlock();                           \* tests cold again
        end if;
    elsif Variant = "highcallback" then
        unlock();
    elsif Variant # "heldcallback" then
        level[self] := 0;
        unlock();
    end if;
    \* the callback: rnd_add_data, entropy_enter
C1: cc := cold;
C2: if cc then
        if ~Old then
            take();
        end if;
C3:     inpool := inpool \cup {self};
C4:     entered := entered + 1;
        credited := credited + 1;
        inpool := inpool \ {self};
        if ~Old then
            unlock();
        end if;
    else
        warm := warm + 1;
    end if;
X6: if Old then
        if ~cold then
            take();
        end if;
    elsif Variant # "heldcallback" then
        take();
        level[self] := IF xc THEN 1 ELSE 0;
    end if;
    unlocksources();
X7: inpool := inpool \cup {self};
X8: inpool := inpool \ {self};
    level[self] := 0;
    if Old then
        if ~cold then
            unlock();                           \* tests cold again
        end if;
    elsif took then
        unlock();
    end if;
end process;

process boot \in {"boot"}
begin
    \* entropy_bootrequest: the lock, the list of sources, a callback
B1: if Old then
        if sourcelock # None then
            bad := TRUE;                        \* KASSERT(!cold)
            goto I1;
        else
            sourcelock := self;
        end if;
    else
        take();
    end if;
B2: if ~Old then
        if sourcelock # None then
            \* cv_wait(&E->sourcelock_cv, &E->lock)
            lock := None;
            waiting := waiting \cup {self};
BW:         await self \notin waiting;
            take();
            goto B2;
        else
            sourcelock := self;
            unlock();
        end if;
    end if;
B3: if ~Old then
        take();
    end if;
B4: inpool := inpool \cup {self};
    level[self] := 1;
B5: entered := entered + 1;
    credited := credited + 1;
    inpool := inpool \ {self};
    level[self] := 0;
    if ~Old then
        unlock();
    end if;
B6: if ~Old then
        take();
    end if;
B7: unlocksources();
    if ~Old then
        unlock();
    end if;
I1: cold := FALSE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "2c5ca269" /\ chksum(tla) = "9f762646")
VARIABLES cold, lock, level, sourcelock, waiting, inpool, entered, credited, 
          warm, dropped, high, bad, pc

(* define statement *)
Total == entered + warm + dropped

VARIABLES k, kc, got, xc, cc, took, asked

vars == << cold, lock, level, sourcelock, waiting, inpool, entered, credited, 
           warm, dropped, high, bad, pc, k, kc, got, xc, cc, took, asked >>

ProcSet == ({"clock"}) \cup ({"extractor"}) \cup ({"boot"})

Init == (* Global variables *)
        /\ cold = TRUE
        /\ lock = None
        /\ level = [p \in {"clock", "extractor", "boot"} |-> 0]
        /\ sourcelock = None
        /\ waiting = {}
        /\ inpool = {}
        /\ entered = 0
        /\ credited = 0
        /\ warm = 0
        /\ dropped = 0
        /\ high = FALSE
        /\ bad = FALSE
        (* Process clock *)
        /\ k = [self \in {"clock"} |-> 0]
        /\ kc = [self \in {"clock"} |-> FALSE]
        /\ got = [self \in {"clock"} |-> FALSE]
        (* Process extractor *)
        /\ xc = [self \in {"extractor"} |-> FALSE]
        /\ cc = [self \in {"extractor"} |-> FALSE]
        /\ took = [self \in {"extractor"} |-> FALSE]
        /\ asked = [self \in {"extractor"} |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self \in {"clock"} -> "K1"
                                        [] self \in {"extractor"} -> "X1"
                                        [] self \in {"boot"} -> "B1"]

K1(self) == /\ pc[self] = "K1"
            /\ IF k[self] < Samples
                  THEN /\ k' = [k EXCEPT ![self] = k[self] + 1]
                       /\ kc' = [kc EXCEPT ![self] = cold]
                       /\ pc' = [pc EXCEPT ![self] = "K2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << k, kc >>
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, inpool, 
                            entered, credited, warm, dropped, high, bad, got, 
                            xc, cc, took, asked >>

K2(self) == /\ pc[self] = "K2"
            /\ IF kc[self]
                  THEN /\ IF Old
                             THEN /\ IF ~cold /\ Variant = "old"
                                        THEN /\ bad' = TRUE
                                        ELSE /\ TRUE
                                             /\ bad' = bad
                                  /\ got' = [got EXCEPT ![self] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = "K3"]
                                  /\ UNCHANGED << lock, dropped >>
                             ELSE /\ IF lock = None
                                        THEN /\ lock' = self
                                             /\ got' = [got EXCEPT ![self] = TRUE]
                                             /\ pc' = [pc EXCEPT ![self] = "K3"]
                                             /\ UNCHANGED dropped
                                        ELSE /\ dropped' = dropped + 1
                                             /\ pc' = [pc EXCEPT ![self] = "K1"]
                                             /\ UNCHANGED << lock, got >>
                                  /\ bad' = bad
                       /\ warm' = warm
                  ELSE /\ warm' = warm + 1
                       /\ pc' = [pc EXCEPT ![self] = "K1"]
                       /\ UNCHANGED << lock, dropped, bad, got >>
            /\ UNCHANGED << cold, level, sourcelock, waiting, inpool, entered, 
                            credited, high, k, kc, xc, cc, took, asked >>

K3(self) == /\ pc[self] = "K3"
            /\ inpool' = (inpool \cup {self})
            /\ level' = [level EXCEPT ![self] = 1]
            /\ pc' = [pc EXCEPT ![self] = "K4"]
            /\ UNCHANGED << cold, lock, sourcelock, waiting, entered, credited, 
                            warm, dropped, high, bad, k, kc, got, xc, cc, took, 
                            asked >>

K4(self) == /\ pc[self] = "K4"
            /\ entered' = entered + 1
            /\ inpool' = inpool \ {self}
            /\ level' = [level EXCEPT ![self] = 0]
            /\ IF Variant # "latecredit"
                  THEN /\ credited' = credited + 1
                  ELSE /\ TRUE
                       /\ UNCHANGED credited
            /\ pc' = [pc EXCEPT ![self] = "K5"]
            /\ UNCHANGED << cold, lock, sourcelock, waiting, warm, dropped, 
                            high, bad, k, kc, got, xc, cc, took, asked >>

K5(self) == /\ pc[self] = "K5"
            /\ IF got[self]
                  THEN /\ IF lock # self
                             THEN /\ bad' = TRUE
                                  /\ lock' = lock
                             ELSE /\ lock' = None
                                  /\ bad' = bad
                  ELSE /\ TRUE
                       /\ UNCHANGED << lock, bad >>
            /\ IF Variant = "latecredit"
                  THEN /\ pc' = [pc EXCEPT ![self] = "K6"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "K1"]
            /\ UNCHANGED << cold, level, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, high, k, kc, got, xc, cc, 
                            took, asked >>

K6(self) == /\ pc[self] = "K6"
            /\ IF lock = None
                  THEN /\ credited' = credited + 1
                  ELSE /\ TRUE
                       /\ UNCHANGED credited
            /\ pc' = [pc EXCEPT ![self] = "K1"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, inpool, 
                            entered, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took, asked >>

clock(self) == K1(self) \/ K2(self) \/ K3(self) \/ K4(self) \/ K5(self)
                  \/ K6(self)

X1(self) == /\ pc[self] = "X1"
            /\ xc' = [xc EXCEPT ![self] = cold]
            /\ pc' = [pc EXCEPT ![self] = "X2"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, inpool, 
                            entered, credited, warm, dropped, high, bad, k, kc, 
                            got, cc, took, asked >>

X2(self) == /\ pc[self] = "X2"
            /\ IF Old /\ xc[self]
                  THEN /\ took' = [took EXCEPT ![self] = FALSE]
                       /\ UNCHANGED << lock, high >>
                  ELSE /\ lock = None
                       /\ lock' = self
                       /\ IF level[self] # 0
                             THEN /\ high' = TRUE
                             ELSE /\ TRUE
                                  /\ high' = high
                       /\ took' = [took EXCEPT ![self] = TRUE]
            /\ level' = [level EXCEPT ![self] = IF xc[self] THEN 1 ELSE 0]
            /\ pc' = [pc EXCEPT ![self] = "X3"]
            /\ UNCHANGED << cold, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, bad, k, kc, got, xc, cc, 
                            asked >>

X3(self) == /\ pc[self] = "X3"
            /\ inpool' = (inpool \cup {self})
            /\ pc' = [pc EXCEPT ![self] = "X4"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, entered, 
                            credited, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took, asked >>

X4(self) == /\ pc[self] = "X4"
            /\ inpool' = inpool \ {self}
            /\ pc' = [pc EXCEPT ![self] = "XS"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, entered, 
                            credited, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took, asked >>

XS(self) == /\ pc[self] = "XS"
            /\ IF sourcelock = None
                  THEN /\ sourcelock' = self
                       /\ asked' = [asked EXCEPT ![self] = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "X5"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "X7"]
                       /\ UNCHANGED << sourcelock, asked >>
            /\ UNCHANGED << cold, lock, level, waiting, inpool, entered, 
                            credited, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took >>

X5(self) == /\ pc[self] = "X5"
            /\ IF Old
                  THEN /\ IF ~cold
                             THEN /\ IF lock # self
                                        THEN /\ bad' = TRUE
                                             /\ lock' = lock
                                        ELSE /\ lock' = None
                                             /\ bad' = bad
                             ELSE /\ TRUE
                                  /\ UNCHANGED << lock, bad >>
                       /\ level' = level
                  ELSE /\ IF Variant = "highcallback"
                             THEN /\ IF lock # self
                                        THEN /\ bad' = TRUE
                                             /\ lock' = lock
                                        ELSE /\ lock' = None
                                             /\ bad' = bad
                                  /\ level' = level
                             ELSE /\ IF Variant # "heldcallback"
                                        THEN /\ level' = [level EXCEPT ![self] = 0]
                                             /\ IF lock # self
                                                   THEN /\ bad' = TRUE
                                                        /\ lock' = lock
                                                   ELSE /\ lock' = None
                                                        /\ bad' = bad
                                        ELSE /\ TRUE
                                             /\ UNCHANGED << lock, level, bad >>
            /\ pc' = [pc EXCEPT ![self] = "C1"]
            /\ UNCHANGED << cold, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, high, k, kc, got, xc, cc, 
                            took, asked >>

C1(self) == /\ pc[self] = "C1"
            /\ cc' = [cc EXCEPT ![self] = cold]
            /\ pc' = [pc EXCEPT ![self] = "C2"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, inpool, 
                            entered, credited, warm, dropped, high, bad, k, kc, 
                            got, xc, took, asked >>

C2(self) == /\ pc[self] = "C2"
            /\ IF cc[self]
                  THEN /\ IF ~Old
                             THEN /\ lock = None
                                  /\ lock' = self
                                  /\ IF level[self] # 0
                                        THEN /\ high' = TRUE
                                        ELSE /\ TRUE
                                             /\ high' = high
                             ELSE /\ TRUE
                                  /\ UNCHANGED << lock, high >>
                       /\ pc' = [pc EXCEPT ![self] = "C3"]
                       /\ warm' = warm
                  ELSE /\ warm' = warm + 1
                       /\ pc' = [pc EXCEPT ![self] = "X6"]
                       /\ UNCHANGED << lock, high >>
            /\ UNCHANGED << cold, level, sourcelock, waiting, inpool, entered, 
                            credited, dropped, bad, k, kc, got, xc, cc, took, 
                            asked >>

C3(self) == /\ pc[self] = "C3"
            /\ inpool' = (inpool \cup {self})
            /\ pc' = [pc EXCEPT ![self] = "C4"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, entered, 
                            credited, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took, asked >>

C4(self) == /\ pc[self] = "C4"
            /\ entered' = entered + 1
            /\ credited' = credited + 1
            /\ inpool' = inpool \ {self}
            /\ IF ~Old
                  THEN /\ IF lock # self
                             THEN /\ bad' = TRUE
                                  /\ lock' = lock
                             ELSE /\ lock' = None
                                  /\ bad' = bad
                  ELSE /\ TRUE
                       /\ UNCHANGED << lock, bad >>
            /\ pc' = [pc EXCEPT ![self] = "X6"]
            /\ UNCHANGED << cold, level, sourcelock, waiting, warm, dropped, 
                            high, k, kc, got, xc, cc, took, asked >>

X6(self) == /\ pc[self] = "X6"
            /\ IF Old
                  THEN /\ IF ~cold
                             THEN /\ lock = None
                                  /\ lock' = self
                                  /\ IF level[self] # 0
                                        THEN /\ high' = TRUE
                                        ELSE /\ TRUE
                                             /\ high' = high
                             ELSE /\ TRUE
                                  /\ UNCHANGED << lock, high >>
                       /\ level' = level
                  ELSE /\ IF Variant # "heldcallback"
                             THEN /\ lock = None
                                  /\ lock' = self
                                  /\ IF level[self] # 0
                                        THEN /\ high' = TRUE
                                        ELSE /\ TRUE
                                             /\ high' = high
                                  /\ level' = [level EXCEPT ![self] = IF xc[self] THEN 1 ELSE 0]
                             ELSE /\ TRUE
                                  /\ UNCHANGED << lock, level, high >>
            /\ sourcelock' = None
            /\ IF Variant # "coldsignal" \/ ~cold
                  THEN /\ waiting' = {}
                  ELSE /\ TRUE
                       /\ UNCHANGED waiting
            /\ pc' = [pc EXCEPT ![self] = "X7"]
            /\ UNCHANGED << cold, inpool, entered, credited, warm, dropped, 
                            bad, k, kc, got, xc, cc, took, asked >>

X7(self) == /\ pc[self] = "X7"
            /\ inpool' = (inpool \cup {self})
            /\ pc' = [pc EXCEPT ![self] = "X8"]
            /\ UNCHANGED << cold, lock, level, sourcelock, waiting, entered, 
                            credited, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took, asked >>

X8(self) == /\ pc[self] = "X8"
            /\ inpool' = inpool \ {self}
            /\ level' = [level EXCEPT ![self] = 0]
            /\ IF Old
                  THEN /\ IF ~cold
                             THEN /\ IF lock # self
                                        THEN /\ bad' = TRUE
                                             /\ lock' = lock
                                        ELSE /\ lock' = None
                                             /\ bad' = bad
                             ELSE /\ TRUE
                                  /\ UNCHANGED << lock, bad >>
                  ELSE /\ IF took[self]
                             THEN /\ IF lock # self
                                        THEN /\ bad' = TRUE
                                             /\ lock' = lock
                                        ELSE /\ lock' = None
                                             /\ bad' = bad
                             ELSE /\ TRUE
                                  /\ UNCHANGED << lock, bad >>
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << cold, sourcelock, waiting, entered, credited, warm, 
                            dropped, high, k, kc, got, xc, cc, took, asked >>

extractor(self) == X1(self) \/ X2(self) \/ X3(self) \/ X4(self) \/ XS(self)
                      \/ X5(self) \/ C1(self) \/ C2(self) \/ C3(self)
                      \/ C4(self) \/ X6(self) \/ X7(self) \/ X8(self)

B1(self) == /\ pc[self] = "B1"
            /\ IF Old
                  THEN /\ IF sourcelock # None
                             THEN /\ bad' = TRUE
                                  /\ pc' = [pc EXCEPT ![self] = "I1"]
                                  /\ UNCHANGED sourcelock
                             ELSE /\ sourcelock' = self
                                  /\ pc' = [pc EXCEPT ![self] = "B2"]
                                  /\ bad' = bad
                       /\ UNCHANGED << lock, high >>
                  ELSE /\ lock = None
                       /\ lock' = self
                       /\ IF level[self] # 0
                             THEN /\ high' = TRUE
                             ELSE /\ TRUE
                                  /\ high' = high
                       /\ pc' = [pc EXCEPT ![self] = "B2"]
                       /\ UNCHANGED << sourcelock, bad >>
            /\ UNCHANGED << cold, level, waiting, inpool, entered, credited, 
                            warm, dropped, k, kc, got, xc, cc, took, asked >>

B2(self) == /\ pc[self] = "B2"
            /\ IF ~Old
                  THEN /\ IF sourcelock # None
                             THEN /\ lock' = None
                                  /\ waiting' = (waiting \cup {self})
                                  /\ pc' = [pc EXCEPT ![self] = "BW"]
                                  /\ UNCHANGED << sourcelock, bad >>
                             ELSE /\ sourcelock' = self
                                  /\ IF lock # self
                                        THEN /\ bad' = TRUE
                                             /\ lock' = lock
                                        ELSE /\ lock' = None
                                             /\ bad' = bad
                                  /\ pc' = [pc EXCEPT ![self] = "B3"]
                                  /\ UNCHANGED waiting
                  ELSE /\ pc' = [pc EXCEPT ![self] = "B3"]
                       /\ UNCHANGED << lock, sourcelock, waiting, bad >>
            /\ UNCHANGED << cold, level, inpool, entered, credited, warm, 
                            dropped, high, k, kc, got, xc, cc, took, asked >>

BW(self) == /\ pc[self] = "BW"
            /\ self \notin waiting
            /\ lock = None
            /\ lock' = self
            /\ IF level[self] # 0
                  THEN /\ high' = TRUE
                  ELSE /\ TRUE
                       /\ high' = high
            /\ pc' = [pc EXCEPT ![self] = "B2"]
            /\ UNCHANGED << cold, level, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, bad, k, kc, got, xc, cc, 
                            took, asked >>

B3(self) == /\ pc[self] = "B3"
            /\ IF ~Old
                  THEN /\ lock = None
                       /\ lock' = self
                       /\ IF level[self] # 0
                             THEN /\ high' = TRUE
                             ELSE /\ TRUE
                                  /\ high' = high
                  ELSE /\ TRUE
                       /\ UNCHANGED << lock, high >>
            /\ pc' = [pc EXCEPT ![self] = "B4"]
            /\ UNCHANGED << cold, level, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, bad, k, kc, got, xc, cc, 
                            took, asked >>

B4(self) == /\ pc[self] = "B4"
            /\ inpool' = (inpool \cup {self})
            /\ level' = [level EXCEPT ![self] = 1]
            /\ pc' = [pc EXCEPT ![self] = "B5"]
            /\ UNCHANGED << cold, lock, sourcelock, waiting, entered, credited, 
                            warm, dropped, high, bad, k, kc, got, xc, cc, took, 
                            asked >>

B5(self) == /\ pc[self] = "B5"
            /\ entered' = entered + 1
            /\ credited' = credited + 1
            /\ inpool' = inpool \ {self}
            /\ level' = [level EXCEPT ![self] = 0]
            /\ IF ~Old
                  THEN /\ IF lock # self
                             THEN /\ bad' = TRUE
                                  /\ lock' = lock
                             ELSE /\ lock' = None
                                  /\ bad' = bad
                  ELSE /\ TRUE
                       /\ UNCHANGED << lock, bad >>
            /\ pc' = [pc EXCEPT ![self] = "B6"]
            /\ UNCHANGED << cold, sourcelock, waiting, warm, dropped, high, k, 
                            kc, got, xc, cc, took, asked >>

B6(self) == /\ pc[self] = "B6"
            /\ IF ~Old
                  THEN /\ lock = None
                       /\ lock' = self
                       /\ IF level[self] # 0
                             THEN /\ high' = TRUE
                             ELSE /\ TRUE
                                  /\ high' = high
                  ELSE /\ TRUE
                       /\ UNCHANGED << lock, high >>
            /\ pc' = [pc EXCEPT ![self] = "B7"]
            /\ UNCHANGED << cold, level, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, bad, k, kc, got, xc, cc, 
                            took, asked >>

B7(self) == /\ pc[self] = "B7"
            /\ sourcelock' = None
            /\ IF Variant # "coldsignal" \/ ~cold
                  THEN /\ waiting' = {}
                  ELSE /\ TRUE
                       /\ UNCHANGED waiting
            /\ IF ~Old
                  THEN /\ IF lock # self
                             THEN /\ bad' = TRUE
                                  /\ lock' = lock
                             ELSE /\ lock' = None
                                  /\ bad' = bad
                  ELSE /\ TRUE
                       /\ UNCHANGED << lock, bad >>
            /\ pc' = [pc EXCEPT ![self] = "I1"]
            /\ UNCHANGED << cold, level, inpool, entered, credited, warm, 
                            dropped, high, k, kc, got, xc, cc, took, asked >>

I1(self) == /\ pc[self] = "I1"
            /\ cold' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, level, sourcelock, waiting, inpool, entered, 
                            credited, warm, dropped, high, bad, k, kc, got, xc, 
                            cc, took, asked >>

boot(self) == B1(self) \/ B2(self) \/ BW(self) \/ B3(self) \/ B4(self)
                 \/ B5(self) \/ B6(self) \/ B7(self) \/ I1(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in {"clock"}: clock(self))
           \/ (\E self \in {"extractor"}: extractor(self))
           \/ (\E self \in {"boot"}: boot(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 

NoAssert == ~bad

Exclusion == Cardinality(inpool) <= 1

Accounted == (inpool = {} /\ pc["clock"] \notin {"K5", "K6"}) =>
                 entered = credited

LowLevel == ~high

Finishes == <>(\A p \in {"clock", "extractor", "boot"} : pc[p] = "Done")

AllCounted == [](pc["clock"] = "Done" /\ pc["extractor"] = "Done"
                     /\ pc["boot"] = "Done" =>
                   Total = Samples + 1 + (IF asked["extractor"] THEN 1 ELSE 0)
                       /\ entered = credited)

=============================================================================
