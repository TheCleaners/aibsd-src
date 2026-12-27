------------------------------ MODULE SchedSwap ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedSwap: two programs that both do better with the one large cache, and
 * which of them gets it (home_swap() in sys/kern/sched_home.c).  SchedGuess
 * has what one program does alone.
 *
 * What a program gains is measured only while it is in the other group.  The
 * first few looks can say anything, and the mean of enough of them is right
 * but for a step.  Whoever comes first takes the cache, and is measured there
 * once more by a trial, which says too much: the cache is cold, and both lose
 * while they share the other one.  The other one gets it instead if its gain
 * is larger by a margin, and it has been measured enough.  What was measured is remembered for the next start, but only up to
 * a limit.  A third program may run beside them where the cache is large, for
 * a while.
 *
 * Not here: if the CPUs there are as fast or faster, one that has the cache by
 * chance leaves only if somebody waits for it (home_wanted).  Nor how soon the
 * cache changes hands: that one with few looks can lose it only saves time.
 *
 * What holds:
 * - Alone: nobody is sent to the cache while another one stays there.
 * - Quiet: if both gain the same, one that has been measured doesn't lose it
 *   to the other.
 * - Wins: if one gains much more, it gets the cache from the other, and does
 *   not have to wait until that one's time there is over.
 *
 * Each of these variants fails:
 *   Swap = FALSE	Wins: whoever is first keeps the cache
 *   Margin = 1		Quiet: the one that waits always looks a bit better
 *   Enough = FALSE	Quiet: the first looks say anything
 *   Apart = FALSE	Quiet, Wins: a trial makes the one that has the cache look
 *			better than it is
 *   Limit = 1		Quiet: more can be measured than remembered, so
 *			the one that was just started seems to gain less
 *   Third = FALSE	Alone: the cache is still shared after the swap
 *)
EXTENDS Integers
CONSTANTS Swap,		\* the cache can be taken from somebody
	Margin,		\* so much better
	Enough,		\* after enough looks at the one that wants it
	Apart,		\* a trial of the one that has it doesn't count for that
	Limit,		\* the largest gain that can be remembered
	Third		\* not if there is somebody else as well
VARIABLES starts, gain, mean, looks, place, third, alone, swaps
vars == <<starts, gain, mean, looks, place, third, alone, swaps>>

Progs == {1, 2}
Other(p) == 3 - p
Many == 2		\* so many looks are enough
Most == 3

Init ==
	/\ starts = 0
	/\ gain \in [Progs -> 0..Most] /\ mean = [p \in Progs |-> 0]
	/\ looks = [p \in Progs |-> 0]
	/\ place = [p \in Progs |-> "fast"]
	/\ third = FALSE /\ alone = TRUE /\ swaps = FALSE

Measured(p) == looks[p] = Many

Look(p) ==
	/\ place[p] = "fast"
	/\ looks' = [looks EXCEPT ![p] = IF @ < Many THEN @ + 1 ELSE @]
	/\ \E m \in 0..Most + 1 :
	   /\ looks'[p] = Many => m \in {gain[p], gain[p] + 1}
	   /\ mean' = [mean EXCEPT ![p] = m]
	/\ UNCHANGED <<starts, gain, place, third, alone, swaps>>

Go(p) ==
	/\ place[p] = "fast" /\ looks[p] > 0 /\ mean[p] > 0
	/\ place[Other(p)] = "fast" /\ ~third
	/\ place' = [place EXCEPT ![p] = "large"]
	/\ UNCHANGED <<starts, gain, mean, looks, third, alone, swaps>>

Take(p) ==
	/\ Swap /\ place[p] = "fast" /\ place[Other(p)] = "large"
	/\ looks[p] > 0 /\ (Enough => Measured(p))
	/\ mean[p] >= mean[Other(p)] + Margin
	/\ Third => ~third
	/\ place' = [q \in Progs |-> IF q = p THEN "large" ELSE "fast"]
	/\ alone' = (alone /\ ~third) 
	/\ swaps' = (swaps \/ Measured(Other(p)))
	/\ UNCHANGED <<starts, gain, mean, looks, third>>

(* A trial of the one that has the cache. *)
Try(p) ==
	/\ ~Apart /\ place[p] = "large"
	/\ looks' = [looks EXCEPT ![p] = Many]
	/\ mean' = [mean EXCEPT ![p] = gain[p] + 3]
	/\ UNCHANGED <<starts, gain, place, third, alone, swaps>>

(* The time there is over. *)
Back(p) ==
	/\ place[p] = "large" /\ place' = [place EXCEPT ![p] = "fast"]
	/\ UNCHANGED <<starts, gain, mean, looks, third, alone, swaps>>

(* It is started again, and begins with what is known of it. *)
Start(p) ==
	/\ Measured(p) /\ place[p] = "fast" /\ place[Other(p)] = "fast"
	/\ ~third /\ mean[p] > 0 /\ starts < 2 /\ starts' = starts + 1
	/\ mean' = [mean EXCEPT ![p] = IF @ > Limit THEN Limit ELSE @]
	/\ place' = [place EXCEPT ![p] = "large"]
	/\ UNCHANGED <<gain, looks, third, alone, swaps>>

Come ==
	/\ ~third /\ third' = TRUE
	/\ UNCHANGED <<starts, gain, mean, looks, place, alone, swaps>>
Leave ==
	/\ third /\ third' = FALSE
	/\ UNCHANGED <<starts, gain, mean, looks, place, alone, swaps>>

Next ==
	\/ \E p \in Progs : Look(p) \/ Go(p) \/ Take(p) \/ Back(p)
	     \/ Start(p) \/ Try(p)
	\/ Come \/ Leave
(*
 * That the time ends is only counted on for one that hasn't been measured
 * enough, as its first looks may have said too much: all others have to be
 * told apart without it.
 *)
Spec ==
	/\ Init /\ [][Next]_vars /\ WF_vars(Leave)
	/\ \A p \in Progs :
	   /\ SF_vars(Look(p)) /\ SF_vars(Go(p)) /\ SF_vars(Take(p))
	   /\ WF_vars(Back(p) /\ ~Measured(p))

Alone == alone /\ ~(place[1] = "large" /\ place[2] = "large")
Quiet == gain[1] = gain[2] => ~swaps
Wins ==
	\A p \in Progs : gain[p] >= gain[Other(p)] + Margin + 1
	    => []<>(place[p] = "large")
=============================================================================
