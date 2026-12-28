---------------------------- MODULE PowerProfile ----------------------------
(*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 The aiBSD contributors
 *
 * sys/kern/kern_power.c and what sys/kern/kern_cpufreq.c makes of it: the
 * profile that the administrator chooses, the AC adapter that decides under
 * "auto", and a task that acts on the profile in force.
 *
 * The administrator writes, adapters report, the machine sleeps and wakes
 * up, sensors come and go, all in any order and while the task runs.  When
 * nothing is under way any more, what was acted upon and what userland was
 * told is what is in force.
 *
 * The task looks at the profile, runs the hooks, then tells userland what it
 * saw.  A hook looks again by itself, and so does a clock domain that is
 * registered meanwhile (Reapply): what they act on may be newer than what the
 * task saw.  This is why the hooks run every time, even if the task sees the
 * profile that it saw the last time.
 *
 * The order between ceilings is part of it.  Rates are 1 to 4; the CPUs can
 * hold 2 for any length of time.
 *
 * Left out: why the machine is slower than it might be (kern.power.degraded),
 * more than one adapter or domain, how soon a sensor that stops answering is
 * noticed (CpuHeat.tla) and the hand-over to the hardware (CpuFreq.tla,
 * CpuFreqSleep.tla).
 *)
EXTENDS Naturals

CONSTANTS
	KeepChoice,	\* an adapter's report leaves the choice alone
	AlwaysHear,	\* it is recorded under an explicit choice, too
	ClearFirst,	\* the task may be enqueued again once it runs
	AlwaysHook,	\* the hooks run although the task saw nothing new
	ReportAwake,	\* the adapter's driver reports after a suspend
	SleepGivesUp,	\* a suspend gives the firmware its ceiling back
	LossGivesUp,	\* so does a sensor that goes away
	MinWins,	\* "not below" stands above power-saver's request
	HeatWins	\* the ceiling from the temperature holds for it, too

Profiles == {"saver", "balanced", "performance"}
Top == 4
Sustained == 2

Min(a, b) == IF a < b THEN a ELSE b
Max(a, b) == IF a > b THEN a ELSE b

VARIABLES
	ac,		\* the adapter is connected
	note,		\* its driver is about to say so
	src,		\* what it said last, power_sources
	asked,		\* what the administrator wrote last
	choice,		\* power_choice
	pend,		\* the task is enqueued
	phase,		\* what the task does next
	saw,		\* the profile it saw
	told,		\* what userland was told last
	applied,	\* the profile that the clock domain acts on
	asleep,		\* cd_suspended
	sensor,		\* there is a sensor for every CPU
	on,		\* cd_heat_on
	ok,		\* cd_heat_ok: the firmware's ceiling is replaced
	amin, amax,	\* the administrator's "not below" and "not above"
	fw		\* the firmware's ceiling

power == <<ac, note, src, asked, choice>>
task == <<pend, phase, saw, told>>
heat == <<sensor, on, ok>>
limits == <<amin, amax, fw>>
vars == <<power, task, applied, asleep, heat, limits>>

(* power_effective *)
Eff == IF choice # "auto" THEN choice
       ELSE IF src THEN "balanced" ELSE "saver"

Init ==
	/\ ac \in BOOLEAN /\ note = TRUE /\ src = TRUE
	/\ asked = "auto" /\ choice = "auto"
	/\ pend = FALSE /\ phase = "idle"
	/\ saw = "balanced" /\ told = "balanced" /\ applied = "balanced"
	/\ asleep = FALSE /\ sensor = FALSE /\ on = FALSE /\ ok = FALSE
	/\ amin = 0 /\ amax = Top /\ fw = Top

(* power_sysctl_profile *)
Choose ==
	/\ ~asleep
	/\ \E c \in Profiles \cup {"auto"} : asked' = c /\ choice' = c
	/\ pend' = TRUE
	/\ UNCHANGED <<ac, note, src, phase, saw, told, applied, asleep, heat,
	       limits>>

Plug ==
	/\ ac' = ~ac
	/\ note' = (note \/ ~asleep)
	/\ UNCHANGED <<src, asked, choice, task, applied, asleep, heat, limits>>

(* power_source_set *)
Report ==
	/\ note /\ ~asleep
	/\ note' = FALSE
	/\ src' = IF AlwaysHear \/ choice = "auto" THEN ac ELSE src
	/\ choice' = IF KeepChoice THEN choice ELSE "auto"
	/\ pend' = TRUE
	/\ UNCHANGED <<ac, asked, phase, saw, told, applied, asleep, heat,
	       limits>>

