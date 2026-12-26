---------------------------- MODULE VnodeCache ----------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The locks of the vnode cache (sys/kern/vfs_vnode.c).  A key belongs to a
 * chain, a chain to one of the locks.
 *
 * Getters look a key up, wait while the vnode is loading, and load it if
 * there is none; the load may fail.  Renamers move the file of one key to
 * another with a placeholder, as vcache_rekey_enter() and
 * vcache_rekey_exit() do.  Reclaimers take a vnode out.  A resizer changes
 * the table with all locks held.
 *
 * Unique	no key is in the table twice
 * Right	a getter ends with the vnode of the file it asked for
 * deadlock	nobody waits forever
 *
 * Each of these breaks something:
 * ORDERED = FALSE	a renamer locks its first key first: deadlock
 * WAKE = FALSE		whoever takes a loading vnode out doesn't wake those
 *			who wait for it: deadlock
 * AGAIN = FALSE	a getter that comes with a new vnode doesn't look
 *			again whether there is one by now: Unique
 * BOTH = FALSE		a renamer locks the new key only: Right
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Getters, Renamers, Reclaimers, Resizers,
    ORDERED, WAKE, AGAIN, BOTH

Keys == 1..3
LockOf(k) == IF k = 3 THEN 1 ELSE k	\* 1 and 3 share a lock
Locks == {1, 2}
Free == "free"
None == 0
MaxV == 6

