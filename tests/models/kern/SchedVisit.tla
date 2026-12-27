----------------------------- MODULE SchedVisit -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedVisit: one long run of a program that is where the clock is faster,
 * and shows that it waits for memory (home_watch() in sys/kern/sched_home.c).
 *
 * It needs the large cache all the time, or only in phases, or never.  Each
 * step the kernel sees if it needs the cache now, but only while it is where
 * that is small: with the large cache nothing tells whether it could do with
 * less.  So a need is only good for a visit, and each is Longer times as long
 * as the one before.  It is remembered for the next run, until the program is
 * back for Prove steps and hasn't shown it again.  That it did may be by
 * chance, so that it goes back all the same.  Trials are left out: a program
 * that is calm enough for one stays up to twice as long for that.
 *
 * What holds:
 * - Returns: no program is kept with the large cache for good.
 * - Stays: one that always needs it spends a few steps at most elsewhere.
 * - Known: and that is remembered from the first visit on.
 * - Forgets: of one without a need for so long it isn't.
 * - Rare: there are few moves.
 *
 * Each of these variants fails:
 *   Visit = FALSE	Returns: the first need is believed for ever
 *   Prove = 0		Known: it is taken for a program with phases
 *   Prove = 99		Forgets: it is never taken for one
 *   Longer = 1		Stays: it goes to and fro all the time
 *)
EXTENDS Integers
CONSTANTS Visit,	\* the first need is only good for a visit
	Prove,		\* steps after it to show the need again
	Longer,		\* each visit is so many times as long
	Apart,		\* steps between phases, at least
	Steps		\* of the run
VARIABLES always,	\* it needs the cache all the time: constant
	need,		\* it does so now
	calm,		\* steps without need since the last phase
	at,		\* "large", "fast"
	known,		\* it was found to do best with the large cache
	stay, back, left,	\* as in struct sched_fit
	step,
	cost,		\* steps with need where the cache is small
	moves
vars == <<always, need, calm, at, known, stay, back, left, step, cost, moves>>

Max(a, b) == IF a > b THEN a ELSE b

Init ==
	/\ always \in BOOLEAN /\ need = always /\ calm = Apart
	/\ at = "fast" /\ known = FALSE /\ stay = 0 /\ back = 0 /\ left = 0
	/\ step = 0 /\ cost = 0 /\ moves = 0

\* What the program does next: phases of any length.
Phase ==
	/\ need' \in (IF always THEN {TRUE}
	    ELSE IF need \/ calm >= Apart THEN BOOLEAN ELSE {FALSE})
	/\ calm' = IF need' THEN 0 ELSE IF calm < Apart THEN calm + 1 ELSE calm

\* It takes a moment to see the need.
Seen == left = 0 \/ step > left + 1

Return ==
	/\ at = "large" /\ Visit /\ step >= back
	/\ at' = "fast" /\ left' = step /\ moves' = moves + 1
	/\ UNCHANGED <<known, stay, back>>
Go ==
	/\ at = "fast" /\ need /\ Seen
	/\ at' = "large" /\ moves' = moves + 1
	/\ known' = TRUE
	/\ stay' = Max(stay * Longer, 2)
	/\ back' = step + stay'
	/\ UNCHANGED left
Rest ==
	/\ ~(at = "large" /\ Visit /\ step >= back) /\ ~(at = "fast" /\ need /\ Seen)
	/\ known' = (known /\ ~(at = "fast" /\ step - left >= Prove))
	/\ UNCHANGED <<at, stay, back, left, moves>>

Next ==
	/\ step < Steps /\ step' = step + 1
	/\ cost' = cost + (IF need /\ at = "fast" THEN 1 ELSE 0)
	/\ (Return \/ Go \/ Rest) /\ Phase /\ UNCHANGED always
Spec == Init /\ [][Next]_vars

TypeOK ==
	/\ need \in BOOLEAN /\ calm \in 0..Apart /\ at \in {"large", "fast"}
	/\ known \in BOOLEAN /\ stay \in Nat /\ back \in Nat /\ left \in 0..Steps
	/\ cost \in 0..Steps /\ moves \in 0..Steps
Returns == at = "large" => step <= back
Stays == always => cost <= 6
Known == always /\ moves >= 1 => known
\* The number is that of the configuration without a variant.
Forgets == at = "fast" /\ ~need /\ calm = Apart /\ step - left > 2 => ~known
Rare == moves <= 6
==============================================================================
