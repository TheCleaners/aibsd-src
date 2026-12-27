------------------------------- MODULE UvmPin -------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Long-term pins of user pages: uvm_pin(9), sys/uvm/uvm_pin.c, and the
 * places in UVM that have to know of them (uvm_pagefree, amap_copy and
 * uvm_mapent_forkcopy, the page daemon and relocation).
 *
 * One address of a process P, whose memory is anonymous.  Threads of P
 * pin the page there for a device and unpin it later ("holders"), touch
 * the address, unmap it and map something new, and fork; the child C
 * shares the anon copy-on-write or has one of its own, writes to it, and
 * exits.  The page daemon pages out what it finds, and relocation moves
 * it.  Freed pages are used again.
 *
 * Each label is one step.  The map lock of P (readers and a writer) and
 * the amap lock (P's and C's amap have the same one) are modelled as
 * locks.  What is done with a page's interlock held is one step, for
 * nothing else happens under it.  An unpin takes only the interlock.
 *
 * Checked:
 *   Kept      a pinned page is not free
 *   Stays     a pinned page of an anon is not on its way out to swap
 *   Same      while P has not unmapped the address, what it finds there
 *             is the page the device has, whatever was forked, written
 *             or paged meanwhile
 *   Apart     the child never has a page that a device has through P
 *   Cow       a page that two processes share is writable for neither
 *   NoLeak    a page in use has an owner or a pin, or is being freed
 *   Count     the pins of a page are those of its holders
 *   Charge    what is charged is what the holders have or are trying to
 *             get: nothing is left behind by a pin that failed
 *   Limit     and never more than the limit
 *
 * Variants, each caught by the property named:
 *   nohold      uvm_pagefree() does not look at the pins (Kept)
 *   pinunlocked the pin is taken after the amap lock was dropped (Stays)
 *   pdpinned    the page daemon takes pinned pages (Stays)
 *   pinbusy     a page with I/O in progress is pinned (Stays)
 *   relocpin    relocation moves pinned pages (Same)
 *   nobreakcow  a shared page is pinned as it is (Apart)
 *   forkshares  fork shares a pinned page (Apart)
 *   parentcopy  fork leaves the pinned page to the child and gives the
 *               parent the copy, as copying at the next write does (Same)
 *   noprotect   fork shares pages and leaves the parent's mapping
 *               writable (Cow)
 *   norecheck   uvm_pagefree() leaves the page to its pins, without
 *               looking again with the interlock held whether there still
 *               are any: the deferred free is lost (NoLeak)
 *   nofree      the last unpin does not free a page without owner (NoLeak)
 *   noundo      a pin that fails keeps its charge (Charge)
 *   limitrace   the limit is compared, and the charge made later (Limit)
 *
 * Left out: pages of objects, whose owner's lock is the object's and
 * which nothing copies; loans (a pin breaks one first, and a wired page
 * cannot be loaned); more than one page per pin; that a holder comes to
 * its page in the end if others fork all the time.
 *)
EXTENDS Naturals, FiniteSets, Sequences

CONSTANTS Holders, MaxPg, Lim, Variant

V(x) == Variant = x
Pg == 1..MaxPg
Nobody == "nobody"
NoPte == [pg |-> 0, w |-> FALSE]

