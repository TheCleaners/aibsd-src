----------------------------- MODULE UvmMirror -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Memory of a process that devices use too, as sys/uvm/uvm_mirror.c keeps
 * it: pinned for as long as a device may use it, and not longer than the
 * address space has it.
 *
 * Each mirror has a slot for each address: the page that is pinned for it.
 * Its driver reads the sequence, pins the pages with the map locked for
 * reading, puts them into the slots if the sequence is still the same, takes
 * its own lock, checks the sequence again and gives the device the pages.
 *
 * Whoever changes what an address means makes the sequence odd, has the
 * driver stop the device, unpins the slots, and then makes the change:
 * unmapping, fork and exit with the map locked.  Where only pages are
 * dropped (madvise, msync) the map is locked for reading and others may pin
 * meanwhile.
 *
 * A file that is cut short has no map to lock.  It looks which mirrors have
 * the page (Has) and calls those.  From before that until the page is gone
 * nobody can pin a page of the file (cutting); and who pinned one earlier and
 * has not put it into its slot sees there that a file has been cut (cuts),
 * drops it and pins again.
 *
 * The page daemon leaves pinned pages alone and calls nobody.  When memory
 * is short a thread that may wait (recl) calls mirrors back.
 *
 * To pin a page that is copy-on-write makes the process a copy first, as
 * uvm_pin does.  Fork calls back before it shares the pages.  So a write by
 * the process never replaces a page that a device has, and a fault calls
 * nobody.
 *
 * The device can still use its pages when the driver unsubscribes; the
 * driver holds the mirror, and with it the pins, until the device is idle.
 *
 * DevOK: a device has only pages that the address space maps at that address
 * -- or, once the driver has unsubscribed, pages that are nobody else's.
 * PinOK: the pins of a page are those that there is an owner for.  NoReuse:
 * no page is given out that a device still has.  NoGhost: no callback runs
 * for a mirror that is gone.  Ends: everyone finishes.
 *
 * Variant names a fault to be shown failing; "none" is the code:
 *   "noretry"        the driver does not check the sequence under its lock
 *   "nocommitcheck"  the slots are filled without looking at the sequence
 *   "lazyseq"        the sequence recorded only if the device has pages
 *   "unpinearly"     pages unpinned before the device has stopped
 *   "pdignore"       the page daemon takes pinned pages
 *   "freepinned"     a page is given out again though pinned
 *   "unmapnonotify"  unmapping calls nobody
 *   "forknonotify"   fork calls nobody
 *   "pinshared"      a copy-on-write page pinned as it is
 *   "cutnonotify"    a file cut short without a call
 *   "cutnohold"      pages of a file can be pinned while it is cut
 *   "cutnocount"     cuts not looked at when the slots are filled
 *   "exitnonotify"   exit without a call
 *   "insertnowait"   a mirror inserted during a change takes a sequence that
 *                    is not marked invalid
 *   "unsubnowait"    a mirror freed with a callback running
 *   "unsubunpins"    unsubscribing unpins at once though the device may be
 *                    busy
 *   "pinlocked"      the driver pins holding its own lock (Ends)
 *   "seqleftodd"     the sequence left odd (Ends)
 *
 * Acts: which of the changes there are, to have small configurations.
 *
 * Left out: the pages of a mirror are pinned in batches, all of one here;
 * mirrors that a change does not hit; the limit; how the thread that
 * reclaims chooses, and that a mirror called back waits before it has its
 * pages again; two files; memory ordering.
 *)
EXTENDS Integers, Sequences, FiniteSets

CONSTANTS VA, S, First, MaxInv, MaxPop, MaxPD, MaxPg, Acts, Variant

V(x) == Variant = x
Pg == 1..MaxPg

