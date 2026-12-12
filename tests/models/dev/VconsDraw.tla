----------------------------- MODULE VconsDraw -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Drawing a virtual console from a soft interrupt when its text
 * changes, rather than every 33 ms (VCONS_DRAW_INTR: vcons_dirty,
 * vcons_draw_arm, vcons_softintr, vcons_intr, vcons_halt,
 * vcons_resize and vcons_load_font in
 * sys/dev/wscons/wsdisplay_vcons.c).
 *
 * Whoever changes the text counts it in the screen's dirty count and
 * then makes sure a drawing is on its way.  One token says whether
 * one is: a writer that finds it idle takes it (compare-and-swap)
 * and schedules the soft interrupt; one that finds it taken leaves
 * the change to the drawing on its way.  While the token is taken
 * exactly one step is in flight: the soft interrupt, pending or
 * running on some CPU, or the callout that it set to come back (the
 * screen was busy, the drawing lock was held, or the last drawing was
 * less than a frame ago).  The soft interrupt takes the whole dirty
 * count, draws, gives the token back, and then looks at the count
 * again: a writer that found the token taken while it drew has left
 * a count that nobody else will draw, so it takes the token again
 * for one more frame.
 *
 * A resize or a font load holds the drawing lock while it replaces
 * the buffers the drawing reads; the soft interrupt only tries the
 * lock and comes back a frame later if it is held, so nothing breaks
 * the chain from outside.  Tearing down stops the drawing (use_intr
 * cleared), waits for the token to come back idle and marks it dead,
 * after which no writer schedules anything; then the callout and the
 * soft interrupt go.
 *
 * Checked, for two writers, two CPUs and a few changes each:
 * - one drawing at a time (Exclusion): the token is held from the
 *   drawing until it is given back; the second look at the count
 *   after that draws nothing;
 * - a taken token always has its step in flight (Alive), and a change
 *   that nobody draws is never left with an idle token (NoStrand);
 * - nothing is scheduled once the token is dead (NoKickDead), and
 *   nothing is left in flight when the tear-down is done (Gone);
 * - every change is drawn (AllDrawn), and the tear-down finishes
 *   (TornDown).
 *
 * The memory order: the writer's count before its look at the token,
 * and the soft interrupt's idle token before its second look at the
 * count, each need a full barrier between the store and the load;
 * VconsDrawBarrier.c checks that pair under a store buffer.  Here
 * every step is atomic and in one order.
 *
 * VconsDraw.cfg is the code, with a resize; VconsDraw_teardown.cfg
 * tears down while writers write.  Kept outside the tree, to fail:
 * no second look at the count (Variant = "norecheck") and the writer
 * looking at the token before it counts (Variant = "checkfirst"),
 * which break NoStrand and AllDrawn;
 * every writer takes the token and schedules the soft interrupt,
 * taken or not (Variant = "notoken", which breaks Alive and, checked
 * alone, Exclusion);
 * tear-down without waiting for the token (Variant = "nowait"), which
 * breaks NoKickDead.
 *
 * Not modelled: what is drawn (only how many changes); the screen
 * switch and polling paths, which draw directly; the frame limit,
 * which is a choice to come back later, bounded so that a drawing
 * does happen (Defers).
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS Writers, CPUs, Writes, Defers, Resize, Teardown, Variant

VARIABLES
    dirty,      \* scr_dirty
    written,    \* changes counted
    shown,      \* changes drawn
    token,      \* intr_state: "idle", "armed", "dead"
    sq,         \* soft interrupts scheduled, not yet running
    co,         \* the callout is pending
    spc,        \* per CPU: the soft interrupt's step, or "free"
    wpc, wleft, \* per writer
    use,        \* use_intr
    lock,       \* the drawing lock: "none", "resize", or a CPU
    rpc,        \* resize
    tpc,        \* tear-down
    defers,     \* frame-limit returns used
    bad         \* scheduled with a dead token

vars == <<dirty, written, shown, token, sq, co, spc, wpc, wleft, use, lock,
          rpc, tpc, defers, bad>>

