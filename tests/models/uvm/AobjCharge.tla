----------------------------- MODULE AobjCharge -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The pages of anonymous objects that are charged to an account with a limit
 * (uvm_aobj.c: uao_set_account; the shared memory objects of uipc_shm.c).
 * A page index is charged while it has a page, a swap slot, or both.
 *
 * Each step is what happens with the lock of the object held.  In between
 * others come in: while a page is read from swap or written there (it is
 * busy then), while uao_fill() lets go of the lock, and while uao_truncate()
 * waits for a busy page.  Filling and truncating exclude each other (so_lock);
 * faults and the page daemon come at any time.
 *
 * A page is "clean" if nobody has written to it since it was zeroed or read
 * from swap.  The page daemon just frees such a page: without a slot its
 * index is a hole again.
 *
 * Count:	what an object has charged is the number of its indexes with a
 *		page or a slot
 * Exact:	what the account has used is what the objects have charged, and
 *		what a running uao_fill() has paid in advance
 * Limited:	never more than the limit
 * Zero:	an object that has been freed has nothing charged
 * Kept:	where uao_fill(UAO_FILL_ALL) has succeeded there is a page or a
 *		slot until it is truncated: a fault there needs no charge
 * NoLate:	uao_fill(UAO_FILL_ALL) does not find out half way that there is
 *		no room
 *
 * Variants, each of which breaks the property named:
 *	PDFREE = FALSE		Count: the page daemon frees a clean page without
 *				a slot and nobody gives its charge back;
 *				Zero fails with it
 *	REFUND = FALSE		Exact: uao_fill() keeps what it has paid for pages
 *				that a fault has made meanwhile
 *	ATOMIC = FALSE		Limited: a fault looks if there is room, and takes
 *				it later
 *	BADFREE = FALSE		Zero: freeing an object passes over slots marked
 *				bad after a read error
 *	DIRTY = FALSE		Kept: the pages uao_fill() makes are left clean
 *	KEEP = FALSE		NoLate: uao_fill() counts a clean page as there
 *				without making sure that it stays
 *
 * Left out: the credit of each CPU (TmpfsCredit.tla has it; a charge is one
 * step here), pages that are lent or replaced (the index keeps a page), that
 * memory is short, and whether anybody waits for ever.
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS Objs, N, Limit, Fillers,
	  PDFREE, REFUND, ATOMIC, BADFREE, DIRTY, KEEP

Idx == 1..N

VARIABLES
	pg,		\* [o][i]: "none", "clean", "dirty"
	busy,		\* [o][i]: "no", "in", "out"
	slot,		\* [o][i]: "none", "ok", "bad"
	cnt,		\* [o]: u_charged
	used,		\* the account's
	size,		\* [o]: u_bound
	life,		\* [o]: "open", "mapped" (closed), "dying", "freed"
	op,		\* [o]: what the holder of so_lock does
	kept,		\* [o]: indexes promised by a fill (ghost)
	late,		\* a fill of all ran out half way (ghost)
	saw		\* [o]: a fault has seen room (ATOMIC = FALSE)

vars == <<pg, busy, slot, cnt, used, size, life, op, kept, late, saw>>

Idle == [pc |-> "idle", all |-> FALSE, from |-> 1, at |-> 1,
	 missing |-> 0, paid |-> 0]

RECURSIVE Sum(_, _)
Sum(f, S) == IF S = {} THEN 0
	     ELSE LET x == CHOOSE x \in S : TRUE IN f[x] + Sum(f, S \ {x})

There(o, i) == pg[o][i] # "none" \/ slot[o][i] # "none"

Init ==
	/\ pg = [o \in Objs |-> [i \in Idx |-> "none"]]
	/\ busy = [o \in Objs |-> [i \in Idx |-> "no"]]
	/\ slot = [o \in Objs |-> [i \in Idx |-> "none"]]
	/\ cnt = [o \in Objs |-> 0]
	/\ used = 0
	/\ size = [o \in Objs |-> N]
	/\ life = [o \in Objs |-> "open"]
	/\ op = [o \in Objs |-> Idle]
	/\ kept = [o \in Objs |-> {}]
	/\ late = FALSE
	/\ saw = [o \in Objs |-> FALSE]