(* --algorithm UvmMirror {
variables
  map = [v \in VA |-> v],             \* address -> page; 0: none
  cow = [v \in VA |-> FALSE],         \* the child has the page, too
  child = {},                         \* pages only a child still has
  pins = [p \in Pg |-> 0],
  slot = [s \in S |-> [v \in VA |-> 0]],
  dev = [s \in S |-> [v \in VA |-> 0]],
  mseq = 0, active = 0,
  cutting = 0, cuts = 0,              \* the file's page that goes; how often
  calls = [s \in S |-> 0],
  sseq = [s \in S |-> 0],
  slock = [s \in S |-> "free"],
  mlock = "free",                     \* the map lock, held for writing
  subd = [s \in S |-> IF s = First THEN "in" ELSE "no"],
  sfreed = [s \in S |-> FALSE],
  dying = FALSE, invs = 0, pds = 0, bad = FALSE,
  reused = FALSE;                     \* a page given out that a device has

define {
  Odd(n) == n % 2 = 1
  Rng(f) == {f[v] : v \in VA} \ {0}
  \* what the VM may give out for something new
  Free == {p \in Pg : p \notin Rng(map) /\ p \notin child
                      /\ (pins[p] = 0 \/ V("freepinned"))}
  Cnt(f) == [p \in Pg |-> Cardinality({v \in VA : f[v] = p})]
  Plus(a, b) == [p \in Pg |-> a[p] + b[p]]
  Minus(a, b) == [p \in Pg |-> a[p] - b[p]]
  Hits == {x \in S : subd[x] = "in"}
  Owned == Rng(map) \cup child
  DevOK == \A s \in S, v \in VA : dev[s][v] # 0 =>
             IF subd[s] = "in"
             THEN dev[s][v] = map[v] /\ ~cow[v]
             ELSE pins[dev[s][v]] > 0
  NoGhost == ~bad
  Devs == UNION {Rng(dev[s]) : s \in S}
  NoReuse == ~reused
  Ends == <>(\A x \in {"vm", "pd", "recl", "ex"} \cup S : pc[x] = "Done")
}

macro begin_inv() {
  active := active + 1;
}
macro end_inv() {
  active := active - 1;
  if (active = 0 /\ Odd(mseq) /\ ~V("seqleftodd")) { mseq := mseq + 1 };
}

\* call every subscription that is there, for the addresses rng
procedure inval(rng, who)
variables left = {}, x = First;
{
I0: left := who;
    \* one after the other, those that are still there
I1: while ({y \in left : subd[y] = "in"} # {}) {
      with (y \in {z \in left : subd[z] = "in"}) {
        x := y;
        left := left \ {y};
        calls[y] := calls[y] + 1;
        if (~Odd(mseq)) { mseq := mseq + 1 };
        if (V("unpinearly")) {
          pins := Minus(pins, Cnt([v \in VA |->
                    IF v \in rng THEN slot[y][v] ELSE 0]));
          slot[y] := [v \in VA |-> IF v \in rng THEN 0 ELSE slot[y][v]];
        };
      };
I2:   await slock[x] = "free";
      slock[x] := self;
      if (sfreed[x]) { bad := TRUE };
I3:   if (~V("lazyseq") \/ \E v \in rng : dev[x][v] # 0) {
        sseq[x] := mseq;
      };
      dev[x] := [v \in VA |-> IF v \in rng THEN 0 ELSE dev[x][v]];
I4:   slock[x] := "free";
      \* UVM, after the function has returned
I5:   pins := Minus(pins, Cnt([v \in VA |->
                IF v \in rng THEN slot[x][v] ELSE 0]));
      slot[x] := [v \in VA |-> IF v \in rng THEN 0 ELSE slot[x][v]];
      calls[x] := calls[x] - 1;
    };
    return;
}

fair process (drv \in S)
variables sq = 0, ct = 0, got = [v \in VA |-> 0], pops = 0, todo = {};
{
P00: if (self # First) {
       either { skip } or { goto Done };
P00b:  if (active > 0 /\ ~V("insertnowait")) {
         if (~Odd(mseq)) { mseq := mseq + 1 };
         sseq[self] := IF Odd(mseq) THEN mseq ELSE mseq + 1;
       } else {
         sseq[self] := mseq;
       };
       subd[self] := "in";
     };
P0: while (pops < MaxPop /\ ~dying) {
P1:   await ~(sseq[self] = mseq /\ Odd(mseq)) \/ dying;
      sq := sseq[self];
      if (dying) { goto U0 } else {
      todo := VA;
      ct := cuts;
      if (V("pinlocked")) {
P1a:    await slock[self] = "free";
        slock[self] := self;
      } };
P2:   while (todo # {}) {
        \* one address, with the map locked for reading
        await mlock = "free";
        with (v \in {w \in todo : map[w] = 0 \/ map[w] # cutting
                                \/ V("cutnohold")}) {
          todo := todo \ {v};
          if (map[v] # 0) {
            if (cow[v] /\ ~V("pinshared")) {
              \* the child keeps the page, the process has a copy
              await Free # {};
              with (p = CHOOSE p \in Free : TRUE) {
                reused := reused \/ p \in Devs;
                child := child \cup {map[v]};
                map[v] := p;
                cow[v] := FALSE;
                pins[p] := pins[p] + 1;
                got[v] := p;
              };
            } else {
              pins[map[v]] := pins[map[v]] + 1;
              got[v] := map[v];
            };
          };
        };
      };
      \* into the slots, if nothing has happened
P3:   if (sseq[self] # sq /\ ~V("nocommitcheck")) {
        pins := Minus(pins, Cnt(got));
        got := [v \in VA |-> 0];
        if (V("pinlocked")) { slock[self] := "free" };
        goto P1;
      } else if (cuts # ct /\ ~V("cutnocount")) {
        pins := Minus(pins, Cnt(got));
        got := [v \in VA |-> 0];
        todo := VA;
        ct := cuts;
        goto P2;
      } else {
        \* a slot that has a page keeps it, the new pin goes
        pins := Minus(pins, Cnt([v \in VA |->
                  IF slot[self][v] # 0 THEN got[v] ELSE 0]));
        slot[self] := [v \in VA |->
                  IF slot[self][v] # 0 THEN slot[self][v] ELSE got[v]];
        got := [v \in VA |-> 0];
      };
P4:   if (~V("pinlocked")) {
        await slock[self] = "free";
        slock[self] := self;
      };
P5:   if (sseq[self] # sq /\ ~V("noretry")) {
        slock[self] := "free";
        goto P1;
      } else {
        dev[self] := slot[self];
        pops := pops + 1;
      };
P6:   slock[self] := "free";
    };
    \* take the subscription back; the device may still be busy
U0: subd[self] := "out";
U1: if (~V("unsubnowait")) { await calls[self] = 0 };
    sfreed[self] := TRUE;
    if (V("unsubunpins")) {
      pins := Minus(pins, Cnt(slot[self]));
      slot[self] := [v \in VA |-> 0];
    };
    \* idle
U2: dev[self] := [v \in VA |-> 0];
U3: pins := Minus(pins, Cnt(slot[self]));
    slot[self] := [v \in VA |-> 0];
}

\* the process: unmaps, forks, writes, and somebody cuts the file short
fair process (vm = "vm")
variables a = 0, has = {};
{
V0: while (invs < MaxInv /\ ~dying) {
      invs := invs + 1;
      with (y \in VA) { a := y };
      either {                          \* unmap, and map something new
V1:     await "unmap" \in Acts /\ mlock = "free";
        mlock := "vm";
        begin_inv();
V1a:    if (~V("unmapnonotify")) { call inval({a}, Hits) };
V1b:    child := child \ {map[a]};
        cow[a] := FALSE;
        either { map[a] := 0 }
        or { with (p \in Free) {
               reused := reused \/ p \in Devs;
               map[a] := p } };
        end_inv();
        mlock := "free";
      } or {                            \* fork
V2:     await "fork" \in Acts /\ mlock = "free";
        mlock := "vm";
        begin_inv();
V2a:    if (~V("forknonotify")) { call inval(VA, Hits) };
        \* a page that is pinned for a lookup under way the child gets
        \* copied; not so in the variant that calls nobody
V2b:    cow := [v \in VA |-> map[v] # 0 /\
                  (pins[map[v]] = 0 \/ V("forknonotify"))];
V2c:    end_inv();
        mlock := "free";
      } or {                            \* a write: replaces a shared page
V3:     await "write" \in Acts /\ mlock = "free";
        if (map[a] # 0 /\ cow[a] /\ Free # {}) {
          with (p = CHOOSE p \in Free : TRUE) {
            reused := reused \/ p \in Devs;
            child := child \cup {map[a]};
            map[a] := p;
          };
          cow[a] := FALSE;
        };
      } or {                            \* the file cut short
V4:     await "cut" \in Acts /\ cutting = 0;
        \* not one that is copy-on-write: a copy is nobody's file
        cutting := IF cow[a] THEN 0 ELSE map[a];
        cuts := cuts + 1;
V4a:    begin_inv();
        \* the mirrors that have the page, one after the other
        has := {y \in Hits : cutting # 0 /\ slot[y][a] = cutting};
V4b:    if (~V("cutnonotify")) { call inval({a}, has) };
V4c:    end_inv();
V4d:    if (cutting # 0 /\ map[a] = cutting) { map[a] := 0 };
V4e:    cutting := 0;
      } or {                            \* pages dropped, not the mapping
V6:     await "clear" \in Acts;
        begin_inv();
V6a:    call inval({a}, Hits);
V6b:    child := child \ {map[a]};
        map[a] := 0;
        cow[a] := FALSE;
        end_inv();
      } or {                            \* the child exits
V5:     await "child" \in Acts;
        child := {};
        cow := [v \in VA |-> FALSE];
      };
    };
}

\* The page daemon: a page goes to swap and may come back as another.
fair process (pd = "pd")
{
D0: while (pds < MaxPD) {
      pds := pds + 1;
      with (v \in VA) {
        if (map[v] # 0 /\ (pins[map[v]] = 0 \/ V("pdignore"))) {
          map[v] := 0;
          cow[v] := FALSE;
        };
      };
    };
}

\* Memory is short: have the devices let go, the map not locked.
fair process (recl = "recl")
{
R0: either {
      skip;
    } or {
      await "reclaim" \in Acts;
      begin_inv();
R1:   call inval(VA, Hits);
R2:   end_inv();
    };
}

fair process (ex = "ex")
{
E0: either {
      skip;
    } or {
      await "exit" \in Acts;
      dying := TRUE;
      begin_inv();
E1:   if (~V("exitnonotify")) { call inval(VA, Hits) };
E2:   await mlock = "free";
      map := [v \in VA |-> 0];
      cow := [v \in VA |-> FALSE];
E3:   end_inv();
    };
}
} *)
\* BEGIN TRANSLATION
CONSTANT defaultInitValue
VARIABLES map, cow, child, pins, slot, dev, mseq, active, cutting, cuts,
          calls, sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
          reused, pc, stack

(* define statement *)
Odd(n) == n % 2 = 1
Rng(f) == {f[v] : v \in VA} \ {0}

Free == {p \in Pg : p \notin Rng(map) /\ p \notin child
                    /\ (pins[p] = 0 \/ V("freepinned"))}
Cnt(f) == [p \in Pg |-> Cardinality({v \in VA : f[v] = p})]
Plus(a, b) == [p \in Pg |-> a[p] + b[p]]
Minus(a, b) == [p \in Pg |-> a[p] - b[p]]
Hits == {x \in S : subd[x] = "in"}
Owned == Rng(map) \cup child
DevOK == \A s \in S, v \in VA : dev[s][v] # 0 =>
           IF subd[s] = "in"
           THEN dev[s][v] = map[v] /\ ~cow[v]
           ELSE pins[dev[s][v]] > 0
NoGhost == ~bad
Devs == UNION {Rng(dev[s]) : s \in S}
NoReuse == ~reused
Ends == <>(\A x \in {"vm", "pd", "recl", "ex"} \cup S : pc[x] = "Done")

VARIABLES rng, who, left, x, sq, ct, got, pops, todo, a, has

vars == << map, cow, child, pins, slot, dev, mseq, active, cutting, cuts,
           calls, sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
           reused, pc, stack, rng, who, left, x, sq, ct, got, pops, todo, a,
           has >>

ProcSet == (S) \cup {"vm"} \cup {"pd"} \cup {"recl"} \cup {"ex"}

Init == (* Global variables *)
        /\ map = [v \in VA |-> v]
        /\ cow = [v \in VA |-> FALSE]
        /\ child = {}
        /\ pins = [p \in Pg |-> 0]
        /\ slot = [s \in S |-> [v \in VA |-> 0]]
        /\ dev = [s \in S |-> [v \in VA |-> 0]]
        /\ mseq = 0
        /\ active = 0
        /\ cutting = 0
        /\ cuts = 0
        /\ calls = [s \in S |-> 0]
        /\ sseq = [s \in S |-> 0]
        /\ slock = [s \in S |-> "free"]
        /\ mlock = "free"
        /\ subd = [s \in S |-> IF s = First THEN "in" ELSE "no"]
        /\ sfreed = [s \in S |-> FALSE]
        /\ dying = FALSE
        /\ invs = 0
        /\ pds = 0
        /\ bad = FALSE
        /\ reused = FALSE
        (* Procedure inval *)
        /\ rng = [ self \in ProcSet |-> defaultInitValue]
        /\ who = [ self \in ProcSet |-> defaultInitValue]
        /\ left = [ self \in ProcSet |-> {}]
        /\ x = [ self \in ProcSet |-> First]
        (* Process drv *)
        /\ sq = [self \in S |-> 0]
        /\ ct = [self \in S |-> 0]
        /\ got = [self \in S |-> [v \in VA |-> 0]]
        /\ pops = [self \in S |-> 0]
        /\ todo = [self \in S |-> {}]
        (* Process vm *)
        /\ a = 0
        /\ has = {}
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in S -> "P00"
                                        [] self = "vm" -> "V0"
                                        [] self = "pd" -> "D0"
                                        [] self = "recl" -> "R0"
                                        [] self = "ex" -> "E0"]

I0(self) == /\ pc[self] = "I0"
            /\ left' = [left EXCEPT ![self] = who[self]]
            /\ pc' = [pc EXCEPT ![self] = "I1"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, slock, mlock, subd,
                            sfreed, dying, invs, pds, bad, reused, stack, rng,
                            who, x, sq, ct, got, pops, todo, a, has >>

I1(self) == /\ pc[self] = "I1"
            /\ IF {y \in left[self] : subd[y] = "in"} # {}
                  THEN /\ \E y \in {z \in left[self] : subd[z] = "in"}:
                            /\ x' = [x EXCEPT ![self] = y]
                            /\ left' = [left EXCEPT ![self] = left[self] \ {y}]
                            /\ calls' = [calls EXCEPT ![y] = calls[y] + 1]
                            /\ IF ~Odd(mseq)
                                  THEN /\ mseq' = mseq + 1
                                  ELSE /\ TRUE
                                       /\ mseq' = mseq
                            /\ IF V("unpinearly")
                                  THEN /\ pins' = Minus(pins, Cnt([v \in VA |->
                                                    IF v \in rng[self] THEN slot[y][v] ELSE 0]))
                                       /\ slot' = [slot EXCEPT ![y] = [v \in VA |-> IF v \in rng[self] THEN 0 ELSE slot[y][v]]]
                                  ELSE /\ TRUE
                                       /\ UNCHANGED << pins, slot >>
                       /\ pc' = [pc EXCEPT ![self] = "I2"]
                       /\ UNCHANGED << stack, rng, who >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ left' = [left EXCEPT ![self] = Head(stack[self]).left]
                       /\ x' = [x EXCEPT ![self] = Head(stack[self]).x]
                       /\ rng' = [rng EXCEPT ![self] = Head(stack[self]).rng]
                       /\ who' = [who EXCEPT ![self] = Head(stack[self]).who]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << pins, slot, mseq, calls >>
            /\ UNCHANGED << map, cow, child, dev, active, cutting, cuts, sseq,
                            slock, mlock, subd, sfreed, dying, invs, pds, bad,
                            reused, sq, ct, got, pops, todo, a, has >>

I2(self) == /\ pc[self] = "I2"
            /\ slock[x[self]] = "free"
            /\ slock' = [slock EXCEPT ![x[self]] = self]
            /\ IF sfreed[x[self]]
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "I3"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, mlock, subd, sfreed,
                            dying, invs, pds, reused, stack, rng, who, left, x,
                            sq, ct, got, pops, todo, a, has >>

I3(self) == /\ pc[self] = "I3"
            /\ IF ~V("lazyseq") \/ \E v \in rng[self] : dev[x[self]][v] # 0
                  THEN /\ sseq' = [sseq EXCEPT ![x[self]] = mseq]
                  ELSE /\ TRUE
                       /\ sseq' = sseq
            /\ dev' = [dev EXCEPT ![x[self]] = [v \in VA |-> IF v \in rng[self] THEN 0 ELSE dev[x[self]][v]]]
            /\ pc' = [pc EXCEPT ![self] = "I4"]
            /\ UNCHANGED << map, cow, child, pins, slot, mseq, active, cutting,
                            cuts, calls, slock, mlock, subd, sfreed, dying,
                            invs, pds, bad, reused, stack, rng, who, left, x,
                            sq, ct, got, pops, todo, a, has >>

I4(self) == /\ pc[self] = "I4"
            /\ slock' = [slock EXCEPT ![x[self]] = "free"]
            /\ pc' = [pc EXCEPT ![self] = "I5"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, mlock, subd, sfreed,
                            dying, invs, pds, bad, reused, stack, rng, who,
                            left, x, sq, ct, got, pops, todo, a, has >>

I5(self) == /\ pc[self] = "I5"
            /\ pins' = Minus(pins, Cnt([v \in VA |->
                         IF v \in rng[self] THEN slot[x[self]][v] ELSE 0]))
            /\ slot' = [slot EXCEPT ![x[self]] = [v \in VA |-> IF v \in rng[self] THEN 0 ELSE slot[x[self]][v]]]
            /\ calls' = [calls EXCEPT ![x[self]] = calls[x[self]] - 1]
            /\ pc' = [pc EXCEPT ![self] = "I1"]
            /\ UNCHANGED << map, cow, child, dev, mseq, active, cutting, cuts,
                            sseq, slock, mlock, subd, sfreed, dying, invs, pds,
                            bad, reused, stack, rng, who, left, x, sq, ct, got,
                            pops, todo, a, has >>