Init ==
    /\ dirty = 0 /\ written = 0 /\ shown = 0
    /\ token = "idle" /\ sq = 0 /\ co = FALSE
    /\ spc = [c \in CPUs |-> "free"]
    /\ wpc = [w \in Writers |-> IF Variant = "checkfirst" THEN "chk" ELSE "inc"]
    /\ wleft = [w \in Writers |-> Writes]
    /\ use = 1 /\ lock = "none"
    /\ rpc = IF Resize THEN "lock" ELSE "done"
    /\ tpc = IF Teardown THEN "use0" ELSE "done"
    /\ defers = 0 /\ bad = FALSE

\* softint_schedule(vdp->intr_softint)
Kick == /\ sq' = sq + 1
        /\ bad' = (bad \/ token = "dead")

\* vcons_dirty: count, membar_sync, then take an idle token and kick.
WInc(w) ==
    /\ wpc[w] = "inc" /\ wleft[w] > 0
    /\ dirty' = dirty + 1 /\ written' = written + 1
    /\ wleft' = [wleft EXCEPT ![w] = @ - 1]
    /\ wpc' = [wpc EXCEPT ![w] = IF Variant = "checkfirst"
                  THEN (IF wleft[w] > 1 THEN "chk" ELSE "done") ELSE "chk"]
    /\ UNCHANGED <<shown, token, sq, co, spc, use, lock, rpc, tpc, defers, bad>>

WChk(w) ==
    /\ wpc[w] = "chk"
    /\ IF Variant = "notoken" /\ use = 1
       THEN token' = "armed" /\ Kick
       ELSE IF use = 1 /\ token = "idle"
       THEN token' = "armed" /\ Kick
       ELSE UNCHANGED <<token, sq, bad>>
    /\ wpc' = [wpc EXCEPT ![w] = IF Variant = "checkfirst" THEN "inc"
                  ELSE IF wleft[w] > 0 THEN "inc" ELSE "done"]
    /\ UNCHANGED <<dirty, written, shown, co, spc, wleft, use, lock, rpc, tpc,
                   defers>>

\* A CPU runs a pending soft interrupt.
SRun(c) ==
    /\ sq > 0 /\ spc[c] = "free"
    /\ sq' = sq - 1 /\ spc' = [spc EXCEPT ![c] = "draw"]
    /\ UNCHANGED <<dirty, written, shown, token, co, wpc, wleft, use, lock, rpc,
                   tpc, defers, bad>>

\* vcons_intr: the callout schedules the soft interrupt.
CFire ==
    /\ co
    /\ co' = FALSE /\ Kick
    /\ UNCHANGED <<dirty, written, shown, token, spc, wpc, wleft, use, lock,
                   rpc, tpc, defers>>

\* vcons_softintr: come back later, or take the count and draw.
SDraw(c) ==
    /\ spc[c] = "draw"
    /\ IF use = 1 /\ dirty > 0 /\ (lock # "none" \/ defers < Defers)
       THEN \* lock held, screen busy, or under a frame ago: back later
            \/ /\ lock # "none"
               /\ co' = TRUE /\ spc' = [spc EXCEPT ![c] = "free"]
               /\ UNCHANGED <<dirty, shown, defers>>
            \/ /\ defers < Defers
               /\ defers' = defers + 1
               /\ co' = TRUE /\ spc' = [spc EXCEPT ![c] = "free"]
               /\ UNCHANGED <<dirty, shown>>
            \/ /\ lock = "none"
               /\ shown' = shown + dirty /\ dirty' = 0
               /\ spc' = [spc EXCEPT ![c] = "disarm"]
               /\ UNCHANGED <<co, defers>>
       ELSE /\ IF use = 1
               THEN shown' = shown + dirty /\ dirty' = 0
               ELSE UNCHANGED <<shown, dirty>>
            /\ spc' = [spc EXCEPT ![c] = "disarm"]
            /\ UNCHANGED <<co, defers>>
    /\ UNCHANGED <<written, token, sq, wpc, wleft, use, lock, rpc, tpc, bad>>

\* Give the token back; membar_sync.
SDisarm(c) ==
    /\ spc[c] = "disarm"
    /\ token' = "idle"
    /\ spc' = [spc EXCEPT ![c] = IF Variant = "norecheck" THEN "free"
                                 ELSE "recheck"]
    /\ UNCHANGED <<dirty, written, shown, sq, co, wpc, wleft, use, lock, rpc,
                   tpc, defers, bad>>

