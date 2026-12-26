----------------------------- MODULE BlockSplit -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Splitting a large mapping of user memory (sys/arch/x86/x86/pmap.c).
 *
 * A block of contiguous fresh pages is mapped by one large PDE.  The page
 * table page that would map it is there, with valid PTEs that have A and D
 * set, but not linked; it is marked as a block.  Who wants to change less
 * than the block splits it first: under the lock of the pmap the PDE is
 * cleared, the TLBs are flushed, the PDE is made to point to the page table
 * page, and the mark is cleared.  Who touches the memory meanwhile faults,
 * and waits for the lock.
 *
 * The page daemon comes from the page, with the lock of the page only.  If it
 * finds the mark and has something to clear, it drops that lock, takes the
 * one of the pmap, splits, and starts over.  If it only asks, the PTE's A and
 * D answer for the block.
 *
 * The kernel reads and writes PTEs through a window that the page tables
 * themselves map.  While the PDE is a leaf the window shows the data of the
 * block in the place of the PTEs, and a CPU may have loaded that translation.
 *
 * CPUs load translations at any time, write through a writable one that has
 * D without looking at the tables, and set D in the tables otherwise.
 *
 * Checked, with two pages, two CPUs, a page daemon that clears "modified" of
 * a page or takes its write permission, and a thread that unmaps a page and
 * frees it:
 * - nobody reads or writes a page after it was freed, nor writes to one after
 *   its write permission was taken, and the kernel never takes data for
 *   PTEs, nor does a CPU hold a large and a small translation of one
 *   address (Safe);
 * - a write is seen: the PTE or the page has "modified" until that is cleared
 *   (Seen);
 * - all of them come to an end (Done).
 *
 * Kept outside the tree, to fail: the page daemon clearing in the PTE of a
 * block that is not split (Split = FALSE: Safe); no flush (Flush = FALSE:
 * Safe, the window shows data); the mark cleared first (MarkLast = FALSE:
 * Safe, the page daemon looks through the window too early); the PDE changed
 * in one step (Break = FALSE: Safe, large and small translations at once);
 * PTEs without A and D (PreSet = FALSE: Seen, writes through the large
 * mapping are forgotten at the split).
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS
  Cpus,
  Split,      \* the page daemon splits before it clears
  Flush,      \* a split flushes the TLBs
  MarkLast,   \* the mark is cleared after all that
  Break,      \* the PDE is cleared before the flush
  PreSet      \* the PTEs have A and D from the start

Pages == {1, 2}
None == 0
Block == 0