inval(self) == I0(self) \/ I1(self) \/ I2(self) \/ I3(self) \/ I4(self)
                  \/ I5(self)

P00(self) == /\ pc[self] = "P00"
             /\ IF self # First
                   THEN /\ \/ /\ TRUE
                              /\ pc' = [pc EXCEPT ![self] = "P00b"]
                           \/ /\ pc' = [pc EXCEPT ![self] = "Done"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "P0"]
             /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                             cutting, cuts, calls, sseq, slock, mlock, subd,
                             sfreed, dying, invs, pds, bad, reused, stack, rng,
                             who, left, x, sq, ct, got, pops, todo, a, has >>

P00b(self) == /\ pc[self] = "P00b"
              /\ IF active > 0 /\ ~V("insertnowait")
                    THEN /\ IF ~Odd(mseq)
                               THEN /\ mseq' = mseq + 1
                               ELSE /\ TRUE
                                    /\ mseq' = mseq
                         /\ sseq' = [sseq EXCEPT ![self] = IF Odd(mseq') THEN mseq' ELSE mseq' + 1]
                    ELSE /\ sseq' = [sseq EXCEPT ![self] = mseq]
                         /\ mseq' = mseq
              /\ subd' = [subd EXCEPT ![self] = "in"]
              /\ pc' = [pc EXCEPT ![self] = "P0"]
              /\ UNCHANGED << map, cow, child, pins, slot, dev, active,
                              cutting, cuts, calls, slock, mlock, sfreed,
                              dying, invs, pds, bad, reused, stack, rng, who,
                              left, x, sq, ct, got, pops, todo, a, has >>

