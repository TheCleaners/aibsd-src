---------------------------- MODULE ShmNames -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The names of POSIX shared memory objects (shm_open, shm_unlink) kept
 * by the kernel, and the life of the objects behind them
 * (sys/kern/uipc_shm.c).
 *
 * ns is the name space (a hash table under a reader/writer lock).  In
 * the code a name is the pair of the caller's root directory and the
 * string; Names stands for those pairs, which the rules below do not
 * look inside.  An
 * object counts one reference for its name entry, one for each open
 * file and one for each mapping, and is freed with the last.  In the
 * code the object is two: struct shmobj, referenced by the name and the
 * files, holds one reference to the memory (a uvm object), which the
 * mappings reference too; "freed" here is the memory going.  Open
 * looks a name up and takes its reference in one step under the lock.
 * O_CREAT|O_EXCL looks up under the shared lock, allocates the object
 * without the lock, and inserts it under the exclusive lock after a
 * second lookup; a name that appeared meanwhile fails the call
 * (EEXIST) and the new object is freed before anyone sees it.  Unlink
 * removes the name and drops only the name's reference.
 *
 * Each constant below that is TRUE breaks one of those rules, as code
 * could; ShmNames.cfg sets all three FALSE.  With any one TRUE the
 * checker finds a violation:
 *   SPLIT_LOOKUP   the reference is taken after the lock is dropped:
 *                  HeldLive (a reference to a freed object)
 *   FREE_ON_UNLINK unlink frees the object while it is open: HeldLive
 *   NO_RECHECK     O_CREAT inserts after its first lookup without the
 *                  second: RefExact (a name entry replaced, the old
 *                  object's reference lost)
 *
 * The code asserts NameLive in shm_lookup (a name's object has a
 * reference and its link) and that no reference is dropped from zero.
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS Procs, Names, Objs, SPLIT_LOOKUP, FREE_ON_UNLINK, NO_RECHECK

None == "none"

VARIABLES
    ns,       \* [Names -> Objs \cup {None}]: the namespace
    state,    \* [Objs -> {"free", "live", "dead"}]
    refs,     \* [Objs -> Nat]: the object's reference count
    hold,     \* [Procs -> [Objs -> 0..2]]: files + mappings held per process
    pending,  \* [Procs -> Objs \cup {None}]: looked up, not yet referenced
    creating, \* [Procs -> Names \cup {None}]: O_CREAT missed, not inserted
    winners   \* [Names -> Nat]: O_EXCL creators that succeeded on the
              \* name since it was last unlinked

vars == <<ns, state, refs, hold, pending, creating, winners>>

Init ==
    /\ ns = [n \in Names |-> None]
    /\ state = [o \in Objs |-> "free"]
    /\ refs = [o \in Objs |-> 0]
    /\ hold = [p \in Procs |-> [o \in Objs |-> 0]]
    /\ pending = [p \in Procs |-> None]
    /\ creating = [p \in Procs |-> None]
    /\ winners = [n \in Names |-> 0]

Named(o) == \E n \in Names : ns[n] = o

\* Drop one reference; the last one destroys the object.
Release(o, r) == IF r = 0 THEN "dead" ELSE state[o]

Take(p, o) ==
    /\ hold' = [hold EXCEPT ![p][o] = @ + 1]
    /\ refs' = [refs EXCEPT ![o] = @ + 1]

\* O_CREAT|O_EXCL: the lookup under the shared lock misses ...
CreateMiss(p, n) ==
    /\ ns[n] = None
    /\ pending[p] = None
    /\ creating[p] = None
    /\ creating' = [creating EXCEPT ![p] = n]
    /\ UNCHANGED <<ns, state, refs, hold, pending, winners>>

\* ... and the object, allocated meanwhile, goes in under the exclusive
\* lock after a second lookup: a name that appeared in between fails
\* the call (EEXIST) and the new object is freed unseen.
CreateInsert(p) ==
    /\ creating[p] # None
    /\ LET n == creating[p] IN
        IF ns[n] # None /\ ~NO_RECHECK
        THEN /\ creating' = [creating EXCEPT ![p] = None]
             /\ UNCHANGED <<ns, state, refs, hold, pending, winners>>
        ELSE IF \E o \in Objs : state[o] = "free"
        THEN \E o \in Objs :
            /\ state[o] = "free"
            /\ ns' = [ns EXCEPT ![n] = o]
            /\ state' = [state EXCEPT ![o] = "live"]
            /\ refs' = [refs EXCEPT ![o] = 2]
            /\ hold' = [hold EXCEPT ![p][o] = 1]
            /\ creating' = [creating EXCEPT ![p] = None]
            /\ winners' = [winners EXCEPT ![n] = @ + 1]
            /\ UNCHANGED pending
        \* no memory for the object: the call fails (ENOMEM)
        ELSE /\ creating' = [creating EXCEPT ![p] = None]
             /\ UNCHANGED <<ns, state, refs, hold, pending, winners>>

\* Open of a present name (without O_EXCL): lookup and reference are one
\* step under the lock, unless SPLIT_LOOKUP.
Open(p, n) ==
    /\ ns[n] # None
    /\ pending[p] = None
    /\ creating[p] = None
    /\ hold[p][ns[n]] < 2
    /\ IF SPLIT_LOOKUP
       THEN /\ pending' = [pending EXCEPT ![p] = ns[n]]
            /\ UNCHANGED <<ns, state, refs, hold, creating, winners>>
       ELSE /\ Take(p, ns[n])
            /\ UNCHANGED <<ns, state, pending, creating, winners>>

OpenFinish(p) ==
    /\ pending[p] # None
    /\ hold[p][pending[p]] < 2
    /\ Take(p, pending[p])
    /\ pending' = [pending EXCEPT ![p] = None]
    /\ UNCHANGED <<ns, state, creating, winners>>

\* mmap of an open file: one more reference from the mapping.
Map(p, o) ==
    /\ hold[p][o] = 1
    /\ Take(p, o)
    /\ UNCHANGED <<ns, state, pending, creating, winners>>

\* close or munmap: drop one of the process's references.
Drop(p, o) ==
    /\ hold[p][o] > 0
    /\ hold' = [hold EXCEPT ![p][o] = @ - 1]
    /\ refs' = [refs EXCEPT ![o] = @ - 1]
    /\ state' = [state EXCEPT ![o] = Release(o, refs[o] - 1)]
    /\ UNCHANGED <<ns, pending, creating, winners>>

Unlink(n) ==
    /\ ns[n] # None
    /\ LET o == ns[n] IN
        /\ ns' = [ns EXCEPT ![n] = None]
        /\ refs' = [refs EXCEPT ![o] = @ - 1]
        /\ state' = [state EXCEPT ![o] =
                        IF FREE_ON_UNLINK THEN "dead"
                        ELSE Release(o, refs[o] - 1)]
        /\ winners' = [winners EXCEPT ![n] = 0]
    /\ UNCHANGED <<hold, pending, creating>>