(*--algorithm BlockSplit
variables
  pde = "leaf",
  mark = TRUE,
  pte = [p \in Pages |-> [v |-> TRUE, w |-> TRUE, a |-> PreSet, d |-> PreSet]],
  \* a TLB holds at most one entry per page and one for the block
  tlb = [c \in Cpus |-> {}],
  \* what each CPU holds for the window through which the kernel sees
  \* the page table page: the PDE read as if it were a PTE
  win = [c \in Cpus |-> "none"],
  pm = None, pp = [p \in Pages |-> None],
  pv = [p \in Pages |-> TRUE],
  attrD = [p \in Pages |-> FALSE],
  freed = [p \in Pages |-> FALSE],
  ro = [p \in Pages |-> FALSE],
  unseen = [p \in Pages |-> FALSE],   \* written since "modified" was cleared
  bad = FALSE;

define
  Covers(e, p) == e.pg = Block \/ e.pg = p
  \* what CPU c sees through the window
  Window(c) == IF win[c] = "none" THEN pde ELSE win[c]
  \* never a large and a small translation for one address
  Mixed == \E c \in Cpus : \E e, f \in tlb[c] : e.pg = Block /\ f.pg # Block
  Safe == ~bad /\ ~Mixed
  \* an unmap has the PTE in its hand: who asks then waits for it
  Moving(p) == pv[p] /\ ~pte[p].v
  Seen == \A p \in Pages :
      (unseen[p] /\ pp[p] = None /\ ~Moving(p)) =>
	  (attrD[p] \/ pte[p].d)
end define;

macro shoot(p) begin
  tlb := [c \in Cpus |-> {e \in tlb[c] : ~Covers(e, p)}];
end macro;

procedure split() begin
s1: \* with the lock of the pmap
  if mark then
    pde := IF Break THEN "none" ELSE "ptp";
    if ~MarkLast then
      mark := FALSE;
    end if;
s2:
    if Flush then
      shoot(1);
      win := [c \in Cpus |-> "none"];
    end if;
s3:
    pde := "ptp";
    mark := FALSE;
  end if;
s4:
  return;
end procedure;

fair process daemon = 1
variables g = 1, what \in {"mod", "write"}, o = [v |-> FALSE, w |-> FALSE, a |-> FALSE, d |-> FALSE];
begin
d0: with q \in Pages do g := q; end with;
d1: await pp[g] = None; pp[g] := 1;
d2: if ~pv[g] then
      pp[g] := None; goto dend;
    elsif mark /\ Split then
      pp[g] := None;
    else
      goto d5;
    end if;
d3: await pm = None; pm := 1;
    call split();
d4: pm := None; goto d1;
d5: \* compare and swap, on CPU 1
    bad := bad \/ Window(1) # "ptp";
    if ~pte[g].v then
      \* lost a race with an unmap: wait for it
      pp[g] := None;
d6:   await pm = None; goto d1;
    elsif what = "mod" /\ pte[g].d then
      o := pte[g];
      pte[g] := [pte[g] EXCEPT !.a = FALSE, !.d = FALSE];
    elsif what = "write" /\ pte[g].w then
      o := pte[g];
      pte[g] := [pte[g] EXCEPT !.w = FALSE, !.d = FALSE,
	  !.a = IF pte[g].d THEN FALSE ELSE @];
    else
      o := [pte[g] EXCEPT !.a = FALSE];
    end if;
d7: if o.a then
      shoot(g);
    end if;
    if what = "mod" then
      attrD[g] := FALSE; unseen[g] := FALSE;
    else
      ro[g] := TRUE; attrD[g] := attrD[g] \/ o.d;
    end if;
    pp[g] := None;
dend: skip;
end process;

fair process unmap = 2
variables u = 1, ou = [v |-> FALSE, w |-> FALSE, a |-> FALSE, d |-> FALSE];
begin
u0: with q \in Pages do u := q; end with;
u1: await pm = None; pm := 2;
    call split();
u2: bad := bad \/ Window(2) # "ptp";   \* on CPU 2
    ou := pte[u]; pte[u] := [v |-> FALSE, w |-> FALSE, a |-> FALSE, d |-> FALSE];
u3: await pp[u] = None; pp[u] := 2;
u4: attrD[u] := attrD[u] \/ ou.d; pv[u] := FALSE; pp[u] := None;
u5: if ou.a then
      shoot(u);
    end if;
    pm := None;
u6: freed[u] := TRUE;
end process;

process cpu \in {10 + c : c \in 1..Cardinality(Cpus)}
variables steps = 0;
begin
c0: while steps < 3 do
      with c = self - 10, q \in Pages do
	either \* a walk
	  if pde = "none" then
	    skip;
	  elsif pde = "leaf" then
	    tlb[c] := tlb[c] \cup {[pg |-> Block, w |-> TRUE, d |-> TRUE]};
	  elsif pte[q].v then
	    tlb[c] := {e \in tlb[c] : e.pg # q} \cup
		{[pg |-> q, w |-> pte[q].w, d |-> pte[q].d]};
	    pte[q].a := TRUE;
	  end if;
	or \* a walk for the window, also by speculation
	  win[c] := pde;   \* "none": nothing to load
	or \* a read
	  await \E e \in tlb[c] : Covers(e, q);
	  bad := bad \/ freed[q];
	or \* a write
	  with e \in {x \in tlb[c] : Covers(x, q) /\ x.w} do
	    if e.d then
	      bad := bad \/ freed[q] \/ ro[q];
	      unseen[q] := TRUE;
	    elsif pde = "ptp" /\ pte[q].v /\ pte[q].w then
	      pte[q].a := TRUE || pte[q].d := TRUE;
	      tlb[c] := (tlb[c] \ {e}) \cup {[e EXCEPT !.d = TRUE]};
	      unseen[q] := TRUE;
	      bad := bad \/ freed[q] \/ ro[q];
	    else
	      tlb[c] := tlb[c] \ {e};
	    end if;
	  end with;
	end either;
	steps := steps + 1;
      end with;
    end while;
end process;
end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "f4bfb4ec" /\ chksum(tla) = "3214f60")
VARIABLES pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, ro, unseen, bad, 
          pc, stack

(* define statement *)
Covers(e, p) == e.pg = Block \/ e.pg = p

Window(c) == IF win[c] = "none" THEN pde ELSE win[c]

Mixed == \E c \in Cpus : \E e, f \in tlb[c] : e.pg = Block /\ f.pg # Block
Safe == ~bad /\ ~Mixed

Moving(p) == pv[p] /\ ~pte[p].v
Seen == \A p \in Pages :
    (unseen[p] /\ pp[p] = None /\ ~Moving(p)) =>
        (attrD[p] \/ pte[p].d)

VARIABLES g, what, o, u, ou, steps

vars == << pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, ro, unseen, 
           bad, pc, stack, g, what, o, u, ou, steps >>

ProcSet == {1} \cup {2} \cup ({10 + c : c \in 1..Cardinality(Cpus)})

Init == (* Global variables *)
        /\ pde = "leaf"
        /\ mark = TRUE
        /\ pte = [p \in Pages |-> [v |-> TRUE, w |-> TRUE, a |-> PreSet, d |-> PreSet]]
        /\ tlb = [c \in Cpus |-> {}]
        /\ win = [c \in Cpus |-> "none"]
        /\ pm = None
        /\ pp = [p \in Pages |-> None]
        /\ pv = [p \in Pages |-> TRUE]
        /\ attrD = [p \in Pages |-> FALSE]
        /\ freed = [p \in Pages |-> FALSE]
        /\ ro = [p \in Pages |-> FALSE]
        /\ unseen = [p \in Pages |-> FALSE]
        /\ bad = FALSE
        (* Process daemon *)
        /\ g = 1
        /\ what \in {"mod", "write"}
        /\ o = [v |-> FALSE, w |-> FALSE, a |-> FALSE, d |-> FALSE]
        (* Process unmap *)
        /\ u = 1
        /\ ou = [v |-> FALSE, w |-> FALSE, a |-> FALSE, d |-> FALSE]
        (* Process cpu *)
        /\ steps = [self \in {10 + c : c \in 1..Cardinality(Cpus)} |-> 0]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self = 1 -> "d0"
                                        [] self = 2 -> "u0"
                                        [] self \in {10 + c : c \in 1..Cardinality(Cpus)} -> "c0"]