(* --algorithm VnodeCache {
variables
	lock = [l \in Locks |-> Free];
	asleep = [l \in Locks |-> {}];
	\* The vnodes: in the table with their key, and their state.
	inTable = {};
	key = [v \in 1..MaxV |-> None];
	state = [v \in 1..MaxV |-> "unused"];
	owner = [v \in 1..MaxV |-> Free];	\* reference that stops reclaim
	next = 1;
	moving = FALSE;		\* the table is being changed
	bad = FALSE;

define {
	Find(k) == {v \in inTable : key[v] = k}
	Unique == \A k \in Keys : Cardinality(Find(k)) <= 1
	Right == ~bad
	Sleeping(p) == \E l \in Locks : p \in asleep[l]
}

macro acquire(l) { await lock[l] = Free; lock[l] := self; }
macro release(l) { lock[l] := Free; }
macro check(l, c) { bad := bad \/ moving \/ lock[l] /= self \/ ~(c); }

process (getter \in Getters)
variables want \in Keys, vn = None, lk = None;
{
g0:	lk := LockOf(want);
again:	acquire(lk);
look:	check(lk, \A x \in Find(want) : state[x] \in {"loading", "loaded"});
	if (Find(want) /= {}) {
		vn := CHOOSE x \in Find(want) : TRUE;
		if (state[vn] = "loading") {
			\* cv_wait(9)
			asleep[lk] := asleep[lk] \cup {self};
			release(lk);
			goto wait;
		} else {
			release(lk);
			goto done;
		}
	} else {
		release(lk);
	};
new:	if (next > MaxV) goto done;
	else {
		vn := next; next := next + 1;
		key[vn] := want; state[vn] := "loading"; owner[vn] := self;
	};
ins:	acquire(lk);
ins2:	check(lk, TRUE);
	if (AGAIN /\ Find(want) /= {}) {
		state[vn] := "dead"; key[vn] := None; owner[vn] := Free;
		release(lk);
		goto again;
	} else {
		inTable := inTable \cup {vn};
		release(lk);
	};
load:	acquire(lk);
load2:	check(lk, TRUE);
	either {
		state[vn] := "loaded"; owner[vn] := Free;
		asleep[lk] := {};
		release(lk);
	} or {
		inTable := inTable \ {vn};
		state[vn] := "dead"; owner[vn] := Free;
		if (WAKE) asleep[lk] := {};
		release(lk);
	};
	goto done;
wait:	await ~Sleeping(self);
	goto again;
done:	skip;
}

process (renamer \in Renamers)
variables from \in {1, 2}, to = 3 - from, f = None, ph = None,
    l1 = None, l2 = None;
{
r0:	if (~BOTH) { l1 := LockOf(to); l2 := l1; }
	else if (ORDERED /\ LockOf(to) < LockOf(from)) {
		l1 := LockOf(to); l2 := LockOf(from);
	} else {
		l1 := LockOf(from); l2 := LockOf(to);
	};
	\* The caller has a reference to the file, or there is nothing to do.
	if (\E x \in Find(from) : state[x] = "loaded" /\ owner[x] = Free
	    /\ next <= MaxV) {
		f := CHOOSE x \in Find(from) : TRUE;
		ph := next; next := next + 1;
		key[ph] := to; state[ph] := "loading";
		owner[ph] := self || owner[f] := self;
	} else goto rdone;
r1:	acquire(l1);
r2:	if (l2 /= l1) acquire(l2);
r3:	check(LockOf(to), TRUE);
	if (Find(to) /= {}) {
		state[ph] := "dead"; owner[ph] := Free || owner[f] := Free;
		lock := [x \in Locks |-> IF x \in {l1, l2} THEN Free ELSE lock[x]];
		goto rdone;
	} else {
		inTable := inTable \cup {ph};
		lock := [x \in Locks |-> IF x \in {l1, l2} THEN Free ELSE lock[x]];
	};
r4:	acquire(l1);
r5:	if (l2 /= l1) acquire(l2);
r6:	check(LockOf(to), lock[LockOf(from)] = self);
	key[f] := to;
	inTable := inTable \ {ph};
	state[ph] := "dead"; owner[ph] := Free || owner[f] := Free;
	if (WAKE) asleep[LockOf(to)] := {};
	lock := [x \in Locks |-> IF x \in {l1, l2} THEN Free ELSE lock[x]];
rdone:	skip;
}

process (reclaimer \in Reclaimers)
variables w = None, m = None;
{
c0:	either {
		with (x \in {y \in inTable : state[y] = "loaded" /\
		    owner[y] = Free}) {
			w := x; owner[x] := self; m := LockOf(key[x]);
		}
	} or goto cdone;
c1:	acquire(m);
c2:	check(m, key[w] /= None /\ LockOf(key[w]) = m);
	inTable := inTable \ {w};
	state[w] := "dead";
	owner[w] := Free;
	release(m);
cdone:	skip;
}

process (resizer \in Resizers)
{
z1:	acquire(1);
z2:	acquire(2);
z3:	moving := TRUE;
z4:	moving := FALSE;
	lock := [x \in Locks |-> Free];
}
} *)
\* BEGIN TRANSLATION
VARIABLES lock, asleep, inTable, key, state, owner, next, moving, bad, pc

(* define statement *)
Find(k) == {v \in inTable : key[v] = k}
Unique == \A k \in Keys : Cardinality(Find(k)) <= 1
Right == ~bad
Sleeping(p) == \E l \in Locks : p \in asleep[l]

VARIABLES want, vn, lk, from, to, f, ph, l1, l2, w, m

vars == << lock, asleep, inTable, key, state, owner, next, moving, bad, pc, 
           want, vn, lk, from, to, f, ph, l1, l2, w, m >>

ProcSet == (Getters) \cup (Renamers) \cup (Reclaimers) \cup (Resizers)

Init == (* Global variables *)
        /\ lock = [l \in Locks |-> Free]
        /\ asleep = [l \in Locks |-> {}]
        /\ inTable = {}
        /\ key = [v \in 1..MaxV |-> None]
        /\ state = [v \in 1..MaxV |-> "unused"]
        /\ owner = [v \in 1..MaxV |-> Free]
        /\ next = 1
        /\ moving = FALSE
        /\ bad = FALSE
        (* Process getter *)
        /\ want \in [Getters -> Keys]
        /\ vn = [self \in Getters |-> None]
        /\ lk = [self \in Getters |-> None]
        (* Process renamer *)
        /\ from \in [Renamers -> {1, 2}]
        /\ to = [self \in Renamers |-> 3 - from[self]]
        /\ f = [self \in Renamers |-> None]
        /\ ph = [self \in Renamers |-> None]
        /\ l1 = [self \in Renamers |-> None]
        /\ l2 = [self \in Renamers |-> None]
        (* Process reclaimer *)
        /\ w = [self \in Reclaimers |-> None]
        /\ m = [self \in Reclaimers |-> None]
        /\ pc = [self \in ProcSet |-> CASE self \in Getters -> "g0"
                                        [] self \in Renamers -> "r0"
                                        [] self \in Reclaimers -> "c0"
                                        [] self \in Resizers -> "z1"]

