------------------------------ MODULE EpollScan ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The ready list of an epoll queue (epoll_scan, kqueue_epoll_wait,
 * kqueue_epoll_del and epoll_activate in sys/kern/kern_event.c).
 *
 * An object (socket, pipe, ...) becomes ready and, still under its own
 * lock, puts its item on the ready list, whatever the item asks for.  A
 * waiter takes items off the list under the queue's scan lock and asks
 * each object, under the object's lock, what poll(2) would report:
 * nothing, and the item stays off the list; something, and the item is
 * reported and, if level-triggered, goes back on the list.  One sleeper
 * is woken for an item put on the list, and a waiter that leaves while
 * the list is not empty wakes the next one.  A sleeper can use up a
 * wake-up and return an error all the same, if a signal is pending.
 *
 * Checked:
 * - an item whose object is ready is on the list, or a waiter that has
 *   taken it off has yet to ask the object, or it was reported and is
 *   edge-triggered (Listed);
 * - waiters sleep while the list is not empty only if another one is
 *   awake and will look at it or pass the wake-up on (Awake);
 * - no waiter uses an item that was freed (Safe);
 * - an item being removed is removed in the end (Gone).
 *
 * EpollScan.cfg is the code.  Kept outside the tree, to fail: an item
 * marked as off the list only after its object was asked (Mode =
 * "late"), a waiter that leaves without passing on (Mode = "nopass"),
 * the same only where it leaves with an error (Mode = "nopasserr"), and
 * removal that does not wait for the scan (Mode = "noflux").
 *)
EXTENDS FiniteSets, TLC

CONSTANTS ITEMS, WAITERS, EDGE, Mode, NONE

VARIABLES ready,    \* objects that poll(2) would report
          olock,    \* objects whose lock a producer holds, to notify
          listed,   \* items on the ready list
          item,     \* "on", "dying" or "freed"
          pc,       \* per waiter
          cur,      \* the item a waiter has taken off the list
          got,      \* the waiter has something to return
          todo,     \* items on the list when the scan began (the marker)
          scanlock,
          owed      \* ET: ready since the last report (for Listed)

vars == <<ready, olock, listed, item, pc, cur, got, todo, scanlock, owed>>

Init == /\ ready = {} /\ olock = {}
        /\ listed = ITEMS            \* EPOLL_CTL_ADD activates
        /\ item = [i \in ITEMS |-> "on"]
        /\ pc = [w \in WAITERS |-> "out"]
        /\ cur = [w \in WAITERS |-> NONE]
        /\ got = [w \in WAITERS |-> FALSE]
        /\ todo = {}
        /\ scanlock = NONE
        /\ owed = {}

\* cv_signal(): one sleeper, any of them.
Signal(p) == LET s == {w \in WAITERS : p[w] = "asleep"} IN
             IF s = {} THEN {p} ELSE {[p EXCEPT ![w] = "awake"] : w \in s}

\* The object becomes ready (or gets more), under its lock ...
Produce(i) == /\ i \notin olock /\ item[i] = "on"
              /\ ready' = ready \cup {i} /\ owed' = owed \cup {i}
              /\ olock' = olock \cup {i}
              /\ UNCHANGED <<listed, item, pc, cur, got, todo, scanlock>>

\* ... and knote() activates the item under the queue's lock.
Notify(i) == /\ i \in olock
             /\ olock' = olock \ {i}
             /\ IF item[i] = "on" /\ i \notin listed
                THEN /\ listed' = listed \cup {i}
                     /\ pc' \in Signal(pc)
                ELSE UNCHANGED <<listed, pc>>
             /\ UNCHANGED <<ready, item, cur, got, todo, scanlock, owed>>

\* Somebody reads the data.
Consume(i) == /\ i \in ready /\ i \notin olock
              /\ ready' = ready \ {i} /\ owed' = owed \ {i}
              /\ UNCHANGED <<olock, listed, item, pc, cur, got, todo, scanlock>>

Lock(w) == /\ pc[w] \in {"out", "awake"} /\ scanlock = NONE
           /\ scanlock' = w
           /\ pc' = [pc EXCEPT ![w] = "scan"]
           /\ todo' = listed
           /\ got' = [got EXCEPT ![w] = FALSE]
           /\ UNCHANGED <<ready, olock, listed, item, cur, owed>>

\* A waiter that was woken, but has a signal pending: it leaves.
Eintr(w) == /\ pc[w] = "awake"
            /\ IF Mode \in {"nopass", "nopasserr"} \/ listed = {}
               THEN pc' = [pc EXCEPT ![w] = "out"]
               ELSE pc' \in Signal([pc EXCEPT ![w] = "out"])
            /\ UNCHANGED <<ready, olock, listed, item, cur, got, todo, scanlock, owed>>