s1(self) == /\ pc[self] = "s1"
            /\ IF mark
                  THEN /\ pde' = IF Break THEN "none" ELSE "ptp"
                       /\ IF ~MarkLast
                             THEN /\ mark' = FALSE
                             ELSE /\ TRUE
                                  /\ mark' = mark
                       /\ pc' = [pc EXCEPT ![self] = "s2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "s4"]
                       /\ UNCHANGED << pde, mark >>
            /\ UNCHANGED << pte, tlb, win, pm, pp, pv, attrD, freed, ro, 
                            unseen, bad, stack, g, what, o, u, ou, steps >>

s2(self) == /\ pc[self] = "s2"
            /\ IF Flush
                  THEN /\ tlb' = [c \in Cpus |-> {e \in tlb[c] : ~Covers(e, 1)}]
                       /\ win' = [c \in Cpus |-> "none"]
                  ELSE /\ TRUE
                       /\ UNCHANGED << tlb, win >>
            /\ pc' = [pc EXCEPT ![self] = "s3"]
            /\ UNCHANGED << pde, mark, pte, pm, pp, pv, attrD, freed, ro, 
                            unseen, bad, stack, g, what, o, u, ou, steps >>

s3(self) == /\ pc[self] = "s3"
            /\ pde' = "ptp"
            /\ mark' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "s4"]
            /\ UNCHANGED << pte, tlb, win, pm, pp, pv, attrD, freed, ro, 
                            unseen, bad, stack, g, what, o, u, ou, steps >>