g0(self) == /\ pc[self] = "g0"
            /\ lk' = [lk EXCEPT ![self] = LockOf(want[self])]
            /\ pc' = [pc EXCEPT ![self] = "again"]
            /\ UNCHANGED << lock, asleep, inTable, key, state, owner, next, 
                            moving, bad, want, vn, from, to, f, ph, l1, l2, w, 
                            m >>

again(self) == /\ pc[self] = "again"
               /\ lock[lk[self]] = Free
               /\ lock' = [lock EXCEPT ![lk[self]] = self]
               /\ pc' = [pc EXCEPT ![self] = "look"]
               /\ UNCHANGED << asleep, inTable, key, state, owner, next, 
                               moving, bad, want, vn, lk, from, to, f, ph, l1, 
                               l2, w, m >>

look(self) == /\ pc[self] = "look"
              /\ bad' = (bad \/ moving \/ lock[lk[self]] /= self \/ ~((\A x \in Find(want[self]) : state[x] \in {"loading", "loaded"})))
              /\ IF Find(want[self]) /= {}
                    THEN /\ vn' = [vn EXCEPT ![self] = CHOOSE x \in Find(want[self]) : TRUE]
                         /\ IF state[vn'[self]] = "loading"
                               THEN /\ asleep' = [asleep EXCEPT ![lk[self]] = asleep[lk[self]] \cup {self}]
                                    /\ lock' = [lock EXCEPT ![lk[self]] = Free]
                                    /\ pc' = [pc EXCEPT ![self] = "wait"]
                               ELSE /\ lock' = [lock EXCEPT ![lk[self]] = Free]
                                    /\ pc' = [pc EXCEPT ![self] = "done"]
                                    /\ UNCHANGED asleep
                    ELSE /\ lock' = [lock EXCEPT ![lk[self]] = Free]
                         /\ pc' = [pc EXCEPT ![self] = "new"]
                         /\ UNCHANGED << asleep, vn >>
              /\ UNCHANGED << inTable, key, state, owner, next, moving, want, 
                              lk, from, to, f, ph, l1, l2, w, m >>

new(self) == /\ pc[self] = "new"
             /\ IF next > MaxV
                   THEN /\ pc' = [pc EXCEPT ![self] = "done"]
                        /\ UNCHANGED << key, state, owner, next, vn >>
                   ELSE /\ vn' = [vn EXCEPT ![self] = next]
                        /\ next' = next + 1
                        /\ key' = [key EXCEPT ![vn'[self]] = want[self]]
                        /\ state' = [state EXCEPT ![vn'[self]] = "loading"]
                        /\ owner' = [owner EXCEPT ![vn'[self]] = self]
                        /\ pc' = [pc EXCEPT ![self] = "ins"]
             /\ UNCHANGED << lock, asleep, inTable, moving, bad, want, lk, 
                             from, to, f, ph, l1, l2, w, m >>

ins(self) == /\ pc[self] = "ins"
             /\ lock[lk[self]] = Free
             /\ lock' = [lock EXCEPT ![lk[self]] = self]
             /\ pc' = [pc EXCEPT ![self] = "ins2"]
             /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                             bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

