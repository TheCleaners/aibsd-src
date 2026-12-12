---------------------------- MODULE LwpContinue ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * An LWP created suspended, and the continue that starts it
 * (sys/kern/kern_lwp.c: lwp_start, lwp_userret, lwp_continue).
 *
 * lwp_start() does not leave the new LWP suspended: it sets
 * LW_WSUSPEND and makes the LWP runnable, and the LWP suspends itself
 * in lwp_userret() on its way to user space.  lwp_userret() reads
 * l_flag without locks; lwp_continue(), with p_lock and the LWP lock
 * held, clears LW_WSUSPEND and makes the LWP runnable if it is
 * LSSUSPENDED.  pthread_create() with explicit scheduling calls
 * _lwp_continue() right after _lwp_create(), so the two meet.
 *
 * The locks are one lock here (both are taken by both sides).
 *
 * Steps (labels) and the code, in lwp_userret():
 *   "read"   f = atomic_load_relaxed(&l->l_flag) & LW_USERRET
 *   "test"   if ((f & LW_WSUSPEND) != 0)
 *   "lock"   mutex_enter(p->p_lock); lwp_lock(l)
 *   "check"  if ((l->l_flag & LW_WSUSPEND) == 0) ... continue  (the fix)
 *            l->l_stat = LSSUSPENDED; ... mi_switch(l)
 *   "asleep" switched away until setrunnable()
 *   "user"   no more work: return to user space
 * and lwp_continue() is one step under the lock ("cont").
 *
 * Checked:
 * - NotLost: once the continue is done, the LWP is not suspended (and
 *   so reaches user space).
 *
 * Variants (Variant):
 *   "code"      the code;
 *   "norecheck" the suspend acts on the unlocked read alone, as before
 *               the fix (NotLost fails).
 *)
EXTENDS TLC

CONSTANT Variant

VARIABLES wsuspend, stat, f, cpc, ppc, lock

vars == <<wsuspend, stat, f, cpc, ppc, lock>>

Init ==
    /\ wsuspend = TRUE          \* lwp_start: LW_WSUSPEND, then setrunnable
    /\ stat = "run"
    /\ f = FALSE
    /\ cpc = "read"
    /\ ppc = "cont"
    /\ lock = "none"

Read ==
    /\ cpc = "read"
    /\ f' = wsuspend
    /\ cpc' = "test"
    /\ UNCHANGED <<wsuspend, stat, ppc, lock>>

Test ==
    /\ cpc = "test"
    /\ cpc' = IF f THEN "lock" ELSE "user"
    /\ UNCHANGED <<wsuspend, stat, f, ppc, lock>>

Lock ==
    /\ cpc = "lock" /\ lock = "none"
    /\ lock' = "child"
    /\ cpc' = "check"
    /\ UNCHANGED <<wsuspend, stat, f, ppc>>

Check ==
    /\ cpc = "check"
    /\ lock' = "none"
    /\ IF Variant = "code" /\ ~wsuspend
       THEN /\ cpc' = "read"            \* continued meanwhile: go on
            /\ UNCHANGED stat
       ELSE /\ stat' = "susp"
            /\ cpc' = "asleep"
    /\ UNCHANGED <<wsuspend, f, ppc>>

Wake ==
    /\ cpc = "asleep" /\ stat = "run"
    /\ cpc' = "read"
    /\ UNCHANGED <<wsuspend, stat, f, ppc, lock>>

Continue ==
    /\ ppc = "cont" /\ lock = "none"
    /\ wsuspend' = FALSE
    /\ stat' = "run"                    \* setrunnable if LSSUSPENDED
    /\ ppc' = "done"
    /\ UNCHANGED <<f, cpc, lock>>

Next == Read \/ Test \/ Lock \/ Check \/ Wake \/ Continue

Spec == Init /\ [][Next]_vars

NotLost == (ppc = "done" /\ cpc = "asleep") => stat = "run"
=============================================================================
