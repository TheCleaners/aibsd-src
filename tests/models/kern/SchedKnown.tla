----------------------------- MODULE SchedKnown -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedKnown: what the kernel remembers of a program from one start to the
 * next (the table home_known[] in sys/kern/sched_home.c), and what that costs.
 * SchedGuess has how a guess is made.
 *
 * The same file is started again and again.  It gains from the large cache,
 * or does other work that doesn't, and then it may be gone before anybody
 * looks ("quick").  What it does changes a few times.  If it is known, it
 * begins with the large cache, else a guess brings it there after a while.
 * After some time there it is checked by a trial, that takes it away from its
 * cache for a moment, and says whether it still gains.  Guesses and checks are
 * what costs.
 *
 * What is known has a trust, and looks that it is from.  Each start that uses
 * it lowers the trust, or halves the looks if there is no trust left.  A check
 * that confirms it gives the trust back, and so does a guess that says the
 * same as what was known before.  The more trust, the later the check.
 *
 * What holds:
 * - Rare: if it always gains, and was confirmed once, there are Trust starts
 *   for free after each that costs something, though it runs only for a
 *   short time.
 * - Forgets: a quick one that gains no longer isn't sent there for ever.
 * - Leaves: one that runs for long and gains no longer doesn't stay there.
 *
 * Each of these variants fails:
 *   Confirm = FALSE	Rare: a check that was passed changes nothing, so that
 *			what is known is soon forgotten
 *   Later = FALSE	Rare: each start is checked
 *   Falls = FALSE	Forgets: nothing shows that it was wrong
 *   Denied = FALSE	Leaves: a check that fails changes nothing
 *)
EXTENDS Integers
CONSTANTS Trust,	\* the most
	Confirm,	\* a check that is passed gives the trust back
	Later,		\* the more trust, the later the check
	Falls,		\* each use lowers it
	Denied,		\* a check that fails sends it away
	Changes		\* how often it does something else
VARIABLES gains, quick, long, trust, looks, seen, place, time, due, free,
	proven, changes
vars == <<gains, quick, long, trust, looks, seen, place, time, due, free,
	proven, changes>>

Most == 3		\* looks, in powers of two
Short == 2		\* so long does it run if not "long"

Init ==
	/\ gains = TRUE /\ quick = FALSE /\ long = FALSE
	/\ trust = 0 /\ looks = 0 /\ seen = FALSE
	/\ place = "none" /\ time = 0 /\ due = 1
	/\ free = 0		\* starts without cost since the last with it
	/\ proven = FALSE
	/\ changes = 0

(* It isn't running: something else may be done with the same file now. *)
Change ==
	/\ place = "none" /\ changes < Changes /\ changes' = changes + 1
	/\ gains' \in BOOLEAN
	/\ quick' \in BOOLEAN /\ (quick' => ~gains')
	/\ long' \in BOOLEAN /\ ~(quick' /\ long')
	/\ proven' = FALSE /\ free' = 0
	/\ UNCHANGED <<trust, looks, seen, place, time, due>>

Start ==
	/\ place = "none" /\ time' = 0
	/\ seen' = (looks > 0)
	/\ due' = IF Later THEN 2 ^ trust ELSE 1
	/\ IF looks > 0
	   THEN /\ place' = "large"
		/\ trust' = IF Falls /\ trust > 0 THEN trust - 1 ELSE trust
		/\ looks' = IF Falls /\ trust = 0 THEN looks - 1 ELSE looks
	   ELSE place' = "fast" /\ UNCHANGED <<trust, looks>>
	/\ UNCHANGED <<gains, quick, long, free, proven, changes>>

(* The clock.  A start is free if it ended without a guess or a check. *)
Run ==
	/\ place # "none" /\ ~quick
	/\ time < Short \/ (long /\ time < 2 ^ Trust)
	/\ ~(place = "fast" /\ gains)
	/\ place = "large" => time < due
	/\ time' = time + 1
	/\ UNCHANGED <<gains, quick, long, trust, looks, seen, place, due,
	    free, proven, changes>>

Guess ==
	/\ place = "fast" /\ ~quick /\ gains
	/\ place' = "guessed" /\ looks' = Most
	/\ trust' = IF seen /\ Confirm THEN Trust ELSE 0
	/\ proven' = (proven \/ seen) /\ seen' = TRUE
	/\ free' = -1
	/\ UNCHANGED <<gains, quick, long, time, due, changes>>

(* Where it is now it doesn't wait: that is remembered as well. *)
Unlearn ==
	/\ place = "fast" /\ ~quick /\ ~gains /\ looks > 0
	/\ looks' = 0 /\ trust' = 0
	/\ seen' = FALSE
	/\ UNCHANGED <<gains, quick, long, place, time, due, free, proven,
	    changes>>

Check ==
	/\ place = "large" /\ ~quick /\ time = due /\ (time < Short \/ long)
	/\ free' = -1
	/\ IF gains
	   THEN /\ place' = "guessed" /\ proven' = TRUE
		/\ IF Confirm THEN trust' = Trust /\ looks' = Most
		   ELSE UNCHANGED <<trust, looks>>
		/\ UNCHANGED seen
	   ELSE /\ UNCHANGED proven /\ seen' = FALSE
		/\ IF Denied THEN place' = "fast" /\ looks' = 0 /\ trust' = 0
		   ELSE UNCHANGED <<place, looks, trust>>
	/\ UNCHANGED <<gains, quick, long, time, due, changes>>

End ==
	/\ place # "none" /\ (quick \/ (~long /\
	   (time >= Short \/ place = "guessed")))
	/\ place' = "none"
	/\ free' = IF free < Trust THEN free + 1 ELSE free
	/\ UNCHANGED <<gains, quick, long, trust, looks, seen, time, due,
	    proven, changes>>

Next == Change \/ Start \/ Run \/ Guess \/ Unlearn \/ Check \/ End
Spec == Init /\ [][Next]_vars /\ WF_vars(Start) /\ WF_vars(Run)
	/\ WF_vars(Guess) /\ WF_vars(Unlearn) /\ WF_vars(Check) /\ WF_vars(End)

TypeOK ==
	/\ trust \in 0..Trust /\ looks \in 0..Most
	/\ place \in {"none", "fast", "large", "guessed"}
	/\ free \in -1..Trust

(* What costs something, after it was confirmed, comes after Trust others. *)
Rare == [][(proven /\ free' = -1 /\ free # -1) => free >= Trust]_vars
Forgets == (<>[]quick) => (<>[](place # "large"))
Leaves == (<>[](long /\ ~gains)) => (<>[](place # "large"))
=============================================================================
