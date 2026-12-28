------------------------------ MODULE CpuHeat ------------------------------
(*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 The aiBSD contributors
 *
 * sys/kern/kern_cpufreq.c, the ceiling from the temperature: who notices
 * that nobody watches the temperature any more?
 *
 * A thread looks at the temperature and sets a ceiling above the
 * firmware's.  Its samples come from the clock ticks of the busy CPUs.
 * It sleeps when they are all idle, and the first busy tick wakes it.  It
 * may not run for a long time, and a sensor may stop answering.  In each
 * case the firmware's ceiling has to hold again soon.  The ticks see to
 * that: they look at when the thread looked last, and report a sensor
 * that does not answer.  While the machine is suspended nobody looks, and
 * the firmware's ceiling holds from the start of the suspend.
 *
 * One step of the clock here is one sample (20 ms).  Limit stands for the
 * second that the thread has.  What the ceiling is does not matter here,
 * only whose it is (tests of the rule itself: cpufreq_heat.h).
 *)
EXTENDS Naturals

CONSTANTS
	Limit,		\* samples for which the thread may be silent
	Quiet,		\* looks without a sample before it sleeps
	CheckSeen,	\* a tick checks when the thread looked last
	CheckAsleep,	\* a tick wakes the sleeping thread
	ReportBad,	\* a tick reports a sensor that does not answer
	SleepGivesUp	\* a suspend gives the firmware its ceiling back

VARIABLES
	busy,		\* some CPU of the domain runs something
	good,		\* its sensor answers
	use,		\* cd_heat_use
	ok,		\* cd_heat_ok: the firmware's ceiling is off
	asleep,		\* cd_heat_asleep
	age,		\* samples since cd_heat_seen
	badage,		\* samples since cd_heat_bad
	fresh,		\* there is a sample from the last tick
	quiet,		\* looks without one
	pend,		\* the softint is scheduled
	susp,		\* cd_suspended
	risk		\* busy ticks without the firmware's ceiling since the
			\* thread last saw a temperature

vars == <<busy, good, use, ok, asleep, age, badage, fresh, quiet, pend, susp,
	  risk>>

Cap == Limit + 6
Inc(n) == IF n < Cap THEN n + 1 ELSE n

Init ==
	/\ busy = FALSE /\ good = TRUE /\ use = FALSE /\ ok = FALSE
	/\ asleep = FALSE /\ age = 0 /\ badage = Cap /\ fresh = FALSE
	/\ quiet = 0 /\ pend = FALSE /\ susp = FALSE /\ risk = 0

Env ==
	/\ \/ busy' = ~busy /\ UNCHANGED good
	   \/ good' = ~good /\ UNCHANGED busy
	/\ UNCHANGED <<use, ok, asleep, age, badage, fresh, quiet, pend, susp,
	       risk>>

(* cpufreq_domain_suspend, cpufreq_domain_resume *)
Suspend ==
	/\ susp' = ~susp
	/\ ok' = (ok /\ ~SleepGivesUp)
	/\ UNCHANGED <<busy, good, use, asleep, age, badage, fresh, quiet, pend,
	       risk>>

(* cpufreq_heat_decide, or the firmware's ceiling comes and goes *)
Switch ==
	/\ use' = ~use
	/\ ok' = FALSE
	/\ asleep' = FALSE
	/\ age' = 0
	/\ UNCHANGED <<busy, good, badage, fresh, quiet, pend, susp, risk>>

(* cpufreq_heat_sample; softints run before the next tick *)
Tick ==
	/\ ~pend
	/\ age' = Inc(age)
	/\ badage' = IF use /\ busy /\ ~good /\ ReportBad THEN 0 ELSE Inc(badage)
	/\ fresh' = (use /\ busy /\ good)
	/\ pend' = (use /\ busy /\
	       (\/ ~good /\ ReportBad
		\/ asleep /\ CheckAsleep
		\/ age > Limit /\ CheckSeen))
	/\ risk' = IF busy /\ ok THEN Inc(risk) ELSE 0
	/\ UNCHANGED <<busy, good, use, ok, asleep, quiet, susp>>

(* cpufreq_heat_check *)
Softint ==
	/\ pend
	/\ pend' = FALSE
	/\ IF ~use
	   THEN UNCHANGED <<ok, asleep, age>>
	   ELSE	/\ asleep' = FALSE
		/\ age' = IF asleep THEN 0 ELSE age
		/\ ok' = (ok /\ badage > Limit /\ (asleep \/ age <= Limit))
	/\ UNCHANGED <<busy, good, use, badage, fresh, quiet, susp, risk>>

(* cpufreq_heat_thread, one round *)
Look ==
	/\ use /\ ~asleep /\ ~susp
	/\ age' = 0
	/\ IF badage <= Limit
	   THEN ok' = FALSE /\ quiet' = 0 /\ UNCHANGED <<asleep, risk>>
	   ELSE IF fresh
	   THEN ok' = TRUE /\ quiet' = 0 /\ risk' = 0 /\ UNCHANGED asleep
	   ELSE /\ quiet' = IF quiet + 1 >= Quiet THEN 0 ELSE quiet + 1
		/\ asleep' = (quiet + 1 >= Quiet)
		/\ UNCHANGED <<ok, risk>>
	/\ UNCHANGED <<busy, good, use, badage, fresh, pend, susp>>

Next == Env \/ Suspend \/ Switch \/ Tick \/ Softint \/ Look

Spec == Init /\ [][Next]_vars /\ WF_vars(Tick) /\ WF_vars(Softint)
	/\ WF_vars(Look)

(*
 * A CPU never runs for long above the firmware's ceiling unwatched: the
 * thread's second, the tick that wakes it, and the two around the end.
 *)
Watched == risk <= Limit + 3

Asleep == susp => ~ok

(* And while there is something to watch, the thread does so. *)
Looks == <>[](use /\ busy /\ good /\ ~susp) => []<>(ok /\ risk = 0)
=============================================================================
