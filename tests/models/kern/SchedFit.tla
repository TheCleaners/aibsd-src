------------------------------ MODULE SchedFit ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedFit: which last level cache a program runs best on, found by trying
 * (sys/kern/sched_home.c).
 *
 * A team, the threads of a program, has one of the options in Opts.  How
 * much each team gets done depends on where ALL of them are, which the
 * kernel doesn't know: "gain" is fixed but arbitrary.  The kernel tries
 * another option for one team at a time, measures before, during and
 * after, with noise, and settles on it only for a clear gain.  If the gain
 * is not clear the team may be left where it seemed better, to be tried
 * the other way round from there: a guess, like the place it began.  Between
 * trials a team may begin elsewhere, where the same program did well before
 * (sched_home_exec()), which can be plain wrong, and is no evidence for the
 * trials after it.  Meanwhile
 * programs change phase, sleep and exit, and CPUs are taken away from them.
 *
 * What holds:
 * - Allowed: a team only ever is where it may be.
 * - RealGain: each move that a trial settled made things better in sum.
 * - Bounded: so there is an end to them while the programs stay the same
 *   and nobody guesses.  The kernel guesses ever more rarely: a trial waits
 *   longer after each one, and longer still when it is settled.
 * - Sensible: no guess after a trial leaves a team where it is much worse.
 * - TrialEnds (SchedFit_live.cfg): a trial ends, whatever the team does.
 *
 * A trial may also end after its second window, if what the CPUs count there
 * says that the program doesn't need the larger cache.  That isn't a gain in
 * the sense of this model, as nothing is compared: SchedTrial.tla has it.
 *
 * The constants give the variants.  Each of these fails:
 *   Selfish = TRUE, Noise = Margin = 0	Bounded: two teams chase each other
 *   Margin = 1 (less than twice Noise)	RealGain
 *   WildGuess = TRUE			Sensible
 *   HintCounts = TRUE			RealGain
 *   NoReturn = TRUE, Flips = 1		RealGain: a change of phase is
 *					taken for a gain
 *   NoAbort = TRUE			RealGain
 *   OwnOnly = TRUE			RealGain
 *   ExitUnseen = TRUE, Exits = TRUE	RealGain
 *   NoDeadline = TRUE			TrialEnds
 *   SleepDeadline = TRUE		TrialEnds: a team that dozes off
 *					now and then never ends it
 *
 * With Flips = 2, RealGain fails as it is: a program that gets faster just
 * for the trial, and slower again right after, can't be told from one that
 * gains.  The kernel guards against that as far as it can: trials start at
 * random, and how many it wants depends on how much the program changes its
 * speed while nothing is tried, see home_decide().  Such a mistake is put
 * right by a later trial.
 *)
EXTENDS Integers, FiniteSets, TLC
CONSTANTS Teams, Opts, Vals, Noise, Margin, Flips, PhaseGain,
	Selfish,	\* look only at the team tried, not at the sum
	NoReturn,	\* compare A-B, not A-B-A
	NoDeadline,	\* a trial waits for its samples however long
	SleepDeadline,	\* the deadline is taken only while the team sleeps
	NoAbort,	\* a restriction doesn't end a running trial
	OwnOnly,	\* it ends only the trial of the team restricted
	Guesses,	\* how often a team is left where it seemed better
	Hints,		\* how often one is sent elsewhere without a trial
	HintCounts,	\* ... and the next trial takes that for its result
	WildGuess,	\* ... or just anywhere
	Exits,		\* teams may exit
	ExitUnseen	\* the exit of another team doesn't end a trial
VARIABLES gain, cfg, pc, who, home, m1, m2, asleep, allowed, flips, phase, moves, good, sane, guesses, restr, alive, hints
vars == <<gain, cfg, pc, who, home, m1, m2, asleep, allowed, flips, phase, moves, good, sane, guesses, restr, alive, hints>>