Alive(o) == life[o] \in {"open", "mapped"}

(* uao_get, a hole: past the limit it is SIGBUS, and nothing changes. *)
FaultNew(o, i) ==
	/\ Alive(o) /\ i <= size[o] /\ ~There(o, i)
	/\ IF ATOMIC THEN used < Limit ELSE saw[o]
	/\ \E s \in {"clean", "dirty"} : pg' = [pg EXCEPT ![o][i] = s]
	/\ cnt' = [cnt EXCEPT ![o] = @ + 1]
	/\ used' = used + 1
	/\ saw' = [saw EXCEPT ![o] = FALSE]
	/\ UNCHANGED <<busy, slot, size, life, op, kept, late>>

Look(o) ==
	/\ ~ATOMIC /\ Alive(o) /\ ~saw[o] /\ used < Limit
	/\ saw' = [saw EXCEPT ![o] = TRUE]
	/\ UNCHANGED <<pg, busy, slot, cnt, used, size, life, op, kept, late>>

(* uao_get, the page is in swap: the lock is let go while it is read. *)
PageIn(o, i) ==
	/\ Alive(o) /\ i <= size[o] /\ pg[o][i] = "none" /\ slot[o][i] = "ok"
	/\ pg' = [pg EXCEPT ![o][i] = "clean"]
	/\ busy' = [busy EXCEPT ![o][i] = "in"]
	/\ UNCHANGED <<slot, cnt, used, size, life, op, kept, late, saw>>

PageInDone(o, i) ==
	/\ busy[o][i] = "in"
	/\ busy' = [busy EXCEPT ![o][i] = "no"]
	/\ \/ UNCHANGED <<pg, slot>>
	   \/ /\ pg' = [pg EXCEPT ![o][i] = "none"]
	      /\ slot' = [slot EXCEPT ![o][i] = "bad"]
	/\ UNCHANGED <<cnt, used, size, life, op, kept, late, saw>>

Store(o, i) ==
	/\ Alive(o) /\ i <= size[o] /\ pg[o][i] = "clean" /\ busy[o][i] = "no"
	/\ pg' = [pg EXCEPT ![o][i] = "dirty"]
	/\ UNCHANGED <<busy, slot, cnt, used, size, life, op, kept, late, saw>>

(* The page daemon and a clean page: uvm_pagefree, uao_page_gone. *)
PdFree(o, i) ==
	/\ life[o] # "freed" /\ pg[o][i] = "clean" /\ busy[o][i] = "no"
	/\ pg' = [pg EXCEPT ![o][i] = "none"]
	/\ IF slot[o][i] = "none" /\ PDFREE
	   THEN /\ cnt' = [cnt EXCEPT ![o] = @ - 1]
		/\ used' = used - 1
	   ELSE UNCHANGED <<cnt, used>>
	/\ UNCHANGED <<busy, slot, size, life, op, kept, late, saw>>

(* A dirty one: the old slot is dropped, a new one is set, it is written. *)
PageOut(o, i) ==
	/\ life[o] # "freed" /\ pg[o][i] = "dirty" /\ busy[o][i] = "no"
	/\ slot' = [slot EXCEPT ![o][i] = "ok"]
	/\ busy' = [busy EXCEPT ![o][i] = "out"]
	/\ UNCHANGED <<pg, cnt, used, size, life, op, kept, late, saw>>

PageOutDone(o, i) ==
	/\ busy[o][i] = "out"
	/\ busy' = [busy EXCEPT ![o][i] = "no"]
	/\ \/ pg' = [pg EXCEPT ![o][i] = "none"] /\ UNCHANGED slot
	   \/ slot' = [slot EXCEPT ![o][i] = "none"] /\ UNCHANGED pg
	/\ UNCHANGED <<cnt, used, size, life, op, kept, late, saw>>

(* Wiring, swapoff: the slot goes, the page is dirty from now on. *)
DropSlot(o, i) ==
	/\ Alive(o) /\ pg[o][i] # "none" /\ busy[o][i] = "no"
	/\ slot[o][i] = "ok"
	/\ slot' = [slot EXCEPT ![o][i] = "none"]
	/\ pg' = [pg EXCEPT ![o][i] = "dirty"]
	/\ UNCHANGED <<busy, cnt, used, size, life, op, kept, late, saw>>