Next ==
    \/ \E p \in Procs, n \in Names : CreateMiss(p, n) \/ Open(p, n)
    \/ \E p \in Procs : OpenFinish(p) \/ CreateInsert(p)
    \/ \E p \in Procs, o \in Objs : Map(p, o) \/ Drop(p, o)
    \/ \E n \in Names : Unlink(n)

Spec == Init /\ [][Next]_vars

-----------------------------------------------------------------------------
TypeOK ==
    /\ ns \in [Names -> Objs \cup {None}]
    /\ state \in [Objs -> {"free", "live", "dead"}]
    /\ refs \in [Objs -> Nat]

\* A name never leads to a destroyed or unallocated object.
NameLive == \A n \in Names : ns[n] # None => state[ns[n]] = "live"

\* Nothing a process holds is destroyed (no use after free).
HeldLive == \A p \in Procs, o \in Objs : hold[p][o] > 0 => state[o] = "live"

\* At most one name per object: a name is never shared after unlink and
\* re-create.
OneName == \A m, n \in Names : (m # n /\ ns[m] # None) => ns[m] # ns[n]

\* The count is exact for every live object ...
RefExact ==
    \A o \in Objs : state[o] = "live" =>
        refs[o] = (IF Named(o) THEN 1 ELSE 0)
                  + (LET S == {p \in Procs : hold[p][o] > 0}
                     IN IF S = {} THEN 0
                        ELSE LET Sum[T \in SUBSET S] ==
                                   IF T = {} THEN 0
                                   ELSE LET q == CHOOSE q \in T : TRUE
                                        IN hold[q][o] + Sum[T \ {q}]
                             IN Sum[S])

\* O_EXCL has one winner per life of a name.
ExclOne == \A n \in Names : winners[n] <= 1

\* ... and a live object always has a reference (no leak of an
\* unreachable object).
NoLeak == \A o \in Objs : state[o] = "live" => refs[o] > 0
=============================================================================