(* --algorithm UvmPin {
variables
  \* Pages: in use, the anon that owns it (0: none), pins, I/O in
  \* progress, and to be freed when that is done.
  used = [p \in Pg |-> p = 1],
  own  = [p \in Pg |-> IF p = 1 THEN 1 ELSE 0],
  pin  = [p \in Pg |-> 0],
  busy = [p \in Pg |-> FALSE],
  rel  = [p \in Pg |-> FALSE],
  \* Anons: references, and the page (0: it is in swap).
  ref  = [a \in Pg |-> IF a = 1 THEN 1 ELSE 0],
  page = [a \in Pg |-> IF a = 1 THEN 1 ELSE 0],
  \* The address: its anon (0: not mapped) and what the pmap has.
  map  = [x \in {"P", "C"} |-> IF x = "P" THEN 1 ELSE 0],
  pte  = [x \in {"P", "C"} |-> NoPte],
  \* The map lock of P, and the lock of the amaps.
  rd = {}, wrl = FALSE, amap = Nobody,
  charged = 0,
  \* What each holder has, and whether P has unmapped it since.
  has  = [h \in Holders |-> 0],
  gone = [h \in Holders |-> FALSE],
  owes = [h \in Holders |-> FALSE];

define {
  FreePg == {p \in Pg : ~used[p]}
  FreeAn == {a \in Pg : ref[a] = 0 /\ page[a] = 0}
  Low(S) == CHOOSE p \in S : \A q \in S : p <= q

  Held(p) == {h \in Holders : has[h] = p}

  Kept == \A p \in Pg : pin[p] > 0 => used[p]
  Stays == \A p \in Pg : pin[p] > 0 /\ own[p] # 0 => ~busy[p]
  Same == \A h \in Holders : has[h] # 0 /\ ~gone[h] =>
	    map["P"] # 0 /\ page[map["P"]] = has[h]
  Apart == \A h \in Holders : has[h] # 0 /\ map["C"] # 0 =>
	    page[map["C"]] # has[h]
  Cow == \A x \in {"P", "C"} : pte[x].w /\ ~wrl =>
	    pte[x].pg # 0 /\ ref[own[pte[x].pg]] = 1
  Count == \A p \in Pg : pin[p] = Cardinality(Held(p))
  Charge == charged = Cardinality({h \in Holders : owes[h]})
  Limit == charged <= Lim
}

\* The write fault of process x at the address, or the one a pin makes:
\* page the anon in, or copy a shared one.  With the map and amap locks.
macro Fault(x) {
  await amap = Nobody /\ map[x] # 0;
  if (page[map[x]] = 0) {
    await FreePg # {};
    with (a = map[x], p = Low(FreePg)) {
      used[p] := TRUE; own[p] := a; page[a] := p;
      pte[x] := [pg |-> p, w |-> ref[a] = 1];
    };
  } else if (busy[page[map[x]]]) {
    \* wait for the I/O
    await FALSE;
  } else if (ref[map[x]] > 1) {
    await FreePg # {} /\ FreeAn # {};
    with (a = map[x], p = Low(FreePg), n = Low(FreeAn)) {
      used[p] := TRUE; own[p] := n; page[n] := p;
      ref := [ref EXCEPT ![a] = @ - 1, ![n] = 1];
      map[x] := n;
      pte[x] := [pg |-> p, w |-> TRUE];
    };
  } else {
    pte[x] := [pg |-> page[map[x]], w |-> TRUE];
  };
}

\* uvm_pagefree(), with the owner's lock held.
procedure Free(fp = 0)
variables seen = FALSE;
{
R1: seen := pin[fp] > 0 /\ ~V("nohold");
R2: if (seen) {
      \* with the interlock: are there still pins?
      if (pin[fp] > 0 \/ V("norecheck")) {
	page[own[fp]] := 0;
	own[fp] := 0;
	busy[fp] := FALSE;
	return;
      };
    };
R3: page[own[fp]] := 0;
    own[fp] := 0;
    busy[fp] := FALSE;
    used[fp] := FALSE;
    return;
}

\* Drop process x's reference to its anon (amap_unref, uvm_anfree); the
\* caller has the amap lock.
procedure Drop(dx = "P")
variables da = 0;
{
D1: da := map[dx];
    map[dx] := 0;
    pte[dx] := NoPte;
    if (dx = "P") {
      gone := [h \in Holders |-> gone[h] \/ has[h] # 0];
    };
    ref[da] := ref[da] - 1;
    if (ref[da] = 0 /\ page[da] # 0) {
      if (busy[page[da]]) {
	rel[page[da]] := TRUE;		\* the page daemon does it
      } else {
	call Free(page[da]);
      };
    };
D2: skip;
    return;
}

fair process (holder \in Holders)
variables pg = 0, last = FALSE, ok = FALSE;
{
H0: while (TRUE) {
      \* uvm_pin_charge()
      if (V("limitrace")) {
	ok := charged < Lim;
      } else if (charged < Lim) {
	charged := charged + 1;
	owes[self] := TRUE;
	ok := TRUE;
      };
H1:   if (ok) {
	if (V("limitrace")) {
	  charged := charged + 1;
	  owes[self] := TRUE;
	};
H2:	await ~wrl;
	rd := rd \cup {self};
H3:	if (map["P"] = 0) {
	  \* EFAULT: undo the charge
	  rd := rd \ {self};
	  if (~V("noundo")) { charged := charged - 1 };
	  owes[self] := FALSE;
	} else {
	  await amap = Nobody;
	  amap := self;
H4:	  \* uvm_pin_anon()
	  if (page[map["P"]] # 0 /\
	      (~busy[page[map["P"]]] \/ V("pinbusy")) /\
	      (ref[map["P"]] = 1 \/ V("nobreakcow"))) {
	    pg := page[map["P"]];
	    if (V("pinunlocked")) {
	      amap := Nobody;
	      rd := rd \ {self};
	    } else {
	      pin[pg] := pin[pg] + 1;
	      has[self] := pg;
	      gone[self] := FALSE;
	    };
H5:	    if (V("pinunlocked")) {
	      pin[pg] := pin[pg] + 1;
	      has[self] := pg;
	      gone[self] := map["P"] = 0;
	    } else {
	      amap := Nobody;
	      rd := rd \ {self};
	    };
H6:	    \* the device works; then uvm_page_unpin(), interlock only
	    pin[pg] := pin[pg] - 1;
	    has[self] := 0;
	    last := pin[pg] = 0 /\ own[pg] = 0;
H7:	    if (last) {
	      if (~V("nofree")) { used[pg] := FALSE };
	    };
	    last := FALSE;
	    pg := 0;
	    gone[self] := FALSE;
	    charged := charged - 1;
	    owes[self] := FALSE;
	  } else {
	    amap := Nobody;
	    rd := rd \ {self};
H8:	    \* uvm_fault_internal(UVM_FAULT_PIN), and look again; if the
	    \* address is no longer mapped the next look finds that
	    either {
	      await ~wrl;
	      Fault("P");
	    } or {
	      await map["P"] = 0 /\ ~wrl;
	    };
	    goto H2;
	  };
	};
      };
H9:   ok := FALSE;
    };
}

\* Threads of P that touch, unmap, map and fork; and the child.
fair process (vm = "vm")
{
V0: while (TRUE) {
      either {
	\* P writes to the address, or maps something new there
	await ~wrl;
	if (map["P"] # 0) {
	  Fault("P");
	} else {
	  await FreeAn # {};
	  with (n = Low(FreeAn)) { ref[n] := 1; map["P"] := n };
	};
      } or {
	\* the child writes to it
	Fault("C");
      } or {
	\* the child exits
	await map["C"] # 0 /\ amap = Nobody;
	amap := "vm";
	call Drop("C");
VC:	amap := Nobody;
      } or {
	\* munmap, or exit
	await map["P"] # 0 /\ rd = {} /\ ~wrl;
	wrl := TRUE;
VU:	await amap = Nobody;
	amap := "vm";
	call Drop("P");
VV:	amap := Nobody;
	wrl := FALSE;
      } or {
	\* fork: uvm_mapent_forkcopy()
	await map["P"] # 0 /\ map["C"] = 0 /\ rd = {} /\ ~wrl;
	wrl := TRUE;
	if (~V("noprotect")) { pte["P"] := NoPte };
VF:	await amap = Nobody;
	if (page[map["P"]] # 0 /\ pin[page[map["P"]]] > 0 /\
	    ~V("forkshares")) {
	  \* amap_copy() copies what is pinned
	  await FreePg # {} /\ FreeAn # {};
	  with (p = Low(FreePg), n = Low(FreeAn)) {
	    used[p] := TRUE; own[p] := n; page[n] := p; ref[n] := 1;
	    if (V("parentcopy")) {
	      map := [map EXCEPT !["C"] = map["P"], !["P"] = n];
	    } else {
	      map["C"] := n;
	    };
	  };
	} else {
	  ref[map["P"]] := ref[map["P"]] + 1;
	  map["C"] := map["P"];
	};
VG:	wrl := FALSE;
      };
    };
}

\* The page daemon, and relocation.
fair process (pd = "pd")
variables vp = 0;
{
P0: while (TRUE) {
      either {
	await amap = Nobody;
	with (p \in {q \in Pg : used[q] /\ own[q] # 0 /\ ~busy[q] /\
	    (pin[q] = 0 \/ V("pdpinned"))}) {
	  await ref[own[p]] > 0;
	  vp := p;
	  busy[p] := TRUE;
	  pte := [x \in {"P", "C"} |->
	      IF pte[x].pg = p THEN NoPte ELSE pte[x]];
	};
P1:	\* the write to swap is done
	await amap = Nobody;
	amap := "pd";
	rel[vp] := FALSE;
	call Free(vp);
P2:	amap := Nobody;
	vp := 0;
      } or {
	\* uvm_page_relocate(), all of it with the owner locked
	await amap = Nobody /\ FreePg # {};
	with (p \in {q \in Pg : used[q] /\ own[q] # 0 /\ ~busy[q] /\
	    (pin[q] = 0 \/ V("relocpin"))}, n = Low(FreePg)) {
	  await ref[own[p]] > 0;
	  page[own[p]] := n;
	  own := [own EXCEPT ![n] = own[p], ![p] = 0];
	  used := [used EXCEPT ![n] = TRUE, ![p] = pin[p] > 0];
	  pte := [x \in {"P", "C"} |->
	      IF pte[x].pg = p THEN NoPte ELSE pte[x]];
	};
      };
    };
}
} *)
\* BEGIN TRANSLATION
VARIABLES used, own, pin, busy, rel, ref, page, map, pte, rd, wrl, amap, 
          charged, has, gone, owes, pc, stack

(* define statement *)
FreePg == {p \in Pg : ~used[p]}
FreeAn == {a \in Pg : ref[a] = 0 /\ page[a] = 0}
Low(S) == CHOOSE p \in S : \A q \in S : p <= q

Held(p) == {h \in Holders : has[h] = p}

Kept == \A p \in Pg : pin[p] > 0 => used[p]
Stays == \A p \in Pg : pin[p] > 0 /\ own[p] # 0 => ~busy[p]
Same == \A h \in Holders : has[h] # 0 /\ ~gone[h] =>
          map["P"] # 0 /\ page[map["P"]] = has[h]
Apart == \A h \in Holders : has[h] # 0 /\ map["C"] # 0 =>
          page[map["C"]] # has[h]
Cow == \A x \in {"P", "C"} : pte[x].w /\ ~wrl =>
          pte[x].pg # 0 /\ ref[own[pte[x].pg]] = 1
Count == \A p \in Pg : pin[p] = Cardinality(Held(p))
Charge == charged = Cardinality({h \in Holders : owes[h]})
Limit == charged <= Lim

VARIABLES fp, seen, dx, da, pg, last, ok, vp

vars == << used, own, pin, busy, rel, ref, page, map, pte, rd, wrl, amap, 
           charged, has, gone, owes, pc, stack, fp, seen, dx, da, pg, last, 
           ok, vp >>

ProcSet == (Holders) \cup {"vm"} \cup {"pd"}

Init == (* Global variables *)
        /\ used = [p \in Pg |-> p = 1]
        /\ own = [p \in Pg |-> IF p = 1 THEN 1 ELSE 0]
        /\ pin = [p \in Pg |-> 0]
        /\ busy = [p \in Pg |-> FALSE]
        /\ rel = [p \in Pg |-> FALSE]
        /\ ref = [a \in Pg |-> IF a = 1 THEN 1 ELSE 0]
        /\ page = [a \in Pg |-> IF a = 1 THEN 1 ELSE 0]
        /\ map = [x \in {"P", "C"} |-> IF x = "P" THEN 1 ELSE 0]
        /\ pte = [x \in {"P", "C"} |-> NoPte]
        /\ rd = {}
        /\ wrl = FALSE
        /\ amap = Nobody
        /\ charged = 0
        /\ has = [h \in Holders |-> 0]
        /\ gone = [h \in Holders |-> FALSE]
        /\ owes = [h \in Holders |-> FALSE]
        (* Procedure Free *)
        /\ fp = [ self \in ProcSet |-> 0]
        /\ seen = [ self \in ProcSet |-> FALSE]
        (* Procedure Drop *)
        /\ dx = [ self \in ProcSet |-> "P"]
        /\ da = [ self \in ProcSet |-> 0]
        (* Process holder *)
        /\ pg = [self \in Holders |-> 0]
        /\ last = [self \in Holders |-> FALSE]
        /\ ok = [self \in Holders |-> FALSE]
        (* Process pd *)
        /\ vp = 0
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in Holders -> "H0"
                                        [] self = "vm" -> "V0"
                                        [] self = "pd" -> "P0"]