(* An index loses all it has: uao_dropswap, uvm_pagefree. *)
Clear(o, i, bad) ==
	LET stays == slot[o][i] = "bad" /\ ~bad IN
	/\ busy[o][i] = "no"
	/\ pg' = [pg EXCEPT ![o][i] = "none"]
	/\ slot' = [slot EXCEPT ![o][i] = IF stays THEN "bad" ELSE "none"]
	/\ IF There(o, i) /\ ~stays
	   THEN /\ cnt' = [cnt EXCEPT ![o] = @ - 1]
		/\ used' = used - 1
	   ELSE UNCHANGED <<cnt, used>>

(* ftruncate: the bound first, then page after page. *)
Resize(o) ==
	/\ life[o] = "open" /\ op[o].pc = "idle"
	/\ \E n \in 0..N :
		/\ n # size[o]
		/\ size' = [size EXCEPT ![o] = n]
		/\ IF n < size[o]
		   THEN op' = [op EXCEPT ![o] =
				[Idle EXCEPT !.pc = "trunc", !.at = n + 1]]
		   ELSE UNCHANGED op
		/\ kept' = [kept EXCEPT ![o] = {i \in @ : i <= n}]
	/\ UNCHANGED <<pg, busy, slot, cnt, used, life, late, saw>>

Trunc(o) ==
	/\ op[o].pc = "trunc"
	/\ IF op[o].at > N
	   THEN /\ op' = [op EXCEPT ![o] = Idle]
		/\ UNCHANGED <<pg, slot, cnt, used>>
	   ELSE /\ Clear(o, op[o].at, TRUE)
		/\ op' = [op EXCEPT ![o].at = @ + 1]
	/\ UNCHANGED <<busy, size, life, kept, late, saw>>

(* uao_fill, from some index up to the size.  First what must be missing. *)
Fill(o) ==
	/\ o \in Fillers /\ life[o] = "open" /\ op[o].pc = "idle"
	/\ \E all \in BOOLEAN, from \in 1..size[o] :
	   LET range == size[o] - from + 1
	       need == IF all /\ range > cnt[o] THEN range - cnt[o] ELSE 0 IN
		/\ used + need <= Limit
		/\ used' = used + need
		/\ op' = [op EXCEPT ![o] = [pc |-> "count", all |-> all,
			from |-> from, at |-> from, missing |-> 0,
			paid |-> need]]
	/\ UNCHANGED <<pg, busy, slot, cnt, size, life, kept, late, saw>>

(* uao_keep_locked *)
MakeStay(o, i) ==
	IF pg[o][i] = "clean" /\ slot[o][i] = "none"
	THEN pg' = [pg EXCEPT ![o][i] = "dirty"]
	ELSE UNCHANGED pg

FillCount(o) ==
	LET i == op[o].at IN
	/\ op[o].pc = "count"
	/\ IF i > size[o]
	   THEN /\ op' = [op EXCEPT ![o].pc = "charge"]
		/\ UNCHANGED pg
	   ELSE /\ op' = [op EXCEPT ![o].at = @ + 1,
			![o].missing = IF There(o, i) THEN @ ELSE @ + 1]
		/\ IF KEEP THEN MakeStay(o, i) ELSE UNCHANGED pg
	/\ UNCHANGED <<busy, slot, cnt, used, size, life, kept, late, saw>>

FillCharge(o) ==
	LET r == op[o]
	    need == IF r.missing > r.paid THEN r.missing - r.paid ELSE 0
	    room == Limit - used
	    got == IF need <= room THEN need ELSE IF r.all THEN 0 ELSE room IN
	/\ r.pc = "charge"
	/\ used' = used + got
	/\ op' = [op EXCEPT ![o].paid = @ + got, ![o].at = r.from,
		![o].pc = IF r.all /\ got < need THEN "refund" ELSE "make"]
	/\ UNCHANGED <<pg, busy, slot, cnt, size, life, kept, late, saw>>