Cfgs == [Teams -> Opts]
RECURSIVE SumOf(_, _)
SumOf(f, S) == IF S = {} THEN 0 ELSE LET t == CHOOSE x \in S : TRUE IN f[t] + SumOf(f, S \ {t})
True(c, t) == IF Selfish THEN gain[c][t] ELSE SumOf(gain[c], alive)
Max(a, b) == IF a > b THEN a ELSE b
N == (0 - Noise) .. Noise
Meas(c, t, n) == True(c, t) + n + phase * PhaseGain

Init == /\ gain \in [Cfgs -> [Teams -> Vals]]
	/\ cfg = [t \in Teams |-> CHOOSE o \in Opts : TRUE]
	/\ pc = "settled" /\ who = CHOOSE t \in Teams : TRUE
	/\ home = CHOOSE o \in Opts : TRUE
	/\ m1 = 0 /\ m2 = 0 /\ asleep = {} /\ allowed = [t \in Teams |-> Opts]
	/\ flips = 0 /\ phase = 0 /\ moves = 0 /\ good = TRUE /\ sane = TRUE /\ guesses = 0 /\ restr = FALSE /\ alive = Teams /\ hints = 0

Start(t, o, n) ==
	/\ pc = "settled" /\ t \in alive /\ t \notin asleep /\ o \in allowed[t] \ {cfg[t]}
	/\ who' = t /\ home' = cfg[t] /\ m1' = Meas(cfg, t, n)
	/\ cfg' = [cfg EXCEPT ![t] = o] /\ pc' = "try"
	/\ UNCHANGED <<gain, m2, asleep, allowed, flips, phase, moves, good, sane, guesses, restr, alive>>

(* Keep option "new" for the team tried if it is clearly better than "old". *)
Decide(a, b, old, new) ==
	LET co == [cfg EXCEPT ![who] = old]  cn == [cfg EXCEPT ![who] = new]
	    ok == b > a + Margin IN
	\E guess \in {FALSE, ~ok /\ guesses < Guesses /\ (WildGuess \/ b > a)} :
	/\ pc' = "settled"
	/\ cfg' = IF ok \/ guess THEN cn ELSE co
	/\ guesses' = IF guess THEN guesses + 1 ELSE guesses
	/\ sane' = (sane /\ (guess => True(cn, who) > True(co, who) - 2 * Noise))
	/\ moves' = IF ok THEN moves + 1 ELSE moves
	/\ good' = (good /\ (ok => True(cn, who) > True(co, who)))
	/\ home' = home

(* Enough samples at the new place: go back to measure at home again. *)
Sampled(n) ==
	/\ pc = "try" /\ who \notin asleep
	/\ IF NoReturn
	   THEN Decide(m1, Meas(cfg, who, n), home, cfg[who]) /\ m2' = m2
	   ELSE /\ pc' = "back" /\ m2' = Meas(cfg, who, n)
		/\ home' = cfg[who] /\ cfg' = [cfg EXCEPT ![who] = home]
		/\ UNCHANGED <<moves, good, sane, guesses>>
	/\ UNCHANGED <<gain, who, m1, asleep, allowed, flips, phase, restr, alive>>

(* At home again; "home" now holds the option that was tried. *)
Again(n) ==
	/\ pc = "back" /\ who \notin asleep
	/\ Decide(Max(m1, Meas(cfg, who, n)), m2, cfg[who], home)
	/\ UNCHANGED <<gain, who, m1, m2, asleep, allowed, flips, phase, restr, alive>>

(* Too little measured in time: home, nothing learned.  By the clock, not by  *)
(* noticing that the team sleeps: one that dozes now and then never ends it. *)
Deadline ==
	/\ ~NoDeadline /\ pc # "settled" /\ (SleepDeadline => who \in asleep)
	/\ cfg' = IF pc = "try" THEN [cfg EXCEPT ![who] = home] ELSE cfg
	/\ pc' = "settled"
	/\ UNCHANGED <<gain, who, home, m1, m2, asleep, allowed, flips, phase, moves, good, sane, guesses, restr, alive>>

Sleep(t) == /\ t \notin asleep /\ asleep' = asleep \cup {t}
	/\ UNCHANGED <<gain, cfg, pc, who, home, m1, m2, allowed, flips, phase, moves, good, sane, guesses, restr, alive>>