s4(self) == /\ pc[self] = "s4"
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, 
                            ro, unseen, bad, g, what, o, u, ou, steps >>

split(self) == s1(self) \/ s2(self) \/ s3(self) \/ s4(self)

d0 == /\ pc[1] = "d0"
      /\ \E q \in Pages:
           g' = q
      /\ pc' = [pc EXCEPT ![1] = "d1"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, ro, 
                      unseen, bad, stack, what, o, u, ou, steps >>

d1 == /\ pc[1] = "d1"
      /\ pp[g] = None
      /\ pp' = [pp EXCEPT ![g] = 1]
      /\ pc' = [pc EXCEPT ![1] = "d2"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pv, attrD, freed, ro, 
                      unseen, bad, stack, g, what, o, u, ou, steps >>

d2 == /\ pc[1] = "d2"
      /\ IF ~pv[g]
            THEN /\ pp' = [pp EXCEPT ![g] = None]
                 /\ pc' = [pc EXCEPT ![1] = "dend"]
            ELSE /\ IF mark /\ Split
                       THEN /\ pp' = [pp EXCEPT ![g] = None]
                            /\ pc' = [pc EXCEPT ![1] = "d3"]
                       ELSE /\ pc' = [pc EXCEPT ![1] = "d5"]
                            /\ pp' = pp
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pv, attrD, freed, ro, 
                      unseen, bad, stack, g, what, o, u, ou, steps >>

d3 == /\ pc[1] = "d3"
      /\ pm = None
      /\ pm' = 1
      /\ stack' = [stack EXCEPT ![1] = << [ procedure |->  "split",
                                            pc        |->  "d4" ] >>
                                        \o stack[1]]
      /\ pc' = [pc EXCEPT ![1] = "s1"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pp, pv, attrD, freed, ro, 
                      unseen, bad, g, what, o, u, ou, steps >>

d4 == /\ pc[1] = "d4"
      /\ pm' = None
      /\ pc' = [pc EXCEPT ![1] = "d1"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pp, pv, attrD, freed, ro, 
                      unseen, bad, stack, g, what, o, u, ou, steps >>

d5 == /\ pc[1] = "d5"
      /\ bad' = (bad \/ Window(1) # "ptp")
      /\ IF ~pte[g].v
            THEN /\ pp' = [pp EXCEPT ![g] = None]
                 /\ pc' = [pc EXCEPT ![1] = "d6"]
                 /\ UNCHANGED << pte, o >>
            ELSE /\ IF what = "mod" /\ pte[g].d
                       THEN /\ o' = pte[g]
                            /\ pte' = [pte EXCEPT ![g] = [pte[g] EXCEPT !.a = FALSE, !.d = FALSE]]
                       ELSE /\ IF what = "write" /\ pte[g].w
                                  THEN /\ o' = pte[g]
                                       /\ pte' = [pte EXCEPT ![g] =       [pte[g] EXCEPT !.w = FALSE, !.d = FALSE,
                                                                    !.a = IF pte[g].d THEN FALSE ELSE @]]
                                  ELSE /\ o' = [pte[g] EXCEPT !.a = FALSE]
                                       /\ pte' = pte
                 /\ pc' = [pc EXCEPT ![1] = "d7"]
                 /\ pp' = pp
      /\ UNCHANGED << pde, mark, tlb, win, pm, pv, attrD, freed, ro, unseen, 
                      stack, g, what, u, ou, steps >>

