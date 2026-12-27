----------------------------- MODULE SchedClock -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedClock: how fast the CPUs of two groups are, as the kernel finds out
 * by looking at them now and then (home_clocks() and home_speeds() in
 * sys/kern/sched_home.c).
 *
 * The CPUs of "f" are the faster ones.  Both are slow after a pause, and
 * slower while many of them are busy.  Programs come and go: at each look a
 * group is idle, or busy with one program, or crowded.  The best speed of a
 * group is taken from Sure looks in a row at one program that runs alone.
 * If it isn't known for both, a program goes and sees; if it is, and "f" is
 * not the faster one, nothing would run there any more to correct that.
 *
 * What holds:
 * - Right: once both are known, "f" is known to be faster.
 * - Learns: Sure looks at a program that runs alone are enough to know it.
 *
 * Each of these variants fails:
 *   Alone = FALSE	Right: "f" was only seen crowded, the other one alone
 *   Row = FALSE	Right: short programs with pauses only see slow CPUs
 *   Sure = 1		Right: the first look at "f" is at a slow CPU
 *)
EXTENDS Integers
CONSTANTS Alone,	\* only looks at a program that runs alone count
	Row,		\* only looks in a row count
	Sure,		\* so many of them
	Warm		\* looks at a busy group until it is at full speed
VARIABLES warm,		\* looks since the group was idle
	looks,		\* that count
	rate,		\* the best of those
	most,		\* what is known, 0: nothing
	alone		\* looks in a row at a program that runs alone
vars == <<warm, looks, rate, most, alone>>

Groups == {"f", "l"}
Max(a, b) == IF a > b THEN a ELSE b
Min(a, b) == IF a < b THEN a ELSE b

Speed(g, load, w) ==
	IF w < Warm THEN 1
	ELSE IF load = "crowd" THEN IF g = "f" THEN 3 ELSE 2
	ELSE IF g = "f" THEN 5 ELSE 4

Init ==
	/\ warm = [g \in Groups |-> 0] /\ looks = [g \in Groups |-> 0]
	/\ rate = [g \in Groups |-> 0] /\ most = [g \in Groups |-> 0]
	/\ alone = [g \in Groups |-> 0]

Idle(g) ==
	/\ warm' = [warm EXCEPT ![g] = 0]
	/\ alone' = [alone EXCEPT ![g] = 0]
	/\ looks' = [looks EXCEPT ![g] = IF Row THEN 0 ELSE @]
	/\ rate' = [rate EXCEPT ![g] = IF Row THEN 0 ELSE @]
	/\ UNCHANGED most

Busy(g, load) ==
	LET s == Speed(g, load, warm[g])
	    count == load = "one" \/ ~Alone
	    n == IF count THEN Min(looks[g] + 1, Sure) ELSE 0
	    r == Max(IF looks[g] = 0 THEN 0 ELSE rate[g], s)
	IN
	/\ warm' = [warm EXCEPT ![g] = Min(@ + 1, Warm)]
	/\ alone' = [alone EXCEPT ![g] =
	    IF load = "one" THEN Min(@ + 1, Sure) ELSE 0]
	/\ looks' = [looks EXCEPT ![g] = n]
	/\ rate' = [rate EXCEPT ![g] = r]
	/\ most' = [most EXCEPT ![g] =
	    IF @ # 0 THEN Max(@, s) ELSE IF n = Sure THEN r ELSE 0]

Next == \E g \in Groups : Idle(g) \/ \E load \in {"one", "crowd"} : Busy(g, load)
Spec == Init /\ [][Next]_vars

TypeOK ==
	/\ warm \in [Groups -> 0..Warm] /\ looks \in [Groups -> 0..Sure]
	/\ rate \in [Groups -> 0..5] /\ most \in [Groups -> 0..5]
	/\ alone \in [Groups -> 0..Sure]
Right == (most["f"] # 0 /\ most["l"] # 0) => most["f"] > most["l"]
Learns == \A g \in Groups : alone[g] = Sure => most[g] # 0
=============================================================================