ins2(self) == /\ pc[self] = "ins2"
              /\ bad' = (bad \/ moving \/ lock[lk[self]] /= self \/ ~(TRUE))
              /\ IF AGAIN /\ Find(want[self]) /= {}
                    THEN /\ state' = [state EXCEPT ![vn[self]] = "dead"]
                         /\ key' = [key EXCEPT ![vn[self]] = None]
                         /\ owner' = [owner EXCEPT ![vn[self]] = Free]
                         /\ lock' = [lock EXCEPT ![lk[self]] = Free]
                         /\ pc' = [pc EXCEPT ![self] = "again"]
                         /\ UNCHANGED inTable
                    ELSE /\ inTable' = (inTable \cup {vn[self]})
                         /\ lock' = [lock EXCEPT ![lk[self]] = Free]
                         /\ pc' = [pc EXCEPT ![self] = "load"]
                         /\ UNCHANGED << key, state, owner >>
              /\ UNCHANGED << asleep, next, moving, want, vn, lk, from, to, f, 
                              ph, l1, l2, w, m >>

load(self) == /\ pc[self] = "load"
              /\ lock[lk[self]] = Free
              /\ lock' = [lock EXCEPT ![lk[self]] = self]
              /\ pc' = [pc EXCEPT ![self] = "load2"]
              /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                              bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

load2(self) == /\ pc[self] = "load2"
               /\ bad' = (bad \/ moving \/ lock[lk[self]] /= self \/ ~(TRUE))
               /\ \/ /\ state' = [state EXCEPT ![vn[self]] = "loaded"]
                     /\ owner' = [owner EXCEPT ![vn[self]] = Free]
                     /\ asleep' = [asleep EXCEPT ![lk[self]] = {}]
                     /\ lock' = [lock EXCEPT ![lk[self]] = Free]
                     /\ UNCHANGED inTable
                  \/ /\ inTable' = inTable \ {vn[self]}
                     /\ state' = [state EXCEPT ![vn[self]] = "dead"]
                     /\ owner' = [owner EXCEPT ![vn[self]] = Free]
                     /\ IF WAKE
                           THEN /\ asleep' = [asleep EXCEPT ![lk[self]] = {}]
                           ELSE /\ TRUE
                                /\ UNCHANGED asleep
                     /\ lock' = [lock EXCEPT ![lk[self]] = Free]
               /\ pc' = [pc EXCEPT ![self] = "done"]
               /\ UNCHANGED << key, next, moving, want, vn, lk, from, to, f, 
                               ph, l1, l2, w, m >>

wait(self) == /\ pc[self] = "wait"
              /\ ~Sleeping(self)
              /\ pc' = [pc EXCEPT ![self] = "again"]
              /\ UNCHANGED << lock, asleep, inTable, key, state, owner, next, 
                              moving, bad, want, vn, lk, from, to, f, ph, l1, 
                              l2, w, m >>

done(self) == /\ pc[self] = "done"
              /\ TRUE
              /\ pc' = [pc EXCEPT ![self] = "Done"]
              /\ UNCHANGED << lock, asleep, inTable, key, state, owner, next, 
                              moving, bad, want, vn, lk, from, to, f, ph, l1, 
                              l2, w, m >>

getter(self) == g0(self) \/ again(self) \/ look(self) \/ new(self)
                   \/ ins(self) \/ ins2(self) \/ load(self) \/ load2(self)
                   \/ wait(self) \/ done(self)

