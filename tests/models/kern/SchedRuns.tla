------------------------------ MODULE SchedRuns ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedRuns: what is learned from whole runs of one program that does the
 * same work each time, and what that costs (sys/kern/sched_home.c, where
 * CPUs count the time that programs wait for memory).
 *
 * There is a large cache and a faster clock.  The work needs the one, or does
 * better with the other.  A run takes some steps, one or many, and that isn't
 * known before.  Without all this each run would be where the cache is large,
 * so that is what "cost" is compared with: steps that work which needs the
 * cache spent elsewhere.  Runs that others disturb each time are left out.
 *
 * At the end of a run the place it was in and its speed are noted, unless
 * others disturbed it.  If nothing is known yet, a hint tells what to try
 * next: how much memory it had, or how long it waited for the cache.  The
 * hint may be wrong, for ever, or there is none.  With a speed for each place
 * the faster one is known.  A run that lasts for Budget steps is tried in the
 * other place for one step, and again after several times as many.  If there
 * is no hint and no trial, a whole run goes there once that is only a small
 * part of all so far, and again after several times as many if it is disturbed.
 *
 * What holds:
 * - First: the first run costs nothing if it is short.
 * - Cost: work that needs the cache spends one run at most where that is
 *   small, and then the rarer a step the longer it ran.
 * - Settled: once both speeds are known, runs begin at the right place.
 * - Finds: work that does better with the clock gets there in the end, if it
 *   is undisturbed at times.
 *
 * Each of these variants fails:
 *   StartFast = TRUE	First: unknown programs begin with the faster clock,
 *			as most do better there
 *   Compare = FALSE	Settled: a hint is believed for ever
 *   Budget = 1		Cost: short runs are tried as well
 *   Quiet = FALSE	Settled: what was measured while others ran counts
 *   Again = 0		Cost: a long run is tried all the time
 *   Share = 0		Finds: short runs without a hint stay where they are
 *)
EXTENDS Integers
CONSTANTS StartFast,	\* an unknown program begins with the faster clock
	Compare,	\* whole runs in both places are compared
	Budget,		\* steps before the first trial
	Quiet,		\* disturbed runs don't count
	Again,		\* so many times as many steps until the next trial
	Share,		\* so many times as long as a run before one goes
			\* elsewhere without a hint; 0: none does
	Long,		\* steps of a long run
	Runs		\* how many to look at for the cost
VARIABLES needs, hint, long,	\* what the work is like: constant
	where,		\* what is known: "none", "large", "fast"
	speed,		\* of a whole run in each place: 0, or what it was
	at, step, len,	\* this run: the place, steps so far and to go
	moved,		\* it was in both places
	loud,		\* it was disturbed
	due,		\* steps of all runs when a trial is due
	whole,		\* the same when a whole run is, or 0
	ran,		\* steps of all runs
	cost, runs
vars == <<needs, hint, long, where, speed, at, step, len, moved, loud, due,
    whole, ran, cost, runs>>
work == <<needs, hint, long>>

Places == {"large", "fast"}
Other(p) == IF p = "large" THEN "fast" ELSE "large"
Best == IF needs THEN "large" ELSE "fast"
Speed(p) == IF p = Best THEN 2 ELSE 1

Init ==
	/\ needs \in BOOLEAN /\ hint \in BOOLEAN /\ long \in BOOLEAN
	/\ where = "none" /\ speed = [p \in Places |-> 0]
	/\ at = "none" /\ step = 0 /\ len = 0 /\ moved = FALSE /\ loud = FALSE
	/\ due = Budget /\ whole = 0 /\ ran = 0 /\ cost = 0 /\ runs = 0

\* home_begin(): a place that was only tried gets a whole run for each.
Elsewhere ==
	/\ where = "none" /\ whole # 0 /\ ran >= whole /\ speed["fast"] = 0