R1(self) == /\ pc[self] = "R1"
            /\ seen' = [seen EXCEPT ![self] = pin[fp[self]] > 0 /\ ~V("nohold")]
            /\ pc' = [pc EXCEPT ![self] = "R2"]
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, 
                            wrl, amap, charged, has, gone, owes, stack, fp, dx, 
                            da, pg, last, ok, vp >>

R2(self) == /\ pc[self] = "R2"
            /\ IF seen[self]
                  THEN /\ IF pin[fp[self]] > 0 \/ V("norecheck")
                             THEN /\ page' = [page EXCEPT ![own[fp[self]]] = 0]
                                  /\ own' = [own EXCEPT ![fp[self]] = 0]
                                  /\ busy' = [busy EXCEPT ![fp[self]] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                                  /\ seen' = [seen EXCEPT ![self] = Head(stack[self]).seen]
                                  /\ fp' = [fp EXCEPT ![self] = Head(stack[self]).fp]
                                  /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "R3"]
                                  /\ UNCHANGED << own, busy, page, stack, fp, 
                                                  seen >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "R3"]
                       /\ UNCHANGED << own, busy, page, stack, fp, seen >>
            /\ UNCHANGED << used, pin, rel, ref, map, pte, rd, wrl, amap, 
                            charged, has, gone, owes, dx, da, pg, last, ok, vp >>