\* A change that came while drawing: take the token for one more frame.
SRecheck(c) ==
    /\ spc[c] = "recheck"
    /\ IF dirty > 0 /\ use = 1 /\ token = "idle"
       THEN token' = "armed" /\ co' = TRUE
       ELSE UNCHANGED <<token, co>>
    /\ spc' = [spc EXCEPT ![c] = "free"]
    /\ UNCHANGED <<dirty, written, shown, sq, wpc, wleft, use, lock, rpc, tpc,
                   defers, bad>>

\* vcons_resize / vcons_load_font: the buffers replaced under the lock,
\* the screen redrawn directly, then a writer's arming (vcons_draw_arm).
RLock ==
    /\ rpc = "lock" /\ lock = "none"
    /\ lock' = "resize" /\ rpc' = "work"
    /\ UNCHANGED <<dirty, written, shown, token, sq, co, spc, wpc, wleft, use,
                   tpc, defers, bad>>

RWork ==
    /\ rpc = "work"
    /\ shown' = shown + dirty /\ dirty' = 0     \* vcons_redraw_screen
    /\ lock' = "none" /\ rpc' = "done"
    /\ UNCHANGED <<written, token, sq, co, spc, wpc, wleft, use, tpc, defers,
                   bad>>

\* vcons_halt
TUse ==
    /\ tpc = "use0"
    /\ use' = 0 /\ tpc' = "cas"
    /\ UNCHANGED <<dirty, written, shown, token, sq, co, spc, wpc, wleft, lock,
                   rpc, defers, bad>>

TCas ==
    /\ tpc = "cas"
    /\ IF Variant = "nowait" THEN TRUE ELSE token = "idle"
    /\ token' = "dead" /\ tpc' = "halt"
    /\ UNCHANGED <<dirty, written, shown, sq, co, spc, wpc, wleft, use, lock,
                   rpc, defers, bad>>

\* callout_halt, then softint_disestablish (waits for the handler)
THalt ==
    /\ tpc = "halt"
    /\ co' = FALSE /\ tpc' = "dis"
    /\ UNCHANGED <<dirty, written, shown, token, sq, spc, wpc, wleft, use, lock,
                   rpc, defers, bad>>

TDis ==
    /\ tpc = "dis"
    /\ sq = 0 /\ \A c \in CPUs : spc[c] = "free"
    /\ tpc' = "done"
    /\ UNCHANGED <<dirty, written, shown, token, sq, co, spc, wpc, wleft, use,
                   lock, rpc, defers, bad>>

Next ==
    \/ \E w \in Writers : WInc(w) \/ WChk(w)
    \/ \E c \in CPUs : SRun(c) \/ SDraw(c) \/ SDisarm(c) \/ SRecheck(c)
    \/ CFire \/ RLock \/ RWork \/ TUse \/ TCas \/ THalt \/ TDis

Fair ==
    /\ \A w \in Writers : WF_vars(WInc(w)) /\ WF_vars(WChk(w))
    /\ \A c \in CPUs : WF_vars(SRun(c)) /\ WF_vars(SDraw(c))
                       /\ WF_vars(SDisarm(c)) /\ WF_vars(SRecheck(c))
    /\ WF_vars(CFire) /\ WF_vars(RLock) /\ WF_vars(RWork)
    /\ WF_vars(TUse) /\ WF_vars(TCas) /\ WF_vars(THalt) /\ WF_vars(TDis)

Spec == Init /\ [][Next]_vars /\ Fair

\* The soft interrupt holds the token while it draws and until it gives
\* it back; its second look at the count comes after and draws nothing.
Holding == {c \in CPUs : spc[c] \in {"draw", "disarm"}}

Exclusion == Cardinality(Holding) <= 1

\* A taken token has its one step in flight.
Alive == token = "armed" =>
    sq + (IF co THEN 1 ELSE 0) + Cardinality(Holding) = 1

\* A change nobody draws: an idle token only while its writer is still
\* on its way to look, or a drawing is about to look again.
NoStrand ==
    (dirty > 0 /\ use = 1 /\ token = "idle") =>
        \/ \E w \in Writers : wpc[w] = "chk"
        \/ \E c \in CPUs : spc[c] = "recheck"

NoKickDead == ~bad

Gone == tpc = "done" => sq = 0 /\ ~co /\ \A c \in CPUs : spc[c] = "free"

AllDrawn == <>(use = 1 => shown = Writes * Cardinality(Writers))

TornDown == <>(tpc = "done")

=============================================================================