d6 == /\ pc[1] = "d6"
      /\ pm = None
      /\ pc' = [pc EXCEPT ![1] = "d1"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, ro, 
                      unseen, bad, stack, g, what, o, u, ou, steps >>

d7 == /\ pc[1] = "d7"
      /\ IF o.a
            THEN /\ tlb' = [c \in Cpus |-> {e \in tlb[c] : ~Covers(e, g)}]
            ELSE /\ TRUE
                 /\ tlb' = tlb
      /\ IF what = "mod"
            THEN /\ attrD' = [attrD EXCEPT ![g] = FALSE]
                 /\ unseen' = [unseen EXCEPT ![g] = FALSE]
                 /\ ro' = ro
            ELSE /\ ro' = [ro EXCEPT ![g] = TRUE]
                 /\ attrD' = [attrD EXCEPT ![g] = attrD[g] \/ o.d]
                 /\ UNCHANGED unseen
      /\ pp' = [pp EXCEPT ![g] = None]
      /\ pc' = [pc EXCEPT ![1] = "dend"]
      /\ UNCHANGED << pde, mark, pte, win, pm, pv, freed, bad, stack, g, what, 
                      o, u, ou, steps >>

dend == /\ pc[1] = "dend"
        /\ TRUE
        /\ pc' = [pc EXCEPT ![1] = "Done"]
        /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, ro, 
                        unseen, bad, stack, g, what, o, u, ou, steps >>

daemon == d0 \/ d1 \/ d2 \/ d3 \/ d4 \/ d5 \/ d6 \/ d7 \/ dend

u0 == /\ pc[2] = "u0"
      /\ \E q \in Pages:
           u' = q
      /\ pc' = [pc EXCEPT ![2] = "u1"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pp, pv, attrD, freed, ro, 
                      unseen, bad, stack, g, what, o, ou, steps >>

u1 == /\ pc[2] = "u1"
      /\ pm = None
      /\ pm' = 2
      /\ stack' = [stack EXCEPT ![2] = << [ procedure |->  "split",
                                            pc        |->  "u2" ] >>
                                        \o stack[2]]
      /\ pc' = [pc EXCEPT ![2] = "s1"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pp, pv, attrD, freed, ro, 
                      unseen, bad, g, what, o, u, ou, steps >>

u2 == /\ pc[2] = "u2"
      /\ bad' = (bad \/ Window(2) # "ptp")
      /\ ou' = pte[u]
      /\ pte' = [pte EXCEPT ![u] = [v |-> FALSE, w |-> FALSE, a |-> FALSE, d |-> FALSE]]
      /\ pc' = [pc EXCEPT ![2] = "u3"]
      /\ UNCHANGED << pde, mark, tlb, win, pm, pp, pv, attrD, freed, ro, 
                      unseen, stack, g, what, o, u, steps >>

u3 == /\ pc[2] = "u3"
      /\ pp[u] = None
      /\ pp' = [pp EXCEPT ![u] = 2]
      /\ pc' = [pc EXCEPT ![2] = "u4"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pv, attrD, freed, ro, 
                      unseen, bad, stack, g, what, o, u, ou, steps >>

u4 == /\ pc[2] = "u4"
      /\ attrD' = [attrD EXCEPT ![u] = attrD[u] \/ ou.d]
      /\ pv' = [pv EXCEPT ![u] = FALSE]
      /\ pp' = [pp EXCEPT ![u] = None]
      /\ pc' = [pc EXCEPT ![2] = "u5"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, freed, ro, unseen, bad, 
                      stack, g, what, o, u, ou, steps >>

u5 == /\ pc[2] = "u5"
      /\ IF ou.a
            THEN /\ tlb' = [c \in Cpus |-> {e \in tlb[c] : ~Covers(e, u)}]
            ELSE /\ TRUE
                 /\ tlb' = tlb
      /\ pm' = None
      /\ pc' = [pc EXCEPT ![2] = "u6"]
      /\ UNCHANGED << pde, mark, pte, win, pp, pv, attrD, freed, ro, unseen, 
                      bad, stack, g, what, o, u, ou, steps >>