R3(self) == /\ pc[self] = "R3"
            /\ page' = [page EXCEPT ![own[fp[self]]] = 0]
            /\ own' = [own EXCEPT ![fp[self]] = 0]
            /\ busy' = [busy EXCEPT ![fp[self]] = FALSE]
            /\ used' = [used EXCEPT ![fp[self]] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ seen' = [seen EXCEPT ![self] = Head(stack[self]).seen]
            /\ fp' = [fp EXCEPT ![self] = Head(stack[self]).fp]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << pin, rel, ref, map, pte, rd, wrl, amap, charged, 
                            has, gone, owes, dx, da, pg, last, ok, vp >>

Free(self) == R1(self) \/ R2(self) \/ R3(self)

D1(self) == /\ pc[self] = "D1"
            /\ da' = [da EXCEPT ![self] = map[dx[self]]]
            /\ map' = [map EXCEPT ![dx[self]] = 0]
            /\ pte' = [pte EXCEPT ![dx[self]] = NoPte]
            /\ IF dx[self] = "P"
                  THEN /\ gone' = [h \in Holders |-> gone[h] \/ has[h] # 0]
                  ELSE /\ TRUE
                       /\ gone' = gone
            /\ ref' = [ref EXCEPT ![da'[self]] = ref[da'[self]] - 1]
            /\ IF ref'[da'[self]] = 0 /\ page[da'[self]] # 0
                  THEN /\ IF busy[page[da'[self]]]
                             THEN /\ rel' = [rel EXCEPT ![page[da'[self]]] = TRUE]
                                  /\ pc' = [pc EXCEPT ![self] = "D2"]
                                  /\ UNCHANGED << stack, fp, seen >>
                             ELSE /\ /\ fp' = [fp EXCEPT ![self] = page[da'[self]]]
                                     /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "Free",
                                                                              pc        |->  "D2",
                                                                              seen      |->  seen[self],
                                                                              fp        |->  fp[self] ] >>
                                                                          \o stack[self]]
                                  /\ seen' = [seen EXCEPT ![self] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = "R1"]
                                  /\ rel' = rel
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D2"]
                       /\ UNCHANGED << rel, stack, fp, seen >>
            /\ UNCHANGED << used, own, pin, busy, page, rd, wrl, amap, charged, 
                            has, owes, dx, pg, last, ok, vp >>

D2(self) == /\ pc[self] = "D2"
            /\ TRUE
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ da' = [da EXCEPT ![self] = Head(stack[self]).da]
            /\ dx' = [dx EXCEPT ![self] = Head(stack[self]).dx]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, 
                            wrl, amap, charged, has, gone, owes, fp, seen, pg, 
                            last, ok, vp >>

Drop(self) == D1(self) \/ D2(self)

