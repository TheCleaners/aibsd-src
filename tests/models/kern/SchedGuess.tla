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
 * off.  A load that heats the CPUs there makes it slower ("stale"), and that
 * is what is known when the load is gone.  And something may slow all CPUs
 * ("limit"), which shows only in the group that is busy: the other one then
 * looks faster than it is.  If the clock was learned at such a time it is too
 * low when that is over ("low").
 *
 * The same file can be started for work that is done before anybody looks
 * ("quick"), again and again.  What is known then is from other work.
 *
 * What holds, once the program has come to its last phase and the looks are
 * right:
 * - Gains: one that gains, and is busy, is in the large cache again and
 *   again, and never away from it for ever.
 * - Leaves: one that loses is where the clock is fast from some time on.
 * - Forgets: and it isn't sent away from there when it is started again.
 * - Quick: one that is always gone before a look isn't sent to the large
 *   cache for ever, as nothing ever shows that it gains there.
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
 *   Cooler = FALSE	Gains: it was slow there under a load, so nothing runs
 *			there that would show that it is fast again
 *   Alike = FALSE	Leaves: the best clock of the idle group is compared
 *			with what the busy one runs at under a limit
 *   Renew = FALSE	Gains: the clock there is from a time under a limit, and
 *			nothing runs there that would show that it is faster
 *   Doubted = FALSE	Quick: what is remembered counts for ever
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
	Cooler,		\* without a load the clock is as fast as ever
	Alike,		\* now with now, or best with best
	Renew,		\* the clock is forgotten when nothing ran there for long
	Doubted,	\* what is remembered counts less with each use
	Fade,		\* what it waited there is forgotten
	Learned,	\* each guess is remembered
	LookFirst,	\* whether the large cache is free
	Claim		\* and nobody was sent there just now
VARIABLES limit, quick, belief, loads, kind, busy, place, old, clock, ranks, phases, wrongs, known, starts,
	other, others, alone
new == <<limit, quick, belief, loads>>
vars == <<limit, quick, belief, loads, kind, busy, place, old, clock, ranks, phases, wrongs, known, starts,
	other, others, alone>>

Kinds == {"gain", "both", "lose"}

Uses == 2

Init ==
	/\ limit \in BOOLEAN /\ quick = FALSE /\ belief = 0 /\ loads = 0
	/\ kind \in Kinds /\ busy = TRUE /\ place = "fast" /\ old = FALSE
	/\ clock \in {"unknown", "right"} /\ ranks \in BOOLEAN
	/\ phases = 0 /\ wrongs = 0 /\ known = FALSE /\ starts = 0
	/\ other = "no" /\ others = 0 /\ alone = TRUE

(* What the look says; a clock that seems too slow says no to everything. *)
Says(waits) == clock \notin {"slow", "stale"} /\ (clock = "low" => limit) /\ waits /\ ~old
Waits == kind # "lose"
(* The other clock looks so fast that a gain is seen where there is none. *)
Flatters == ~Alike /\ limit /\ clock = "right"

