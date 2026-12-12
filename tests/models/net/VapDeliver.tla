---------------------------- MODULE VapDeliver ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A frame handed to the network interface of an 802.11 vap
 * (ieee80211_vap_deliver_data in sys/net80211/ieee80211_netbsd.c)
 * while the interface is detached (if_detach in sys/net/if.c, called
 * first thing by ieee80211_vap_detach).
 *
 * The receiver:
 *   R1  pserialize_read_enter (if_get_byindex);
 *   R2  the index table is read;
 *   R3  the passive reference is taken, if the table had the interface;
 *   R4  pserialize_read_exit;
 *   R5  the frame is put on the interface's per-CPU input queue
 *       (if_percpuq_enqueue);
 *   R6  the reference is given back.
 * A receiver that does not find the interface drops the frame.
 *
 * The queue's soft interrupt (if_percpuq_softint), on any CPU:
 *   S1  takes a frame off the queue and calls the interface's input
 *       routine: the real one (ether_input), or if_nullinput, which
 *       frees the frame, once the interface is deactivated;
 *   S2  the input routine returns.
 *
 * The detach:
 *   D0  if_deactivate: the input routine becomes if_nullinput;
 *   D1  the entry is taken out of the index table;
 *   D2  pserialize_perform: every read section that was open at D1 has
 *       been left;
 *   D3  psref_target_destroy: no reference is left;
 *   D3b if_percpuq_destroy, softint_disestablish: xc_barrier, which
 *       waits for the soft interrupts running at that time;
 *   D3c the frames still queued are freed, the queue is gone;
 *   D4  if_detach has returned: the rest of the vap goes;
 *   D5  if_free.
 *
 * Checked, for any number of frames in any order with the detach:
 * - no reference is taken on a target that is destroyed (Taken);
 * - no frame is queued on a queue that is gone (Queued);
 * - no real input routine runs once if_detach has returned, and so
 *   none on freed memory (Quiet);
 * - no frame is left on the queue (Drained);
 * - the detach ends (Ends).
 *
 * VapDeliver.cfg is the code (Lookup = "index", Perform = TRUE,
 * Deactivate = TRUE, Barrier = TRUE, QueueFirst = FALSE, Purge = TRUE).  Kept outside the tree, to fail:
 * the reference taken on the vap's pointer to the interface without
 * the table (Lookup = "pointer"): it is taken on a destroyed target;
 * no pserialize_perform (Perform = FALSE): a receiver that read the
 * table before D1 takes its reference after D3; no barrier (Barrier =
 * FALSE): an input routine that started before the detach still runs
 * after it; no if_deactivate (Deactivate = FALSE): a soft interrupt
 * that starts between the barrier and the purge calls the real input
 * routine, which runs on after the detach; the queue destroyed before
 * the references are gone (QueueFirst = TRUE): a receiver queues its
 * frame on a queue that is gone; the frames left on the queue not
 * freed (Purge = FALSE).
 *
 * Not modelled: the vap itself, which the driver keeps the receive
 * path away from before it detaches it; an index given to another
 * interface, which the receiver tells by comparing the pointers.
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS Rx, Lookup, Perform, Deactivate, Barrier, QueueFirst, Purge

VARIABLES
    rpc,	\* receiver -> where it is
    found,	\* receiver -> what it read in the table
    dpc,	\* where the detach is
    inTable,	\* the index table has the interface
    reading,	\* receivers in a read section
    await,	\* read sections pserialize_perform waits for
    refs,	\* receivers holding a reference
    destroyed,	\* the reference target is destroyed
    deact,	\* the input routine is if_nullinput
    q,		\* frames (by receiver) on the input queue
    running,	\* frames in the real input routine
    bwait,	\* input routines the barrier waits for
    qgone	\* the queue is destroyed

vars == <<rpc, found, dpc, inTable, reading, await, refs, destroyed,
	  deact, q, running, bwait, qgone>>
qvars == <<deact, q, running, bwait, qgone>>

Init ==
    /\ rpc = [r \in Rx |-> "R1"]
    /\ found = [r \in Rx |-> FALSE]
    /\ dpc = "D0"
    /\ inTable = TRUE
    /\ reading = {}
    /\ await = {}
    /\ refs = {}
    /\ destroyed = FALSE
    /\ deact = FALSE
    /\ q = {}
    /\ running = {}
    /\ bwait = {}
    /\ qgone = FALSE

R1(r) ==
    /\ rpc[r] = "R1"
    /\ reading' = reading \cup {r}
    /\ rpc' = [rpc EXCEPT ![r] = "R2"]
    /\ UNCHANGED <<found, dpc, inTable, await, refs, destroyed>>
    /\ UNCHANGED qvars

R2(r) ==
    /\ rpc[r] = "R2"
    /\ found' = [found EXCEPT ![r] =
	IF Lookup = "index" THEN inTable ELSE TRUE]
    /\ rpc' = [rpc EXCEPT ![r] = "R3"]
    /\ UNCHANGED <<dpc, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED qvars

