---------------------------- MODULE TmpfsCredit ----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * What a tmpfs has used of its limit, with some of it in the hands of each
 * CPU (tmpfs_mem_incr, tmpfs_mem_decr, tmpfs_mem_drain).
 *
 * "used" has everything given out, to files and to CPUs.  A CPU takes a chunk
 * more than it needs when there is plenty, and keeps some of what is given
 * back.  Before a request is refused all CPUs' credit goes back, with the
 * locks of all of them held, and it is tried once more under the same locks.
 *
 * Each step here is what happens with the locks held: that of the CPU, or
 * that and the one of the mount.
 *
 * Exact:	never more in files than the limit, and nothing is lost
 * Honest:	a request is refused only if at some moment while it ran the
 *		files had too much for it
 *
 * Variants, which break Honest:
 *	DRAIN = FALSE		no look at the others' credit
 *	ATONCE = FALSE		the credit is taken back from one CPU after the
 *				other: it can move, bit by bit, from one that is
 *				still to come to one that is done
 * and Exact:
 *	COUNTED = FALSE		what a CPU keeps isn't in "used"
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS CPUs, Threads, Limit, Chunk, Sizes,
	  DRAIN, ATONCE, COUNTED

VARIABLES
	used,		\* the mount's count
	credit,		\* each CPU's
	held,		\* what each thread has in files
	pc, size, cpu,	\* where each thread is, and its request
	todo,		\* CPUs it has still to drain
	excuse,		\* there was no room at some moment (ghost)
	refused		\* a refusal without one (ghost)

vars == <<used, credit, held, pc, size, cpu, todo, excuse, refused>>

RECURSIVE Sum(_, _)
Sum(f, S) == IF S = {} THEN 0
	     ELSE LET x == CHOOSE x \in S : TRUE IN f[x] + Sum(f, S \ {x})
Files == Sum(held, Threads)
Credits == Sum(credit, CPUs)
Plenty(s) == used + s + Chunk * 2 * Cardinality(CPUs) <= Limit

Init ==
	/\ used = 0
	/\ credit = [c \in CPUs |-> 0]
	/\ held = [t \in Threads |-> 0]
	/\ pc = [t \in Threads |-> "idle"]
	/\ size = [t \in Threads |-> 0]
	/\ cpu = [t \in Threads |-> CHOOSE c \in CPUs : TRUE]
	/\ todo = [t \in Threads |-> {}]
	/\ excuse = [t \in Threads |-> FALSE]
	/\ refused = FALSE

(* The ghost: every step may be the moment that excuses a refusal. *)
Note == excuse' = [t \in Threads |->
	IF pc'[t] = "idle" THEN FALSE
	ELSE excuse[t] \/ Sum(held', Threads) + size'[t] > Limit]

Ask(t) ==
	/\ pc[t] = "idle"
	/\ \E s \in Sizes, c \in CPUs :
		/\ size' = [size EXCEPT ![t] = s]
		/\ cpu' = [cpu EXCEPT ![t] = c]
	/\ pc' = [pc EXCEPT ![t] = "try"]
	/\ UNCHANGED <<used, credit, held, todo, refused>>

Try(t) ==
	LET c == cpu[t]  s == size[t]  last == pc[t] = "again" IN
	/\ pc[t] \in {"try", "again"}
	/\ \/ /\ credit[c] >= s
	      /\ credit' = [credit EXCEPT ![c] = @ - s]
	      /\ held' = [held EXCEPT ![t] = @ + s]
	      /\ pc' = [pc EXCEPT ![t] = "idle"]
	      /\ UNCHANGED <<used, todo, refused>>
	   \/ /\ credit[c] < s
	      /\ used + s <= Limit
	      /\ LET more == IF Plenty(s) THEN Chunk ELSE 0 IN
		 /\ used' = used + s + (IF COUNTED THEN more ELSE 0)
		 /\ credit' = [credit EXCEPT ![c] = @ + more]
	      /\ held' = [held EXCEPT ![t] = @ + s]
	      /\ pc' = [pc EXCEPT ![t] = "idle"]
	      /\ UNCHANGED <<todo, refused>>
	   \/ /\ credit[c] < s
	      /\ used + s > Limit
	      /\ IF last \/ ~DRAIN
		 THEN /\ pc' = [pc EXCEPT ![t] = "idle"]
		      /\ refused' = (refused \/ ~excuse[t])
		      /\ UNCHANGED todo
		 ELSE /\ pc' = [pc EXCEPT ![t] =
				IF ATONCE THEN "all" ELSE "drain"]
		      /\ todo' = [todo EXCEPT ![t] =
				IF ATONCE THEN {} ELSE CPUs]
		      /\ UNCHANGED refused
	      /\ UNCHANGED <<used, credit, held>>
	/\ UNCHANGED <<size, cpu>>

(* All locks held: what is left is what the files have. *)
All(t) ==
	LET s == size[t]  real == used - Credits IN
	/\ pc[t] = "all"
	/\ credit' = [c \in CPUs |-> 0]
	/\ pc' = [pc EXCEPT ![t] = "idle"]
	/\ IF real + s <= Limit
	   THEN /\ used' = real + s
		/\ held' = [held EXCEPT ![t] = @ + s]
		/\ UNCHANGED refused
	   ELSE /\ used' = real
		/\ refused' = (refused \/ ~excuse[t])
		/\ UNCHANGED held
	/\ UNCHANGED <<size, cpu, todo>>

Drain(t) ==
	/\ pc[t] = "drain"
	/\ IF todo[t] = {}
	   THEN /\ pc' = [pc EXCEPT ![t] = "again"]
		/\ UNCHANGED <<used, credit, todo>>
	   ELSE \E c \in todo[t] :
		/\ used' = used - credit[c]
		/\ credit' = [credit EXCEPT ![c] = 0]
		/\ todo' = [todo EXCEPT ![t] = @ \ {c}]
		/\ UNCHANGED pc
	/\ UNCHANGED <<held, size, cpu, refused>>

(* Files are given back on any CPU.  More than two chunks do not stay there. *)
Free(t) ==
	/\ pc[t] = "idle"
	/\ \E s \in Sizes, c \in CPUs :
		/\ held[t] >= s
		/\ held' = [held EXCEPT ![t] = @ - s]
		/\ LET n == credit[c] + s
		       back == IF n > 2 * Chunk THEN n - Chunk ELSE 0 IN
			/\ credit' = [credit EXCEPT ![c] = n - back]
			/\ used' = used - back
	/\ UNCHANGED <<pc, size, cpu, todo, refused>>

Next == \E t \in Threads : (Ask(t) \/ Try(t) \/ All(t) \/ Drain(t) \/ Free(t)) /\ Note
Spec == Init /\ [][Next]_vars

Exact == /\ Files <= Limit
	 /\ used = Files + Credits
Honest == ~refused
=============================================================================