Free ==
	/\ (LookFirst => other # "there")
	/\ (Claim => other # "sent")

(* The sum of several looks: gone if one says no. *)
Go ==
	/\ ~quick /\ place = "fast" /\ busy /\ Free
	/\ \/ (Says(Waits) \/ Flatters) /\ UNCHANGED wrongs
	   \/ /\ ~Waits /\ Says(TRUE) /\ wrongs < Wrongs
	      /\ wrongs' = wrongs + 1
	/\ place' = "large" /\ alone' = (alone /\ other = "no")
	/\ known' = (Learned \/ known)
	/\ belief' = IF known' THEN Uses ELSE belief
	/\ UNCHANGED <<limit, quick, loads>>
	/\ UNCHANGED <<kind, busy, old, clock, ranks, phases, starts, other,
	    others>>

(* What is remembered is the mean of all looks, and those are on this side. *)
Mean ==
	/\ ~quick /\ place = "fast" /\ busy /\ ~Learned
	/\ (known # Says(Waits) \/ (known /\ belief # Uses))
	/\ known' = Says(Waits)
	/\ belief' = IF known' THEN Uses ELSE 0
	/\ UNCHANGED <<limit, quick, loads>>
	/\ UNCHANGED <<kind, busy, place, old, clock, ranks, phases, wrongs,
	    starts, other, others, alone>>

(* A trial says that it does gain there, see SchedKnown. *)
Shown ==
	/\ ~quick /\ place = "large" /\ busy /\ kind = "gain"
	/\ ~(known /\ belief = Uses)
	/\ known' = TRUE /\ belief' = Uses
	/\ UNCHANGED <<limit, quick, loads>>
	/\ UNCHANGED <<kind, busy, place, old, clock, ranks, phases, wrongs,
	    starts, other, others, alone>>

(* How long it still waits there, and that this was long ago. *)
Rest ==
	/\ ~quick /\ place = "large" /\ busy /\ old # (kind = "both")
	/\ old' = (kind = "both")
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, clock, ranks, phases, wrongs, known,
	    starts, other, others, alone>>
Faded ==
	/\ ~quick /\ Fade /\ place = "fast" /\ busy /\ old /\ old' = FALSE
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, clock, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

Back ==
	/\ ~quick /\ Expire /\ place = "large"
	/\ IF busy THEN Measured \/ ranks ELSE Lapse
	/\ place' = "fast"
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, old, clock, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

(* Something ran there for a moment, just after the CPU woke up. *)
Short ==
	/\ clock = "unknown" /\ ~Relearn /\ clock' = "slow"
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

(* The program runs there, long enough. *)
Clock ==
	/\ ~quick /\ place = "large" /\ busy
	/\ clock' = IF limit THEN "low" ELSE "right"
	/\ clock # clock' /\ ~(clock = "right" /\ limit)
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, ranks, phases, wrongs, known,
	    starts, other, others, alone>>

(* A load on all CPUs there comes and goes. *)
Load ==
	/\ clock = "right" /\ place = "fast" /\ loads < 1 /\ loads' = loads + 1
	/\ clock' = "stale"
	/\ UNCHANGED <<limit, quick, belief, kind, busy, place, old, ranks, phases,
	    wrongs, known, starts, other, others, alone>>
Cool ==
	/\ Cooler /\ clock = "stale" /\ clock' = "right"
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, ranks,
	    phases, wrongs, known, starts, other, others, alone>>

(* Nothing ran there for long.  That matters if what is known is wrong. *)
Renewed ==
	/\ Renew /\ clock = "low" /\ ~limit /\ place = "fast" /\ busy
	/\ clock' = "unknown"
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, ranks,
	    phases, wrongs, known, starts, other, others, alone>>

Phase ==
	/\ phases < Phases /\ phases' = phases + 1
	/\ kind' \in Kinds /\ busy' \in BOOLEAN /\ limit' \in BOOLEAN
	/\ quick' \in BOOLEAN /\ UNCHANGED <<belief, loads>>
	/\ UNCHANGED <<place, old, clock, ranks, wrongs, known, starts, other,
	    others, alone>>

(* Again from the start, where it is known to do well. *)
Start ==
	/\ quick \/ starts < Starts
	/\ starts' = IF quick THEN starts ELSE starts + 1
	/\ old' = FALSE
	/\ place' = IF known /\ Free THEN "large" ELSE "fast"
	/\ belief' = IF place' = "large" /\ Doubted /\ belief > 0
	   THEN belief - 1 ELSE belief
	/\ known' = (known /\ (Doubted => belief' > 0))
	/\ alone' = (alone /\ (place' = "large" => other = "no"))
	/\ UNCHANGED <<limit, quick, loads, kind, busy, clock, ranks, phases, wrongs,
	    other, others>>

Send ==
	/\ other = "no" /\ others < Others /\ place = "fast"
	/\ other' = "sent" /\ others' = others + 1
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, clock, ranks, phases, wrongs,
	    known, starts, alone>>
Arrive ==
	/\ other = "sent" /\ other' = "there"
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, clock, ranks, phases, wrongs,
	    known, starts, others, alone>>
Leave ==
	/\ other = "there" /\ other' = "no"
	/\ UNCHANGED <<limit, quick, belief, loads, kind, busy, place, old, clock, ranks, phases, wrongs,
	    known, starts, others, alone>>

Next == Renewed \/ Load \/ Cool \/ (quick /\ Start) \/ Go \/ Mean \/ Shown \/ Rest \/ Faded \/ Back \/ Short \/ Clock \/ Phase
	\/ Start \/ Send \/ Arrive \/ Leave
Spec == Init /\ [][Next]_vars /\ SF_vars(Go) /\ WF_vars(Mean) /\ SF_vars(Rest)
	/\ WF_vars(Faded) /\ WF_vars(Back) /\ WF_vars(Clock)
	/\ WF_vars(Cool) /\ WF_vars(Renewed) /\ SF_vars(quick /\ Start)
	/\ WF_vars(Arrive) /\ WF_vars(Leave)

Alone == alone
Gains == (<>[](kind = "gain" /\ busy /\ ~quick)) => ([]<>(place = "large"))
Quick == (<>[]quick) => (<>[](place = "fast"))
Leaves == (<>[](kind = "lose")) => (<>[](place = "fast"))
Forgets == (<>[](kind = "lose" /\ busy)) => (<>[]~known)
=============================================================================