P0(self) == /\ pc[self] = "P0"
            /\ IF pops[self] < MaxPop /\ ~dying
                  THEN /\ pc' = [pc EXCEPT ![self] = "P1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "U0"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, slock, mlock, subd,
                            sfreed, dying, invs, pds, bad, reused, stack, rng,
                            who, left, x, sq, ct, got, pops, todo, a, has >>

P1(self) == /\ pc[self] = "P1"
            /\ ~(sseq[self] = mseq /\ Odd(mseq)) \/ dying
            /\ sq' = [sq EXCEPT ![self] = sseq[self]]
            /\ IF dying
                  THEN /\ pc' = [pc EXCEPT ![self] = "U0"]
                       /\ UNCHANGED << ct, todo >>
                  ELSE /\ todo' = [todo EXCEPT ![self] = VA]
                       /\ ct' = [ct EXCEPT ![self] = cuts]
                       /\ IF V("pinlocked")
                             THEN /\ pc' = [pc EXCEPT ![self] = "P1a"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "P2"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, slock, mlock, subd,
                            sfreed, dying, invs, pds, bad, reused, stack, rng,
                            who, left, x, got, pops, a, has >>

P1a(self) == /\ pc[self] = "P1a"
             /\ slock[self] = "free"
             /\ slock' = [slock EXCEPT ![self] = self]
             /\ pc' = [pc EXCEPT ![self] = "P2"]
             /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                             cutting, cuts, calls, sseq, mlock, subd, sfreed,
                             dying, invs, pds, bad, reused, stack, rng, who,
                             left, x, sq, ct, got, pops, todo, a, has >>

