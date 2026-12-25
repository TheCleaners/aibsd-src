------------------------------ MODULE KmemPages ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The pages of one kernel memory allocation that may sleep
 * (uvm_km_getpages in sys/uvm/uvm_km.c, used by uvm_km_kmem_alloc and
 * uvm_km_alloc; uvmpd_want_free in sys/uvm/uvm_pdaemon.c).
 *
 * An allocation takes its pages one by one.  If there are too few, it
 * gives back what it has, tells the page daemon how many it needs, and
 * sleeps with nothing.  From its second attempt on it takes the pages in
 * turn with others like it, so that two do not take half each time after
 * time.
 *
 * Pages are free, or in use for something the page daemon can reclaim
 * (cache), or held by an allocation.  A page free may go to the cache at
 * any time, a limited number of times.  The page daemon, once woken,
 * reclaims until its target is met or nothing is left, and wakes all.
 *
 * Checked: no page is lost (Conserved), nobody sleeps with pages in hand
 * (EmptyHanded), and every allocation that fits in memory is had in the
 * end (AllServed), each being freed some time later.
 *
 * Kept outside the tree, to fail: the pages kept while asleep, as in the
 * old code (Keep = TRUE: EmptyHanded, and without that AllServed); no
 * turn (Turn = FALSE: AllServed); the page daemon not told (Tell = FALSE:
 * AllServed).
 *)
EXTENDS Integers, FiniteSets, TLC

CONSTANTS Reqs, Need, Total, Target, Refills, Keep, Turn, Tell

(*
--algorithm KmemPages {
  variables
    free = 0; cache = Total;
    have = [r \in Reqs |-> 0];
    asleep = {};
    want = 0;		\* uvm_extrapages
    turn = "none";	\* the lock

  define {
    RECURSIVE Sum(_)
    Sum(S) == IF S = {} THEN 0
	      ELSE LET x == CHOOSE x \in S: TRUE IN have[x] + Sum(S \ {x})
    Conserved == free + cache + Sum(Reqs) = Total
    EmptyHanded == \A r \in asleep: have[r] = 0
    AllServed == <>(\A r \in Reqs: pc[r] = "Done")
    Max(a, b) == IF a > b THEN a ELSE b
  }

  fair process (r \in Reqs)
    variables again = FALSE;
  {
Try:	if (again /\ Turn) {
	  await turn = "none";
	  turn := self;
	};
Page:	while (have[self] < Need) {
	  if (free > 0) {
	    free := free - 1;
	    have[self] := have[self] + 1;
	  } else {
	    if (~Keep) {
	      free := free + have[self];
	      have[self] := 0;
	    };
	    if (turn = self) { turn := "none"; };
	    goto Tellpd;
	  }
	};
	if (turn = self) { turn := "none"; };
	goto Use;

Tellpd:	if (Tell) { want := Max(want, Need); };
Sleep:	again := TRUE;
	asleep := asleep \cup {self};
Woken:	await self \notin asleep;
	goto Try;

Use:	free := free + have[self];
	have[self] := 0;
  }

  fair process (pd = "pagedaemon")
    variables target = 0;
  {
Idle:	while (TRUE) {
	  await asleep # {};
	  target := Target + want;
	  want := 0;
Scan:	  while (free < target /\ cache > 0) {
	    cache := cache - 1;
	    free := free + 1;
	  };
	  asleep := {};
	}
  }

  process (user = "user")
    variables n = Refills;
  {
Fill:	while (n > 0) {
	  await free > 0;
	  n := n - 1;
	  free := free - 1;
	  cache := cache + 1;
	}
  }
}
*)
\* BEGIN TRANSLATION
VARIABLES free, cache, have, asleep, want, turn, pc

(* define statement *)
RECURSIVE Sum(_)
Sum(S) == IF S = {} THEN 0
          ELSE LET x == CHOOSE x \in S: TRUE IN have[x] + Sum(S \ {x})
Conserved == free + cache + Sum(Reqs) = Total
EmptyHanded == \A r \in asleep: have[r] = 0
AllServed == <>(\A r \in Reqs: pc[r] = "Done")
Max(a, b) == IF a > b THEN a ELSE b

VARIABLES again, target, n

vars == << free, cache, have, asleep, want, turn, pc, again, target, n >>

ProcSet == (Reqs) \cup {"pagedaemon"} \cup {"user"}

Init == (* Global variables *)
        /\ free = 0
        /\ cache = Total
        /\ have = [r \in Reqs |-> 0]
        /\ asleep = {}
        /\ want = 0
        /\ turn = "none"
        (* Process r *)
        /\ again = [self \in Reqs |-> FALSE]
        (* Process pd *)
        /\ target = 0
        (* Process user *)
        /\ n = Refills
        /\ pc = [self \in ProcSet |-> CASE self \in Reqs -> "Try"
                                        [] self = "pagedaemon" -> "Idle"
                                        [] self = "user" -> "Fill"]