R3(r) ==
    /\ rpc[r] = "R3"
    /\ refs' = IF found[r] THEN refs \cup {r} ELSE refs
    /\ rpc' = [rpc EXCEPT ![r] = "R4"]
    /\ UNCHANGED <<found, dpc, inTable, reading, await, destroyed>>
    /\ UNCHANGED qvars

R4(r) ==
    /\ rpc[r] = "R4"
    /\ reading' = reading \ {r}
    /\ await' = await \ {r}
    /\ rpc' = [rpc EXCEPT ![r] = IF found[r] THEN "R5" ELSE "done"]
    /\ UNCHANGED <<found, dpc, inTable, refs, destroyed>>
    /\ UNCHANGED qvars

R5(r) ==
    /\ rpc[r] = "R5"
    /\ q' = q \cup {r}
    /\ rpc' = [rpc EXCEPT ![r] = "R6"]
    /\ UNCHANGED <<found, dpc, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED <<deact, running, bwait, qgone>>

R6(r) ==
    /\ rpc[r] = "R6"
    /\ refs' = refs \ {r}
    /\ rpc' = [rpc EXCEPT ![r] = "done"]
    /\ UNCHANGED <<found, dpc, inTable, reading, await, destroyed>>
    /\ UNCHANGED qvars

S1(r) ==
    /\ r \in q
    /\ ~qgone
    /\ q' = q \ {r}
    /\ running' = IF deact THEN running ELSE running \cup {r}
    /\ UNCHANGED <<rpc, found, dpc, inTable, reading, await, refs,
		   destroyed, deact, bwait, qgone>>

S2(r) ==
    /\ r \in running
    /\ running' = running \ {r}
    /\ bwait' = bwait \ {r}
    /\ UNCHANGED <<rpc, found, dpc, inTable, reading, await, refs,
		   destroyed, deact, q, qgone>>

D0 ==
    /\ dpc = "D0"
    /\ deact' = Deactivate
    /\ dpc' = "D1"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED <<q, running, bwait, qgone>>

D1 ==
    /\ dpc = "D1"
    /\ inTable' = FALSE
    /\ await' = IF Perform THEN reading ELSE {}
    /\ dpc' = "D2"
    /\ UNCHANGED <<rpc, found, reading, refs, destroyed>>
    /\ UNCHANGED qvars

D2 ==
    /\ dpc = "D2"
    /\ await = {}
    /\ dpc' = IF QueueFirst THEN "D3b" ELSE "D3"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED qvars

D3 ==
    /\ dpc = "D3"
    /\ refs = {}
    /\ destroyed' = TRUE
    /\ dpc' = IF QueueFirst THEN "D4" ELSE "D3b"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs>>
    /\ UNCHANGED qvars

D3b ==
    /\ dpc = "D3b"
    /\ bwait' = IF Barrier THEN running ELSE {}
    /\ dpc' = "D3w"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED <<deact, q, running, qgone>>

D3w ==
    /\ dpc = "D3w"
    /\ bwait = {}
    /\ dpc' = "D3c"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED qvars

D3c ==
    /\ dpc = "D3c"
    /\ q' = IF Purge THEN {} ELSE q
    /\ qgone' = TRUE
    /\ dpc' = IF QueueFirst THEN "D3" ELSE "D4"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED <<deact, running, bwait>>

D4 ==
    /\ dpc = "D4"
    /\ dpc' = "D5"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED qvars

D5 ==
    /\ dpc = "D5"
    /\ dpc' = "done"
    /\ UNCHANGED <<rpc, found, inTable, reading, await, refs, destroyed>>
    /\ UNCHANGED qvars

Next ==
    \/ \E r \in Rx : R1(r) \/ R2(r) \/ R3(r) \/ R4(r) \/ R5(r) \/ R6(r)
			\/ S1(r) \/ S2(r)
    \/ D0 \/ D1 \/ D2 \/ D3 \/ D3b \/ D3w \/ D3c \/ D4 \/ D5
    \/ (dpc = "done" /\ \A r \in Rx : rpc[r] = "done" /\ running = {}
	/\ UNCHANGED vars)

Spec == Init /\ [][Next]_vars /\ WF_vars(Next)

(* No reference is taken on a destroyed target. *)
Taken == \A r \in Rx : (rpc[r] = "R3" /\ found[r]) => ~destroyed

(* No frame is queued on a queue that is gone. *)
Queued == \A r \in Rx : rpc[r] = "R5" => ~qgone

(* No real input routine runs once if_detach has returned. *)
Quiet == dpc \in {"D4", "D5", "done"} => running = {}

(* No frame is left on the queue once it is gone. *)
Drained == qgone => q = {}

Ends == <>(dpc = "done")
=============================================================================