r0(self) == /\ pc[self] = "r0"
            /\ IF ~BOTH
                  THEN /\ l1' = [l1 EXCEPT ![self] = LockOf(to[self])]
                       /\ l2' = [l2 EXCEPT ![self] = l1'[self]]
                  ELSE /\ IF ORDERED /\ LockOf(to[self]) < LockOf(from[self])
                             THEN /\ l1' = [l1 EXCEPT ![self] = LockOf(to[self])]
                                  /\ l2' = [l2 EXCEPT ![self] = LockOf(from[self])]
                             ELSE /\ l1' = [l1 EXCEPT ![self] = LockOf(from[self])]
                                  /\ l2' = [l2 EXCEPT ![self] = LockOf(to[self])]
            /\ IF \E x \in Find(from[self]) : state[x] = "loaded" /\ owner[x] = Free
                  /\ next <= MaxV
                  THEN /\ f' = [f EXCEPT ![self] = CHOOSE x \in Find(from[self]) : TRUE]
                       /\ ph' = [ph EXCEPT ![self] = next]
                       /\ next' = next + 1
                       /\ key' = [key EXCEPT ![ph'[self]] = to[self]]
                       /\ state' = [state EXCEPT ![ph'[self]] = "loading"]
                       /\ owner' = [owner EXCEPT ![ph'[self]] = self,
                                                 ![f'[self]] = self]
                       /\ pc' = [pc EXCEPT ![self] = "r1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "rdone"]
                       /\ UNCHANGED << key, state, owner, next, f, ph >>
            /\ UNCHANGED << lock, asleep, inTable, moving, bad, want, vn, lk, 
                            from, to, w, m >>

r1(self) == /\ pc[self] = "r1"
            /\ lock[l1[self]] = Free
            /\ lock' = [lock EXCEPT ![l1[self]] = self]
            /\ pc' = [pc EXCEPT ![self] = "r2"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

r2(self) == /\ pc[self] = "r2"
            /\ IF l2[self] /= l1[self]
                  THEN /\ lock[l2[self]] = Free
                       /\ lock' = [lock EXCEPT ![l2[self]] = self]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = "r3"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

r3(self) == /\ pc[self] = "r3"
            /\ bad' = (bad \/ moving \/ lock[(LockOf(to[self]))] /= self \/ ~(TRUE))
            /\ IF Find(to[self]) /= {}
                  THEN /\ state' = [state EXCEPT ![ph[self]] = "dead"]
                       /\ owner' = [owner EXCEPT ![ph[self]] = Free,
                                                 ![f[self]] = Free]
                       /\ lock' = [x \in Locks |-> IF x \in {l1[self], l2[self]} THEN Free ELSE lock[x]]
                       /\ pc' = [pc EXCEPT ![self] = "rdone"]
                       /\ UNCHANGED inTable
                  ELSE /\ inTable' = (inTable \cup {ph[self]})
                       /\ lock' = [x \in Locks |-> IF x \in {l1[self], l2[self]} THEN Free ELSE lock[x]]
                       /\ pc' = [pc EXCEPT ![self] = "r4"]
                       /\ UNCHANGED << state, owner >>
            /\ UNCHANGED << asleep, key, next, moving, want, vn, lk, from, to, 
                            f, ph, l1, l2, w, m >>

r4(self) == /\ pc[self] = "r4"
            /\ lock[l1[self]] = Free
            /\ lock' = [lock EXCEPT ![l1[self]] = self]
            /\ pc' = [pc EXCEPT ![self] = "r5"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

r5(self) == /\ pc[self] = "r5"
            /\ IF l2[self] /= l1[self]
                  THEN /\ lock[l2[self]] = Free
                       /\ lock' = [lock EXCEPT ![l2[self]] = self]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = "r6"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

r6(self) == /\ pc[self] = "r6"
            /\ bad' = (bad \/ moving \/ lock[(LockOf(to[self]))] /= self \/ ~((lock[LockOf(from[self])] = self)))
            /\ key' = [key EXCEPT ![f[self]] = to[self]]
            /\ inTable' = inTable \ {ph[self]}
            /\ state' = [state EXCEPT ![ph[self]] = "dead"]
            /\ owner' = [owner EXCEPT ![ph[self]] = Free,
                                      ![f[self]] = Free]
            /\ IF WAKE
                  THEN /\ asleep' = [asleep EXCEPT ![LockOf(to[self])] = {}]
                  ELSE /\ TRUE
                       /\ UNCHANGED asleep
            /\ lock' = [x \in Locks |-> IF x \in {l1[self], l2[self]} THEN Free ELSE lock[x]]
            /\ pc' = [pc EXCEPT ![self] = "rdone"]
            /\ UNCHANGED << next, moving, want, vn, lk, from, to, f, ph, l1, 
                            l2, w, m >>