P2(self) == /\ pc[self] = "P2"
            /\ IF todo[self] # {}
                  THEN /\ mlock = "free"
                       /\ \E v \in {w \in todo[self] : map[w] = 0 \/ map[w] # cutting
                                                     \/ V("cutnohold")}:
                            /\ todo' = [todo EXCEPT ![self] = todo[self] \ {v}]
                            /\ IF map[v] # 0
                                  THEN /\ IF cow[v] /\ ~V("pinshared")
                                             THEN /\ Free # {}
                                                  /\ LET p == CHOOSE p \in Free : TRUE IN
                                                       /\ reused' = (reused \/ p \in Devs)
                                                       /\ child' = (child \cup {map[v]})
                                                       /\ map' = [map EXCEPT ![v] = p]
                                                       /\ cow' = [cow EXCEPT ![v] = FALSE]
                                                       /\ pins' = [pins EXCEPT ![p] = pins[p] + 1]
                                                       /\ got' = [got EXCEPT ![self][v] = p]
                                             ELSE /\ pins' = [pins EXCEPT ![map[v]] = pins[map[v]] + 1]
                                                  /\ got' = [got EXCEPT ![self][v] = map[v]]
                                                  /\ UNCHANGED << map, cow,
                                                                  child,
                                                                  reused >>
                                  ELSE /\ TRUE
                                       /\ UNCHANGED << map, cow, child, pins,
                                                       reused, got >>
                       /\ pc' = [pc EXCEPT ![self] = "P2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "P3"]
                       /\ UNCHANGED << map, cow, child, pins, reused, got,
                                       todo >>
            /\ UNCHANGED << slot, dev, mseq, active, cutting, cuts, calls,
                            sseq, slock, mlock, subd, sfreed, dying, invs, pds,
                            bad, stack, rng, who, left, x, sq, ct, pops, a,
                            has >>

P3(self) == /\ pc[self] = "P3"
            /\ IF sseq[self] # sq[self] /\ ~V("nocommitcheck")
                  THEN /\ pins' = Minus(pins, Cnt(got[self]))
                       /\ got' = [got EXCEPT ![self] = [v \in VA |-> 0]]
                       /\ IF V("pinlocked")
                             THEN /\ slock' = [slock EXCEPT ![self] = "free"]
                             ELSE /\ TRUE
                                  /\ slock' = slock
                       /\ pc' = [pc EXCEPT ![self] = "P1"]
                       /\ UNCHANGED << slot, ct, todo >>
                  ELSE /\ IF cuts # ct[self] /\ ~V("cutnocount")
                             THEN /\ pins' = Minus(pins, Cnt(got[self]))
                                  /\ got' = [got EXCEPT ![self] = [v \in VA |-> 0]]
                                  /\ todo' = [todo EXCEPT ![self] = VA]
                                  /\ ct' = [ct EXCEPT ![self] = cuts]
                                  /\ pc' = [pc EXCEPT ![self] = "P2"]
                                  /\ slot' = slot
                             ELSE /\ pins' = Minus(pins, Cnt([v \in VA |->
                                               IF slot[self][v] # 0 THEN got[self][v] ELSE 0]))
                                  /\ slot' = [slot EXCEPT ![self] =     [v \in VA |->
                                                                    IF slot[self][v] # 0 THEN slot[self][v] ELSE got[self][v]]]
                                  /\ got' = [got EXCEPT ![self] = [v \in VA |-> 0]]
                                  /\ pc' = [pc EXCEPT ![self] = "P4"]
                                  /\ UNCHANGED << ct, todo >>
                       /\ slock' = slock
            /\ UNCHANGED << map, cow, child, dev, mseq, active, cutting, cuts,
                            calls, sseq, mlock, subd, sfreed, dying, invs, pds,
                            bad, reused, stack, rng, who, left, x, sq, pops, a,
                            has >>

P4(self) == /\ pc[self] = "P4"
            /\ IF ~V("pinlocked")
                  THEN /\ slock[self] = "free"
                       /\ slock' = [slock EXCEPT ![self] = self]
                  ELSE /\ TRUE
                       /\ slock' = slock
            /\ pc' = [pc EXCEPT ![self] = "P5"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, mlock, subd, sfreed,
                            dying, invs, pds, bad, reused, stack, rng, who,
                            left, x, sq, ct, got, pops, todo, a, has >>

P5(self) == /\ pc[self] = "P5"
            /\ IF sseq[self] # sq[self] /\ ~V("noretry")
                  THEN /\ slock' = [slock EXCEPT ![self] = "free"]
                       /\ pc' = [pc EXCEPT ![self] = "P1"]
                       /\ UNCHANGED << dev, pops >>
                  ELSE /\ dev' = [dev EXCEPT ![self] = slot[self]]
                       /\ pops' = [pops EXCEPT ![self] = pops[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "P6"]
                       /\ slock' = slock
            /\ UNCHANGED << map, cow, child, pins, slot, mseq, active, cutting,
                            cuts, calls, sseq, mlock, subd, sfreed, dying,
                            invs, pds, bad, reused, stack, rng, who, left, x,
                            sq, ct, got, todo, a, has >>

P6(self) == /\ pc[self] = "P6"
            /\ slock' = [slock EXCEPT ![self] = "free"]
            /\ pc' = [pc EXCEPT ![self] = "P0"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, mlock, subd, sfreed,
                            dying, invs, pds, bad, reused, stack, rng, who,
                            left, x, sq, ct, got, pops, todo, a, has >>

U0(self) == /\ pc[self] = "U0"
            /\ subd' = [subd EXCEPT ![self] = "out"]
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active,
                            cutting, cuts, calls, sseq, slock, mlock, sfreed,
                            dying, invs, pds, bad, reused, stack, rng, who,
                            left, x, sq, ct, got, pops, todo, a, has >>

U1(self) == /\ pc[self] = "U1"
            /\ IF ~V("unsubnowait")
                  THEN /\ calls[self] = 0
                  ELSE /\ TRUE
            /\ sfreed' = [sfreed EXCEPT ![self] = TRUE]
            /\ IF V("unsubunpins")
                  THEN /\ pins' = Minus(pins, Cnt(slot[self]))
                       /\ slot' = [slot EXCEPT ![self] = [v \in VA |-> 0]]
                  ELSE /\ TRUE
                       /\ UNCHANGED << pins, slot >>
            /\ pc' = [pc EXCEPT ![self] = "U2"]
            /\ UNCHANGED << map, cow, child, dev, mseq, active, cutting, cuts,
                            calls, sseq, slock, mlock, subd, dying, invs, pds,
                            bad, reused, stack, rng, who, left, x, sq, ct, got,
                            pops, todo, a, has >>

U2(self) == /\ pc[self] = "U2"
            /\ dev' = [dev EXCEPT ![self] = [v \in VA |-> 0]]
            /\ pc' = [pc EXCEPT ![self] = "U3"]
            /\ UNCHANGED << map, cow, child, pins, slot, mseq, active, cutting,
                            cuts, calls, sseq, slock, mlock, subd, sfreed,
                            dying, invs, pds, bad, reused, stack, rng, who,
                            left, x, sq, ct, got, pops, todo, a, has >>