Begin ==
	/\ at = "none" /\ runs < Runs
	/\ at' = IF Elsewhere THEN "fast"
		ELSE IF where = "none"
		THEN (IF StartFast THEN "fast" ELSE "large")
		ELSE IF where = "fast" /\ Compare /\ speed["large"] = 0
		THEN "large" ELSE where
	/\ step' = 0 /\ len' = IF long THEN Long ELSE 1
	/\ moved' = FALSE /\ loud' \in BOOLEAN /\ runs' = runs + 1
	/\ whole' = IF Elsewhere THEN ran * 4 ELSE whole
	/\ UNCHANGED <<work, where, speed, due, ran, cost>>

Pay(p) == IF needs /\ p = "fast" /\ ~loud THEN 1 ELSE 0
More == at # "none" /\ step < len

\* A step where it is.
Run ==
	/\ More
	/\ ~(at = "large" /\ ran >= due /\ (step # 0 \/ Budget = 1))
	/\ step' = step + 1 /\ ran' = ran + 1 /\ cost' = cost + Pay(at)
	/\ UNCHANGED <<work, where, speed, at, len, moved, loud, due,
	    whole, runs>>

\* home_try(): one step elsewhere, and it stays where it is faster.  A short
\* run is over before there is anything to compare with.
Try ==
	/\ More /\ at = "large" /\ ran >= due /\ (step # 0 \/ Budget = 1)
	/\ step' = step + 1 /\ ran' = ran + 1 /\ cost' = cost + Pay("fast")
	/\ due' = IF Again = 0 THEN ran + 1 ELSE (ran + 1) * Again
	/\ at' = Best /\ where' = Best /\ moved' = TRUE
	/\ speed' = [p \in Places |-> 0]
	/\ UNCHANGED <<work, len, loud, whole, runs>>

\* sched_home_exit()
End ==
	/\ at # "none" /\ step = len
	/\ LET counts == ~moved /\ (loud => ~Quiet)
	       \* Others take some of the cache: that may look slower or not.
	       seen == IF loud THEN {1, 2} ELSE {Speed(at)}
	   IN \E s \in seen :
		LET now == IF counts THEN [speed EXCEPT ![at] = s] ELSE speed
		    both == now["large"] # 0 /\ now["fast"] # 0
		IN /\ speed' = now
		   /\ whole' = IF counts /\ at = "large" /\ whole = 0
			THEN Share * len ELSE whole
		   /\ where' = IF Compare /\ both /\ now["large"] # now["fast"]
			THEN (IF now["large"] > now["fast"] THEN "large"
			    ELSE "fast")
			ELSE IF where = "none" /\ hint THEN "fast" ELSE where
	/\ at' = "none"
	/\ UNCHANGED <<work, step, len, moved, loud, due, ran, cost, runs>>

\* The cost is only looked at for some runs: then all goes on without it, and
\* trials are so rare that there is none.
Forget ==
	/\ at = "none" /\ runs = Runs
	/\ runs' = 1 /\ cost' = 0 /\ ran' = 0 /\
	   due' = Runs * Long + 1
	/\ whole' = IF whole = 0 THEN 0 ELSE Share
	/\ UNCHANGED <<work, where, speed, at, step, len, moved, loud>>

Next == Begin \/ Run \/ Try \/ End \/ Forget
Spec == Init /\ [][Next]_vars /\ WF_vars(Next) /\
    \* It isn't disturbed each time.
    SF_vars(Begin /\ ~loud') /\ SF_vars(Begin /\ ~loud' /\ at' = "large") /\
    SF_vars(Begin /\ ~loud' /\ at' = "fast")

TypeOK ==
	/\ where \in Places \cup {"none"} /\ at \in Places \cup {"none"}
	/\ speed \in [Places -> 0..2] /\ step \in 0..Long /\ len \in 0..Long
	/\ runs \in 0..Runs /\ cost \in 0..(Runs * Long)
First == runs = 1 /\ where = "none" /\ ~long => cost = 0
\* The numbers are those of the configuration without a variant.
Cost == cost <= (IF long THEN Long ELSE 1) +
    (IF ran <= 3 THEN 0 ELSE 1 + ran \div 12)
Settled ==
	speed["large"] # 0 /\ speed["fast"] # 0 /\ at # "none" /\ ~moved =>
	    at = Best
Finds == ~needs =>
    <>[](at # "none" /\ step = 0 => at = "fast")
==============================================================================