H0(self) == /\ pc[self] = "H0"
            /\ IF V("limitrace")
                  THEN /\ ok' = [ok EXCEPT ![self] = charged < Lim]
                       /\ UNCHANGED << charged, owes >>
                  ELSE /\ IF charged < Lim
                             THEN /\ charged' = charged + 1
                                  /\ owes' = [owes EXCEPT ![self] = TRUE]
                                  /\ ok' = [ok EXCEPT ![self] = TRUE]
                             ELSE /\ TRUE
                                  /\ UNCHANGED << charged, owes, ok >>
            /\ pc' = [pc EXCEPT ![self] = "H1"]
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, 
                            wrl, amap, has, gone, stack, fp, seen, dx, da, pg, 
                            last, vp >>

H1(self) == /\ pc[self] = "H1"
            /\ IF ok[self]
                  THEN /\ IF V("limitrace")
                             THEN /\ charged' = charged + 1
                                  /\ owes' = [owes EXCEPT ![self] = TRUE]
                             ELSE /\ TRUE
                                  /\ UNCHANGED << charged, owes >>
                       /\ pc' = [pc EXCEPT ![self] = "H2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "H9"]
                       /\ UNCHANGED << charged, owes >>
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, 
                            wrl, amap, has, gone, stack, fp, seen, dx, da, pg, 
                            last, ok, vp >>

H2(self) == /\ pc[self] = "H2"
            /\ ~wrl
            /\ rd' = (rd \cup {self})
            /\ pc' = [pc EXCEPT ![self] = "H3"]
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, 
                            wrl, amap, charged, has, gone, owes, stack, fp, 
                            seen, dx, da, pg, last, ok, vp >>

H3(self) == /\ pc[self] = "H3"
            /\ IF map["P"] = 0
                  THEN /\ rd' = rd \ {self}
                       /\ IF ~V("noundo")
                             THEN /\ charged' = charged - 1
                             ELSE /\ TRUE
                                  /\ UNCHANGED charged
                       /\ owes' = [owes EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "H9"]
                       /\ amap' = amap
                  ELSE /\ amap = Nobody
                       /\ amap' = self
                       /\ pc' = [pc EXCEPT ![self] = "H4"]
                       /\ UNCHANGED << rd, charged, owes >>
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, 
                            wrl, has, gone, stack, fp, seen, dx, da, pg, last, 
                            ok, vp >>

H4(self) == /\ pc[self] = "H4"
            /\ IF page[map["P"]] # 0 /\
                  (~busy[page[map["P"]]] \/ V("pinbusy")) /\
                  (ref[map["P"]] = 1 \/ V("nobreakcow"))
                  THEN /\ pg' = [pg EXCEPT ![self] = page[map["P"]]]
                       /\ IF V("pinunlocked")
                             THEN /\ amap' = Nobody
                                  /\ rd' = rd \ {self}
                                  /\ UNCHANGED << pin, has, gone >>
                             ELSE /\ pin' = [pin EXCEPT ![pg'[self]] = pin[pg'[self]] + 1]
                                  /\ has' = [has EXCEPT ![self] = pg'[self]]
                                  /\ gone' = [gone EXCEPT ![self] = FALSE]
                                  /\ UNCHANGED << rd, amap >>
                       /\ pc' = [pc EXCEPT ![self] = "H5"]
                  ELSE /\ amap' = Nobody
                       /\ rd' = rd \ {self}
                       /\ pc' = [pc EXCEPT ![self] = "H8"]
                       /\ UNCHANGED << pin, has, gone, pg >>
            /\ UNCHANGED << used, own, busy, rel, ref, page, map, pte, wrl, 
                            charged, owes, stack, fp, seen, dx, da, last, ok, 
                            vp >>

H5(self) == /\ pc[self] = "H5"
            /\ IF V("pinunlocked")
                  THEN /\ pin' = [pin EXCEPT ![pg[self]] = pin[pg[self]] + 1]
                       /\ has' = [has EXCEPT ![self] = pg[self]]
                       /\ gone' = [gone EXCEPT ![self] = map["P"] = 0]
                       /\ UNCHANGED << rd, amap >>
                  ELSE /\ amap' = Nobody
                       /\ rd' = rd \ {self}
                       /\ UNCHANGED << pin, has, gone >>
            /\ pc' = [pc EXCEPT ![self] = "H6"]
            /\ UNCHANGED << used, own, busy, rel, ref, page, map, pte, wrl, 
                            charged, owes, stack, fp, seen, dx, da, pg, last, 
                            ok, vp >>