U3(self) == /\ pc[self] = "U3"
            /\ pins' = Minus(pins, Cnt(slot[self]))
            /\ slot' = [slot EXCEPT ![self] = [v \in VA |-> 0]]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << map, cow, child, dev, mseq, active, cutting, cuts,
                            calls, sseq, slock, mlock, subd, sfreed, dying,
                            invs, pds, bad, reused, stack, rng, who, left, x,
                            sq, ct, got, pops, todo, a, has >>

drv(self) == P00(self) \/ P00b(self) \/ P0(self) \/ P1(self) \/ P1a(self)
                \/ P2(self) \/ P3(self) \/ P4(self) \/ P5(self) \/ P6(self)
                \/ U0(self) \/ U1(self) \/ U2(self) \/ U3(self)

V0 == /\ pc["vm"] = "V0"
      /\ IF invs < MaxInv /\ ~dying
            THEN /\ invs' = invs + 1
                 /\ \E y \in VA:
                      a' = y
                 /\ \/ /\ pc' = [pc EXCEPT !["vm"] = "V1"]
                    \/ /\ pc' = [pc EXCEPT !["vm"] = "V2"]
                    \/ /\ pc' = [pc EXCEPT !["vm"] = "V3"]
                    \/ /\ pc' = [pc EXCEPT !["vm"] = "V4"]
                    \/ /\ pc' = [pc EXCEPT !["vm"] = "V6"]
                    \/ /\ pc' = [pc EXCEPT !["vm"] = "V5"]
            ELSE /\ pc' = [pc EXCEPT !["vm"] = "Done"]
                 /\ UNCHANGED << invs, a >>
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                      cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                      pds, bad, reused, stack, rng, who, left, x, sq, ct, got,
                      pops, todo, has >>

V1 == /\ pc["vm"] = "V1"
      /\ "unmap" \in Acts /\ mlock = "free"
      /\ mlock' = "vm"
      /\ active' = active + 1
      /\ pc' = [pc EXCEPT !["vm"] = "V1a"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, cutting, cuts,
                      calls, sseq, slock, subd, sfreed, dying, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

V1a == /\ pc["vm"] = "V1a"
       /\ IF ~V("unmapnonotify")
             THEN /\ /\ rng' = [rng EXCEPT !["vm"] = {a}]
                     /\ stack' = [stack EXCEPT !["vm"] = << [ procedure |->  "inval",
                                                              pc        |->  "V1b",
                                                              left      |->  left["vm"],
                                                              x         |->  x["vm"],
                                                              rng       |->  rng["vm"],
                                                              who       |->  who["vm"] ] >>
                                                          \o stack["vm"]]
                     /\ who' = [who EXCEPT !["vm"] = Hits]
                  /\ left' = [left EXCEPT !["vm"] = {}]
                  /\ x' = [x EXCEPT !["vm"] = First]
                  /\ pc' = [pc EXCEPT !["vm"] = "I0"]
             ELSE /\ pc' = [pc EXCEPT !["vm"] = "V1b"]
                  /\ UNCHANGED << stack, rng, who, left, x >>
       /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                       cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                       invs, pds, bad, reused, sq, ct, got, pops, todo, a, has >>

V1b == /\ pc["vm"] = "V1b"
       /\ child' = child \ {map[a]}
       /\ cow' = [cow EXCEPT ![a] = FALSE]
       /\ \/ /\ map' = [map EXCEPT ![a] = 0]
             /\ UNCHANGED reused
          \/ /\ \E p \in Free:
                  /\ reused' = (reused \/ p \in Devs)
                  /\ map' = [map EXCEPT ![a] = p]
       /\ active' = active - 1
       /\ IF active' = 0 /\ Odd(mseq) /\ ~V("seqleftodd")
             THEN /\ mseq' = mseq + 1
             ELSE /\ TRUE
                  /\ mseq' = mseq
       /\ mlock' = "free"
       /\ pc' = [pc EXCEPT !["vm"] = "V0"]
       /\ UNCHANGED << pins, slot, dev, cutting, cuts, calls, sseq, slock,
                       subd, sfreed, dying, invs, pds, bad, stack, rng, who,
                       left, x, sq, ct, got, pops, todo, a, has >>

V2 == /\ pc["vm"] = "V2"
      /\ "fork" \in Acts /\ mlock = "free"
      /\ mlock' = "vm"
      /\ active' = active + 1
      /\ pc' = [pc EXCEPT !["vm"] = "V2a"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, cutting, cuts,
                      calls, sseq, slock, subd, sfreed, dying, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

V2a == /\ pc["vm"] = "V2a"
       /\ IF ~V("forknonotify")
             THEN /\ /\ rng' = [rng EXCEPT !["vm"] = VA]
                     /\ stack' = [stack EXCEPT !["vm"] = << [ procedure |->  "inval",
                                                              pc        |->  "V2b",
                                                              left      |->  left["vm"],
                                                              x         |->  x["vm"],
                                                              rng       |->  rng["vm"],
                                                              who       |->  who["vm"] ] >>
                                                          \o stack["vm"]]
                     /\ who' = [who EXCEPT !["vm"] = Hits]
                  /\ left' = [left EXCEPT !["vm"] = {}]
                  /\ x' = [x EXCEPT !["vm"] = First]
                  /\ pc' = [pc EXCEPT !["vm"] = "I0"]
             ELSE /\ pc' = [pc EXCEPT !["vm"] = "V2b"]
                  /\ UNCHANGED << stack, rng, who, left, x >>
       /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                       cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                       invs, pds, bad, reused, sq, ct, got, pops, todo, a, has >>

V2b == /\ pc["vm"] = "V2b"
       /\ cow' = [v \in VA |-> map[v] # 0 /\
                    (pins[map[v]] = 0 \/ V("forknonotify"))]
       /\ pc' = [pc EXCEPT !["vm"] = "V2c"]
       /\ UNCHANGED << map, child, pins, slot, dev, mseq, active, cutting,
                       cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                       invs, pds, bad, reused, stack, rng, who, left, x, sq,
                       ct, got, pops, todo, a, has >>

V2c == /\ pc["vm"] = "V2c"
       /\ active' = active - 1
       /\ IF active' = 0 /\ Odd(mseq) /\ ~V("seqleftodd")
             THEN /\ mseq' = mseq + 1
             ELSE /\ TRUE
                  /\ mseq' = mseq
       /\ mlock' = "free"
       /\ pc' = [pc EXCEPT !["vm"] = "V0"]
       /\ UNCHANGED << map, cow, child, pins, slot, dev, cutting, cuts, calls,
                       sseq, slock, subd, sfreed, dying, invs, pds, bad,
                       reused, stack, rng, who, left, x, sq, ct, got, pops,
                       todo, a, has >>