u6 == /\ pc[2] = "u6"
      /\ freed' = [freed EXCEPT ![u] = TRUE]
      /\ pc' = [pc EXCEPT ![2] = "Done"]
      /\ UNCHANGED << pde, mark, pte, tlb, win, pm, pp, pv, attrD, ro, unseen, 
                      bad, stack, g, what, o, u, ou, steps >>

unmap == u0 \/ u1 \/ u2 \/ u3 \/ u4 \/ u5 \/ u6

c0(self) == /\ pc[self] = "c0"
            /\ IF steps[self] < 3
                  THEN /\ LET c == self - 10 IN
                            \E q \in Pages:
                              /\ \/ /\ IF pde = "none"
                                          THEN /\ TRUE
                                               /\ UNCHANGED << pte, tlb >>
                                          ELSE /\ IF pde = "leaf"
                                                     THEN /\ tlb' = [tlb EXCEPT ![c] = tlb[c] \cup {[pg |-> Block, w |-> TRUE, d |-> TRUE]}]
                                                          /\ pte' = pte
                                                     ELSE /\ IF pte[q].v
                                                                THEN /\ tlb' = [tlb EXCEPT ![c] =       {e \in tlb[c] : e.pg # q} \cup
                                                                                                  {[pg |-> q, w |-> pte[q].w, d |-> pte[q].d]}]
                                                                     /\ pte' = [pte EXCEPT ![q].a = TRUE]
                                                                ELSE /\ TRUE
                                                                     /\ UNCHANGED << pte, 
                                                                                     tlb >>
                                    /\ UNCHANGED <<win, unseen, bad>>
                                 \/ /\ win' = [win EXCEPT ![c] = pde]
                                    /\ UNCHANGED <<pte, tlb, unseen, bad>>
                                 \/ /\ \E e \in tlb[c] : Covers(e, q)
                                    /\ bad' = (bad \/ freed[q])
                                    /\ UNCHANGED <<pte, tlb, win, unseen>>
                                 \/ /\ \E e \in {x \in tlb[c] : Covers(x, q) /\ x.w}:
                                         IF e.d
                                            THEN /\ bad' = (bad \/ freed[q] \/ ro[q])
                                                 /\ unseen' = [unseen EXCEPT ![q] = TRUE]
                                                 /\ UNCHANGED << pte, tlb >>
                                            ELSE /\ IF pde = "ptp" /\ pte[q].v /\ pte[q].w
                                                       THEN /\ pte' = [pte EXCEPT ![q].a = TRUE,
                                                                                  ![q].d = TRUE]
                                                            /\ tlb' = [tlb EXCEPT ![c] = (tlb[c] \ {e}) \cup {[e EXCEPT !.d = TRUE]}]
                                                            /\ unseen' = [unseen EXCEPT ![q] = TRUE]
                                                            /\ bad' = (bad \/ freed[q] \/ ro[q])
                                                       ELSE /\ tlb' = [tlb EXCEPT ![c] = tlb[c] \ {e}]
                                                            /\ UNCHANGED << pte, 
                                                                            unseen, 
                                                                            bad >>
                                    /\ win' = win
                              /\ steps' = [steps EXCEPT ![self] = steps[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "c0"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << pte, tlb, win, unseen, bad, steps >>
            /\ UNCHANGED << pde, mark, pm, pp, pv, attrD, freed, ro, stack, g, 
                            what, o, u, ou >>

cpu(self) == c0(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == daemon \/ unmap
           \/ (\E self \in ProcSet: split(self))
           \/ (\E self \in {10 + c : c \in 1..Cardinality(Cpus)}: cpu(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(daemon) /\ WF_vars(split(1))
        /\ WF_vars(unmap) /\ WF_vars(split(2))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 

Done == <>(pc[1] = "Done") /\ <>(pc[2] = "Done")
=============================================================================