H6(self) == /\ pc[self] = "H6"
            /\ pin' = [pin EXCEPT ![pg[self]] = pin[pg[self]] - 1]
            /\ has' = [has EXCEPT ![self] = 0]
            /\ last' = [last EXCEPT ![self] = pin'[pg[self]] = 0 /\ own[pg[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = "H7"]
            /\ UNCHANGED << used, own, busy, rel, ref, page, map, pte, rd, wrl, 
                            amap, charged, gone, owes, stack, fp, seen, dx, da, 
                            pg, ok, vp >>

H7(self) == /\ pc[self] = "H7"
            /\ IF last[self]
                  THEN /\ IF ~V("nofree")
                             THEN /\ used' = [used EXCEPT ![pg[self]] = FALSE]
                             ELSE /\ TRUE
                                  /\ used' = used
                  ELSE /\ TRUE
                       /\ used' = used
            /\ last' = [last EXCEPT ![self] = FALSE]
            /\ pg' = [pg EXCEPT ![self] = 0]
            /\ gone' = [gone EXCEPT ![self] = FALSE]
            /\ charged' = charged - 1
            /\ owes' = [owes EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "H9"]
            /\ UNCHANGED << own, pin, busy, rel, ref, page, map, pte, rd, wrl, 
                            amap, has, stack, fp, seen, dx, da, ok, vp >>

H8(self) == /\ pc[self] = "H8"
            /\ \/ /\ ~wrl
                  /\ amap = Nobody /\ map["P"] # 0
                  /\ IF page[map["P"]] = 0
                        THEN /\ FreePg # {}
                             /\ LET a == map["P"] IN
                                  LET p == Low(FreePg) IN
                                    /\ used' = [used EXCEPT ![p] = TRUE]
                                    /\ own' = [own EXCEPT ![p] = a]
                                    /\ page' = [page EXCEPT ![a] = p]
                                    /\ pte' = [pte EXCEPT !["P"] = [pg |-> p, w |-> ref[a] = 1]]
                             /\ UNCHANGED << ref, map >>
                        ELSE /\ IF busy[page[map["P"]]]
                                   THEN /\ FALSE
                                        /\ UNCHANGED << used, own, ref, page, 
                                                        map, pte >>
                                   ELSE /\ IF ref[map["P"]] > 1
                                              THEN /\ FreePg # {} /\ FreeAn # {}
                                                   /\ LET a == map["P"] IN
                                                        LET p == Low(FreePg) IN
                                                          LET n == Low(FreeAn) IN
                                                            /\ used' = [used EXCEPT ![p] = TRUE]
                                                            /\ own' = [own EXCEPT ![p] = n]
                                                            /\ page' = [page EXCEPT ![n] = p]
                                                            /\ ref' = [ref EXCEPT ![a] = @ - 1, ![n] = 1]
                                                            /\ map' = [map EXCEPT !["P"] = n]
                                                            /\ pte' = [pte EXCEPT !["P"] = [pg |-> p, w |-> TRUE]]
                                              ELSE /\ pte' = [pte EXCEPT !["P"] = [pg |-> page[map["P"]], w |-> TRUE]]
                                                   /\ UNCHANGED << used, own, 
                                                                   ref, page, 
                                                                   map >>
               \/ /\ map["P"] = 0 /\ ~wrl
                  /\ UNCHANGED <<used, own, ref, page, map, pte>>
            /\ pc' = [pc EXCEPT ![self] = "H2"]
            /\ UNCHANGED << pin, busy, rel, rd, wrl, amap, charged, has, gone, 
                            owes, stack, fp, seen, dx, da, pg, last, ok, vp >>

H9(self) == /\ pc[self] = "H9"
            /\ ok' = [ok EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "H0"]
            /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, 
                            wrl, amap, charged, has, gone, owes, stack, fp, 
                            seen, dx, da, pg, last, vp >>

holder(self) == H0(self) \/ H1(self) \/ H2(self) \/ H3(self) \/ H4(self)
                   \/ H5(self) \/ H6(self) \/ H7(self) \/ H8(self)
                   \/ H9(self)

V0 == /\ pc["vm"] = "V0"
      /\ \/ /\ ~wrl
            /\ IF map["P"] # 0
                  THEN /\ amap = Nobody /\ map["P"] # 0
                       /\ IF page[map["P"]] = 0
                             THEN /\ FreePg # {}
                                  /\ LET a == map["P"] IN
                                       LET p == Low(FreePg) IN
                                         /\ used' = [used EXCEPT ![p] = TRUE]
                                         /\ own' = [own EXCEPT ![p] = a]
                                         /\ page' = [page EXCEPT ![a] = p]
                                         /\ pte' = [pte EXCEPT !["P"] = [pg |-> p, w |-> ref[a] = 1]]
                                  /\ UNCHANGED << ref, map >>
                             ELSE /\ IF busy[page[map["P"]]]
                                        THEN /\ FALSE
                                             /\ UNCHANGED << used, own, ref, 
                                                             page, map, pte >>
                                        ELSE /\ IF ref[map["P"]] > 1
                                                   THEN /\ FreePg # {} /\ FreeAn # {}
                                                        /\ LET a == map["P"] IN
                                                             LET p == Low(FreePg) IN
                                                               LET n == Low(FreeAn) IN
                                                                 /\ used' = [used EXCEPT ![p] = TRUE]
                                                                 /\ own' = [own EXCEPT ![p] = n]
                                                                 /\ page' = [page EXCEPT ![n] = p]
                                                                 /\ ref' = [ref EXCEPT ![a] = @ - 1, ![n] = 1]
                                                                 /\ map' = [map EXCEPT !["P"] = n]
                                                                 /\ pte' = [pte EXCEPT !["P"] = [pg |-> p, w |-> TRUE]]
                                                   ELSE /\ pte' = [pte EXCEPT !["P"] = [pg |-> page[map["P"]], w |-> TRUE]]
                                                        /\ UNCHANGED << used, 
                                                                        own, 
                                                                        ref, 
                                                                        page, 
                                                                        map >>
                  ELSE /\ FreeAn # {}
                       /\ LET n == Low(FreeAn) IN
                            /\ ref' = [ref EXCEPT ![n] = 1]
                            /\ map' = [map EXCEPT !["P"] = n]
                       /\ UNCHANGED << used, own, page, pte >>
            /\ pc' = [pc EXCEPT !["vm"] = "V0"]
            /\ UNCHANGED <<wrl, amap, stack, dx, da>>
         \/ /\ amap = Nobody /\ map["C"] # 0
            /\ IF page[map["C"]] = 0
                  THEN /\ FreePg # {}
                       /\ LET a == map["C"] IN
                            LET p == Low(FreePg) IN
                              /\ used' = [used EXCEPT ![p] = TRUE]
                              /\ own' = [own EXCEPT ![p] = a]
                              /\ page' = [page EXCEPT ![a] = p]
                              /\ pte' = [pte EXCEPT !["C"] = [pg |-> p, w |-> ref[a] = 1]]
                       /\ UNCHANGED << ref, map >>
                  ELSE /\ IF busy[page[map["C"]]]
                             THEN /\ FALSE
                                  /\ UNCHANGED << used, own, ref, page, map, 
                                                  pte >>
                             ELSE /\ IF ref[map["C"]] > 1
                                        THEN /\ FreePg # {} /\ FreeAn # {}
                                             /\ LET a == map["C"] IN
                                                  LET p == Low(FreePg) IN
                                                    LET n == Low(FreeAn) IN
                                                      /\ used' = [used EXCEPT ![p] = TRUE]
                                                      /\ own' = [own EXCEPT ![p] = n]
                                                      /\ page' = [page EXCEPT ![n] = p]
                                                      /\ ref' = [ref EXCEPT ![a] = @ - 1, ![n] = 1]
                                                      /\ map' = [map EXCEPT !["C"] = n]
                                                      /\ pte' = [pte EXCEPT !["C"] = [pg |-> p, w |-> TRUE]]
                                        ELSE /\ pte' = [pte EXCEPT !["C"] = [pg |-> page[map["C"]], w |-> TRUE]]
                                             /\ UNCHANGED << used, own, ref, 
                                                             page, map >>
            /\ pc' = [pc EXCEPT !["vm"] = "V0"]
            /\ UNCHANGED <<wrl, amap, stack, dx, da>>
         \/ /\ map["C"] # 0 /\ amap = Nobody
            /\ amap' = "vm"
            /\ /\ dx' = [dx EXCEPT !["vm"] = "C"]
               /\ stack' = [stack EXCEPT !["vm"] = << [ procedure |->  "Drop",
                                                        pc        |->  "VC",
                                                        da        |->  da["vm"],
                                                        dx        |->  dx["vm"] ] >>
                                                    \o stack["vm"]]
            /\ da' = [da EXCEPT !["vm"] = 0]
            /\ pc' = [pc EXCEPT !["vm"] = "D1"]
            /\ UNCHANGED <<used, own, ref, page, map, pte, wrl>>
         \/ /\ map["P"] # 0 /\ rd = {} /\ ~wrl
            /\ wrl' = TRUE
            /\ pc' = [pc EXCEPT !["vm"] = "VU"]
            /\ UNCHANGED <<used, own, ref, page, map, pte, amap, stack, dx, da>>
         \/ /\ map["P"] # 0 /\ map["C"] = 0 /\ rd = {} /\ ~wrl
            /\ wrl' = TRUE
            /\ IF ~V("noprotect")
                  THEN /\ pte' = [pte EXCEPT !["P"] = NoPte]
                  ELSE /\ TRUE
                       /\ pte' = pte
            /\ pc' = [pc EXCEPT !["vm"] = "VF"]
            /\ UNCHANGED <<used, own, ref, page, map, amap, stack, dx, da>>
      /\ UNCHANGED << pin, busy, rel, rd, charged, has, gone, owes, fp, seen, 
                      pg, last, ok, vp >>

