------------------------------ MODULE PoolLimit ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Waiting at the hard limit of a pool that has a cache (pool_cache_get_slow,
 * pool_cache_limit_wait, pool_cache_take, pool_cache_put_paddr,
 * pool_cache_wake and pool_cache_transfer in sys/kern/subr_pool.c).
 *
 * The limit counts the objects that are out of the pool.  Those lying in
 * the cache, in the groups of the CPUs and in the depot, count too, though
 * they are free.  So one who waits at the limit has to get at them, and
 * has to be told when an object is put into the cache.
 *
 * The waiter raises a flag (PR_LIMITWAIT) that every put looks at, and has
 * each CPU move its groups to the depot.  From then on a put moves what
 * its CPU has to the depot at once and wakes the waiters, and a get that
 * finds nothing on its CPU takes one object from the depot instead of a
 * whole group.  So nothing lies where a waiter cannot reach it.
 *
 * Steps, each under splvm on its CPU or under the pool's lock:
 *   Get     pool_cache_get_paddr, and pool_cache_get_slow up to the pool
 *   Rest    pool_cache_take: the rest of a group back to the depot
 *   RestW   the same: its wakeup
 *   PGet    pool_get, called by pool_cache_get_slow
 *   Flag    pool_cache_limit_wait: count the waiter, raise the flag
 *   Xc      the cross-call, one CPU after the other
 *   Take    pool_cache_take
 *   WGet    pool_get, called by the waiter
 *   Look    look at the depot and the limit under the lock, and sleep
 *   Sleep   cv_wait
 *   Fin     the waiter's object is had: count down, drop the flag
 *   Put     pool_cache_put_paddr, and put_slow
 *   PWake   pool_cache_wake: its wakeup
 *   PPut    pool_put, where put_slow found no empty group
 *   DXc, DTrunc, DPut   a drain: the cross-call, the depot taken, and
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
 * was put back (RestWake = FALSE, three threads); a put that looks at the flag before it is at splvm
 * (FlagAtSpl = FALSE); a waiter that does not look at the depot again
 * under the lock before it sleeps (LookAgain = FALSE).
 *)
EXTENDS Integers, FiniteSets, TLC

CONSTANTS
  Threads, CPUs,	\* who and where
  Pair,			\* the threads that share the first CPU
  Limit, Ops,		\* the hard limit; gets and puts of a thread
  Drains,		\* number of drains
  Cached, Xcall, TakeOne, RestWake, FlagAtSpl, LookAgain

GS == 2			\* objects of a group
Drainer == "drainer"
CpuOf(t) == IF t \in Pair THEN 1 ELSE 2

