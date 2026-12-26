----------------------------- MODULE SchedGuess -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedGuess: which of two last level caches a program belongs to, told from
 * how long it waits for memory (home_guess() and home_fit() in
 * sys/kern/sched_home.c).
 *
 * The CPUs of one group are faster, those of the other share a larger cache.
 * A program has phases.  In a phase of the kind "gain" it does better where
 * the cache is large, in others it does not: either it waits for nothing
 * ("lose"), or as long in both places ("both").  Whether it waits shows
 * only where it is, and where the cache is large nothing shows whether it
 * would wait in the small one.  A look may be wrong a few times.  How long
 * it still waited with the large cache is remembered ("old") and counts
 * against going there.  How much slower the clock is there has to be learned
 * too, from programs that run there, and the first measurement can be far
 * off.
 *
 * What holds, once the program has come to its last phase and the looks are
 * right:
 * - Gains: one that gains, and is busy, is in the large cache again and
 *   again, and never away from it for ever.
 * - Leaves: one that loses is where the clock is fast from some time on.
 * - Forgets: and it isn't sent away from there when it is started again.
 *
 * and always:
 * - Alone: it only is sent to the large cache when nobody else is there or
 *   on the way.
 *
 * Each of these variants fails:
 *   Expire = FALSE	Leaves: the phase in which it gained is over, and there
 *			is nothing where it is now that shows it
 *   Lapse = FALSE	Leaves: it isn't busy any more, and only busy programs
 *			are looked at
 *   Measured = FALSE	Leaves: the firmware says nothing about which CPUs
 *			are faster, and so there is no way back
 *   Relearn = FALSE	Gains: the first measurement of the clock says that the
 *			large cache is never worth it, so nothing runs there
 *			and there is never a second one
 *   Fade = FALSE	Gains: what it waited there in an earlier phase
 *			counts for ever, as it never goes there again
 *   Learned = TRUE	Forgets: a guess is remembered as if it was shown
 *   LookFirst = FALSE	Alone
 *   Claim = FALSE	Alone: somebody else is on the way
 *)
EXTENDS Integers
CONSTANTS Phases,	\* how often it changes
	Wrongs,		\* how many looks are wrong
	Starts,		\* how often it is started again
	Others,		\* how often another program comes to the large cache
	Expire,		\* a guess is only for a time
	Lapse,		\* also for a program that isn't busy
	Measured,	\* the clocks count, not what the firmware says
	Relearn,	\* a short measurement of the clock isn't used
	Fade,		\* what it waited there is forgotten
	Learned,	\* each guess is remembered
	LookFirst,	\* whether the large cache is free
	Claim		\* and nobody was sent there just now
VARIABLES kind, busy, place, old, clock, ranks, phases, wrongs, known, starts,
	other, others, alone
vars == <<kind, busy, place, old, clock, ranks, phases, wrongs, known, starts,
	other, others, alone>>

Kinds == {"gain", "both", "lose"}

Init ==
	/\ kind \in Kinds /\ busy = TRUE /\ place = "fast" /\ old = FALSE
	/\ clock \in {"unknown", "right"} /\ ranks \in BOOLEAN
	/\ phases = 0 /\ wrongs = 0 /\ known = FALSE /\ starts = 0
	/\ other = "no" /\ others = 0 /\ alone = TRUE

(* What the look says; a clock that seems too slow says no to everything. *)
Says(waits) == clock # "slow" /\ waits /\ ~old
Waits == kind # "lose"

Free ==
	/\ (LookFirst => other # "there")
	/\ (Claim => other # "sent")

(* The sum of several looks: gone if one says no. *)
Go ==
	/\ place = "fast" /\ busy /\ Free
	/\ \/ Says(Waits) /\ UNCHANGED wrongs
	   \/ /\ ~Waits /\ Says(TRUE) /\ wrongs < Wrongs
	      /\ wrongs' = wrongs + 1
	/\ place' = "large" /\ alone' = (alone /\ other = "no")
	/\ known' = (Learned \/ known)
	/\ UNCHANGED <<kind, busy, old, clock, ranks, phases, starts, other,
	    others>>

(* What is remembered is the mean of all looks, and those are on this side. *)
Mean ==
	/\ place = "fast" /\ busy /\ ~Learned /\ known # Says(Waits)
	/\ known' = Says(Waits)
	/\ UNCHANGED <<kind, busy, place, old, clock, ranks, phases, wrongs,
	    starts, other, others, alone>>

(* How long it still waits there, and that this was long ago. *)
Rest ==
	/\ place = "large" /\ busy /\ old # (kind = "both")
	/\ old' = (kind = "both")
	/\ UNCHANGED <<kind, busy, place, clock, ranks, phases, wrongs, known,
	    starts, other, others, alone>>
Faded ==
	/\ Fade /\ place = "fast" /\ busy /\ old /\ old' = FALSE
	/\ UNCHANGED <<kind, busy, place, clock, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

Back ==
	/\ Expire /\ place = "large"
	/\ IF busy THEN Measured \/ ranks ELSE Lapse
	/\ place' = "fast"
	/\ UNCHANGED <<kind, busy, old, clock, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

(* Something ran there for a moment, just after the CPU woke up. *)
Short ==
	/\ clock = "unknown" /\ ~Relearn /\ clock' = "slow"
	/\ UNCHANGED <<kind, busy, place, old, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

(* The program runs there, long enough. *)
Clock ==
	/\ place = "large" /\ busy /\ clock # "right" /\ clock' = "right"
	/\ UNCHANGED <<kind, busy, place, old, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

Phase ==
	/\ phases < Phases /\ phases' = phases + 1
	/\ kind' \in Kinds /\ busy' \in BOOLEAN
	/\ UNCHANGED <<place, old, clock, ranks, wrongs, known, starts, other,
	    others, alone>>

(* Again from the start, where it is known to do well. *)
Start ==
	/\ starts < Starts /\ starts' = starts + 1 /\ old' = FALSE
	/\ place' = IF known /\ Free THEN "large" ELSE "fast"
	/\ alone' = (alone /\ (place' = "large" => other = "no"))
	/\ UNCHANGED <<kind, busy, clock, ranks, phases, wrongs, known, other,
	    others>>

Send ==
	/\ other = "no" /\ others < Others /\ place = "fast"
	/\ other' = "sent" /\ others' = others + 1
	/\ UNCHANGED <<kind, busy, place, old, clock, ranks, phases, wrongs,
	    known, starts, alone>>
Arrive ==
	/\ other = "sent" /\ other' = "there"
	/\ UNCHANGED <<kind, busy, place, old, clock, ranks, phases, wrongs,
	    known, starts, others, alone>>
Leave ==
	/\ other = "there" /\ other' = "no"
	/\ UNCHANGED <<kind, busy, place, old, clock, ranks, phases, wrongs,
	    known, starts, others, alone>>

Next == Go \/ Mean \/ Rest \/ Faded \/ Back \/ Short \/ Clock \/ Phase
	\/ Start \/ Send \/ Arrive \/ Leave
Spec == Init /\ [][Next]_vars /\ SF_vars(Go) /\ WF_vars(Mean) /\ SF_vars(Rest)
	/\ WF_vars(Faded) /\ WF_vars(Back) /\ WF_vars(Clock)
	/\ WF_vars(Arrive) /\ WF_vars(Leave)

Alone == alone
Gains == (<>[](kind = "gain" /\ busy)) => ([]<>(place = "large"))
Leaves == (<>[](kind = "lose")) => (<>[](place = "fast"))
Forgets == (<>[](kind = "lose" /\ busy)) => (<>[]~known)
=============================================================================
