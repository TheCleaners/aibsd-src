---------------------------- MODULE SysctlNode ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * What a subsystem may keep of a sysctl node it has created, when it
 * comes back later to put nodes below it (sys/kern/kern_sysctl.c,
 * sys/dev/clk/clk.c).
 *
 * The children of a node are one array.  When a creation finds it
 * full, sysctl_realloc() copies it into one twice the size and frees
 * the old: every child then has a new address.  sysctl_createv()
 * hands the address of the new node back after it has given up the
 * tree lock; sysctl_createv_num() hands back the node's number, taken
 * with the lock held.
 *
 * Not modelled: the array is kept in the order of the node numbers,
 * so its elements also shift, without a new array, when a node is
 * created or destroyed before them.  An address kept across that
 * names another node; a number does not change, and is never reused
 * while the node exists.
 *
 * Checked, for threads that each create a child of the same parent
 * and later name their child again:
 * - no thread reads an array that has been freed (Live);
 * - the number a thread holds is its own child's (Named).
 *
 * The labels follow the code: C0 sysctl_lock in sysctl_vcreatev, C1
 * sysctl_create (with sysctl_realloc when the array is full) and the
 * values handed back, C2 sysctl_unlock, C3 the caller's first use of
 * what it got; U0-U2 a later creation below the child, under the
 * lock: by the kept address as rnode, or by the number, found again
 * in the array as it is then (sysctl_locate).
 *
 * SysctlNode.cfg is the code as it is (Keep = "num").
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Threads,  \* the creators
          Cap,      \* sysctl_alloc: the first size of the array (8)
          Keep      \* what the caller keeps:
                    \* "num"  the number from sysctl_createv_num
                    \* "read" node->sysctl_num, read from the address
                    \*        sysctl_createv gave, once it has returned
                    \* "addr" that address itself, as a later rnode

(* --algorithm SysctlNode
variables
    lock = "free",              \* sysctl_treelock
    arr = 1,                    \* which array p->sysctl_child is
    csize = Cap, clen = 0,      \* p->sysctl_csize, p->sysctl_clen
    numbers = << >>,            \* sysctl_num of each child, by index
    nextnum = 1,                \* the number CTL_CREATE picks next
    stale = FALSE,              \* ghost: a freed array was read
    mine = [t \in Threads |-> 0];   \* ghost: the number of t's child

macro acquire(me) begin await lock = "free"; lock := me; end macro;
macro release() begin lock := "free"; end macro;

process creator \in Threads
variables
    ptr = <<0, 0>>,     \* the address: which array, which element
    num = 0;            \* the number the caller holds
begin
C0: acquire(self);
C1: if clen = csize then
        arr := arr + 1;         \* sysctl_realloc: the old array is freed
        csize := 2 * csize;
    end if;
    clen := clen + 1;
    numbers := Append(numbers, nextnum);
    ptr := <<arr, clen>>;
    mine[self] := nextnum;
    if Keep = "num" then
        num := nextnum;         \* *nump = onode.sysctl_num
    end if;
    nextnum := nextnum + 1;
C2: release();
C3: if Keep = "read" then
        if ptr[1] # arr then
            stale := TRUE;
        end if;
        num := numbers[ptr[2]]; \* node->sysctl_num
    end if;
U0: acquire(self);
U1: if Keep = "addr" then
        if ptr[1] # arr then    \* rnode->sysctl_ver, rnode->sysctl_child
            stale := TRUE;
        end if;
    else
        assert \E i \in 1..clen : numbers[i] = num;
    end if;
U2: release();
end process;
end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES lock, arr, csize, clen, numbers, nextnum, stale, mine, pc, ptr, num

vars == << lock, arr, csize, clen, numbers, nextnum, stale, mine, pc, ptr, 
           num >>

ProcSet == (Threads)

Init == (* Global variables *)
        /\ lock = "free"
        /\ arr = 1
        /\ csize = Cap
        /\ clen = 0
        /\ numbers = << >>
        /\ nextnum = 1
        /\ stale = FALSE
        /\ mine = [t \in Threads |-> 0]
        (* Process creator *)
        /\ ptr = [self \in Threads |-> <<0, 0>>]
        /\ num = [self \in Threads |-> 0]
        /\ pc = [self \in ProcSet |-> "C0"]

C0(self) == /\ pc[self] = "C0"
            /\ lock = "free"
            /\ lock' = self
            /\ pc' = [pc EXCEPT ![self] = "C1"]
            /\ UNCHANGED << arr, csize, clen, numbers, nextnum, stale, mine, 
                            ptr, num >>

C1(self) == /\ pc[self] = "C1"
            /\ IF clen = csize
                  THEN /\ arr' = arr + 1
                       /\ csize' = 2 * csize
                  ELSE /\ TRUE
                       /\ UNCHANGED << arr, csize >>
            /\ clen' = clen + 1
            /\ numbers' = Append(numbers, nextnum)
            /\ ptr' = [ptr EXCEPT ![self] = <<arr', clen'>>]
            /\ mine' = [mine EXCEPT ![self] = nextnum]
            /\ IF Keep = "num"
                  THEN /\ num' = [num EXCEPT ![self] = nextnum]
                  ELSE /\ TRUE
                       /\ num' = num
            /\ nextnum' = nextnum + 1
            /\ pc' = [pc EXCEPT ![self] = "C2"]
            /\ UNCHANGED << lock, stale >>

C2(self) == /\ pc[self] = "C2"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "C3"]
            /\ UNCHANGED << arr, csize, clen, numbers, nextnum, stale, mine, 
                            ptr, num >>

C3(self) == /\ pc[self] = "C3"
            /\ IF Keep = "read"
                  THEN /\ IF ptr[self][1] # arr
                             THEN /\ stale' = TRUE
                             ELSE /\ TRUE
                                  /\ stale' = stale
                       /\ num' = [num EXCEPT ![self] = numbers[ptr[self][2]]]
                  ELSE /\ TRUE
                       /\ UNCHANGED << stale, num >>
            /\ pc' = [pc EXCEPT ![self] = "U0"]
            /\ UNCHANGED << lock, arr, csize, clen, numbers, nextnum, mine, 
                            ptr >>

U0(self) == /\ pc[self] = "U0"
            /\ lock = "free"
            /\ lock' = self
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << arr, csize, clen, numbers, nextnum, stale, mine, 
                            ptr, num >>

U1(self) == /\ pc[self] = "U1"
            /\ IF Keep = "addr"
                  THEN /\ IF ptr[self][1] # arr
                             THEN /\ stale' = TRUE
                             ELSE /\ TRUE
                                  /\ stale' = stale
                  ELSE /\ Assert(\E i \in 1..clen : numbers[i] = num[self], 
                                 "Failure of assertion at line 90, column 9.")
                       /\ stale' = stale
            /\ pc' = [pc EXCEPT ![self] = "U2"]
            /\ UNCHANGED << lock, arr, csize, clen, numbers, nextnum, mine, 
                            ptr, num >>

U2(self) == /\ pc[self] = "U2"
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << arr, csize, clen, numbers, nextnum, stale, mine, 
                            ptr, num >>

creator(self) == C0(self) \/ C1(self) \/ C2(self) \/ C3(self) \/ U0(self)
                    \/ U1(self) \/ U2(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Threads: creator(self))
           \/ Terminating

Spec == Init /\ [][Next]_vars

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

Live == ~stale

Named == \A t \in Threads :
    (Keep # "addr" /\ pc[t] \in {"U0", "U1", "U2", "Done"}) => num[t] = mine[t]
=============================================================================