V3 == /\ pc["vm"] = "V3"
      /\ "write" \in Acts /\ mlock = "free"
      /\ IF map[a] # 0 /\ cow[a] /\ Free # {}
            THEN /\ LET p == CHOOSE p \in Free : TRUE IN
                      /\ reused' = (reused \/ p \in Devs)
                      /\ child' = (child \cup {map[a]})
                      /\ map' = [map EXCEPT ![a] = p]
                 /\ cow' = [cow EXCEPT ![a] = FALSE]
            ELSE /\ TRUE
                 /\ UNCHANGED << map, cow, child, reused >>
      /\ pc' = [pc EXCEPT !["vm"] = "V0"]
      /\ UNCHANGED << pins, slot, dev, mseq, active, cutting, cuts, calls,
                      sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
                      stack, rng, who, left, x, sq, ct, got, pops, todo, a,
                      has >>

V4 == /\ pc["vm"] = "V4"
      /\ "cut" \in Acts /\ cutting = 0
      /\ cutting' = IF cow[a] THEN 0 ELSE map[a]
      /\ cuts' = cuts + 1
      /\ pc' = [pc EXCEPT !["vm"] = "V4a"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, calls,
                      sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

V4a == /\ pc["vm"] = "V4a"
       /\ active' = active + 1
       /\ has' = {y \in Hits : cutting # 0 /\ slot[y][a] = cutting}
       /\ pc' = [pc EXCEPT !["vm"] = "V4b"]
       /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, cutting, cuts,
                       calls, sseq, slock, mlock, subd, sfreed, dying, invs,
                       pds, bad, reused, stack, rng, who, left, x, sq, ct, got,
                       pops, todo, a >>

V4b == /\ pc["vm"] = "V4b"
       /\ IF ~V("cutnonotify")
             THEN /\ /\ rng' = [rng EXCEPT !["vm"] = {a}]
                     /\ stack' = [stack EXCEPT !["vm"] = << [ procedure |->  "inval",
                                                              pc        |->  "V4c",
                                                              left      |->  left["vm"],
                                                              x         |->  x["vm"],
                                                              rng       |->  rng["vm"],
                                                              who       |->  who["vm"] ] >>
                                                          \o stack["vm"]]
                     /\ who' = [who EXCEPT !["vm"] = has]
                  /\ left' = [left EXCEPT !["vm"] = {}]
                  /\ x' = [x EXCEPT !["vm"] = First]
                  /\ pc' = [pc EXCEPT !["vm"] = "I0"]
             ELSE /\ pc' = [pc EXCEPT !["vm"] = "V4c"]
                  /\ UNCHANGED << stack, rng, who, left, x >>
       /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                       cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                       invs, pds, bad, reused, sq, ct, got, pops, todo, a, has >>

V4c == /\ pc["vm"] = "V4c"
       /\ active' = active - 1
       /\ IF active' = 0 /\ Odd(mseq) /\ ~V("seqleftodd")
             THEN /\ mseq' = mseq + 1
             ELSE /\ TRUE
                  /\ mseq' = mseq
       /\ pc' = [pc EXCEPT !["vm"] = "V4d"]
       /\ UNCHANGED << map, cow, child, pins, slot, dev, cutting, cuts, calls,
                       sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
                       reused, stack, rng, who, left, x, sq, ct, got, pops,
                       todo, a, has >>

V4d == /\ pc["vm"] = "V4d"
       /\ IF cutting # 0 /\ map[a] = cutting
             THEN /\ map' = [map EXCEPT ![a] = 0]
             ELSE /\ TRUE
                  /\ map' = map
       /\ pc' = [pc EXCEPT !["vm"] = "V4e"]
       /\ UNCHANGED << cow, child, pins, slot, dev, mseq, active, cutting,
                       cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                       invs, pds, bad, reused, stack, rng, who, left, x, sq,
                       ct, got, pops, todo, a, has >>

V4e == /\ pc["vm"] = "V4e"
       /\ cutting' = 0
       /\ pc' = [pc EXCEPT !["vm"] = "V0"]
       /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cuts,
                       calls, sseq, slock, mlock, subd, sfreed, dying, invs,
                       pds, bad, reused, stack, rng, who, left, x, sq, ct, got,
                       pops, todo, a, has >>

V6 == /\ pc["vm"] = "V6"
      /\ "clear" \in Acts
      /\ active' = active + 1
      /\ pc' = [pc EXCEPT !["vm"] = "V6a"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, cutting, cuts,
                      calls, sseq, slock, mlock, subd, sfreed, dying, invs,
                      pds, bad, reused, stack, rng, who, left, x, sq, ct, got,
                      pops, todo, a, has >>

V6a == /\ pc["vm"] = "V6a"
       /\ /\ rng' = [rng EXCEPT !["vm"] = {a}]
          /\ stack' = [stack EXCEPT !["vm"] = << [ procedure |->  "inval",
                                                   pc        |->  "V6b",
                                                   left      |->  left["vm"],
                                                   x         |->  x["vm"],
                                                   rng       |->  rng["vm"],
                                                   who       |->  who["vm"] ] >>
                                               \o stack["vm"]]
          /\ who' = [who EXCEPT !["vm"] = Hits]
       /\ left' = [left EXCEPT !["vm"] = {}]
       /\ x' = [x EXCEPT !["vm"] = First]
       /\ pc' = [pc EXCEPT !["vm"] = "I0"]
       /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                       cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                       invs, pds, bad, reused, sq, ct, got, pops, todo, a, has >>

V6b == /\ pc["vm"] = "V6b"
       /\ child' = child \ {map[a]}
       /\ map' = [map EXCEPT ![a] = 0]
       /\ cow' = [cow EXCEPT ![a] = FALSE]
       /\ active' = active - 1
       /\ IF active' = 0 /\ Odd(mseq) /\ ~V("seqleftodd")
             THEN /\ mseq' = mseq + 1
             ELSE /\ TRUE
                  /\ mseq' = mseq
       /\ pc' = [pc EXCEPT !["vm"] = "V0"]
       /\ UNCHANGED << pins, slot, dev, cutting, cuts, calls, sseq, slock,
                       mlock, subd, sfreed, dying, invs, pds, bad, reused,
                       stack, rng, who, left, x, sq, ct, got, pops, todo, a,
                       has >>

V5 == /\ pc["vm"] = "V5"
      /\ "child" \in Acts
      /\ child' = {}
      /\ cow' = [v \in VA |-> FALSE]
      /\ pc' = [pc EXCEPT !["vm"] = "V0"]
      /\ UNCHANGED << map, pins, slot, dev, mseq, active, cutting, cuts, calls,
                      sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

