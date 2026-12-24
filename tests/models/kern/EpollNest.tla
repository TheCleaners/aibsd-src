------------------------------ MODULE EpollNest ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * An epoll queue watched by another one (epoll_scan, filt_kqueue,
 * kqueue_poll and epoll_activate in sys/kern/kern_event.c).
 *
 * The inner queue's list says which items to look at, not which are
 * ready, so the outer queue's scan asks the inner queue, which asks its
 * items' objects: under the inner queue's scan lock it takes them off
 * one by one until one is ready, and puts that one back.  Every
 * activation of an inner item activates the outer item too, also when
 * the inner item was on its list already.
 *
 * One object, one item in the inner queue, one in the outer queue; one
 * waiter on each queue.
 *
 * Checked, with no scan or activation under way:
 * - an object that is ready for a level-triggered inner item is seen
 *   from the outer queue: its item is on the list, unless it is
 *   edge-triggered and the event was reported (Seen);
 * - an edge-triggered outer item is on the list again for every event
 *   after the last report (Edge);
 * - the outer queue reports only if the object was ready when it was
 *   asked (Honest).
 *
 * EpollNest.cfg and EpollNest_level.cfg are the code.  Kept outside the
 * tree, to fail: activating the outer item only when the inner one was
 * not on the list (Mode = "onlynew"), and believing the inner queue's
 * list without asking (Mode = "believe").
 *)
EXTENDS Naturals, TLC

CONSTANTS OuterEdge, Mode, NONE

VARIABLES ready, olock,
          inlist, outlist,     \* the item is on its queue's list
          event,               \* an event since the outer queue last asked
          insc, outsc,         \* holder of the scan locks: "in", "out", NONE
          ipc,                 \* asking the inner queue, for "in" or "out"
          opc,                 \* the outer queue's waiter
          ans, honest

vars == <<ready, olock, inlist, outlist, event, insc, outsc, ipc, opc, ans, honest>>

Init == /\ ready = FALSE /\ olock = FALSE
        /\ inlist = TRUE /\ outlist = TRUE /\ event = FALSE
        /\ insc = NONE /\ outsc = NONE
        /\ ipc = "idle" /\ opc = "idle" /\ ans = FALSE /\ honest = TRUE

Produce == /\ ~olock /\ olock' = TRUE /\ ready' = TRUE /\ event' = TRUE
           /\ UNCHANGED <<inlist, outlist, insc, outsc, ipc, opc, ans, honest>>

\* knote() on the inner item, and through the inner queue on the outer one.
Notify == /\ olock /\ olock' = FALSE
          /\ inlist' = TRUE
          /\ outlist' = IF Mode = "onlynew" /\ inlist THEN outlist ELSE TRUE
          /\ UNCHANGED <<ready, event, insc, outsc, ipc, opc, ans, honest>>

Consume == /\ ready /\ ~olock /\ ready' = FALSE /\ event' = FALSE
           /\ UNCHANGED <<olock, inlist, outlist, insc, outsc, ipc, opc, ans, honest>>

\* epoll_wait() on the outer queue: take the item off, ask the inner queue.
OuterTake == /\ opc = "idle" /\ outlist
             /\ outlist' = FALSE /\ outsc' = "out" /\ opc' = "ask"
             /\ UNCHANGED <<ready, olock, inlist, event, insc, ipc, ans, honest>>

\* The inner queue's scan: for its own waiter or for the outer queue.
InnerLock(who) == /\ insc = NONE
                  /\ who = "out" => opc = "ask"
                  /\ insc' = who
                  /\ opc' = IF who = "out" THEN "asked" ELSE opc
                  /\ event' = IF who = "out" /\ ~olock THEN FALSE ELSE event
                  /\ IF ~inlist \/ (who = "out" /\ Mode = "believe")
                     THEN /\ ipc' = "done" /\ ans' = inlist
                          /\ UNCHANGED inlist
                     ELSE /\ inlist' = FALSE /\ ipc' = "poll" /\ ans' = FALSE
                  /\ honest' = (honest /\ ~(who = "out" /\ Mode = "believe" /\ inlist /\ ~ready))
                  /\ UNCHANGED <<ready, olock, outlist, outsc>>

InnerPoll == /\ ipc = "poll" /\ ~olock
             /\ ans' = ready /\ ipc' = "back"
             /\ event' = IF insc = "out" THEN FALSE ELSE event
             /\ UNCHANGED <<ready, olock, inlist, outlist, insc, outsc, opc, honest>>

\* Level-triggered: back on the list, which is not an activation.
InnerBack == /\ ipc = "back"
             /\ inlist' = (inlist \/ ans) /\ ipc' = "done"
             /\ UNCHANGED <<ready, olock, outlist, event, insc, outsc, opc, ans, honest>>

InnerUnlock == /\ ipc = "done" /\ ipc' = "idle" /\ insc' = NONE
               /\ opc' = IF insc = "out" THEN (IF ans THEN "yes" ELSE "no") ELSE opc
               /\ UNCHANGED <<ready, olock, inlist, outlist, event, outsc, ans, honest>>

OuterAnswer == /\ opc \in {"yes", "no"}
               /\ outlist' = (outlist \/ (opc = "yes" /\ ~OuterEdge))
               /\ opc' = "idle" /\ outsc' = NONE
               /\ UNCHANGED <<ready, olock, inlist, event, insc, ipc, ans, honest>>

Next == \/ Produce \/ Notify \/ Consume \/ OuterTake
        \/ InnerLock("in") \/ InnerLock("out") \/ InnerPoll \/ InnerBack
        \/ InnerUnlock \/ OuterAnswer

Spec == Init /\ [][Next]_vars

Quiet == ~olock /\ insc = NONE /\ outsc = NONE

Seen == Quiet /\ ready => /\ inlist
                          /\ OuterEdge \/ outlist
Edge == Quiet /\ event => outlist
Honest == honest
=============================================================================
