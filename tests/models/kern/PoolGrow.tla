------------------------------ MODULE PoolGrow ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Growing a pool (pool_get and pool_grow in sys/kern/subr_pool.c).
 *
 * A pool with no free item takes a page from its backing allocator.
 * Only one caller that may sleep does so at a time (PR_GROWING): it
 * drops the pool's lock for the call, and others that may sleep wait
 * for it and look again.  A caller that may not sleep keeps the lock
 * across the call, so no two of those grow at once either.
 *
 * The rule checked here: a caller that may not sleep, finding one that
 * may sleep in the middle of growing, grows the pool beside it -- the
 * lock held, as always -- rather than failing.  At most two calls to
 * the backing allocator are then under way at once (one of each kind),
 * the bound that keeps a pool from fragmenting the kernel's address
 * space by asking for many pages at once.  PR_GROWING stays the flag
 * of the caller that may sleep: only it clears the flag.
 *
 * Checked, for two callers that may sleep and two that may not, each
 * wanting one item from an empty pool, with a backing allocator that
 * fails only when memory is short (MemShort):
 * - a caller that may not sleep fails only when its own call to the
 *   backing allocator failed: never for another's growth (Safe);
 * - at most two backing calls at once; the flag is found set by the
 *   one that set it when it clears it (Safe);
 * - every caller returns, also when the growth it waited for failed,
 *   and with memory to spare every one gets an item (Done, AllGot).
 *   Waiting is a real sleep: a caller put to sleep goes on only when
 *   cv_broadcast wakes it, not when the flag happens to be clear.
 *
 * Labels: get looks under the lock; walloc a caller that may sleep in
 * the backing allocator, the lock dropped; wdone it has the lock
 * again; wwait it waits for another's growth (asleep until it is woken,
 * then it looks at the flag again); nalloc a caller that may not sleep in
 * the backing allocator, the lock held.
 *
 * Kept outside the tree, to fail: such a caller failing at once when
 * another grows (Beside = FALSE: Safe, the old rule); the one growing
 * beside clearing the flag as well (OwnFlag = FALSE: Safe, the flag
 * gone from under the one that set it, whose waiters run ahead); a growth
 * that failed clearing the flag and waking nobody (WakeFail = FALSE, with
 * MemShort: Done, those that waited for it sleep for ever).
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS
  Beside,     \* a no-sleep caller grows beside a sleeping grower
  OwnFlag,    \* only the one that set PR_GROWING clears it
  WakeFail,   \* a growth that failed wakes the waiters as well
  MemShort,   \* the backing allocator may fail
  PageItems   \* items a page holds

Ws == {"w1", "w2"}              \* callers that may sleep
N == {"n1", "n2"}               \* callers that may not
Procs == Ws \cup N
None == "none"

VARIABLES
  pc,        \* each caller's label
  lock,      \* who holds the pool's lock
  items,     \* free items
  growing,   \* PR_GROWING
  asleep,    \* the callers asleep on pr_cv
  inflight,  \* calls to the backing allocator under way
  beside,    \* the caller grows beside another (does not own the flag)
  got,       \* the call to the backing allocator succeeded
  result,    \* "none", "item", "nomem", "busy"
  bad        \* the flag found clear by the one that set it

vars == <<pc, lock, items, growing, asleep, inflight, beside, got, result, bad>>

Init ==
  /\ pc = [p \in Procs |-> "get"]
  /\ lock = None
  /\ items = 0
  /\ growing = FALSE
  /\ asleep = {}
  /\ inflight = 0
  /\ beside = [p \in Procs |-> FALSE]
  /\ got = [p \in Procs |-> FALSE]
  /\ result = [p \in Procs |-> "none"]
  /\ bad = FALSE

Free == lock = None

