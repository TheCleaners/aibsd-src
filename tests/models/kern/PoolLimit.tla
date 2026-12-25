------------------------------ MODULE PoolLimit ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Waiting at the hard limit of a pool that has a cache (pool_cache_get_slow,
 * pool_cache_limit_wait, pool_cache_take, pool_cache_put1,
 * pool_cache_wake and pool_cache_transfer in sys/kern/subr_pool.c).
 *
 * The limit counts the objects that are out of the pool.  Those lying in
 * the cache, in the groups of the CPUs and in the depots, count too, though
 * they are free.  So one who waits at the limit has to get at them, and
 * has to be told when an object is put into the cache.
 *
 * There is a depot for each last level cache, with a list of full groups
 * and one of others.  A CPU puts groups into its own.  To find one it goes
 * over the lists one after the other, its own first, and groups come and go
 * behind it meanwhile.
 *
 * The waiter raises a flag (PR_LIMITWAIT) that every put looks at, and has
 * each CPU move its groups to its depot.  From then on a put moves what
 * its CPU has to the depot at once and wakes the waiters, and a get that
 * finds nothing on its CPU takes one object from the depot instead of a
 * whole group.  So nothing lies where a waiter cannot reach it.
 *
 * Steps, each under splvm on its CPU or under the pool's lock:
 *   Get     pool_cache_get1
 *   Scan    pool_cache_fetch, called by pool_cache_get_slow, list by list
 *   Rest    pool_cache_take: the rest of a group back to the depot
 *   RestW   the same: its wakeup
 *   PGet    pool_get, called by pool_cache_get_slow
 *   Flag    pool_cache_limit_wait: count the waiter, raise the flag
 *   Xc      the cross-call, one CPU after the other
 *   Take, TakeL  pool_cache_take, list by list
 *   WGet    pool_get, called by the waiter
 *   Look    look at the limit under the lock,
 *   LookL   at the depots (pool_cache_depots_empty), and sleep
 *   Sleep   cv_wait
 *   Fin     the waiter's object is had: count down, drop the flag
 *   Put     pool_cache_put1, and put_slow
 *   PWake   pool_cache_wake: its wakeup
 *   PPut    pool_put, where put_slow found no empty group
 *   DXc, DTrunc, DPut   a drain: the cross-call, the lists taken, and
 *                       its objects returned to the pool one by one
 *
 * A group holds two objects and each CPU has one group.  Threads get and
 * put as they like and may stop with objects in hand.
 *
 * Checked:
 * - no object is lost or made (Conserved), and never more than the limit
 *   are out of the pool (Limited);
 * - nobody sleeps for ever while an object is free, wherever it lies
 *   (NoIdleWait).
 *
 * PoolLimit.cfg has a thread on each CPU and a drain, PoolLimit_three.cfg
 * three threads.
 *
 * Kept outside the tree, to fail, all NoIdleWait: the limit known to the
 * pool alone (Cached = FALSE, the old code); no cross-call (Xcall =
 * FALSE); a get that takes the whole group while somebody waits
 * (TakeOne = FALSE, three threads); no wakeup after the rest of a group
 * was put back (RestWake = FALSE, three threads); a put that looks at the
 * flag before it is at splvm (FlagAtSpl = FALSE); a waiter that does not look at the depot again
 * under the lock before it sleeps (LookAgain = FALSE); one that looks at
 * its own depot only (LookAll = FALSE).
 *)
EXTENDS Integers, FiniteSets, TLC

CONSTANTS
  Threads, CPUs,	\* who and where
  Pair,			\* the threads that share the first CPU
  Limit, Ops,		\* the hard limit; gets and puts of a thread
  Drains,		\* number of drains
  Depots,		\* the depots, one for each last level cache
  Cached, Xcall, TakeOne, RestWake, FlagAtSpl, LookAgain,
  LookAll		\* the last look goes over the lists of all depots

GS == 2			\* objects of a group
Drainer == "drainer"
CpuOf(t) == IF t \in Pair THEN 1 ELSE 2

\* The depot of a CPU, and the order in which one goes over the lists:
\* the full and the partial groups of the own depot, then of the others.
DepOf(c) == IF c \in Depots THEN c ELSE 1
Lists == 2 * Cardinality(Depots)
DepAt(c, i) == ((DepOf(c) - 1 + (i - 1) \div 2) % Cardinality(Depots)) + 1
FullAt(i) == i % 2 = 1

