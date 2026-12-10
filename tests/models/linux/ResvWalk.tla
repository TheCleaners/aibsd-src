----------------------------- MODULE ResvWalk -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A lockless walk of a reservation object's fences that pauses, against
 * writers that replace the list (iter_restart_unlocked,
 * iter_walk_unlocked, list_publish and list_defer_free in
 * sys/external/bsd/drm2/linux/linux_dma_resv.c).
 *
 * The fences are in a list that is replaced as a whole when it grows
 * or is copied over; the old list is freed once every reader that was
 * inside a read section at the time has left it.  A walk remembers the
 * list and its place in it from one call to the next, and between the
 * calls it is in no read section: the list it remembers may be freed,
 * and a later list may be given the same memory.  By the address the
 * two cannot be told apart.  The object therefore counts its lists,
 * and the walk remembers the count: where it has changed, the walk
 * starts over.
 *
 * Checked, for one walk and any replacements in between:
 * - the walk goes on at its remembered place only in the list it
 *   remembers; it never reads a list that is freed (NoAssert).
 *
 * The labels follow the code.  The walk: W1 a call begins (the read
 * section is entered), W2 the test whether the list is still the one
 * remembered, with a new start if not, W3 an entry is read and the
 * section left.  The writer: P1 list_publish, the new list and then
 * the count; F1 the old list freed after a grace period.
 *
 * ResvWalk.cfg is the code (Test = "count").  Kept outside the tree,
 * to fail: the test by address alone (Test = "addr"), as it was.
 *
 * Not modelled: the entries and the references taken on fences, more
 * than one walk, the count wrapping around.
 *)
EXTENDS Naturals, TLC

CONSTANTS Addrs,        \* memory a list can be at
          Lists,        \* how many lists there are in all (1..Lists)
          Calls,        \* calls of the walk
          Test          \* "count" or "addr"

None == 0