\* pool_get: take an item, or grow.
Get(p) ==
  /\ pc[p] = "get" /\ Free
  /\ IF items > 0
     THEN /\ items' = items - 1 /\ result' = [result EXCEPT ![p] = "item"]
          /\ pc' = [pc EXCEPT ![p] = "done"]
          /\ UNCHANGED <<lock, growing, asleep, inflight, beside>>
     ELSE IF growing
     THEN IF p \in Ws
          THEN \* wait for it, then look again
               /\ pc' = [pc EXCEPT ![p] = "wwait"]
               /\ asleep' = asleep \cup {p}
               /\ UNCHANGED <<lock, items, growing, inflight, beside, result>>
          ELSE IF Beside
          THEN \* grow beside it, the lock held
               /\ lock' = p /\ inflight' = inflight + 1
               /\ beside' = [beside EXCEPT ![p] = TRUE]
               /\ pc' = [pc EXCEPT ![p] = "nalloc"]
               /\ UNCHANGED <<items, growing, asleep, result>>
          ELSE \* EWOULDBLOCK: no item, memory or not
               /\ result' = [result EXCEPT ![p] = "busy"]
               /\ pc' = [pc EXCEPT ![p] = "done"]
               /\ UNCHANGED <<lock, items, growing, asleep, inflight, beside>>
     ELSE /\ growing' = TRUE /\ inflight' = inflight + 1
          /\ IF p \in Ws
             THEN /\ pc' = [pc EXCEPT ![p] = "walloc"] /\ UNCHANGED lock
             ELSE /\ lock' = p /\ pc' = [pc EXCEPT ![p] = "nalloc"]
          /\ UNCHANGED <<items, asleep, beside, result>>
  /\ UNCHANGED <<got, bad>>

\* Waiting for another's growth to end: woken, the lock again, a look at
\* the flag, and back to sleep if it is set (cv_wait on pr_cv, in a loop).
WWait(p) ==
  /\ pc[p] = "wwait" /\ p \notin asleep /\ Free
  /\ IF growing
     THEN /\ asleep' = asleep \cup {p} /\ UNCHANGED pc
     ELSE /\ pc' = [pc EXCEPT ![p] = "get"] /\ UNCHANGED asleep
  /\ UNCHANGED <<lock, items, growing, inflight, beside, got, result, bad>>

\* The backing allocator, the lock dropped.
WAlloc(p) ==
  /\ pc[p] = "walloc"
  /\ \E ok \in IF MemShort THEN {TRUE, FALSE} ELSE {TRUE}:
        got' = [got EXCEPT ![p] = ok]
  /\ inflight' = inflight - 1
  /\ pc' = [pc EXCEPT ![p] = "wdone"]
  /\ UNCHANGED <<lock, items, growing, asleep, beside, result, bad>>

\* The lock again: the page added, the flag cleared, waiters woken.
WDone(p) ==
  /\ pc[p] = "wdone" /\ Free
  /\ bad' = (bad \/ ~growing)
  /\ growing' = FALSE
  /\ asleep' = IF got[p] \/ WakeFail THEN {} ELSE asleep
  /\ IF got[p]
     THEN /\ items' = items + PageItems
          /\ pc' = [pc EXCEPT ![p] = "get"] /\ UNCHANGED result
     ELSE /\ result' = [result EXCEPT ![p] = "nomem"]
          /\ pc' = [pc EXCEPT ![p] = "done"] /\ UNCHANGED items
  /\ UNCHANGED <<lock, inflight, beside, got>>

\* The backing allocator with the lock held; the item taken at once.
NAlloc(p) ==
  /\ pc[p] = "nalloc"
  /\ \E ok \in IF MemShort THEN {TRUE, FALSE} ELSE {TRUE}:
       /\ IF ok
          THEN /\ items' = items + PageItems - 1
               /\ result' = [result EXCEPT ![p] = "item"]
          ELSE /\ result' = [result EXCEPT ![p] = "nomem"]
               /\ UNCHANGED items
  /\ IF ~beside[p] \/ ~OwnFlag
     THEN growing' = FALSE ELSE UNCHANGED growing
  /\ asleep' = IF (~beside[p] \/ ~OwnFlag)
                 /\ (result'[p] = "item" \/ WakeFail)
               THEN {} ELSE asleep
  /\ inflight' = inflight - 1 /\ lock' = None
  /\ pc' = [pc EXCEPT ![p] = "done"]
  /\ UNCHANGED <<beside, got, bad>>

Step(p) == Get(p) \/ WWait(p) \/ WAlloc(p) \/ WDone(p) \/ NAlloc(p)

Next == \E p \in Procs: Step(p)

Spec == Init /\ [][Next]_vars /\ \A p \in Procs: WF_vars(Step(p))

Safe ==
  /\ \A p \in N: result[p] # "busy"
  /\ inflight <= 2
  /\ ~bad

Done == <>(\A p \in Procs: pc[p] = "done")

AllGot == ~MemShort => <>(\A p \in Procs: result[p] = "item")

=============================================================================