(*
--algorithm PoolLimit {
  variables
    grp = [c \in CPUs |-> 0];		\* objects in the CPU's group
    full = [e \in Depots |-> 0];		\* groups of two
    part = [e \in Depots |-> 0];		\* groups of one
    nout = 0;				\* pr_nout
    flag = FALSE; nwait = 0;		\* PR_LIMITWAIT and its count
    wanted = FALSE;			\* PR_WANTED
    asleep = {};			\* those asleep on pr_cv
    lock = 0;				\* who holds pr_lock over several steps
    spl = [c \in CPUs |-> 0];		\* who is at splvm over several steps
    held = [t \in Threads |-> 0];
    transit = [p \in Threads \cup {Drainer} |-> 0];

  define {
    RECURSIVE SumF(_, _)
    SumF(f, S) == IF S = {} THEN 0
		  ELSE LET x == CHOOSE x \in S: TRUE
		       IN f[x] + SumF(f, S \ {x})
    Free == SumF(grp, CPUs) + GS * SumF(full, Depots) + SumF(part, Depots)
    Conserved == nout = Free + SumF(held, Threads) +
			SumF(transit, Threads \cup {Drainer})
    Limited == nout <= Limit
    NoIdleWait == ~<>[](asleep # {} /\ (Free > 0 \/ nout < Limit))
  }

  \* pool_cache_transfer on CPU c.
  macro transfer(c) {
    await spl[c] = 0;
    if (grp[c] = GS) { full[DepOf(c)] := full[DepOf(c)] + 1; }
    else if (grp[c] > 0) { part[DepOf(c)] := part[DepOf(c)] + 1; };
    grp[c] := 0;
  }

  macro wakeup() {
    await lock = 0;
    if (wanted) { wanted := FALSE; asleep := {}; }
  }

  fair process (t \in Threads)
    variables ops = Ops; xc = {}; early = FALSE; waiting = FALSE;
      i = 1; one = FALSE;
  {
Main:	while (ops > 0) {
	  either { ops := ops - 1; goto Get; }
	  or { await held[self] > 0; ops := ops - 1; goto Look0; }
	  or { ops := 0; goto Main; };

Get:	  await spl[CpuOf(self)] = 0;
	  if (grp[CpuOf(self)] > 0) {
	    grp[CpuOf(self)] := grp[CpuOf(self)] - 1;
	    held[self] := held[self] + 1;
	    goto Main;
	  } else {
	    spl[CpuOf(self)] := self;
	    one := flag /\ TakeOne;
	    i := 1;
	  };
Scan:	  while (i <= Lists) {
	    if (FullAt(i) /\ full[DepAt(CpuOf(self), i)] > 0) {
	      full[DepAt(CpuOf(self), i)] := full[DepAt(CpuOf(self), i)] - 1;
	      held[self] := held[self] + 1;
	      i := 1;
	      if (one) {
		transit[self] := GS - 1;
		goto Rest;
	      } else {
		grp[CpuOf(self)] := GS - 1;
		spl[CpuOf(self)] := 0;
		goto Main;
	      }
	    } else if (~FullAt(i) /\ part[DepAt(CpuOf(self), i)] > 0) {
	      part[DepAt(CpuOf(self), i)] := part[DepAt(CpuOf(self), i)] - 1;
	      held[self] := held[self] + 1;
	      i := 1;
	      spl[CpuOf(self)] := 0;
	      goto Main;
	    } else {
	      i := i + 1;
	    }
	  };
	  i := 1;
	  spl[CpuOf(self)] := 0;

PGet:	  await lock = 0;
	  if (nout < Limit) {
	    nout := nout + 1;
	    held[self] := held[self] + 1;
	    goto Main;
	  } else if (~Cached) {
	    wanted := TRUE;
	    asleep := asleep \cup {self};
	    goto Sleep;
	  };

Flag:	  await lock = 0;
	  nwait := nwait + 1;
	  flag := TRUE;
	  waiting := TRUE;
	  xc := IF Xcall THEN CPUs ELSE {};
Xc:	  while (xc # {}) {
	    with (c \in xc) {
	      transfer(c);
	      xc := xc \ {c};
	    }
	  };

Take:	  await spl[CpuOf(self)] = 0;
	  spl[CpuOf(self)] := self;
TakeL:	  while (i <= Lists) {
	    if (FullAt(i) /\ full[DepAt(CpuOf(self), i)] > 0) {
	      full[DepAt(CpuOf(self), i)] := full[DepAt(CpuOf(self), i)] - 1;
	      held[self] := held[self] + 1;
	      transit[self] := GS - 1;
	      i := 1;
	      goto Rest;
	    } else if (~FullAt(i) /\ part[DepAt(CpuOf(self), i)] > 0) {
	      part[DepAt(CpuOf(self), i)] := part[DepAt(CpuOf(self), i)] - 1;
	      held[self] := held[self] + 1;
	      i := 1;
	      spl[CpuOf(self)] := 0;
	      goto Fin;
	    } else {
	      i := i + 1;
	    }
	  };
	  i := 1;
	  spl[CpuOf(self)] := 0;
WGet:	  await lock = 0;
	  if (nout < Limit) {
	    nout := nout + 1;
	    held[self] := held[self] + 1;
	    goto Fin;
	  };
	  \* From here to the sleep under the pool's lock.
Look:	  await lock = 0;
	  if (nout < Limit) {
	    goto Take;
	  } else {
	    lock := self;
	    i := IF ~LookAgain THEN Lists + 1 ELSE 1;
	  };
LookL:	  while (i <= (IF LookAll THEN Lists ELSE 2) /\ LookAgain) {
	    if ((IF FullAt(i) THEN full ELSE part)[DepAt(CpuOf(self), i)] > 0) {
	      lock := 0;
	      i := 1;
	      goto Take;
	    } else {
	      i := i + 1;
	    }
	  };
	  i := 1;
	  lock := 0;
	  wanted := TRUE;
	  asleep := asleep \cup {self};
Sleep:	  await self \notin asleep;
	  if (Cached) { goto Take; } else { goto PGet; };

Rest:	  part[DepOf(CpuOf(self))] := part[DepOf(CpuOf(self))] + 1;
	  transit[self] := 0;
	  spl[CpuOf(self)] := 0;
	  if (~RestWake) { if (waiting) { goto Fin; } else { goto Main; } };
RestW:	  wakeup();
	  if (~waiting) { goto Main; };

Fin:	  await lock = 0;
	  nwait := nwait - 1;
	  if (nwait = 0) { flag := FALSE; };
	  waiting := FALSE;
	  goto Main;

Look0:	  early := flag;
Put:	  await spl[CpuOf(self)] = 0;
	  if (grp[CpuOf(self)] = GS) {
	    either {
	      \* put_slow: the full group to the depot, an empty one here
	      full[DepOf(CpuOf(self))] := full[DepOf(CpuOf(self))] + 1;
	      grp[CpuOf(self)] := 0;
	      goto Put;
	    } or {
	      \* no empty group to be had
	      held[self] := held[self] - 1;
	      transit[self] := 1;
	      goto PPut;
	    }
	  } else if (Cached /\ (IF FlagAtSpl THEN flag ELSE early)) {
	    held[self] := held[self] - 1;
	    if (grp[CpuOf(self)] + 1 = GS) {
	      full[DepOf(CpuOf(self))] := full[DepOf(CpuOf(self))] + 1;
	    } else {
	      part[DepOf(CpuOf(self))] := part[DepOf(CpuOf(self))] + 1;
	    };
	    grp[CpuOf(self)] := 0;
	  } else {
	    held[self] := held[self] - 1;
	    grp[CpuOf(self)] := grp[CpuOf(self)] + 1;
	    goto Main;
	  };
PWake:	  wakeup();
	  goto Main;

PPut:	  transit[self] := 0;
	  nout := nout - 1;
	  wakeup();
	}
  }

  fair process (d = Drainer)
    variables n = Drains; dxc = {}; ds = {};
  {
DLoop:	while (n > 0) {
	  n := n - 1;
	  dxc := CPUs;
DXc:	  while (dxc # {}) {
	    with (c \in dxc) {
	      transfer(c);
	      dxc := dxc \ {c};
	    }
	  };
	  ds := {"full", "part"} \X Depots;
DTrunc:	  while (ds # {}) {
	    with (x \in ds) {
	      if (x[1] = "full") {
		transit[Drainer] := transit[Drainer] + GS * full[x[2]];
		full[x[2]] := 0;
	      } else {
		transit[Drainer] := transit[Drainer] + part[x[2]];
		part[x[2]] := 0;
	      };
	      ds := ds \ {x};
	    }
	  };
DPut:	  while (transit[Drainer] > 0) {
	    transit[Drainer] := transit[Drainer] - 1;
	    nout := nout - 1;
	    wakeup();
	  }
	}
  }
}
*)
\* BEGIN TRANSLATION
VARIABLES grp, full, part, nout, flag, nwait, wanted, asleep, lock, spl, held, 
          transit, pc

(* define statement *)
RECURSIVE SumF(_, _)
SumF(f, S) == IF S = {} THEN 0
              ELSE LET x == CHOOSE x \in S: TRUE
                   IN f[x] + SumF(f, S \ {x})
Free == SumF(grp, CPUs) + GS * SumF(full, Depots) + SumF(part, Depots)
Conserved == nout = Free + SumF(held, Threads) +
                    SumF(transit, Threads \cup {Drainer})
Limited == nout <= Limit
NoIdleWait == ~<>[](asleep # {} /\ (Free > 0 \/ nout < Limit))

VARIABLES ops, xc, early, waiting, i, one, n, dxc, ds

vars == << grp, full, part, nout, flag, nwait, wanted, asleep, lock, spl, 
           held, transit, pc, ops, xc, early, waiting, i, one, n, dxc, ds >>

ProcSet == (Threads) \cup {Drainer}

Init == (* Global variables *)
        /\ grp = [c \in CPUs |-> 0]
        /\ full = [e \in Depots |-> 0]
        /\ part = [e \in Depots |-> 0]
        /\ nout = 0
        /\ flag = FALSE
        /\ nwait = 0
        /\ wanted = FALSE
        /\ asleep = {}
        /\ lock = 0
        /\ spl = [c \in CPUs |-> 0]
        /\ held = [t \in Threads |-> 0]
        /\ transit = [p \in Threads \cup {Drainer} |-> 0]
        (* Process t *)
        /\ ops = [self \in Threads |-> Ops]
        /\ xc = [self \in Threads |-> {}]
        /\ early = [self \in Threads |-> FALSE]
        /\ waiting = [self \in Threads |-> FALSE]
        /\ i = [self \in Threads |-> 1]
        /\ one = [self \in Threads |-> FALSE]
        (* Process d *)
        /\ n = Drains
        /\ dxc = {}
        /\ ds = {}
        /\ pc = [self \in ProcSet |-> CASE self \in Threads -> "Main"
                                        [] self = Drainer -> "DLoop"]

Main(self) == /\ pc[self] = "Main"
              /\ IF ops[self] > 0
                    THEN /\ \/ /\ ops' = [ops EXCEPT ![self] = ops[self] - 1]
                               /\ pc' = [pc EXCEPT ![self] = "Get"]
                            \/ /\ held[self] > 0
                               /\ ops' = [ops EXCEPT ![self] = ops[self] - 1]
                               /\ pc' = [pc EXCEPT ![self] = "Look0"]
                            \/ /\ ops' = [ops EXCEPT ![self] = 0]
                               /\ pc' = [pc EXCEPT ![self] = "Main"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                         /\ ops' = ops
              /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                              asleep, lock, spl, held, transit, xc, early, 
                              waiting, i, one, n, dxc, ds >>

Get(self) == /\ pc[self] = "Get"
             /\ spl[CpuOf(self)] = 0
             /\ IF grp[CpuOf(self)] > 0
                   THEN /\ grp' = [grp EXCEPT ![CpuOf(self)] = grp[CpuOf(self)] - 1]
                        /\ held' = [held EXCEPT ![self] = held[self] + 1]
                        /\ pc' = [pc EXCEPT ![self] = "Main"]
                        /\ UNCHANGED << spl, i, one >>
                   ELSE /\ spl' = [spl EXCEPT ![CpuOf(self)] = self]
                        /\ one' = [one EXCEPT ![self] = flag /\ TakeOne]
                        /\ i' = [i EXCEPT ![self] = 1]
                        /\ pc' = [pc EXCEPT ![self] = "Scan"]
                        /\ UNCHANGED << grp, held >>
             /\ UNCHANGED << full, part, nout, flag, nwait, wanted, asleep, 
                             lock, transit, ops, xc, early, waiting, n, dxc, 
                             ds >>

Scan(self) == /\ pc[self] = "Scan"
              /\ IF i[self] <= Lists
                    THEN /\ IF FullAt(i[self]) /\ full[DepAt(CpuOf(self), i[self])] > 0
                               THEN /\ full' = [full EXCEPT ![DepAt(CpuOf(self), i[self])] = full[DepAt(CpuOf(self), i[self])] - 1]
                                    /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                    /\ i' = [i EXCEPT ![self] = 1]
                                    /\ IF one[self]
                                          THEN /\ transit' = [transit EXCEPT ![self] = GS - 1]
                                               /\ pc' = [pc EXCEPT ![self] = "Rest"]
                                               /\ UNCHANGED << grp, spl >>
                                          ELSE /\ grp' = [grp EXCEPT ![CpuOf(self)] = GS - 1]
                                               /\ spl' = [spl EXCEPT ![CpuOf(self)] = 0]
                                               /\ pc' = [pc EXCEPT ![self] = "Main"]
                                               /\ UNCHANGED transit
                                    /\ part' = part
                               ELSE /\ IF ~FullAt(i[self]) /\ part[DepAt(CpuOf(self), i[self])] > 0
                                          THEN /\ part' = [part EXCEPT ![DepAt(CpuOf(self), i[self])] = part[DepAt(CpuOf(self), i[self])] - 1]
                                               /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                               /\ i' = [i EXCEPT ![self] = 1]
                                               /\ spl' = [spl EXCEPT ![CpuOf(self)] = 0]
                                               /\ pc' = [pc EXCEPT ![self] = "Main"]
                                          ELSE /\ i' = [i EXCEPT ![self] = i[self] + 1]
                                               /\ pc' = [pc EXCEPT ![self] = "Scan"]
                                               /\ UNCHANGED << part, spl, held >>
                                    /\ UNCHANGED << grp, full, transit >>
                    ELSE /\ i' = [i EXCEPT ![self] = 1]
                         /\ spl' = [spl EXCEPT ![CpuOf(self)] = 0]
                         /\ pc' = [pc EXCEPT ![self] = "PGet"]
                         /\ UNCHANGED << grp, full, part, held, transit >>
              /\ UNCHANGED << nout, flag, nwait, wanted, asleep, lock, ops, xc, 
                              early, waiting, one, n, dxc, ds >>

PGet(self) == /\ pc[self] = "PGet"
              /\ lock = 0
              /\ IF nout < Limit
                    THEN /\ nout' = nout + 1
                         /\ held' = [held EXCEPT ![self] = held[self] + 1]
                         /\ pc' = [pc EXCEPT ![self] = "Main"]
                         /\ UNCHANGED << wanted, asleep >>
                    ELSE /\ IF ~Cached
                               THEN /\ wanted' = TRUE
                                    /\ asleep' = (asleep \cup {self})
                                    /\ pc' = [pc EXCEPT ![self] = "Sleep"]
                               ELSE /\ pc' = [pc EXCEPT ![self] = "Flag"]
                                    /\ UNCHANGED << wanted, asleep >>
                         /\ UNCHANGED << nout, held >>
              /\ UNCHANGED << grp, full, part, flag, nwait, lock, spl, transit, 
                              ops, xc, early, waiting, i, one, n, dxc, ds >>

Flag(self) == /\ pc[self] = "Flag"
              /\ lock = 0
              /\ nwait' = nwait + 1
              /\ flag' = TRUE
              /\ waiting' = [waiting EXCEPT ![self] = TRUE]
              /\ xc' = [xc EXCEPT ![self] = IF Xcall THEN CPUs ELSE {}]
              /\ pc' = [pc EXCEPT ![self] = "Xc"]
              /\ UNCHANGED << grp, full, part, nout, wanted, asleep, lock, spl, 
                              held, transit, ops, early, i, one, n, dxc, ds >>

Xc(self) == /\ pc[self] = "Xc"
            /\ IF xc[self] # {}
                  THEN /\ \E c \in xc[self]:
                            /\ spl[c] = 0
                            /\ IF grp[c] = GS
                                  THEN /\ full' = [full EXCEPT ![DepOf(c)] = full[DepOf(c)] + 1]
                                       /\ part' = part
                                  ELSE /\ IF grp[c] > 0
                                             THEN /\ part' = [part EXCEPT ![DepOf(c)] = part[DepOf(c)] + 1]
                                             ELSE /\ TRUE
                                                  /\ part' = part
                                       /\ full' = full
                            /\ grp' = [grp EXCEPT ![c] = 0]
                            /\ xc' = [xc EXCEPT ![self] = xc[self] \ {c}]
                       /\ pc' = [pc EXCEPT ![self] = "Xc"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Take"]
                       /\ UNCHANGED << grp, full, part, xc >>
            /\ UNCHANGED << nout, flag, nwait, wanted, asleep, lock, spl, held, 
                            transit, ops, early, waiting, i, one, n, dxc, ds >>

Take(self) == /\ pc[self] = "Take"
              /\ spl[CpuOf(self)] = 0
              /\ spl' = [spl EXCEPT ![CpuOf(self)] = self]
              /\ pc' = [pc EXCEPT ![self] = "TakeL"]
              /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                              asleep, lock, held, transit, ops, xc, early, 
                              waiting, i, one, n, dxc, ds >>

TakeL(self) == /\ pc[self] = "TakeL"
               /\ IF i[self] <= Lists
                     THEN /\ IF FullAt(i[self]) /\ full[DepAt(CpuOf(self), i[self])] > 0
                                THEN /\ full' = [full EXCEPT ![DepAt(CpuOf(self), i[self])] = full[DepAt(CpuOf(self), i[self])] - 1]
                                     /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                     /\ transit' = [transit EXCEPT ![self] = GS - 1]
                                     /\ i' = [i EXCEPT ![self] = 1]
                                     /\ pc' = [pc EXCEPT ![self] = "Rest"]
                                     /\ UNCHANGED << part, spl >>
                                ELSE /\ IF ~FullAt(i[self]) /\ part[DepAt(CpuOf(self), i[self])] > 0
                                           THEN /\ part' = [part EXCEPT ![DepAt(CpuOf(self), i[self])] = part[DepAt(CpuOf(self), i[self])] - 1]
                                                /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                                /\ i' = [i EXCEPT ![self] = 1]
                                                /\ spl' = [spl EXCEPT ![CpuOf(self)] = 0]
                                                /\ pc' = [pc EXCEPT ![self] = "Fin"]
                                           ELSE /\ i' = [i EXCEPT ![self] = i[self] + 1]
                                                /\ pc' = [pc EXCEPT ![self] = "TakeL"]
                                                /\ UNCHANGED << part, spl, 
                                                                held >>
                                     /\ UNCHANGED << full, transit >>
                     ELSE /\ i' = [i EXCEPT ![self] = 1]
                          /\ spl' = [spl EXCEPT ![CpuOf(self)] = 0]
                          /\ pc' = [pc EXCEPT ![self] = "WGet"]
                          /\ UNCHANGED << full, part, held, transit >>
               /\ UNCHANGED << grp, nout, flag, nwait, wanted, asleep, lock, 
                               ops, xc, early, waiting, one, n, dxc, ds >>

WGet(self) == /\ pc[self] = "WGet"
              /\ lock = 0
              /\ IF nout < Limit
                    THEN /\ nout' = nout + 1
                         /\ held' = [held EXCEPT ![self] = held[self] + 1]
                         /\ pc' = [pc EXCEPT ![self] = "Fin"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "Look"]
                         /\ UNCHANGED << nout, held >>
              /\ UNCHANGED << grp, full, part, flag, nwait, wanted, asleep, 
                              lock, spl, transit, ops, xc, early, waiting, i, 
                              one, n, dxc, ds >>

Look(self) == /\ pc[self] = "Look"
              /\ lock = 0
              /\ IF nout < Limit
                    THEN /\ pc' = [pc EXCEPT ![self] = "Take"]
                         /\ UNCHANGED << lock, i >>
                    ELSE /\ lock' = self
                         /\ i' = [i EXCEPT ![self] = IF ~LookAgain THEN Lists + 1 ELSE 1]
                         /\ pc' = [pc EXCEPT ![self] = "LookL"]
              /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                              asleep, spl, held, transit, ops, xc, early, 
                              waiting, one, n, dxc, ds >>

LookL(self) == /\ pc[self] = "LookL"
               /\ IF i[self] <= (IF LookAll THEN Lists ELSE 2) /\ LookAgain
                     THEN /\ IF (IF FullAt(i[self]) THEN full ELSE part)[DepAt(CpuOf(self), i[self])] > 0
                                THEN /\ lock' = 0
                                     /\ i' = [i EXCEPT ![self] = 1]
                                     /\ pc' = [pc EXCEPT ![self] = "Take"]
                                ELSE /\ i' = [i EXCEPT ![self] = i[self] + 1]
                                     /\ pc' = [pc EXCEPT ![self] = "LookL"]
                                     /\ lock' = lock
                          /\ UNCHANGED << wanted, asleep >>
                     ELSE /\ i' = [i EXCEPT ![self] = 1]
                          /\ lock' = 0
                          /\ wanted' = TRUE
                          /\ asleep' = (asleep \cup {self})
                          /\ pc' = [pc EXCEPT ![self] = "Sleep"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, spl, held, 
                               transit, ops, xc, early, waiting, one, n, dxc, 
                               ds >>

Sleep(self) == /\ pc[self] = "Sleep"
               /\ self \notin asleep
               /\ IF Cached
                     THEN /\ pc' = [pc EXCEPT ![self] = "Take"]
                     ELSE /\ pc' = [pc EXCEPT ![self] = "PGet"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                               asleep, lock, spl, held, transit, ops, xc, 
                               early, waiting, i, one, n, dxc, ds >>

Rest(self) == /\ pc[self] = "Rest"
              /\ part' = [part EXCEPT ![DepOf(CpuOf(self))] = part[DepOf(CpuOf(self))] + 1]
              /\ transit' = [transit EXCEPT ![self] = 0]
              /\ spl' = [spl EXCEPT ![CpuOf(self)] = 0]
              /\ IF ~RestWake
                    THEN /\ IF waiting[self]
                               THEN /\ pc' = [pc EXCEPT ![self] = "Fin"]
                               ELSE /\ pc' = [pc EXCEPT ![self] = "Main"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "RestW"]
              /\ UNCHANGED << grp, full, nout, flag, nwait, wanted, asleep, 
                              lock, held, ops, xc, early, waiting, i, one, n, 
                              dxc, ds >>

RestW(self) == /\ pc[self] = "RestW"
               /\ lock = 0
               /\ IF wanted
                     THEN /\ wanted' = FALSE
                          /\ asleep' = {}
                     ELSE /\ TRUE
                          /\ UNCHANGED << wanted, asleep >>
               /\ IF ~waiting[self]
                     THEN /\ pc' = [pc EXCEPT ![self] = "Main"]
                     ELSE /\ pc' = [pc EXCEPT ![self] = "Fin"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, lock, spl, 
                               held, transit, ops, xc, early, waiting, i, one, 
                               n, dxc, ds >>

Fin(self) == /\ pc[self] = "Fin"
             /\ lock = 0
             /\ nwait' = nwait - 1
             /\ IF nwait' = 0
                   THEN /\ flag' = FALSE
                   ELSE /\ TRUE
                        /\ flag' = flag
             /\ waiting' = [waiting EXCEPT ![self] = FALSE]
             /\ pc' = [pc EXCEPT ![self] = "Main"]
             /\ UNCHANGED << grp, full, part, nout, wanted, asleep, lock, spl, 
                             held, transit, ops, xc, early, i, one, n, dxc, ds >>

Look0(self) == /\ pc[self] = "Look0"
               /\ early' = [early EXCEPT ![self] = flag]
               /\ pc' = [pc EXCEPT ![self] = "Put"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                               asleep, lock, spl, held, transit, ops, xc, 
                               waiting, i, one, n, dxc, ds >>

Put(self) == /\ pc[self] = "Put"
             /\ spl[CpuOf(self)] = 0
             /\ IF grp[CpuOf(self)] = GS
                   THEN /\ \/ /\ full' = [full EXCEPT ![DepOf(CpuOf(self))] = full[DepOf(CpuOf(self))] + 1]
                              /\ grp' = [grp EXCEPT ![CpuOf(self)] = 0]
                              /\ pc' = [pc EXCEPT ![self] = "Put"]
                              /\ UNCHANGED <<held, transit>>
                           \/ /\ held' = [held EXCEPT ![self] = held[self] - 1]
                              /\ transit' = [transit EXCEPT ![self] = 1]
                              /\ pc' = [pc EXCEPT ![self] = "PPut"]
                              /\ UNCHANGED <<grp, full>>
                        /\ part' = part
                   ELSE /\ IF Cached /\ (IF FlagAtSpl THEN flag ELSE early[self])
                              THEN /\ held' = [held EXCEPT ![self] = held[self] - 1]
                                   /\ IF grp[CpuOf(self)] + 1 = GS
                                         THEN /\ full' = [full EXCEPT ![DepOf(CpuOf(self))] = full[DepOf(CpuOf(self))] + 1]
                                              /\ part' = part
                                         ELSE /\ part' = [part EXCEPT ![DepOf(CpuOf(self))] = part[DepOf(CpuOf(self))] + 1]
                                              /\ full' = full
                                   /\ grp' = [grp EXCEPT ![CpuOf(self)] = 0]
                                   /\ pc' = [pc EXCEPT ![self] = "PWake"]
                              ELSE /\ held' = [held EXCEPT ![self] = held[self] - 1]
                                   /\ grp' = [grp EXCEPT ![CpuOf(self)] = grp[CpuOf(self)] + 1]
                                   /\ pc' = [pc EXCEPT ![self] = "Main"]
                                   /\ UNCHANGED << full, part >>
                        /\ UNCHANGED transit
             /\ UNCHANGED << nout, flag, nwait, wanted, asleep, lock, spl, ops, 
                             xc, early, waiting, i, one, n, dxc, ds >>

PWake(self) == /\ pc[self] = "PWake"
               /\ lock = 0
               /\ IF wanted
                     THEN /\ wanted' = FALSE
                          /\ asleep' = {}
                     ELSE /\ TRUE
                          /\ UNCHANGED << wanted, asleep >>
               /\ pc' = [pc EXCEPT ![self] = "Main"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, lock, spl, 
                               held, transit, ops, xc, early, waiting, i, one, 
                               n, dxc, ds >>

PPut(self) == /\ pc[self] = "PPut"
              /\ transit' = [transit EXCEPT ![self] = 0]
              /\ nout' = nout - 1
              /\ lock = 0
              /\ IF wanted
                    THEN /\ wanted' = FALSE
                         /\ asleep' = {}
                    ELSE /\ TRUE
                         /\ UNCHANGED << wanted, asleep >>
              /\ pc' = [pc EXCEPT ![self] = "Main"]
              /\ UNCHANGED << grp, full, part, flag, nwait, lock, spl, held, 
                              ops, xc, early, waiting, i, one, n, dxc, ds >>

t(self) == Main(self) \/ Get(self) \/ Scan(self) \/ PGet(self)
              \/ Flag(self) \/ Xc(self) \/ Take(self) \/ TakeL(self)
              \/ WGet(self) \/ Look(self) \/ LookL(self) \/ Sleep(self)
              \/ Rest(self) \/ RestW(self) \/ Fin(self) \/ Look0(self)
              \/ Put(self) \/ PWake(self) \/ PPut(self)

DLoop == /\ pc[Drainer] = "DLoop"
         /\ IF n > 0
               THEN /\ n' = n - 1
                    /\ dxc' = CPUs
                    /\ pc' = [pc EXCEPT ![Drainer] = "DXc"]
               ELSE /\ pc' = [pc EXCEPT ![Drainer] = "Done"]
                    /\ UNCHANGED << n, dxc >>
         /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, asleep, 
                         lock, spl, held, transit, ops, xc, early, waiting, i, 
                         one, ds >>

DXc == /\ pc[Drainer] = "DXc"
       /\ IF dxc # {}
             THEN /\ \E c \in dxc:
                       /\ spl[c] = 0
                       /\ IF grp[c] = GS
                             THEN /\ full' = [full EXCEPT ![DepOf(c)] = full[DepOf(c)] + 1]
                                  /\ part' = part
                             ELSE /\ IF grp[c] > 0
                                        THEN /\ part' = [part EXCEPT ![DepOf(c)] = part[DepOf(c)] + 1]
                                        ELSE /\ TRUE
                                             /\ part' = part
                                  /\ full' = full
                       /\ grp' = [grp EXCEPT ![c] = 0]
                       /\ dxc' = dxc \ {c}
                  /\ pc' = [pc EXCEPT ![Drainer] = "DXc"]
                  /\ ds' = ds
             ELSE /\ ds' = {"full", "part"} \X Depots
                  /\ pc' = [pc EXCEPT ![Drainer] = "DTrunc"]
                  /\ UNCHANGED << grp, full, part, dxc >>
       /\ UNCHANGED << nout, flag, nwait, wanted, asleep, lock, spl, held, 
                       transit, ops, xc, early, waiting, i, one, n >>

DTrunc == /\ pc[Drainer] = "DTrunc"
          /\ IF ds # {}
                THEN /\ \E x \in ds:
                          /\ IF x[1] = "full"
                                THEN /\ transit' = [transit EXCEPT ![Drainer] = transit[Drainer] + GS * full[x[2]]]
                                     /\ full' = [full EXCEPT ![x[2]] = 0]
                                     /\ part' = part
                                ELSE /\ transit' = [transit EXCEPT ![Drainer] = transit[Drainer] + part[x[2]]]
                                     /\ part' = [part EXCEPT ![x[2]] = 0]
                                     /\ full' = full
                          /\ ds' = ds \ {x}
                     /\ pc' = [pc EXCEPT ![Drainer] = "DTrunc"]
                ELSE /\ pc' = [pc EXCEPT ![Drainer] = "DPut"]
                     /\ UNCHANGED << full, part, transit, ds >>
          /\ UNCHANGED << grp, nout, flag, nwait, wanted, asleep, lock, spl, 
                          held, ops, xc, early, waiting, i, one, n, dxc >>

DPut == /\ pc[Drainer] = "DPut"
        /\ IF transit[Drainer] > 0
              THEN /\ transit' = [transit EXCEPT ![Drainer] = transit[Drainer] - 1]
                   /\ nout' = nout - 1
                   /\ lock = 0
                   /\ IF wanted
                         THEN /\ wanted' = FALSE
                              /\ asleep' = {}
                         ELSE /\ TRUE
                              /\ UNCHANGED << wanted, asleep >>
                   /\ pc' = [pc EXCEPT ![Drainer] = "DPut"]
              ELSE /\ pc' = [pc EXCEPT ![Drainer] = "DLoop"]
                   /\ UNCHANGED << nout, wanted, asleep, transit >>
        /\ UNCHANGED << grp, full, part, flag, nwait, lock, spl, held, ops, xc, 
                        early, waiting, i, one, n, dxc, ds >>

d == DLoop \/ DXc \/ DTrunc \/ DPut

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == d
           \/ (\E self \in Threads: t(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Threads : WF_vars(t(self))
        /\ WF_vars(d)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

=============================================================================