Take(w, i) == /\ pc[w] = "scan" /\ i \in todo
              /\ todo' = todo \ {i}
              /\ IF i \in listed /\ item[i] = "on"
                 THEN /\ cur' = [cur EXCEPT ![w] = i]
                      /\ pc' = [pc EXCEPT ![w] = "ask"]
                      /\ listed' = IF Mode = "late" THEN listed ELSE listed \ {i}
                 ELSE UNCHANGED <<cur, pc, listed>>
              /\ UNCHANGED <<ready, olock, item, got, scanlock, owed>>

\* fo_poll(), under the object's lock.  The answer is used later.
Ask(w) == /\ pc[w] = "ask" /\ cur[w] \notin olock
          /\ pc' = [pc EXCEPT ![w] = IF cur[w] \in ready THEN "yes" ELSE "no"]
          /\ owed' = owed \ {cur[w]}
          /\ UNCHANGED <<ready, olock, listed, item, cur, got, todo, scanlock>>

Answer(w) == /\ pc[w] \in {"yes", "no"}
             /\ LET i == cur[w]
                    report == pc[w] = "yes" /\ item[i] = "on"
                    base == IF Mode = "late" THEN listed \ {i} ELSE listed
                IN /\ got' = [got EXCEPT ![w] = @ \/ report]
                   /\ listed' = IF report /\ i \notin EDGE
                                THEN base \cup {i} ELSE base
             /\ cur' = [cur EXCEPT ![w] = NONE]
             /\ pc' = [pc EXCEPT ![w] = "scan"]
             /\ UNCHANGED <<ready, olock, item, todo, scanlock, owed>>

\* A full result buffer ends the scan early.
Unlock(w) == /\ pc[w] = "scan" /\ (todo = {} \/ got[w])
             /\ scanlock' = NONE /\ todo' = {}
             /\ pc' = [pc EXCEPT ![w] = IF got[w] THEN "leave" ELSE "sleep"]
             /\ UNCHANGED <<ready, olock, listed, item, cur, got, owed>>

Leave(w) == /\ pc[w] = "leave"
            /\ IF Mode = "nopass" \/ listed = {}
               THEN pc' = [pc EXCEPT ![w] = "out"]
               ELSE pc' \in Signal([pc EXCEPT ![w] = "out"])
            /\ UNCHANGED <<ready, olock, listed, item, cur, got, todo, scanlock, owed>>

\* cv_wait() only while the list is empty, both under the queue's lock.
Sleep(w) == /\ pc[w] = "sleep"
            /\ pc' = [pc EXCEPT ![w] = IF listed = {} THEN "asleep" ELSE "awake"]
            /\ UNCHANGED <<ready, olock, listed, item, cur, got, todo, scanlock, owed>>

\* The timeout ends the sleep, not a wake-up.
Timeout(w) == /\ pc[w] = "asleep"
              /\ pc' = [pc EXCEPT ![w] = "out"]
              /\ UNCHANGED <<ready, olock, listed, item, cur, got, todo, scanlock, owed>>

\* EPOLL_CTL_DEL or close: claim the item, wait for the scan, free it.
Claim(i) == /\ item[i] = "on"
            /\ item' = [item EXCEPT ![i] = "dying"]
            /\ UNCHANGED <<ready, olock, listed, pc, cur, got, todo, scanlock, owed>>

\* f_detach takes the object's lock, so no knote() is under way.
Free(i) == /\ item[i] = "dying" /\ i \notin olock
           /\ Mode = "noflux" \/ \A w \in WAITERS : cur[w] # i
           /\ item' = [item EXCEPT ![i] = "freed"]
           /\ listed' = listed \ {i}
           /\ UNCHANGED <<ready, olock, pc, cur, got, todo, scanlock, owed>>

Next == \/ \E i \in ITEMS : Produce(i) \/ Notify(i) \/ Consume(i)
                            \/ Claim(i) \/ Free(i)
        \/ \E w \in WAITERS : Lock(w) \/ Eintr(w) \/ Ask(w) \/ Answer(w)
                              \/ Unlock(w) \/ Leave(w) \/ Sleep(w) \/ Timeout(w)
        \/ \E w \in WAITERS, i \in ITEMS : Take(w, i)

Fairness == /\ \A i \in ITEMS : WF_vars(Notify(i)) /\ SF_vars(Free(i))
            /\ \A w \in WAITERS : WF_vars(Ask(w)) /\ WF_vars(Answer(w))

Spec == Init /\ [][Next]_vars /\ Fairness

Listed == \A i \in ITEMS :
            i \in ready /\ item[i] = "on" /\ i \notin olock =>
              \/ i \in listed
              \/ \E w \in WAITERS : cur[w] = i /\ pc[w] \in {"ask", "yes"}
              \/ i \in EDGE /\ i \notin owed

Awake == listed # {} /\ (\E w \in WAITERS : pc[w] = "asleep") =>
           \E w \in WAITERS : pc[w] \notin {"out", "asleep"}

Safe == \A w \in WAITERS : cur[w] # NONE => item[cur[w]] # "freed"

Gone == \A i \in ITEMS : item[i] = "dying" ~> item[i] = "freed"
=============================================================================