Try(self) == /\ pc[self] = "Try"
             /\ IF again[self] /\ Turn
                   THEN /\ turn = "none"
                        /\ turn' = self
                   ELSE /\ TRUE
                        /\ turn' = turn
             /\ pc' = [pc EXCEPT ![self] = "Page"]
             /\ UNCHANGED << free, cache, have, asleep, want, again, target, n >>

Page(self) == /\ pc[self] = "Page"
              /\ IF have[self] < Need
                    THEN /\ IF free > 0
                               THEN /\ free' = free - 1
                                    /\ have' = [have EXCEPT ![self] = have[self] + 1]
                                    /\ pc' = [pc EXCEPT ![self] = "Page"]
                                    /\ turn' = turn
                               ELSE /\ IF ~Keep
                                          THEN /\ free' = free + have[self]
                                               /\ have' = [have EXCEPT ![self] = 0]
                                          ELSE /\ TRUE
                                               /\ UNCHANGED << free, have >>
                                    /\ IF turn = self
                                          THEN /\ turn' = "none"
                                          ELSE /\ TRUE
                                               /\ turn' = turn
                                    /\ pc' = [pc EXCEPT ![self] = "Tellpd"]
                    ELSE /\ IF turn = self
                               THEN /\ turn' = "none"
                               ELSE /\ TRUE
                                    /\ turn' = turn
                         /\ pc' = [pc EXCEPT ![self] = "Use"]
                         /\ UNCHANGED << free, have >>
              /\ UNCHANGED << cache, asleep, want, again, target, n >>

Tellpd(self) == /\ pc[self] = "Tellpd"
                /\ IF Tell
                      THEN /\ want' = Max(want, Need)
                      ELSE /\ TRUE
                           /\ want' = want
                /\ pc' = [pc EXCEPT ![self] = "Sleep"]
                /\ UNCHANGED << free, cache, have, asleep, turn, again, target, 
                                n >>

Sleep(self) == /\ pc[self] = "Sleep"
               /\ again' = [again EXCEPT ![self] = TRUE]
               /\ asleep' = (asleep \cup {self})
               /\ pc' = [pc EXCEPT ![self] = "Woken"]
               /\ UNCHANGED << free, cache, have, want, turn, target, n >>

Woken(self) == /\ pc[self] = "Woken"
               /\ self \notin asleep
               /\ pc' = [pc EXCEPT ![self] = "Try"]
               /\ UNCHANGED << free, cache, have, asleep, want, turn, again, 
                               target, n >>

Use(self) == /\ pc[self] = "Use"
             /\ free' = free + have[self]
             /\ have' = [have EXCEPT ![self] = 0]
             /\ pc' = [pc EXCEPT ![self] = "Done"]
             /\ UNCHANGED << cache, asleep, want, turn, again, target, n >>

r(self) == Try(self) \/ Page(self) \/ Tellpd(self) \/ Sleep(self)
              \/ Woken(self) \/ Use(self)

Idle == /\ pc["pagedaemon"] = "Idle"
        /\ asleep # {}
        /\ target' = Target + want
        /\ want' = 0
        /\ pc' = [pc EXCEPT !["pagedaemon"] = "Scan"]
        /\ UNCHANGED << free, cache, have, asleep, turn, again, n >>

Scan == /\ pc["pagedaemon"] = "Scan"
        /\ IF free < target /\ cache > 0
              THEN /\ cache' = cache - 1
                   /\ free' = free + 1
                   /\ pc' = [pc EXCEPT !["pagedaemon"] = "Scan"]
                   /\ UNCHANGED asleep
              ELSE /\ asleep' = {}
                   /\ pc' = [pc EXCEPT !["pagedaemon"] = "Idle"]
                   /\ UNCHANGED << free, cache >>
        /\ UNCHANGED << have, want, turn, again, target, n >>

pd == Idle \/ Scan

Fill == /\ pc["user"] = "Fill"
        /\ IF n > 0
              THEN /\ free > 0
                   /\ n' = n - 1
                   /\ free' = free - 1
                   /\ cache' = cache + 1
                   /\ pc' = [pc EXCEPT !["user"] = "Fill"]
              ELSE /\ pc' = [pc EXCEPT !["user"] = "Done"]
                   /\ UNCHANGED << free, cache, n >>
        /\ UNCHANGED << have, asleep, want, turn, again, target >>

user == Fill

Next == pd \/ user
           \/ (\E self \in Reqs: r(self))

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Reqs : WF_vars(r(self))
        /\ WF_vars(pd)

\* END TRANSLATION

=============================================================================