FillMake(o) ==
	LET r == op[o]  i == r.at IN
	/\ r.pc = "make"
	/\ \/ /\ i > size[o]
	      /\ op' = [op EXCEPT ![o].pc = "refund"]
	      /\ kept' = [kept EXCEPT ![o] =
			IF r.all THEN @ \cup (r.from..size[o]) ELSE @]
	      /\ UNCHANGED <<pg, cnt, late>>
	   \/ /\ i <= size[o] /\ There(o, i)
	      /\ op' = [op EXCEPT ![o].at = @ + 1]
	      /\ IF DIRTY THEN MakeStay(o, i) ELSE UNCHANGED pg
	      /\ UNCHANGED <<cnt, kept, late>>
	   \/ /\ i <= size[o] /\ ~There(o, i) /\ r.paid > 0
	      /\ pg' = [pg EXCEPT ![o][i] = IF DIRTY THEN "dirty" ELSE "clean"]
	      /\ cnt' = [cnt EXCEPT ![o] = @ + 1]
	      /\ op' = [op EXCEPT ![o].at = @ + 1, ![o].paid = @ - 1]
	      /\ UNCHANGED <<kept, late>>
	   \/ /\ i <= size[o] /\ ~There(o, i) /\ r.paid = 0
	      /\ late' = (late \/ r.all)
	      /\ op' = [op EXCEPT ![o].pc = "refund"]
	      /\ UNCHANGED <<pg, cnt, kept>>
	   \/ /\ r.at > r.from		\* a signal, between two batches
	      /\ op' = [op EXCEPT ![o].pc = "refund"]
	      /\ UNCHANGED <<pg, cnt, kept, late>>
	/\ UNCHANGED <<busy, slot, used, size, life, saw>>

FillRefund(o) ==
	/\ op[o].pc = "refund"
	/\ used' = IF REFUND THEN used - op[o].paid ELSE used
	/\ op' = [op EXCEPT ![o] = Idle]
	/\ UNCHANGED <<pg, busy, slot, cnt, size, life, kept, late, saw>>

(* The last close; the last unmap, or both at once; uao_detach. *)
Close(o) ==
	/\ life[o] = "open" /\ op[o].pc = "idle"
	/\ \E l \in {"mapped", "dying"} : life' = [life EXCEPT ![o] = l]
	/\ kept' = [kept EXCEPT ![o] = {}]
	/\ UNCHANGED <<pg, busy, slot, cnt, used, size, op, late, saw>>

Unmap(o) ==
	/\ life[o] = "mapped" /\ \A i \in Idx : busy[o][i] # "in"
	/\ life' = [life EXCEPT ![o] = "dying"]
	/\ UNCHANGED <<pg, busy, slot, cnt, used, size, op, kept, late, saw>>

Die(o) ==
	/\ life[o] = "dying"
	/\ \/ /\ op[o].at <= N
	      /\ Clear(o, op[o].at, BADFREE)
	      /\ op' = [op EXCEPT ![o].at = @ + 1]
	      /\ UNCHANGED life
	   \/ /\ op[o].at > N
	      /\ life' = [life EXCEPT ![o] = "freed"]
	      /\ op' = [op EXCEPT ![o] = Idle]
	      /\ UNCHANGED <<pg, slot, cnt, used>>
	/\ UNCHANGED <<busy, size, kept, late, saw>>

Next == \E o \in Objs :
	\/ \E i \in Idx : \/ FaultNew(o, i) \/ PageIn(o, i) \/ PageInDone(o, i)
			  \/ Store(o, i) \/ PdFree(o, i) \/ PageOut(o, i)
			  \/ PageOutDone(o, i) \/ DropSlot(o, i)
	\/ Look(o) \/ Resize(o) \/ Trunc(o)
	\/ Fill(o) \/ FillCount(o) \/ FillCharge(o) \/ FillMake(o)
	\/ FillRefund(o) \/ Close(o) \/ Unmap(o) \/ Die(o)

Spec == Init /\ [][Next]_vars

Count == \A o \in Objs : cnt[o] = Cardinality({i \in Idx : There(o, i)})
Exact == used = Sum(cnt, Objs) + Sum([o \in Objs |-> op[o].paid], Objs)
Limited == used <= Limit
Zero == \A o \in Objs : life[o] = "freed" => cnt[o] = 0
Kept == \A o \in Objs : \A i \in kept[o] : There(o, i)
NoLate == ~late
=============================================================================