(*
--algorithm PoolLimit {
  variables
    grp = [c \in CPUs |-> 0];		\* objects in the CPU's group
    full = 0; part = 0;			\* groups of two and of one
    nout = 0;				\* pr_nout
    flag = FALSE; nwait = 0;		\* PR_LIMITWAIT and its count
    wanted = FALSE;			\* PR_WANTED
    asleep = {};			\* those asleep on pr_cv
    held = [t \in Threads |-> 0];
    transit = [p \in Threads \cup {Drainer} |-> 0];

  define {
    RECURSIVE SumF(_, _)
    SumF(f, S) == IF S = {} THEN 0
		  ELSE LET x == CHOOSE x \in S: TRUE
		       IN f[x] + SumF(f, S \ {x})
    Free == SumF(grp, CPUs) + GS * full + part
    Conserved == nout = Free + SumF(held, Threads) +
			SumF(transit, Threads \cup {Drainer})
    Limited == nout <= Limit
    NoIdleWait == ~<>[](asleep # {} /\ (Free > 0 \/ nout < Limit))
  }

  \* pool_cache_transfer on CPU c.
  macro transfer(c) {
    if (grp[c] = GS) { full := full + 1; }
    else if (grp[c] > 0) { part := part + 1; };
    grp[c] := 0;
  }

  macro wakeup() {
    if (wanted) { wanted := FALSE; asleep := {}; }
  }

  fair process (t \in Threads)
    variables ops = Ops; xc = {}; early = FALSE; waiting = FALSE;
  {
Main:	while (ops > 0) {
	  either { ops := ops - 1; goto Get; }
	  or { await held[self] > 0; ops := ops - 1; goto Look0; }
	  or { ops := 0; goto Main; };

Get:	  if (grp[CpuOf(self)] > 0) {
	    grp[CpuOf(self)] := grp[CpuOf(self)] - 1;
	    held[self] := held[self] + 1;
	    goto Main;
	  } else if (full > 0) {
	    if (flag /\ TakeOne) {
	      full := full - 1;
	      held[self] := held[self] + 1;
	      transit[self] := GS - 1;
	      goto Rest;
	    } else {
	      full := full - 1;
	      grp[CpuOf(self)] := GS - 1;
	      held[self] := held[self] + 1;
	      goto Main;
	    }
	  } else if (part > 0) {
	    part := part - 1;
	    held[self] := held[self] + 1;
	    goto Main;
	  };

PGet:	  if (nout < Limit) {
	    nout := nout + 1;
	    held[self] := held[self] + 1;
	    goto Main;
	  } else if (~Cached) {
	    wanted := TRUE;
	    asleep := asleep \cup {self};
	    goto Sleep;
	  };

Flag:	  nwait := nwait + 1;
	  flag := TRUE;
	  waiting := TRUE;
	  xc := IF Xcall THEN CPUs ELSE {};
Xc:	  while (xc # {}) {
	    with (c \in xc) {
	      transfer(c);
	      xc := xc \ {c};
	    }
	  };

Take:	  if (full > 0) {
	    full := full - 1;
	    held[self] := held[self] + 1;
	    transit[self] := GS - 1;
	    goto Rest;
	  } else if (part > 0) {
	    part := part - 1;
	    held[self] := held[self] + 1;
	    goto Fin;
	  };
WGet:	  if (nout < Limit) {
	    nout := nout + 1;
	    held[self] := held[self] + 1;
	    goto Fin;
	  };
Look:	  if (nout >= Limit /\ (~LookAgain \/ (full = 0 /\ part = 0))) {
	    wanted := TRUE;
	    asleep := asleep \cup {self};
	  } else {
	    goto Take;
	  };
Sleep:	  await self \notin asleep;
	  if (Cached) { goto Take; } else { goto PGet; };

Rest:	  part := part + 1;
	  transit[self] := 0;
	  if (~RestWake) { if (waiting) { goto Fin; } else { goto Main; } };
RestW:	  wakeup();
	  if (~waiting) { goto Main; };

Fin:	  nwait := nwait - 1;
	  if (nwait = 0) { flag := FALSE; };
	  waiting := FALSE;
	  goto Main;

Look0:	  early := flag;
Put:	  if (grp[CpuOf(self)] = GS) {
	    either {
	      \* put_slow: the full group to the depot, an empty one here
	      full := full + 1;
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
	    if (grp[CpuOf(self)] + 1 = GS) { full := full + 1; }
	    else { part := part + 1; };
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
    variables n = Drains; dxc = {};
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
DTrunc:	  transit[Drainer] := GS * full + part;
	  full := 0;
	  part := 0;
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
VARIABLES grp, full, part, nout, flag, nwait, wanted, asleep, held, transit, 
          pc

(* define statement *)
RECURSIVE SumF(_, _)
SumF(f, S) == IF S = {} THEN 0
              ELSE LET x == CHOOSE x \in S: TRUE
                   IN f[x] + SumF(f, S \ {x})
Free == SumF(grp, CPUs) + GS * full + part
Conserved == nout = Free + SumF(held, Threads) +
                    SumF(transit, Threads \cup {Drainer})
Limited == nout <= Limit
NoIdleWait == ~<>[](asleep # {} /\ (Free > 0 \/ nout < Limit))

VARIABLES ops, xc, early, waiting, n, dxc

vars == << grp, full, part, nout, flag, nwait, wanted, asleep, held, transit, 
           pc, ops, xc, early, waiting, n, dxc >>

ProcSet == (Threads) \cup {Drainer}

Init == (* Global variables *)
        /\ grp = [c \in CPUs |-> 0]
        /\ full = 0
        /\ part = 0
        /\ nout = 0
        /\ flag = FALSE
        /\ nwait = 0
        /\ wanted = FALSE
        /\ asleep = {}
        /\ held = [t \in Threads |-> 0]
        /\ transit = [p \in Threads \cup {Drainer} |-> 0]
        (* Process t *)
        /\ ops = [self \in Threads |-> Ops]
        /\ xc = [self \in Threads |-> {}]
        /\ early = [self \in Threads |-> FALSE]
        /\ waiting = [self \in Threads |-> FALSE]
        (* Process d *)
        /\ n = Drains
        /\ dxc = {}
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
                              asleep, held, transit, xc, early, waiting, n, 
                              dxc >>

Get(self) == /\ pc[self] = "Get"
             /\ IF grp[CpuOf(self)] > 0
                   THEN /\ grp' = [grp EXCEPT ![CpuOf(self)] = grp[CpuOf(self)] - 1]
                        /\ held' = [held EXCEPT ![self] = held[self] + 1]
                        /\ pc' = [pc EXCEPT ![self] = "Main"]
                        /\ UNCHANGED << full, part, transit >>
                   ELSE /\ IF full > 0
                              THEN /\ IF flag /\ TakeOne
                                         THEN /\ full' = full - 1
                                              /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                              /\ transit' = [transit EXCEPT ![self] = GS - 1]
                                              /\ pc' = [pc EXCEPT ![self] = "Rest"]
                                              /\ grp' = grp
                                         ELSE /\ full' = full - 1
                                              /\ grp' = [grp EXCEPT ![CpuOf(self)] = GS - 1]
                                              /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                              /\ pc' = [pc EXCEPT ![self] = "Main"]
                                              /\ UNCHANGED transit
                                   /\ part' = part
                              ELSE /\ IF part > 0
                                         THEN /\ part' = part - 1
                                              /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                              /\ pc' = [pc EXCEPT ![self] = "Main"]
                                         ELSE /\ pc' = [pc EXCEPT ![self] = "PGet"]
                                              /\ UNCHANGED << part, held >>
                                   /\ UNCHANGED << grp, full, transit >>
             /\ UNCHANGED << nout, flag, nwait, wanted, asleep, ops, xc, early, 
                             waiting, n, dxc >>

PGet(self) == /\ pc[self] = "PGet"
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
              /\ UNCHANGED << grp, full, part, flag, nwait, transit, ops, xc, 
                              early, waiting, n, dxc >>

Flag(self) == /\ pc[self] = "Flag"
              /\ nwait' = nwait + 1
              /\ flag' = TRUE
              /\ waiting' = [waiting EXCEPT ![self] = TRUE]
              /\ xc' = [xc EXCEPT ![self] = IF Xcall THEN CPUs ELSE {}]
              /\ pc' = [pc EXCEPT ![self] = "Xc"]
              /\ UNCHANGED << grp, full, part, nout, wanted, asleep, held, 
                              transit, ops, early, n, dxc >>

Xc(self) == /\ pc[self] = "Xc"
            /\ IF xc[self] # {}
                  THEN /\ \E c \in xc[self]:
                            /\ IF grp[c] = GS
                                  THEN /\ full' = full + 1
                                       /\ part' = part
                                  ELSE /\ IF grp[c] > 0
                                             THEN /\ part' = part + 1
                                             ELSE /\ TRUE
                                                  /\ part' = part
                                       /\ full' = full
                            /\ grp' = [grp EXCEPT ![c] = 0]
                            /\ xc' = [xc EXCEPT ![self] = xc[self] \ {c}]
                       /\ pc' = [pc EXCEPT ![self] = "Xc"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Take"]
                       /\ UNCHANGED << grp, full, part, xc >>
            /\ UNCHANGED << nout, flag, nwait, wanted, asleep, held, transit, 
                            ops, early, waiting, n, dxc >>

Take(self) == /\ pc[self] = "Take"
              /\ IF full > 0
                    THEN /\ full' = full - 1
                         /\ held' = [held EXCEPT ![self] = held[self] + 1]
                         /\ transit' = [transit EXCEPT ![self] = GS - 1]
                         /\ pc' = [pc EXCEPT ![self] = "Rest"]
                         /\ part' = part
                    ELSE /\ IF part > 0
                               THEN /\ part' = part - 1
                                    /\ held' = [held EXCEPT ![self] = held[self] + 1]
                                    /\ pc' = [pc EXCEPT ![self] = "Fin"]
                               ELSE /\ pc' = [pc EXCEPT ![self] = "WGet"]
                                    /\ UNCHANGED << part, held >>
                         /\ UNCHANGED << full, transit >>
              /\ UNCHANGED << grp, nout, flag, nwait, wanted, asleep, ops, xc, 
                              early, waiting, n, dxc >>

WGet(self) == /\ pc[self] = "WGet"
              /\ IF nout < Limit
                    THEN /\ nout' = nout + 1
                         /\ held' = [held EXCEPT ![self] = held[self] + 1]
                         /\ pc' = [pc EXCEPT ![self] = "Fin"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "Look"]
                         /\ UNCHANGED << nout, held >>
              /\ UNCHANGED << grp, full, part, flag, nwait, wanted, asleep, 
                              transit, ops, xc, early, waiting, n, dxc >>

Look(self) == /\ pc[self] = "Look"
              /\ IF nout >= Limit /\ (~LookAgain \/ (full = 0 /\ part = 0))
                    THEN /\ wanted' = TRUE
                         /\ asleep' = (asleep \cup {self})
                         /\ pc' = [pc EXCEPT ![self] = "Sleep"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "Take"]
                         /\ UNCHANGED << wanted, asleep >>
              /\ UNCHANGED << grp, full, part, nout, flag, nwait, held, 
                              transit, ops, xc, early, waiting, n, dxc >>

Sleep(self) == /\ pc[self] = "Sleep"
               /\ self \notin asleep
               /\ IF Cached
                     THEN /\ pc' = [pc EXCEPT ![self] = "Take"]
                     ELSE /\ pc' = [pc EXCEPT ![self] = "PGet"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                               asleep, held, transit, ops, xc, early, waiting, 
                               n, dxc >>

Rest(self) == /\ pc[self] = "Rest"
              /\ part' = part + 1
              /\ transit' = [transit EXCEPT ![self] = 0]
              /\ IF ~RestWake
                    THEN /\ IF waiting[self]
                               THEN /\ pc' = [pc EXCEPT ![self] = "Fin"]
                               ELSE /\ pc' = [pc EXCEPT ![self] = "Main"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "RestW"]
              /\ UNCHANGED << grp, full, nout, flag, nwait, wanted, asleep, 
                              held, ops, xc, early, waiting, n, dxc >>

RestW(self) == /\ pc[self] = "RestW"
               /\ IF wanted
                     THEN /\ wanted' = FALSE
                          /\ asleep' = {}
                     ELSE /\ TRUE
                          /\ UNCHANGED << wanted, asleep >>
               /\ IF ~waiting[self]
                     THEN /\ pc' = [pc EXCEPT ![self] = "Main"]
                     ELSE /\ pc' = [pc EXCEPT ![self] = "Fin"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, held, 
                               transit, ops, xc, early, waiting, n, dxc >>

Fin(self) == /\ pc[self] = "Fin"
             /\ nwait' = nwait - 1
             /\ IF nwait' = 0
                   THEN /\ flag' = FALSE
                   ELSE /\ TRUE
                        /\ flag' = flag
             /\ waiting' = [waiting EXCEPT ![self] = FALSE]
             /\ pc' = [pc EXCEPT ![self] = "Main"]
             /\ UNCHANGED << grp, full, part, nout, wanted, asleep, held, 
                             transit, ops, xc, early, n, dxc >>

Look0(self) == /\ pc[self] = "Look0"
               /\ early' = [early EXCEPT ![self] = flag]
               /\ pc' = [pc EXCEPT ![self] = "Put"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, wanted, 
                               asleep, held, transit, ops, xc, waiting, n, dxc >>

Put(self) == /\ pc[self] = "Put"
             /\ IF grp[CpuOf(self)] = GS
                   THEN /\ \/ /\ full' = full + 1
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
                                         THEN /\ full' = full + 1
                                              /\ part' = part
                                         ELSE /\ part' = part + 1
                                              /\ full' = full
                                   /\ grp' = [grp EXCEPT ![CpuOf(self)] = 0]
                                   /\ pc' = [pc EXCEPT ![self] = "PWake"]
                              ELSE /\ held' = [held EXCEPT ![self] = held[self] - 1]
                                   /\ grp' = [grp EXCEPT ![CpuOf(self)] = grp[CpuOf(self)] + 1]
                                   /\ pc' = [pc EXCEPT ![self] = "Main"]
                                   /\ UNCHANGED << full, part >>
                        /\ UNCHANGED transit
             /\ UNCHANGED << nout, flag, nwait, wanted, asleep, ops, xc, early, 
                             waiting, n, dxc >>

PWake(self) == /\ pc[self] = "PWake"
               /\ IF wanted
                     THEN /\ wanted' = FALSE
                          /\ asleep' = {}
                     ELSE /\ TRUE
                          /\ UNCHANGED << wanted, asleep >>
               /\ pc' = [pc EXCEPT ![self] = "Main"]
               /\ UNCHANGED << grp, full, part, nout, flag, nwait, held, 
                               transit, ops, xc, early, waiting, n, dxc >>

PPut(self) == /\ pc[self] = "PPut"
              /\ transit' = [transit EXCEPT ![self] = 0]
              /\ nout' = nout - 1
              /\ IF wanted
                    THEN /\ wanted' = FALSE
                         /\ asleep' = {}
                    ELSE /\ TRUE
                         /\ UNCHANGED << wanted, asleep >>
              /\ pc' = [pc EXCEPT ![self] = "Main"]
              /\ UNCHANGED << grp, full, part, flag, nwait, held, ops, xc, 
                              early, waiting, n, dxc >>

t(self) == Main(self) \/ Get(self) \/ PGet(self) \/ Flag(self) \/ Xc(self)
              \/ Take(self) \/ WGet(self) \/ Look(self) \/ Sleep(self)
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
                         held, transit, ops, xc, early, waiting >>

DXc == /\ pc[Drainer] = "DXc"
       /\ IF dxc # {}
             THEN /\ \E c \in dxc:
                       /\ IF grp[c] = GS
                             THEN /\ full' = full + 1
                                  /\ part' = part
                             ELSE /\ IF grp[c] > 0
                                        THEN /\ part' = part + 1
                                        ELSE /\ TRUE
                                             /\ part' = part
                                  /\ full' = full
                       /\ grp' = [grp EXCEPT ![c] = 0]
                       /\ dxc' = dxc \ {c}
                  /\ pc' = [pc EXCEPT ![Drainer] = "DXc"]
             ELSE /\ pc' = [pc EXCEPT ![Drainer] = "DTrunc"]
                  /\ UNCHANGED << grp, full, part, dxc >>
       /\ UNCHANGED << nout, flag, nwait, wanted, asleep, held, transit, ops, 
                       xc, early, waiting, n >>

DTrunc == /\ pc[Drainer] = "DTrunc"
          /\ transit' = [transit EXCEPT ![Drainer] = GS * full + part]
          /\ full' = 0
          /\ part' = 0
          /\ pc' = [pc EXCEPT ![Drainer] = "DPut"]
          /\ UNCHANGED << grp, nout, flag, nwait, wanted, asleep, held, ops, 
                          xc, early, waiting, n, dxc >>

DPut == /\ pc[Drainer] = "DPut"
        /\ IF transit[Drainer] > 0
              THEN /\ transit' = [transit EXCEPT ![Drainer] = transit[Drainer] - 1]
                   /\ nout' = nout - 1
                   /\ IF wanted
                         THEN /\ wanted' = FALSE
                              /\ asleep' = {}
                         ELSE /\ TRUE
                              /\ UNCHANGED << wanted, asleep >>
                   /\ pc' = [pc EXCEPT ![Drainer] = "DPut"]
              ELSE /\ pc' = [pc EXCEPT ![Drainer] = "DLoop"]
                   /\ UNCHANGED << nout, wanted, asleep, transit >>
        /\ UNCHANGED << grp, full, part, flag, nwait, held, ops, xc, early, 
                        waiting, n, dxc >>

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
