----------------------------- MODULE SchedTrial -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedTrial: which of two last level caches a program belongs to, where
 * what the CPUs count doesn't always tell and a trial has to (home_fit(),
 * home_guess(), home_unsure() and home_tried() in sys/kern/sched_home.c).
 * SchedGuess.tla has the case that it does tell.
 *
 * A program gains from the larger cache or loses there.  Either the two
 * bounds agree about that ("clear"), or the lower one says no and the upper
 * one yes.  Then a trial compares both places.  But there may be no trial:
 * other programs want one, or have the other place ("turn").  And it may say
 * nothing each time, as other programs come and go ("works").  All of this
 * changes in phases.
 *
 * After trials that said nothing the middle of the two bounds decides, which
 * may be wrong either way ("guess").  But when the time for the next trial has
 * come ("due"), it is waited for again.
 *
 * A trial of the fast place that finds a program there wait too little, by
 * the upper bound, to gain from the cache is over at once ("plain"), and the
 * program stays: that doesn't take the third window, so it works if others
 * come and go meanwhile.
 *
 * Not here: the lower bound itself may be wrong.  Then a program that loses
 * goes to the larger cache, and what the trial finds is taken off the bound
 * (sf_told) for some time.  How often it goes is a matter of numbers.
 *
 * What holds, once the program has come to its last phase:
 * - Gains: one that gains is in the large cache again and again, if the
 *   counts tell or trials do.
 * - Leaves: one that loses is where the clock is fast from some time on,
 *   in the same cases.
 * - Ends: if nothing tells, it doesn't keep the large cache for ever.
 *
 * Each of these variants fails:
 *   Doubt = FALSE	Gains: no trial if the lower bound says no
 *   Late = FALSE	Leaves, Ends: when its time is over it waits for a
 *			trial, and there is none
 *   GiveUp = FALSE	Leaves, Ends: each trial says nothing, and it waits
 *			for the next one
 *   Chance = FALSE	Gains: once given up there is never another trial,
 *			and the middle says no
 *   Warm = FALSE	Leaves: CPUs that were idle are still slow when a trial
 *			is over, so the place where the program runs wins.  It
 *			doesn't if the clock is known, as a trial then is plain
 *			or the difference larger, and else there is no trial
 *   Again = FALSE	Leaves, Ends: an earlier trial counts for ever
 *)
EXTENDS Integers
CONSTANTS Phases,	\* how often everything changes
	Voids,		\* trials that say nothing until they are given up
	Doubt,		\* a trial if the bounds don't agree
	Late,		\* go back if there was no trial for some time
	GiveUp,		\* and if they say nothing
	Warm,		\* that the CPUs are slow at first decides no trial
	Chance,		\* but try again later
	Again		\* the time after a trial is limited too
VARIABLES guess, due, gains, clear, turn, works, place, time, tried, voids, phases
vars == <<guess, due, gains, clear, turn, works, place, time, tried, voids, phases>>
world == <<guess, gains, clear, turn, works, phases>>

Init ==
	/\ gains \in BOOLEAN /\ clear \in BOOLEAN
	/\ turn \in BOOLEAN /\ works \in BOOLEAN
	/\ guess \in BOOLEAN /\ due = TRUE
	/\ place = "fast" /\ time = "none" /\ tried = FALSE
	/\ voids = 0 /\ phases = 0

Phase ==
	/\ phases < Phases /\ phases' = phases + 1
	/\ gains' \in BOOLEAN /\ clear' \in BOOLEAN
	/\ turn' \in BOOLEAN /\ works' \in BOOLEAN
	/\ guess' \in BOOLEAN
	/\ UNCHANGED <<due, place, time, tried, voids>>

(* The time for the next trial comes; and if there was none, it is over. *)
Blind == voids > Voids /\ ~due
Due ==
	/\ Chance /\ Blind /\ due' = TRUE
	/\ UNCHANGED <<world, place, time, tried, voids>>
Missed ==
	/\ voids > Voids /\ due /\ place = "fast" /\ due' = FALSE
	/\ UNCHANGED <<world, place, time, tried, voids>>

(* The lower bound says yes; or trials were given up, and half way between
   the bounds may be a yes too. *)
Lower == clear /\ gains
Middle == ~clear /\ Blind /\ guess
Go ==
	/\ place = "fast" /\ (Lower \/ Middle)
	/\ place' = "large" /\ time' = "runs" /\ tried' = TRUE
	/\ UNCHANGED <<world, due, voids>>

(* Its time there is over, and then the time to wait for a trial. *)
Over ==
	/\ place = "large" /\ time = "runs" /\ (Again \/ voids # 0 \/ ~tried)
	/\ time' = "over" /\ UNCHANGED <<world, due, place, tried, voids>>
TooLate ==
	/\ Late /\ place = "large" /\ time = "over" /\ tried
	/\ tried' = FALSE /\ UNCHANGED <<world, due, place, time, voids>>
Back ==
	/\ place = "large" /\ time = "over" /\ ~tried
	/\ place' = "fast" /\ time' = "none"
	/\ UNCHANGED <<world, due, tried, voids>>

Unsure ==
	\/ Doubt /\ place = "fast" /\ ~clear /\ ~Blind
	\/ place = "large" /\ time = "over" /\ tried
Trial ==
	/\ turn /\ Unsure
	/\ IF works
	   THEN	LET large == gains \/ (~Warm /\ place = "large") IN
		/\ place' = IF large THEN "large" ELSE "fast"
		/\ time' = IF large THEN "runs" ELSE "none"
		/\ tried' = large
		/\ voids' = 0 /\ due' = TRUE
	   ELSE	/\ voids' = IF voids > Voids THEN voids ELSE voids + 1
		/\ due' = (voids' <= Voids)
		/\ tried' = (place = "large" /\ (~GiveUp \/ voids' <= Voids))
		\* The next one is some time later, and it stays until then.
		/\ time' = IF tried' THEN "runs" ELSE time
		/\ UNCHANGED place
	/\ UNCHANGED world

Plain ==
	/\ turn /\ place = "large" /\ time = "over" /\ tried
	/\ clear /\ ~gains
	/\ place' = "fast" /\ time' = "none" /\ tried' = FALSE /\ voids' = 0
	/\ due' = TRUE /\ UNCHANGED world

Next == Due \/ Missed \/ Plain \/ Phase \/ Go \/ Over \/ TooLate \/ Back \/ Trial
Spec == Init /\ [][Next]_vars /\ WF_vars(Go) /\ WF_vars(Over)
	/\ WF_vars(Due) /\ WF_vars(TooLate) /\ WF_vars(Back) /\ SF_vars(Trial)

Tells == clear \/ (turn /\ works)
Gains == (<>[](gains /\ Tells)) => ([]<>(place = "large"))
Leaves == (<>[](~gains /\ Tells)) => (<>[](place = "fast"))
Ends == (<>[](~Tells)) => ([]<>(place = "fast"))
=============================================================================
