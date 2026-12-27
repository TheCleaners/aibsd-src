------------------------------ MODULE SchedPair ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * SchedPair: two threads that wake each other all the time, "a" and "b",
 * belong on cores that share a cache; all others are better off apart, see
 * SchedSpread.  Cores 1 to 3 share a cache, and so do 4 to 6.  Thread "c"
 * only computes, and may end.
 *
 * Who is woken by its partner goes to an idle core next to it, its own first.
 * Who runs at the end of its time slice goes where fewer neighbours are busy,
 * unless it is one of a pair.  "a" may be one that never sleeps, if what it
 * makes is always taken at once: so it isn't woken, and has to learn from the
 * wakeups it does itself that it is one.
 *
 * Not here: how the kernel finds out who is a pair, by counting for a tick;
 * moves that take a while; one that wakes several.  With three or more they
 * can take each other's cores without end, so the kernel moves each thread for
 * this reason only once in PAIR_MS.
 *
 * What holds:
 * - Together: as long as they talk, they end up on one cache.
 * - Settles: and then nobody moves any more.
 * - Even: when they stop to talk, they are spread like all others.
 *
 * Each of these variants fails:
 *   Near = FALSE	Together: each stays where it is.  Settles as well
 *   Both = FALSE	Settles and Together: "a", not known as one of a pair,
 *			leaves its busy neighbour, who follows it, and so on
 *   Own = FALSE	Settles: it changes the core with each wakeup
 *   Forget = FALSE	Even: they stay a pair for good
 *)
EXTENDS Integers, FiniteSets
CONSTANTS Near,		\* the one woken goes to its partner
	Both,		\* the one that wakes is known as one of a pair, too
	Own,		\* its own core comes first
	Forget		\* they aren't a pair any more when they stop to talk
VARIABLES core, st, pair, talk
vars == <<core, st, pair, talk>>

Threads == {"a", "b", "c"}
Cores == 1..6
Group(k) == (k + 2) \div 3
Other(t) == IF t = "a" THEN "b" ELSE "a"

Busy(k) == \E t \in Threads : core[t] = k /\ st[t] = "run"
\* The busy neighbours that thread t has on core k.
Next2(t, k) == Cardinality({u \in Threads \ {t} : st[u] = "run" /\
    core[u] # k /\ Group(core[u]) = Group(k)})
Idle == {k \in Cores : ~Busy(k)}

Init ==
	/\ core \in [Threads -> Cores]
	/\ \A t, u \in Threads : t # u => core[t] # core[u]
	/\ st = [t \in Threads |-> "run"]
	/\ pair = [t \in Threads |-> FALSE]
	/\ talk = TRUE

\* One of the two waits for the other one.  Both never do.
Sleep(t) ==
	/\ talk /\ st[t] = "run" /\ st[Other(t)] = "run"
	/\ st' = [st EXCEPT ![t] = "sleep"]
	/\ UNCHANGED <<core, pair, talk>>

\* Where the usual rules send thread t.
Usual(t) ==
	IF core[t] \in Idle THEN {core[t]}
	ELSE {k \in Idle : \A j \in Idle : Next2(t, k) <= Next2(t, j)}

Close(t) == {k \in Idle : Group(k) = Group(core[Other(t)])}

Place(t) ==
	IF ~Near \/ ~talk \/ Close(t) = {} THEN Usual(t)
	ELSE IF Own /\ core[t] \in Close(t) THEN {core[t]}
	ELSE IF ~Own /\ Close(t) # {core[t]} THEN Close(t) \ {core[t]}
	ELSE Close(t)

Wake(t) ==
	/\ st[t] = "sleep"
	/\ \E k \in Place(t) : core' = [core EXCEPT ![t] = k]
	/\ st' = [st EXCEPT ![t] = "run"]
	/\ pair' = IF ~talk THEN pair
		ELSE [pair EXCEPT ![t] = TRUE,
		    ![Other(t)] = @ \/ Both]
	/\ UNCHANGED talk

Spread(t) ==
	/\ st[t] = "run" /\ ~pair[t]
	/\ \E k \in Idle :
	   /\ Next2(t, k) < Next2(t, core[t])
	   /\ core' = [core EXCEPT ![t] = k]
	/\ UNCHANGED <<st, pair, talk>>

End ==
	/\ st["c"] = "run"
	/\ st' = [st EXCEPT !["c"] = "gone"]
	/\ UNCHANGED <<core, pair, talk>>

Stop ==
	/\ talk
	/\ talk' = FALSE
	/\ pair' = IF Forget THEN [t \in Threads |-> FALSE] ELSE pair
	/\ UNCHANGED <<core, st>>

Next == End \/ Stop \/ (\E t \in {"a", "b"} : Sleep(t) \/ Wake(t)) \/
    \E t \in Threads : Spread(t)

\* "a" need not sleep ever, but "b" does as long as they talk.
Fair ==
	/\ SF_vars(Sleep("b"))
	/\ \A t \in {"a", "b"} : WF_vars(Wake(t))
	/\ \A t \in Threads : SF_vars(Spread(t))
Spec == Init /\ [][Next]_vars /\ Fair

TypeOK ==
	/\ core \in [Threads -> Cores]
	/\ st \in [Threads -> {"run", "sleep", "gone"}]
	/\ pair \in [Threads -> BOOLEAN]
	/\ talk \in BOOLEAN
\* The kernel queues it when no core is idle; here there is always one.
Alone == \A t, u \in Threads :
    t # u /\ st[t] = "run" /\ st[u] = "run" => core[t] # core[u]

Together == <>[]talk => <>[](Group(core["a"]) = Group(core["b"]))
Settles == <>[][core' = core]_vars
Load(g) == Cardinality({t \in Threads : st[t] = "run" /\ Group(core[t]) = g})
Even == <>[](~talk => Load(1) - Load(2) \in -1..1)
==============================================================================