(* --algorithm ResvWalk
variables
    mem = [a \in Addrs |-> None],   \* which list is at an address
    cur = None,                     \* obj->fences: an address
    gen = 0,                        \* obj->gen
    next = 1,                       \* lists made so far, plus one
    old = {},                       \* addresses waiting to be freed
    insect = FALSE,                 \* the walk is in a read section
    waitfor = {},                   \* freed once the section is left
    bad = FALSE;

process walk = "walk"
variables raddr = None, rid = None, rgen = 0, n = 0;
begin
W0: while n < Calls do
        n := n + 1;
W1:     insect := TRUE;
W2:     if (Test = "count" /\ rgen # gen) \/ raddr # cur
            \/ raddr = None then
            \* iter_restart_unlocked: the count, then the list
            rgen := gen;
W2b:        raddr := cur;
            rid := IF cur = None THEN None ELSE mem[cur];
        end if;
W3:     if raddr # None /\ mem[raddr] # rid then
            bad := TRUE;            \* another list, or a freed one
        end if;
        insect := FALSE;
        old := old \cup waitfor;
        waitfor := {};
    end while;
end process;

process writer = "writer"
begin
P0: while next <= Lists do
        either
            \* list_publish, with memory that is free
            with a \in {x \in Addrs : mem[x] = None} do
                mem[a] := next;
                next := next + 1;
                if cur # None then
                    if insect then
                        waitfor := waitfor \cup {cur};
                    else
                        old := old \cup {cur};
                    end if;
                end if;
                cur := a;
            end with;
P1:         gen := gen + 1;
        or
            \* F1: a grace period has passed
            await old # {};
            with a \in old do
                mem[a] := None;
                old := old \ {a};
            end with;
        end either;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES mem, cur, gen, next, old, insect, waitfor, bad, pc, raddr, rid, 
          rgen, n

vars == << mem, cur, gen, next, old, insect, waitfor, bad, pc, raddr, rid, 
           rgen, n >>

ProcSet == {"walk"} \cup {"writer"}

Init == (* Global variables *)
        /\ mem = [a \in Addrs |-> None]
        /\ cur = None
        /\ gen = 0
        /\ next = 1
        /\ old = {}
        /\ insect = FALSE
        /\ waitfor = {}
        /\ bad = FALSE
        (* Process walk *)
        /\ raddr = None
        /\ rid = None
        /\ rgen = 0
        /\ n = 0
        /\ pc = [self \in ProcSet |-> CASE self = "walk" -> "W0"
                                        [] self = "writer" -> "P0"]

W0 == /\ pc["walk"] = "W0"
      /\ IF n < Calls
            THEN /\ n' = n + 1
                 /\ pc' = [pc EXCEPT !["walk"] = "W1"]
            ELSE /\ pc' = [pc EXCEPT !["walk"] = "Done"]
                 /\ n' = n
      /\ UNCHANGED << mem, cur, gen, next, old, insect, waitfor, bad, raddr, 
                      rid, rgen >>

W1 == /\ pc["walk"] = "W1"
      /\ insect' = TRUE
      /\ pc' = [pc EXCEPT !["walk"] = "W2"]
      /\ UNCHANGED << mem, cur, gen, next, old, waitfor, bad, raddr, rid, rgen, 
                      n >>

W2 == /\ pc["walk"] = "W2"
      /\ IF (Test = "count" /\ rgen # gen) \/ raddr # cur
             \/ raddr = None
            THEN /\ rgen' = gen
                 /\ pc' = [pc EXCEPT !["walk"] = "W2b"]
            ELSE /\ pc' = [pc EXCEPT !["walk"] = "W3"]
                 /\ rgen' = rgen
      /\ UNCHANGED << mem, cur, gen, next, old, insect, waitfor, bad, raddr, 
                      rid, n >>

W2b == /\ pc["walk"] = "W2b"
       /\ raddr' = cur
       /\ rid' = (IF cur = None THEN None ELSE mem[cur])
       /\ pc' = [pc EXCEPT !["walk"] = "W3"]
       /\ UNCHANGED << mem, cur, gen, next, old, insect, waitfor, bad, rgen, n >>

W3 == /\ pc["walk"] = "W3"
      /\ IF raddr # None /\ mem[raddr] # rid
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ insect' = FALSE
      /\ old' = (old \cup waitfor)
      /\ waitfor' = {}
      /\ pc' = [pc EXCEPT !["walk"] = "W0"]
      /\ UNCHANGED << mem, cur, gen, next, raddr, rid, rgen, n >>

walk == W0 \/ W1 \/ W2 \/ W2b \/ W3

P0 == /\ pc["writer"] = "P0"
      /\ IF next <= Lists
            THEN /\ \/ /\ \E a \in {x \in Addrs : mem[x] = None}:
                            /\ mem' = [mem EXCEPT ![a] = next]
                            /\ next' = next + 1
                            /\ IF cur # None
                                  THEN /\ IF insect
                                             THEN /\ waitfor' = (waitfor \cup {cur})
                                                  /\ old' = old
                                             ELSE /\ old' = (old \cup {cur})
                                                  /\ UNCHANGED waitfor
                                  ELSE /\ TRUE
                                       /\ UNCHANGED << old, waitfor >>
                            /\ cur' = a
                       /\ pc' = [pc EXCEPT !["writer"] = "P1"]
                    \/ /\ old # {}
                       /\ \E a \in old:
                            /\ mem' = [mem EXCEPT ![a] = None]
                            /\ old' = old \ {a}
                       /\ pc' = [pc EXCEPT !["writer"] = "P0"]
                       /\ UNCHANGED <<cur, next, waitfor>>
            ELSE /\ pc' = [pc EXCEPT !["writer"] = "Done"]
                 /\ UNCHANGED << mem, cur, next, old, waitfor >>
      /\ UNCHANGED << gen, insect, bad, raddr, rid, rgen, n >>

P1 == /\ pc["writer"] = "P1"
      /\ gen' = gen + 1
      /\ pc' = [pc EXCEPT !["writer"] = "P0"]
      /\ UNCHANGED << mem, cur, next, old, insect, waitfor, bad, raddr, rid, 
                      rgen, n >>

writer == P0 \/ P1

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == walk \/ writer
           \/ Terminating

Spec == Init /\ [][Next]_vars

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

NoAssert == ~bad

=============================================================================