(* power_task *)
Look ==
	/\ pend /\ phase = "idle" /\ ~asleep
	/\ pend' = ~ClearFirst
	/\ saw' = Eff
	/\ phase' = IF AlwaysHook \/ Eff # told THEN "hook" ELSE "tell"
	/\ UNCHANGED <<power, told, applied, asleep, heat, limits>>

(* cpufreq_profile_apply, cpufreq_heat_decide *)
Apply ==
	/\ applied' = Eff
	/\ on' = (sensor /\ Eff = "performance")
	/\ ok' = (ok /\ on')

Hook ==
	/\ phase = "hook"
	/\ Apply
	/\ phase' = "tell"
	/\ UNCHANGED <<power, pend, saw, told, asleep, sensor, limits>>

Tell ==
	/\ phase = "tell"
	/\ told' = saw
	/\ phase' = "idle"
	/\ pend' = (pend /\ ClearFirst)
	/\ UNCHANGED <<power, saw, applied, asleep, heat, limits>>

(* A domain is registered, or the administrator gives a setting back *)
Reapply ==
	/\ ~asleep
	/\ Apply
	/\ UNCHANGED <<power, task, asleep, sensor, limits>>

(* cpufreq_domain_suspend, cpufreq_domain_resume *)
Sleep ==
	/\ ~asleep
	/\ asleep' = TRUE
	/\ ok' = (ok /\ ~SleepGivesUp)
	/\ UNCHANGED <<power, task, applied, sensor, on, limits>>

Wake ==
	/\ asleep
	/\ asleep' = FALSE
	/\ note' = (note \/ ReportAwake)
	/\ UNCHANGED <<ac, src, asked, choice, task, applied, heat, limits>>

(* cpufreq_sensor_attach, cpufreq_sensor_detach *)
SensorComes ==
	/\ ~sensor
	/\ sensor' = TRUE
	/\ on' = (Eff = "performance")
	/\ ok' = (ok /\ on')
	/\ UNCHANGED <<power, task, applied, asleep, limits>>

SensorGoes ==
	/\ sensor
	/\ sensor' = FALSE
	/\ on' = (on /\ ~LossGivesUp)
	/\ ok' = (ok /\ ~LossGivesUp)
	/\ UNCHANGED <<power, task, applied, asleep, limits>>

(* cpufreq_heat_thread has seen a temperature *)
Watch ==
	/\ on /\ sensor /\ ~asleep /\ fw < Top
	/\ ok' = TRUE
	/\ UNCHANGED <<power, task, applied, asleep, sensor, on, limits>>

Limit ==
	/\ amin' \in {0, 3}
	/\ amax' \in {1, Top}
	/\ fw' \in {1, 3, Top}
	/\ UNCHANGED <<power, task, applied, asleep, heat>>

Next == Choose \/ Plug \/ Report \/ Look \/ Hook \/ Tell \/ Reapply
	\/ Sleep \/ Wake \/ SensorComes \/ SensorGoes \/ Watch \/ Limit

Spec == Init /\ [][Next]_vars

(* cpufreq_limits; the temperature allows 3 *)
Heat == IF ok THEN 3 ELSE Top
Others == Min(amax, IF ok THEN Heat ELSE fw)
Saver ==
	IF applied # "saver" THEN Top
	ELSE IF MinWins THEN Max(Sustained, amin) ELSE Sustained
Ceil ==
	IF HeatWins \/ applied # "saver" THEN Min(Others, Saver) ELSE Saver

(* Nobody but the administrator changes the choice. *)
Chosen == choice = asked

(* Nothing under way: everybody has the profile in force. *)
Settled ==
	(~pend /\ phase = "idle" /\ ~note /\ ~asleep) =>
	    /\ src = ac
	    /\ applied = Eff
	    /\ told = Eff
	    /\ ok => Eff = "performance"

(* Above the firmware's ceiling only while somebody can watch. *)
Watched == ok => on /\ sensor /\ ~asleep

(*
 * No request brings the clock above another ceiling.  Power-saver keeps it
 * at what the CPUs can hold, unless the administrator wants more.
 *)
Order ==
	/\ Ceil <= amax
	/\ ~ok => Ceil <= fw
	/\ ok => Ceil <= Heat
	/\ (applied = "saver" /\ amin <= Sustained) => Ceil <= Sustained
	/\ amin <= Others => Ceil >= amin
=============================================================================