VC == /\ pc["vm"] = "VC"
      /\ amap' = Nobody
      /\ pc' = [pc EXCEPT !["vm"] = "V0"]
      /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, wrl, 
                      charged, has, gone, owes, stack, fp, seen, dx, da, pg, 
                      last, ok, vp >>

VU == /\ pc["vm"] = "VU"
      /\ amap = Nobody
      /\ amap' = "vm"
      /\ /\ dx' = [dx EXCEPT !["vm"] = "P"]
         /\ stack' = [stack EXCEPT !["vm"] = << [ procedure |->  "Drop",
                                                  pc        |->  "VV",
                                                  da        |->  da["vm"],
                                                  dx        |->  dx["vm"] ] >>
                                              \o stack["vm"]]
      /\ da' = [da EXCEPT !["vm"] = 0]
      /\ pc' = [pc EXCEPT !["vm"] = "D1"]
      /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, wrl, 
                      charged, has, gone, owes, fp, seen, pg, last, ok, vp >>

VV == /\ pc["vm"] = "VV"
      /\ amap' = Nobody
      /\ wrl' = FALSE
      /\ pc' = [pc EXCEPT !["vm"] = "V0"]
      /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, 
                      charged, has, gone, owes, stack, fp, seen, dx, da, pg, 
                      last, ok, vp >>

