----------------------------- MODULE SchedSpread -----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedSpread: cores in groups that share a smaller cache, below one last
 * level cache.  Threads start in any group with an idle core, and stop, so
 * that one group can be full while another one is empty.  Then a thread that
 * runs goes to the other one.  Each thread decides for itself, at its tick.
 *
 * To move, a thread looks for a better group, takes the right to move, of
 * which there is one for each last level cache, looks again, and goes.  For a
 * moment all still see it where it was, and then nowhere: the core it left is
 * idle, and the other one is until it gets there.  So others may start on that
 * one, and it waits there until one of them stops or an idle core takes it.
 *
 * The right is free again after a time that is much longer than a move takes.
 * That this is so is assumed here (Late), the kernel doesn't check it.  If it
 * weren't, there would be more moves than needed, but nothing would be wrong.
 *
 * Groups 1 and 2 have equally fast cores, the ones of group 3 are slower.
 *
 * Not here: two threads on one core, priorities, and threads that wake each
 * other and would better stay together, see SchedPair.
 *
 * What holds:
 * - Settles: when no thread starts or stops any more, the moves end.
 * - Even: and then no group has two busy cores more than another one that is
 *   as fast.
 * - NoSlower: nobody goes to slower cores for a cache of its own.
 *
 * Each of these variants fails:
 *   Diff = 1		Settles: the odd thread goes back and forth
 *   Diff = 3		Even: two in one group stay there
 *   Right = FALSE	Settles: two leave at once, and come back at once
 *   Again = FALSE	Settles: what it saw before it had the right is old
 *   Late = FALSE	Settles: the right is given back before the thread has
 *			left, so the next one still sees it at its old place
 *   Same = FALSE	NoSlower
 *)
EXTENDS Integers, FiniteSets
CONSTANTS Diff,		\* so many more busy cores make a thread leave
	Right,		\* only one moves at a time
	Again,		\* it looks again when it has the right to move
	Late,		\* the right is not given back before it has arrived
	Same,		\* only to a group with equally fast cores
	Nthread,
	Changes		\* so often a thread starts or stops
VARIABLES where, step, dest, right, left, slower
vars == <<where, step, dest, right, left, slower>>

Threads == 1..Nthread
Groups == 1..3
Cores == 2
Fast(g) == g # 3

Busy(g) == Cardinality({t \in Threads : where[t] = g})

Better(t, g) ==
	/\ g # where[t]
	/\ Same => Fast(g) = Fast(where[t])
	/\ Busy(g) < Cores
	/\ Busy(where[t]) - Busy(g) >= Diff	\* with itself

Init ==
	/\ where = [t \in Threads |-> 0]	\* not running
	/\ step = [t \in Threads |-> "run"]
	/\ dest = [t \in Threads |-> 0]
	/\ right = 0
	/\ left = Changes
	/\ slower = FALSE

Start(t) ==
	/\ left > 0 /\ where[t] = 0 /\ step[t] = "run"
	/\ \E g \in Groups :
	   /\ Busy(g) < Cores
	   /\ where' = [where EXCEPT ![t] = g]
	/\ left' = left - 1
	/\ UNCHANGED <<step, dest, right, slower>>

Stop(t) ==
	/\ left > 0 /\ where[t] # 0 /\ step[t] = "run"
	/\ where' = [where EXCEPT ![t] = 0]
	/\ left' = left - 1
	/\ UNCHANGED <<step, dest, right, slower>>

Look(t) ==
	/\ where[t] # 0 /\ step[t] = "run"
	/\ \E g \in Groups :
	   /\ Better(t, g)
	   /\ dest' = [dest EXCEPT ![t] = g]
	/\ step' = [step EXCEPT ![t] = "looked"]
	/\ UNCHANGED <<where, right, left, slower>>

Take(t) ==
	/\ step[t] = "looked"
	/\ IF Right /\ right # 0
	   THEN /\ step' = [step EXCEPT ![t] = "run"]
		/\ UNCHANGED right
	   ELSE /\ step' = [step EXCEPT ![t] = "holds"]
		/\ right' = IF Right THEN t ELSE 0
	/\ UNCHANGED <<where, dest, left, slower>>

Free(t) == IF right = t THEN 0 ELSE right

Go(t) ==
	/\ step[t] = "holds"
	/\ IF Again /\ ~Better(t, dest[t])
	   THEN /\ step' = [step EXCEPT ![t] = "run"]
		/\ right' = Free(t)
	   ELSE /\ step' = [step EXCEPT ![t] = "leaves"]
		/\ UNCHANGED right
	/\ UNCHANGED <<where, dest, left, slower>>

(* Until then all others still see it there. *)
Leave(t) ==
	/\ step[t] = "leaves"
	/\ step' = [step EXCEPT ![t] = "moving"]
	/\ where' = [where EXCEPT ![t] = 0]
	/\ slower' = (slower \/ (Fast(where[t]) /\ ~Fast(dest[t])))
	/\ UNCHANGED <<dest, right, left>>

Arrive(t) ==
	/\ step[t] = "moving"
	/\ step' = [step EXCEPT ![t] = "run"]
	/\ right' = Free(t)
	/\ \E g \in Groups :
	   /\ Busy(g) < Cores
	   /\ g = dest[t] \/ Busy(dest[t]) = Cores	\* taken over
	   /\ where' = [where EXCEPT ![t] = g]
	/\ UNCHANGED <<dest, left, slower>>

Early ==
	/\ ~Late /\ right # 0
	/\ right' = 0
	/\ UNCHANGED <<where, step, dest, left, slower>>

Next ==
	\/ \E t \in Threads :
	   Start(t) \/ Stop(t) \/ Look(t) \/ Take(t) \/ Go(t) \/ Leave(t) \/
	   Arrive(t)
	\/ Early

Spec ==
	/\ Init /\ [][Next]_vars
	/\ \A t \in Threads :
	   WF_vars(Look(t)) /\ WF_vars(Take(t)) /\ WF_vars(Go(t)) /\
	   WF_vars(Leave(t)) /\ WF_vars(Arrive(t))

TypeOK ==
	/\ where \in [Threads -> 0..3] /\ dest \in [Threads -> 0..3]
	/\ step \in [Threads -> {"run", "looked", "holds", "leaves",
	    "moving"}]
	/\ right \in 0..Nthread /\ left \in 0..Changes /\ slower \in BOOLEAN
	/\ \A g \in Groups : Busy(g) <= Cores

NoSlower == ~slower
Settles == <>[](\A t \in Threads : step[t] # "moving")
Even == <>[](\A g, h \in Groups :
	Fast(g) = Fast(h) => Busy(g) - Busy(h) < 2)
=============================================================================