vm == V0 \/ V1 \/ V1a \/ V1b \/ V2 \/ V2a \/ V2b \/ V2c \/ V3 \/ V4 \/ V4a
         \/ V4b \/ V4c \/ V4d \/ V4e \/ V6 \/ V6a \/ V6b \/ V5

D0 == /\ pc["pd"] = "D0"
      /\ IF pds < MaxPD
            THEN /\ pds' = pds + 1
                 /\ \E v \in VA:
                      IF map[v] # 0 /\ (pins[map[v]] = 0 \/ V("pdignore"))
                         THEN /\ map' = [map EXCEPT ![v] = 0]
                              /\ cow' = [cow EXCEPT ![v] = FALSE]
                         ELSE /\ TRUE
                              /\ UNCHANGED << map, cow >>
                 /\ pc' = [pc EXCEPT !["pd"] = "D0"]
            ELSE /\ pc' = [pc EXCEPT !["pd"] = "Done"]
                 /\ UNCHANGED << map, cow, pds >>
      /\ UNCHANGED << child, pins, slot, dev, mseq, active, cutting, cuts,
                      calls, sseq, slock, mlock, subd, sfreed, dying, invs,
                      bad, reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

pd == D0

R0 == /\ pc["recl"] = "R0"
      /\ \/ /\ TRUE
            /\ pc' = [pc EXCEPT !["recl"] = "Done"]
            /\ UNCHANGED active
         \/ /\ "reclaim" \in Acts
            /\ active' = active + 1
            /\ pc' = [pc EXCEPT !["recl"] = "R1"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, cutting, cuts,
                      calls, sseq, slock, mlock, subd, sfreed, dying, invs,
                      pds, bad, reused, stack, rng, who, left, x, sq, ct, got,
                      pops, todo, a, has >>

R1 == /\ pc["recl"] = "R1"
      /\ /\ rng' = [rng EXCEPT !["recl"] = VA]
         /\ stack' = [stack EXCEPT !["recl"] = << [ procedure |->  "inval",
                                                    pc        |->  "R2",
                                                    left      |->  left["recl"],
                                                    x         |->  x["recl"],
                                                    rng       |->  rng["recl"],
                                                    who       |->  who["recl"] ] >>
                                                \o stack["recl"]]
         /\ who' = [who EXCEPT !["recl"] = Hits]
      /\ left' = [left EXCEPT !["recl"] = {}]
      /\ x' = [x EXCEPT !["recl"] = First]
      /\ pc' = [pc EXCEPT !["recl"] = "I0"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                      cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                      invs, pds, bad, reused, sq, ct, got, pops, todo, a, has >>

R2 == /\ pc["recl"] = "R2"
      /\ active' = active - 1
      /\ IF active' = 0 /\ Odd(mseq) /\ ~V("seqleftodd")
            THEN /\ mseq' = mseq + 1
            ELSE /\ TRUE
                 /\ mseq' = mseq
      /\ pc' = [pc EXCEPT !["recl"] = "Done"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, cutting, cuts, calls,
                      sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

recl == R0 \/ R1 \/ R2

E0 == /\ pc["ex"] = "E0"
      /\ \/ /\ TRUE
            /\ pc' = [pc EXCEPT !["ex"] = "Done"]
            /\ UNCHANGED <<active, dying>>
         \/ /\ "exit" \in Acts
            /\ dying' = TRUE
            /\ active' = active + 1
            /\ pc' = [pc EXCEPT !["ex"] = "E1"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, cutting, cuts,
                      calls, sseq, slock, mlock, subd, sfreed, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

E1 == /\ pc["ex"] = "E1"
      /\ IF ~V("exitnonotify")
            THEN /\ /\ rng' = [rng EXCEPT !["ex"] = VA]
                    /\ stack' = [stack EXCEPT !["ex"] = << [ procedure |->  "inval",
                                                             pc        |->  "E2",
                                                             left      |->  left["ex"],
                                                             x         |->  x["ex"],
                                                             rng       |->  rng["ex"],
                                                             who       |->  who["ex"] ] >>
                                                         \o stack["ex"]]
                    /\ who' = [who EXCEPT !["ex"] = Hits]
                 /\ left' = [left EXCEPT !["ex"] = {}]
                 /\ x' = [x EXCEPT !["ex"] = First]
                 /\ pc' = [pc EXCEPT !["ex"] = "I0"]
            ELSE /\ pc' = [pc EXCEPT !["ex"] = "E2"]
                 /\ UNCHANGED << stack, rng, who, left, x >>
      /\ UNCHANGED << map, cow, child, pins, slot, dev, mseq, active, cutting,
                      cuts, calls, sseq, slock, mlock, subd, sfreed, dying,
                      invs, pds, bad, reused, sq, ct, got, pops, todo, a, has >>

E2 == /\ pc["ex"] = "E2"
      /\ mlock = "free"
      /\ map' = [v \in VA |-> 0]
      /\ cow' = [v \in VA |-> FALSE]
      /\ pc' = [pc EXCEPT !["ex"] = "E3"]
      /\ UNCHANGED << child, pins, slot, dev, mseq, active, cutting, cuts,
                      calls, sseq, slock, mlock, subd, sfreed, dying, invs,
                      pds, bad, reused, stack, rng, who, left, x, sq, ct, got,
                      pops, todo, a, has >>

E3 == /\ pc["ex"] = "E3"
      /\ active' = active - 1
      /\ IF active' = 0 /\ Odd(mseq) /\ ~V("seqleftodd")
            THEN /\ mseq' = mseq + 1
            ELSE /\ TRUE
                 /\ mseq' = mseq
      /\ pc' = [pc EXCEPT !["ex"] = "Done"]
      /\ UNCHANGED << map, cow, child, pins, slot, dev, cutting, cuts, calls,
                      sseq, slock, mlock, subd, sfreed, dying, invs, pds, bad,
                      reused, stack, rng, who, left, x, sq, ct, got, pops,
                      todo, a, has >>

ex == E0 \/ E1 \/ E2 \/ E3

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == vm \/ pd \/ recl \/ ex
           \/ (\E self \in ProcSet: inval(self))
           \/ (\E self \in S: drv(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in S : WF_vars(drv(self))
        /\ WF_vars(vm) /\ WF_vars(inval("vm"))
        /\ WF_vars(pd)
        /\ WF_vars(recl) /\ WF_vars(inval("recl"))
        /\ WF_vars(ex) /\ WF_vars(inval("ex"))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

\* nobody has forgotten a pin, and none is taken twice
PinOK == \A p \in Pg : pins[p] =
           Cardinality({<<s, v>> \in S \X VA : slot[s][v] = p}) +
           Cardinality({<<s, v>> \in S \X VA : got[s][v] = p})
=============================================================================