Wake(t) == /\ t \in asleep /\ asleep' = asleep \ {t}
	/\ UNCHANGED <<gain, cfg, pc, who, home, m1, m2, allowed, flips, phase, moves, good, sane, guesses, restr, alive>>

(* Sent where it looks as if it would do better, right or wrong. *)
Hint(t, o) ==
	/\ hints < Hints /\ pc = "settled" /\ t \in alive
	/\ o \in allowed[t] \ {cfg[t]}
	/\ hints' = hints + 1 /\ cfg' = [cfg EXCEPT ![t] = o]
	/\ moves' = IF HintCounts THEN moves + 1 ELSE moves
	/\ good' = (good /\ (HintCounts => True(cfg', t) > True(cfg, t)))
	/\ UNCHANGED <<gain, pc, who, home, m1, m2, asleep, allowed, flips, phase, sane, guesses, restr, alive>>

(* Every program gets faster or slower for reasons of its own. *)
Phase == /\ flips < Flips /\ flips' = flips + 1 /\ phase' = 1 - phase
	/\ UNCHANGED <<gain, cfg, pc, who, home, m1, m2, asleep, allowed, moves, good, sane, guesses, restr, alive>>

(* The administrator forbids an option.  That may move the team, and what  *)
(* was measured of any other team no longer holds: a running trial ends.    *)
Restrict(t, o) ==
	/\ ~restr /\ restr' = TRUE /\ allowed[t] \ {o} # {}
	/\ allowed' = [allowed EXCEPT ![t] = @ \ {o}]
	/\ LET abort == pc # "settled" /\ ~NoAbort /\ (OwnOnly => who = t)
	       c == IF abort /\ pc = "try" THEN [cfg EXCEPT ![who] = home] ELSE cfg IN
	   /\ pc' = IF abort THEN "settled" ELSE pc
	   /\ cfg' = [c EXCEPT ![t] = IF @ # o THEN @ ELSE CHOOSE x \in allowed[t] \ {o} : TRUE]
	/\ UNCHANGED <<gain, who, home, m1, m2, asleep, flips, phase, moves, good, sane, guesses, alive>>

(* A team exits.  What it did is part of what was measured before.         *)
Exit(t) ==
	/\ Exits /\ t \in alive /\ alive' = alive \ {t}
	/\ LET abort == pc # "settled" /\ (ExitUnseen => who = t) IN
	   /\ pc' = IF abort THEN "settled" ELSE pc
	   /\ cfg' = IF abort /\ pc = "try" THEN [cfg EXCEPT ![who] = home] ELSE cfg
	/\ UNCHANGED <<gain, who, home, m1, m2, asleep, allowed, flips, phase, moves, good, sane, guesses, restr>>

Next == \/ (\E t \in Teams, o \in Opts, n \in N : Start(t, o, n)) /\ UNCHANGED hints
	\/ (\E n \in N : Sampled(n) \/ Again(n)) /\ UNCHANGED hints
	\/ (Deadline \/ Phase) /\ UNCHANGED hints
	\/ \E t \in Teams, o \in Opts : Hint(t, o)
	\/ (\E t \in Teams : Exit(t)) /\ UNCHANGED hints
	\/ (\E t \in Teams : Sleep(t) \/ Wake(t) \/ \E o \in Opts : Restrict(t, o)) /\ UNCHANGED hints
Fair == /\ WF_vars(Deadline /\ UNCHANGED hints) /\ WF_vars((\E n \in N : Sampled(n) \/ Again(n)) /\ UNCHANGED hints)
Spec == Init /\ [][Next]_vars /\ Fair

(* Only allowed places, always. *)
Allowed == \A t \in Teams : cfg[t] \in allowed[t]
(* A move was one for the better: so the sum rises with each and moves end. *)
RealGain == good
Bounded == moves < ((IF restr THEN 2 ELSE 1) + guesses + hints + Cardinality(Teams \ alive)) * Cardinality(Cfgs)
(* A guess can be wrong, but by no more than the noise explains. *)
Sensible == sane
TrialEnds == (pc # "settled") ~> (pc = "settled")
Constr == moves <= 4 * Cardinality(Cfgs)
=============================================================================