rdone(self) == /\ pc[self] = "rdone"
               /\ TRUE
               /\ pc' = [pc EXCEPT ![self] = "Done"]
               /\ UNCHANGED << lock, asleep, inTable, key, state, owner, next, 
                               moving, bad, want, vn, lk, from, to, f, ph, l1, 
                               l2, w, m >>

renamer(self) == r0(self) \/ r1(self) \/ r2(self) \/ r3(self) \/ r4(self)
                    \/ r5(self) \/ r6(self) \/ rdone(self)

c0(self) == /\ pc[self] = "c0"
            /\ \/ /\ \E x \in         {y \in inTable : state[y] = "loaded" /\
                              owner[y] = Free}:
                       /\ w' = [w EXCEPT ![self] = x]
                       /\ owner' = [owner EXCEPT ![x] = self]
                       /\ m' = [m EXCEPT ![self] = LockOf(key[x])]
                  /\ pc' = [pc EXCEPT ![self] = "c1"]
               \/ /\ pc' = [pc EXCEPT ![self] = "cdone"]
                  /\ UNCHANGED <<owner, w, m>>
            /\ UNCHANGED << lock, asleep, inTable, key, state, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2 >>

c1(self) == /\ pc[self] = "c1"
            /\ lock[m[self]] = Free
            /\ lock' = [lock EXCEPT ![m[self]] = self]
            /\ pc' = [pc EXCEPT ![self] = "c2"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

c2(self) == /\ pc[self] = "c2"
            /\ bad' = (bad \/ moving \/ lock[m[self]] /= self \/ ~((key[w[self]] /= None /\ LockOf(key[w[self]]) = m[self])))
            /\ inTable' = inTable \ {w[self]}
            /\ state' = [state EXCEPT ![w[self]] = "dead"]
            /\ owner' = [owner EXCEPT ![w[self]] = Free]
            /\ lock' = [lock EXCEPT ![m[self]] = Free]
            /\ pc' = [pc EXCEPT ![self] = "cdone"]
            /\ UNCHANGED << asleep, key, next, moving, want, vn, lk, from, to, 
                            f, ph, l1, l2, w, m >>

cdone(self) == /\ pc[self] = "cdone"
               /\ TRUE
               /\ pc' = [pc EXCEPT ![self] = "Done"]
               /\ UNCHANGED << lock, asleep, inTable, key, state, owner, next, 
                               moving, bad, want, vn, lk, from, to, f, ph, l1, 
                               l2, w, m >>

reclaimer(self) == c0(self) \/ c1(self) \/ c2(self) \/ cdone(self)

z1(self) == /\ pc[self] = "z1"
            /\ lock[1] = Free
            /\ lock' = [lock EXCEPT ![1] = self]
            /\ pc' = [pc EXCEPT ![self] = "z2"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

z2(self) == /\ pc[self] = "z2"
            /\ lock[2] = Free
            /\ lock' = [lock EXCEPT ![2] = self]
            /\ pc' = [pc EXCEPT ![self] = "z3"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, moving, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

z3(self) == /\ pc[self] = "z3"
            /\ moving' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "z4"]
            /\ UNCHANGED << lock, asleep, inTable, key, state, owner, next, 
                            bad, want, vn, lk, from, to, f, ph, l1, l2, w, m >>

z4(self) == /\ pc[self] = "z4"
            /\ moving' = FALSE
            /\ lock' = [x \in Locks |-> Free]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << asleep, inTable, key, state, owner, next, bad, 
                            want, vn, lk, from, to, f, ph, l1, l2, w, m >>

resizer(self) == z1(self) \/ z2(self) \/ z3(self) \/ z4(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Getters: getter(self))
           \/ (\E self \in Renamers: renamer(self))
           \/ (\E self \in Reclaimers: reclaimer(self))
           \/ (\E self \in Resizers: resizer(self))
           \/ Terminating

Spec == Init /\ [][Next]_vars

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION
=============================================================================
