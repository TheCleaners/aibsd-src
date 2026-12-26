---------------------------- MODULE SplLower ----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Lowering the interrupt priority level on amd64: spllower() and
 * mutex_spin_exit(), with Xspllower() and Xdoreti() behind them.
 *
 * An interrupt is taken between any two instructions while the CPU has
 * interrupts enabled.  If its level is above ci_ilevel its handler runs
 * at once, otherwise a bit in ci_ipending is set and whoever lowers the
 * level has to run it.  The level and the pending bits are one word,
 * but they are not read and written as one: the level is stored first,
 * then the pending bits are looked at in two parts.
 *
 * A pending bit may also be set by the thread itself (softint_trigger),
 * at a level that masks it.
 *
 * What has to hold: whenever the thread runs on with interrupts enabled
 * and the lowering is over, nothing that the level allows is pending;
 * and no handler runs that the level it interrupts would mask.
 *
 * Variants, each breaks NothingForgotten:
 *	STORE_FIRST = FALSE	the pending bits looked at before the store
 *	BOTH_PARTS = FALSE	only the first part looked at
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS
	a, b, c,	\* the sources
	Low, High,	\* sources whose bits are in the first, second part
	Lvl,		\* source -> its level, above 0
	MaxLvl,
	MaxIntr,	\* how many interrupts arrive in all
	STORE_FIRST,	\* FALSE: look first, store then (must fail)
	BOTH_PARTS	\* FALSE: forget the second part (must fail)

VARIABLES pc, ilevel, pending, ifl, target, left, masked

LvlDef == (a :> 1) @@ (b :> 3) @@ (c :> 2)

vars == <<pc, ilevel, pending, ifl, target, left, masked>>
Src == Low \cup High
Allowed(l) == {s \in Src : Lvl[s] > l}

Init ==
	/\ pc = "run" /\ ilevel = 0 /\ pending = {} /\ ifl = TRUE
	/\ target = 0 /\ left = MaxIntr /\ masked = FALSE

(* The handler of an interrupt, and Xdoreti: all that is pending and
   allowed at the interrupted level runs before the return.  Handlers
   raise and lower the level by the same rules; what matters to the
   interrupted code is the state they leave. *)
Interrupt(s) ==
	/\ ifl /\ left > 0
	/\ left' = left - 1
	/\ IF Lvl[s] > ilevel
	   THEN pending' = pending \ Allowed(ilevel)
	   ELSE pending' = pending \cup {s}
	/\ UNCHANGED <<pc, ilevel, ifl, target, masked>>

Raise(l) ==
	/\ pc = "run" /\ l > ilevel
	/\ ilevel' = l
	/\ UNCHANGED <<pc, pending, ifl, target, left, masked>>

Softint(s) ==
	/\ pc = "run" /\ left > 0 /\ Lvl[s] <= ilevel
	/\ left' = left - 1
	/\ pending' = pending \cup {s}
	/\ UNCHANGED <<pc, ilevel, ifl, target, masked>>

Lower(l) ==
	/\ pc = "run" /\ l < ilevel
	/\ target' = l
	/\ pc' = IF STORE_FIRST THEN "store" ELSE "test1"
	/\ UNCHANGED <<ilevel, pending, ifl, left, masked>>

Store ==
	/\ pc = "store"
	/\ ilevel' = target
	/\ pc' = IF STORE_FIRST THEN "test1" ELSE "run"
	/\ UNCHANGED <<pending, ifl, target, left, masked>>

Test(from, part, next) ==
	/\ pc = from
	/\ pc' = IF pending \cap part \cap Allowed(target) # {}
	         THEN "slow" ELSE next
	/\ UNCHANGED <<ilevel, pending, ifl, target, left, masked>>

After == IF STORE_FIRST THEN "run" ELSE "store"
Test1 == Test("test1", Low, IF BOTH_PARTS THEN "test2" ELSE After)
Test2 == Test("test2", High, After)

(* Xspllower(): interrupts off, the highest one, its handler, again. *)
SlowCli ==
	/\ pc = "slow"
	/\ ifl' = FALSE /\ pc' = "pick"
	/\ UNCHANGED <<ilevel, pending, target, left, masked>>

SlowPick ==
	/\ pc = "pick"
	/\ LET can == pending \cap Allowed(target) IN
	   IF can = {}
	   THEN /\ ilevel' = target /\ ifl' = TRUE /\ pc' = "run"
	        /\ UNCHANGED <<pending, target, left, masked>>
	   ELSE LET s == CHOOSE s \in can : \A t \in can : Lvl[t] <= Lvl[s]
	        IN /\ pending' = pending \ {s}
	           /\ masked' = (masked \/ Lvl[s] <= target)
	           /\ ilevel' = Lvl[s] /\ ifl' = TRUE /\ pc' = "slow"
	           /\ UNCHANGED <<target, left>>

Next ==
	\/ \E s \in Src : Interrupt(s) \/ Softint(s)
	\/ \E l \in 0..MaxLvl : Raise(l) \/ Lower(l)
	\/ Store \/ Test1 \/ Test2 \/ SlowCli \/ SlowPick

Spec == Init /\ [][Next]_vars /\ WF_vars(Store \/ Test1 \/ Test2 \/
	SlowCli \/ SlowPick)

NothingForgotten == pc = "run" => pending \cap Allowed(ilevel) = {}
NeverMasked == ~masked
LevelReached == pc = "run" => ifl
Ends == (pc # "run") ~> (pc = "run")
=============================================================================