VF == /\ pc["vm"] = "VF"
      /\ amap = Nobody
      /\ IF page[map["P"]] # 0 /\ pin[page[map["P"]]] > 0 /\
            ~V("forkshares")
            THEN /\ FreePg # {} /\ FreeAn # {}
                 /\ LET p == Low(FreePg) IN
                      LET n == Low(FreeAn) IN
                        /\ used' = [used EXCEPT ![p] = TRUE]
                        /\ own' = [own EXCEPT ![p] = n]
                        /\ page' = [page EXCEPT ![n] = p]
                        /\ ref' = [ref EXCEPT ![n] = 1]
                        /\ IF V("parentcopy")
                              THEN /\ map' = [map EXCEPT !["C"] = map["P"], !["P"] = n]
                              ELSE /\ map' = [map EXCEPT !["C"] = n]
            ELSE /\ ref' = [ref EXCEPT ![map["P"]] = ref[map["P"]] + 1]
                 /\ map' = [map EXCEPT !["C"] = map["P"]]
                 /\ UNCHANGED << used, own, page >>
      /\ pc' = [pc EXCEPT !["vm"] = "VG"]
      /\ UNCHANGED << pin, busy, rel, pte, rd, wrl, amap, charged, has, gone, 
                      owes, stack, fp, seen, dx, da, pg, last, ok, vp >>

VG == /\ pc["vm"] = "VG"
      /\ wrl' = FALSE
      /\ pc' = [pc EXCEPT !["vm"] = "V0"]
      /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, amap, 
                      charged, has, gone, owes, stack, fp, seen, dx, da, pg, 
                      last, ok, vp >>

vm == V0 \/ VC \/ VU \/ VV \/ VF \/ VG

P0 == /\ pc["pd"] = "P0"
      /\ \/ /\ amap = Nobody
            /\ \E p \in         {q \in Pg : used[q] /\ own[q] # 0 /\ ~busy[q] /\
                        (pin[q] = 0 \/ V("pdpinned"))}:
                 /\ ref[own[p]] > 0
                 /\ vp' = p
                 /\ busy' = [busy EXCEPT ![p] = TRUE]
                 /\ pte' =    [x \in {"P", "C"} |->
                           IF pte[x].pg = p THEN NoPte ELSE pte[x]]
            /\ pc' = [pc EXCEPT !["pd"] = "P1"]
            /\ UNCHANGED <<used, own, page>>
         \/ /\ amap = Nobody /\ FreePg # {}
            /\ \E p \in         {q \in Pg : used[q] /\ own[q] # 0 /\ ~busy[q] /\
                        (pin[q] = 0 \/ V("relocpin"))}:
                 LET n == Low(FreePg) IN
                   /\ ref[own[p]] > 0
                   /\ page' = [page EXCEPT ![own[p]] = n]
                   /\ own' = [own EXCEPT ![n] = own[p], ![p] = 0]
                   /\ used' = [used EXCEPT ![n] = TRUE, ![p] = pin[p] > 0]
                   /\ pte' =    [x \in {"P", "C"} |->
                             IF pte[x].pg = p THEN NoPte ELSE pte[x]]
            /\ pc' = [pc EXCEPT !["pd"] = "P0"]
            /\ UNCHANGED <<busy, vp>>
      /\ UNCHANGED << pin, rel, ref, map, rd, wrl, amap, charged, has, gone, 
                      owes, stack, fp, seen, dx, da, pg, last, ok >>

P1 == /\ pc["pd"] = "P1"
      /\ amap = Nobody
      /\ amap' = "pd"
      /\ rel' = [rel EXCEPT ![vp] = FALSE]
      /\ /\ fp' = [fp EXCEPT !["pd"] = vp]
         /\ stack' = [stack EXCEPT !["pd"] = << [ procedure |->  "Free",
                                                  pc        |->  "P2",
                                                  seen      |->  seen["pd"],
                                                  fp        |->  fp["pd"] ] >>
                                              \o stack["pd"]]
      /\ seen' = [seen EXCEPT !["pd"] = FALSE]
      /\ pc' = [pc EXCEPT !["pd"] = "R1"]
      /\ UNCHANGED << used, own, pin, busy, ref, page, map, pte, rd, wrl, 
                      charged, has, gone, owes, dx, da, pg, last, ok, vp >>

P2 == /\ pc["pd"] = "P2"
      /\ amap' = Nobody
      /\ vp' = 0
      /\ pc' = [pc EXCEPT !["pd"] = "P0"]
      /\ UNCHANGED << used, own, pin, busy, rel, ref, page, map, pte, rd, wrl, 
                      charged, has, gone, owes, stack, fp, seen, dx, da, pg, 
                      last, ok >>

pd == P0 \/ P1 \/ P2

Next == vm \/ pd
           \/ (\E self \in ProcSet: Free(self) \/ Drop(self))
           \/ (\E self \in Holders: holder(self))

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Holders : WF_vars(holder(self))
        /\ WF_vars(vm) /\ WF_vars(Drop("vm")) /\ WF_vars(Free("vm"))
        /\ WF_vars(pd) /\ WF_vars(Free("pd"))

\* END TRANSLATION

\* A page in use belongs to an anon that somebody has (or whose page is
\* just being freed), or is pinned, or its last pin is just freeing it.
NoLeak == \A p \in Pg : used[p] =>
	    own[p] # 0 \/ pin[p] > 0 \/
	    \E h \in Holders : pc[h] = "H7" /\ last[h] /\ pg[h] = p
=============================================================================
