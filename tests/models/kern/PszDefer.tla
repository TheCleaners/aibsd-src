------------------------------ MODULE PszDefer ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Deferred work after a grace period (pserialize_defer,
 * pserialize_defer_barrier and the reclaimer thread psz_defer_thread
 * in sys/kern/subr_pserialize.c): writers unlink objects and queue
 * them on their CPU; the reclaimer takes every CPU's queue at once,
 * waits for one grace period (xc_barrier(XC_HIGHPRI): a high-priority
 * cross-call runs on a CPU only outside read sections) and then frees
 * the whole batch.
 *
 * Checked, for readers entering and leaving read sections on every
 * CPU and writers unlinking objects at any time:
 * - no reader holds a freed object (Safe);
 * - an object is not both reachable and freed, and is in one batch at
 *   most (TypeOK);
 * - every unlinked object is freed in the end (Done).
 *
 * The cross-call softint pending on a CPU runs when the read section
 * there ends (pserialize_read_exit lowers the IPL), so a reader that
 * enters again at once does not hold the grace period up (Exit).
 *
 * PszDefer.cfg is the code.  Kept outside the tree, to fail: the
 * batch freed without a grace period (Mode = "nowait"), objects queued
 * during a grace period joining the batch in flight (Mode = "join"),
 * and a CPU's quiescent point from before the grace period counted for
 * it (Mode = "stale").
 *
 * The kick that wakes the reclaimer, the take CPU by CPU and
 * pserialize_defer_barrier are in PszDeferKick.tla.
 *)
EXTENDS FiniteSets, TLC

CONSTANTS CPUS, OBJS, Mode

VARIABLES linked,   \* objects reachable by readers
          insec,    \* insec[c]: CPU c is inside a read section
          held,     \* held[c]: objects CPU c's reader holds
          pending,  \* pending[c]: deferred on CPU c, not yet collected
          batch,    \* the batch waiting for the grace period
          waiting,  \* CPUs that have not yet passed a quiescent point
          gp,       \* grace period running
          freed

vars == <<linked, insec, held, pending, batch, waiting, gp, freed>>

Init == /\ linked = OBJS
        /\ insec = [c \in CPUS |-> FALSE]
        /\ held = [c \in CPUS |-> {}]
        /\ pending = [c \in CPUS |-> {}]
        /\ batch = {}
        /\ waiting = {}
        /\ gp = FALSE
        /\ freed = {}

Enter(c) == /\ ~insec[c]
            /\ insec' = [insec EXCEPT ![c] = TRUE]
            /\ UNCHANGED <<linked, held, pending, batch, waiting, gp, freed>>

\* A reader finds an object only while it is linked.
Read(c, o) == /\ insec[c] /\ o \in linked
              /\ held' = [held EXCEPT ![c] = @ \cup {o}]
              /\ UNCHANGED <<linked, insec, pending, batch, waiting, gp, freed>>

\* pserialize_read_exit() lowers the IPL with splx(): a cross-call
\* softint pending on c runs right there, before c can enter again.
Exit(c) == /\ insec[c]
           /\ insec' = [insec EXCEPT ![c] = FALSE]
           /\ held' = [held EXCEPT ![c] = {}]
           /\ waiting' = IF gp THEN waiting \ {c} ELSE waiting
           /\ UNCHANGED <<linked, pending, batch, gp, freed>>

\* A writer on CPU c unlinks o and defers its free (in or out of a
\* read section of its own).
Defer(c, o) == /\ o \in linked
               /\ linked' = linked \ {o}
               /\ IF Mode = "join" /\ gp
                  THEN /\ batch' = batch \cup {o}
                       /\ UNCHANGED pending
                  ELSE /\ pending' = [pending EXCEPT ![c] = @ \cup {o}]
                       /\ UNCHANGED batch
               /\ UNCHANGED <<insec, held, waiting, gp, freed>>

AllPending == UNION {pending[c] : c \in CPUS}

\* The reclaimer takes every queue and starts a grace period.
Collect == /\ ~gp /\ AllPending # {}
           /\ batch' = AllPending
           /\ pending' = [c \in CPUS |-> {}]
           /\ gp' = TRUE
           /\ waiting' = IF Mode = "stale" THEN waiting ELSE CPUS
           /\ UNCHANGED <<linked, insec, held, freed>>

\* The cross-call runs on c once c is outside every read section.
Quiesce(c) == /\ c \in waiting /\ ~insec[c]
              /\ waiting' = waiting \ {c}
              /\ UNCHANGED <<linked, insec, held, pending, batch, gp, freed>>

Reclaim == /\ gp
           /\ Mode = "nowait" \/ waiting = {}
           /\ freed' = freed \cup batch
           /\ batch' = {}
           /\ gp' = FALSE
           /\ waiting' = IF Mode = "stale" THEN CPUS ELSE waiting
           /\ UNCHANGED <<linked, insec, held, pending>>

\* In "stale", quiescence is gathered between grace periods too.
QuiesceIdle(c) == /\ Mode = "stale" /\ ~gp
                  /\ c \in waiting /\ ~insec[c]
                  /\ waiting' = waiting \ {c}
                  /\ UNCHANGED <<linked, insec, held, pending, batch, gp, freed>>

Next == \/ \E c \in CPUS : Enter(c) \/ Exit(c) \/ Quiesce(c) \/ QuiesceIdle(c)
        \/ \E c \in CPUS, o \in OBJS : Read(c, o) \/ Defer(c, o)
        \/ Collect \/ Reclaim

Fairness == /\ \A c \in CPUS : WF_vars(Exit(c)) /\ WF_vars(Quiesce(c))
            /\ WF_vars(Collect) /\ WF_vars(Reclaim)

Spec == Init /\ [][Next]_vars /\ Fairness

Safe == \A c \in CPUS : held[c] \cap freed = {}

TypeOK == /\ freed \cap linked = {}
          /\ batch \cap AllPending = {}

Done == \A o \in OBJS : (o \notin linked) ~> (o \in freed)
=============================================================================
