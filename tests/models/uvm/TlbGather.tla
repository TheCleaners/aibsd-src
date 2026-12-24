----------------------------- MODULE TlbGather -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * One TLB flush for the pages of a segment that pmap_remove() or
 * pmap_protect() changes (pmap_pte_process_range, pmap_pte_remove,
 * pmap_pte_protect, pmap_tlb_invalidate_range in sys/uvm/pmap), where
 * the TLBs of all CPUs share one ASID space (PMAP_TLB_MAX 1: riscv).
 *
 * A CPU loads an entry from the page table of the address space it
 * runs whenever it likes, for any page that is mapped, and keeps it
 * until it is flushed.  Nothing is evicted: an entry that may be gone
 * is no worse than one that is there.  An entry can be used while the
 * CPU runs with the ASID the entry is tagged with.
 *
 * A caller locks the owner of the pages as a reader, as
 * uvm_unmap_remove() does (as a writer, which leaves less room, on
 * ports with __HAVE_UNLOCKED_PMAP), and changes the page
 * table entries of each segment one by one, without being switched
 * out.  Then it flushes: with the TLB lock held it reads the ASID,
 * flushes its own TLB, asks the other CPUs, and waits until each has
 * done it.  Whether it asks for the range from the first to the last
 * changed page or for the whole ASID is left open, so that every
 * threshold is covered.  After the last segment the call has
 * returned; the caller drops the lock, and after an unmap it frees
 * the pages.
 *
 * Others lock the owner as a writer and free a page of it: the page
 * daemon, a truncation, uvm_anfree().  They remove the mappings the
 * page still has, with a flush each (pmap_page_remove), and trust
 * that a page without mappings is in no TLB.  A free page can be
 * mapped again, by any address space.
 *
 * Where nothing was mapped, pmap_enter() flushes only the CPU it runs
 * on (PMAP_TLB_NEW).  A CPU may remember that nothing was mapped
 * (Neg); then it faults although the page table entry is there, and
 * pmap_enter() finds a valid entry and flushes all CPUs.
 *
 * Checked:
 * - NoStale: no CPU can use an entry for a page that has been freed
 *   since the entry was loaded, whether or not it is in use again;
 * - NoWrite: when pmap_protect() has returned, no CPU can write to a
 *   page of the range;
 * - Gone: when pmap_remove() has returned, no CPU can use an entry
 *   that was there before for a page of the range;
 * - NoCross: no CPU can use an entry of another address space;
 * - NoOld: where a page is mapped, no CPU can use an entry for
 *   another page that was mapped there before;
 * - Through: a CPU that remembers that nothing was mapped does not
 *   fault for ever on a page that is.
 *
 * Variant "code" is the code.  Each of the others has a mistake and
 * must fail:
 *	none	no flush
 *	afterfree	the flush comes when the pages have been freed
 *	unlocked	the flush comes when the owner's lock has been
 *		given up
 *	early	the flush comes before the page table entries change
 *	local	the other CPUs are not asked
 *	nowait	the other CPUs are not waited for
 *	short	the range ends before the last changed page
 *	oldasid	the ASID is read before the page table entries change
 *	keepasid	an ASID is given out without a flush
 *	overlap	pmap_enter() in a range that a caller is working on,
 *		where the page table entry is gone and the TLB entries
 *		are not; the locks of the map and the pages' owner
 *		prevent it
 *	noflush	the second pmap_enter() does not flush
 * Variant "overlapall" must hold NoOld: overlap, but pmap_enter()
 * flushes all CPUs.
 *
 * Not modelled: the steps inside a context switch (leaving the old
 * address space, giving out an ASID and entering the new one are one
 * step under the TLB lock); the order in which stores to the page
 * table reach other CPUs -- a flush is taken to see all of the
 * caller's earlier stores, and to end the page table walks in
 * progress; modified and referenced bits; page table pages, which are
 * not freed while the pmap lives; global (kernel) entries; pages
 * mapped uncached, which are still flushed one by one; ports that
 * shoot down with their own IPIs (PMAP_TLB_NEED_SHOOTDOWN).
 *)
EXTENDS Naturals, FiniteSets, Sequences

CONSTANTS CPUs,
          Pmaps,        \* the callers work on Pm
          Pm,
          NASID,        \* ASIDs 1..NASID
          Pages,
          Callers,      \* a subset of CPUs: one caller runs on each
          Segs,         \* [Callers -> sequence of sets of pages' VAs]
          Ops,          \* subset of {"remove", "protect"}
          Free,         \* how often others free a page
          Maps,         \* how often a free page is mapped
          Neg,          \* CPUs may remember that nothing is mapped
          Variant

VAs == {1, 2, 3}

\* What Segs can be, for the configurations: one segment of two pages;
\* two segments; two with a hole at the start; two callers, a page each.
SegOne == [k \in Callers |-> <<{1, 2}>>]
SegTwo == [k \in Callers |-> <<{1, 2}, {3}>>]
SegHole == [k \in Callers |-> <<{1}, {2, 3}>>]
SegBoth == LET a == CHOOSE k \in Callers : TRUE
           IN [k \in Callers |-> IF k = a THEN <<{1}>> ELSE <<{2}>>]
None == "none"
Off == [pg |-> None, w |-> FALSE]
Max(s) == CHOOSE x \in s : \A y \in s : y <= x
Min(s) == CHOOSE x \in s : \A y \in s : y >= x

VARIABLES
    pte,        \* [Pmaps -> [VAs -> [pg, w]]]
    gen,        \* [Pages -> Nat]: times the page has been freed
    free,       \* the free pages
    asid,       \* [Pmaps -> 0..NASID], 0: none
    used,       \* the ASIDs given out since the last rollover
    cur,        \* [CPUs -> Pmaps or None]
    tlb,        \* [CPUs -> set of entries]
    neg,        \* [CPUs -> set of <<ASID, VA>>]: nothing mapped there
    tilock,     \* the TLB lock: None or a caller
    pend,       \* flushes asked for and not done: [c, by, a, vs]
    readers,    \* callers with the owner's lock
    writer,     \* someone has it as a writer: None or a page
    pc, op, seg, todo, chg, sav,        \* of each caller
    old,        \* ghost: [Callers -> entries its call takes away]
    frees, maps

vars == <<pte, gen, free, asid, used, cur, tlb, neg, tilock, pend, readers,
          writer, pc, op, seg, todo, chg, sav, old, frees, maps>>

Range(k) == UNION {Segs[k][i] : i \in 1..Len(Segs[k])}

\* Two pages of Pm are mapped at the start, at the lowest addresses; a
\* third one if there are enough pages.
Init ==
    /\ \E f \in [VAs -> Pages \cup {None}] :
        /\ \A v, u \in VAs : v # u /\ f[v] # None => f[v] # f[u]
        /\ f = CHOOSE g \in [VAs -> Pages \cup {None}] :
            /\ \A v, u \in VAs : v # u /\ g[v] # None => g[v] # g[u]
            /\ \A v \in VAs : (g[v] # None) <=> v <= Cardinality(Pages)
        /\ pte = [p \in Pmaps |-> [v \in VAs |->
            IF p = Pm /\ f[v] # None THEN [pg |-> f[v], w |-> TRUE]
            ELSE Off]]
        /\ free = Pages \ {f[v] : v \in VAs}
    /\ gen = [g \in Pages |-> 0]
    /\ asid = [p \in Pmaps |-> 0]
    /\ used = {}
    /\ cur = [c \in CPUs |-> None]
    /\ tlb = [c \in CPUs |-> {}]
    /\ neg = [c \in CPUs |-> {}]
    /\ tilock = None
    /\ pend = {}
    /\ readers = {}
    /\ writer = None
    /\ pc = [k \in Callers |-> "start"]
    /\ op \in [Callers -> Ops]
    /\ seg = [k \in Callers |-> 1]
    /\ todo = [k \in Callers |-> {}]
    /\ chg = [k \in Callers |-> {}]
    /\ sav = [k \in Callers |-> 0]
    /\ old = [k \in Callers |-> {}]
    /\ frees = 0
    /\ maps = 0

----------------------------------------------------------------------------
\* The CPUs

Fill(c, v) ==
    /\ cur[c] # None
    /\ pte[cur[c]][v].pg # None
    /\ <<asid[cur[c]], v>> \notin neg[c]
    /\ LET t == pte[cur[c]][v] IN
        tlb' = [tlb EXCEPT ![c] = @ \cup
            {[a |-> asid[cur[c]], v |-> v, pg |-> t.pg, w |-> t.w,
              g |-> gen[t.pg], p |-> cur[c]]}]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, neg, tilock, pend, readers,
                   writer, pc, op, seg, todo, chg, sav, old, frees, maps>>

Remember(c, v) ==
    /\ Neg
    /\ \E k \in Callers : v \in Range(k)     \* fewer states
    /\ cur[c] # None
    /\ pte[cur[c]][v].pg = None
    /\ neg' = [neg EXCEPT ![c] = @ \cup {<<asid[cur[c]], v>>}]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, tilock, pend, readers,
                   writer, pc, op, seg, todo, chg, sav, old, frees, maps>>

\* A caller that is inside a segment is not switched out.
Pinned(c) == c \in Callers /\ pc[c] \in {"change", "flush", "wait"}

\* pmap_deactivate, pmap_activate: pmap_tlb_asid_acquire, with
\* pmap_tlb_asid_reinitialize when no ASID is left.
Switch(c, q) ==
    /\ ~Pinned(c)
    /\ tilock = None
    /\ q # cur[c]
    /\ cur' = [cur EXCEPT ![c] = q]
    /\ IF q = None \/ (q # None /\ asid[q] # 0) THEN
            UNCHANGED <<asid, used, tlb, neg>>
       ELSE
        LET on == {cur[d] : d \in CPUs \ {c}} \ {None}
            roll == used = 1..NASID
            keep == IF roll THEN {asid[p] : p \in on} ELSE used
            has == [p \in Pmaps |-> IF roll /\ p \notin on THEN 0
                                    ELSE asid[p]]
        IN  \E a \in (1..NASID) \ keep :
            /\ asid' = [has EXCEPT ![q] = a]
            /\ used' = keep \cup {a}
            /\ tlb' = IF Variant = "keepasid" THEN tlb
                      ELSE [d \in CPUs |-> {e \in tlb[d] : e.a # a}]
            /\ neg' = IF Variant = "keepasid" THEN neg
                      ELSE [d \in CPUs |-> {n \in neg[d] : n[1] # a}]
    /\ UNCHANGED <<pte, gen, free, tilock, pend, readers, writer, pc, op,
                   seg, todo, chg, sav, old, frees, maps>>

\* A CPU does a flush it was asked for.
Hit(e, r) == e.a = r.a /\ e.v \in r.vs
Answer(r) ==
    /\ tlb' = [tlb EXCEPT ![r.c] = {e \in @ : ~Hit(e, r)}]
    /\ neg' = [neg EXCEPT ![r.c] = {n \in @ : ~(n[1] = r.a /\ n[2] \in r.vs)}]
    /\ pend' = pend \ {r}
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tilock, readers, writer,
                   pc, op, seg, todo, chg, sav, old, frees, maps>>

----------------------------------------------------------------------------
\* The callers

Start(k) ==
    /\ pc[k] = "start"
    /\ writer = None
    /\ readers' = readers \cup {k}
    /\ pc' = [pc EXCEPT ![k] = "segment"]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, neg, tilock, pend, writer,
                   op, seg, todo, chg, sav, old, frees, maps>>

\* pmap_pte_process_range: the next segment, or the end of the call.
Segment(k) ==
    /\ pc[k] = "segment"
    /\ IF seg[k] <= Len(Segs[k]) THEN
            /\ todo' = [todo EXCEPT ![k] = Segs[k][seg[k]]]
            /\ seg' = [seg EXCEPT ![k] = @ + 1]
            /\ chg' = [chg EXCEPT ![k] =
                IF Variant \in {"unlocked", "afterfree"} THEN @ ELSE {}]
            /\ sav' = [sav EXCEPT ![k] = asid[Pm]]
            /\ pc' = [pc EXCEPT ![k] =
                IF Variant = "early" THEN "flush" ELSE "change"]
       ELSE
            /\ pc' = [pc EXCEPT ![k] = "return"]
            /\ UNCHANGED <<todo, seg, chg, sav>>
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, neg, tilock, pend,
                   readers, writer, op, old, frees, maps>>

\* pmap_pte_remove, pmap_pte_protect: one page table entry.
Change(k, v) ==
    /\ pc[k] = "change"
    /\ v \in todo[k]
    /\ v = Min(todo[k])
    /\ todo' = [todo EXCEPT ![k] = @ \ {v}]
    /\ LET t == pte[Pm][v] IN
       IF t.pg = None \/ (op[k] = "protect" /\ ~t.w) THEN
            UNCHANGED <<pte, chg, old>>
       ELSE
            /\ pte' = [pte EXCEPT ![Pm][v] =
                IF op[k] = "remove" THEN Off ELSE [t EXCEPT !.w = FALSE]]
            /\ chg' = [chg EXCEPT ![k] = @ \cup {v}]
            /\ old' = [old EXCEPT ![k] = @ \cup
                {[v |-> v, pg |-> t.pg, g |-> gen[t.pg]]}]
    /\ UNCHANGED <<gen, free, asid, used, cur, tlb, neg, tilock, pend, readers,
                   writer, pc, op, seg, sav, frees, maps>>

NextSeg == CASE Variant \in {"none", "unlocked", "afterfree", "early"} ->
                "segment"
             [] OTHER -> "flush"
Changed(k) ==
    /\ pc[k] = "change"
    /\ todo[k] = {}
    /\ pc' = [pc EXCEPT ![k] = NextSeg]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, neg, tilock, pend,
                   readers, writer, op, seg, todo, chg, sav, old, frees, maps>>

\* pmap_tlb_invalidate_range, tlb_invalidate_range.
What(k) == IF Variant = "early" THEN todo[k] ELSE chg[k]
Span(k) == LET s == What(k) IN
    IF Variant = "short" THEN {v \in VAs : v >= Min(s) /\ v < Max(s)}
    ELSE {v \in VAs : v >= Min(s) /\ v <= Max(s)}
Tag(k) == IF Variant = "oldasid" THEN sav[k] ELSE asid[Pm]
Flush(k) ==
    /\ pc[k] = "flush"
    /\ tilock = None
    /\ IF What(k) = {} \/ Tag(k) = 0 THEN
            /\ pc' = [pc EXCEPT ![k] = "wait"]
            /\ tilock' = k
            /\ UNCHANGED <<tlb, neg, pend>>
       ELSE \E vs \in {Span(k), VAs} :
            /\ Variant = "short" => vs = Span(k)
            /\ tlb' = [tlb EXCEPT ![k] =
                {e \in @ : ~(e.a = Tag(k) /\ e.v \in vs)}]
            /\ neg' = [neg EXCEPT ![k] =
                {n \in @ : ~(n[1] = Tag(k) /\ n[2] \in vs)}]
            /\ pend' = IF Variant = "local" THEN pend ELSE pend \cup
                {[c |-> c, by |-> k, a |-> Tag(k), vs |-> vs] :
                 c \in CPUs \ {k}}
            /\ tilock' = k
            /\ pc' = [pc EXCEPT ![k] = "wait"]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, readers, writer, op, seg,
                   todo, chg, sav, old, frees, maps>>

AfterFlush(k) ==
    CASE Variant = "early" -> "change"
      [] Variant = "unlocked" -> "dispose"
      [] Variant = "afterfree" -> "done"
      [] OTHER -> "segment"
Wait(k) ==
    /\ pc[k] = "wait"
    /\ Variant # "nowait" => ~\E r \in pend : r.by = k
    /\ tilock' = None
    /\ pc' = [pc EXCEPT ![k] = AfterFlush(k)]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, neg, pend, readers,
                   writer, op, seg, todo, chg, sav, old, frees, maps>>

\* pmap_remove() or pmap_protect() has returned: drop the owner's lock.
Return(k) ==
    /\ pc[k] = "return"
    /\ readers' = readers \ {k}
    /\ pc' = [pc EXCEPT ![k] =
        IF Variant = "unlocked" THEN "flush" ELSE "dispose"]
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, neg, tilock, pend, writer,
                   op, seg, todo, chg, sav, old, frees, maps>>

\* uvm_unmap_detach: the pages lose their last user, unless someone
\* else has freed them before.  A page that is mapped still stays.
Mapped(g) == \E p \in Pmaps, v \in VAs : pte[p][v].pg = g
Dispose(k) ==
    /\ pc[k] = "dispose"
    /\ writer = None /\ readers = {}
    /\ IF op[k] = "protect" THEN UNCHANGED <<gen, free>>
       ELSE LET s == {o.pg : o \in {x \in old[k] :
                        x.g = gen[x.pg] /\ x.pg \notin free
                        /\ ~Mapped(x.pg)}} IN
            /\ free' = free \cup s
            /\ gen' = [g \in Pages |-> IF g \in s THEN gen[g] + 1
                                       ELSE gen[g]]
    /\ pc' = [pc EXCEPT ![k] =
        IF Variant = "afterfree" THEN "flush" ELSE "done"]
    /\ UNCHANGED <<pte, asid, used, cur, tlb, neg, tilock, pend, readers, writer,
                   op, seg, todo, chg, sav, old, frees, maps>>

----------------------------------------------------------------------------
\* Someone else frees a page of the owner.

Take(g) ==
    /\ frees < Free
    /\ writer = None /\ readers = {}
    /\ g \notin free
    /\ writer' = g
    /\ frees' = frees + 1
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tlb, neg, tilock, pend,
                   readers, pc, op, seg, todo, chg, sav, old, maps>>

\* pmap_page_remove: the flush is waited for with the TLB lock held,
\* and nobody can load the entry again, so it is one step.
Unmap ==
    /\ writer # None
    /\ tilock = None
    /\ \E p \in Pmaps, v \in VAs :
        /\ pte[p][v].pg = writer
        /\ pte' = [pte EXCEPT ![p][v] = Off]
        /\ tlb' = [c \in CPUs |->
            {e \in tlb[c] : ~(asid[p] # 0 /\ e.a = asid[p] /\ e.v = v)}]
        /\ neg' = [c \in CPUs |-> neg[c] \ {<<asid[p], v>>}]
    /\ UNCHANGED <<gen, free, asid, used, cur, tilock, pend, readers, writer,
                   pc, op, seg, todo, chg, sav, old, frees, maps>>

Release ==
    /\ writer # None
    /\ ~Mapped(writer)
    /\ free' = free \cup {writer}
    /\ gen' = [gen EXCEPT ![writer] = @ + 1]
    /\ writer' = None
    /\ UNCHANGED <<pte, asid, used, cur, tlb, neg, tilock, pend, readers, pc, op,
                   seg, todo, chg, sav, old, frees, maps>>

\* pmap_enter on CPU c where nothing is mapped: a flush of c only.  In
\* Pm a fault waits for the map's lock: not in a range that a caller
\* is working on.
Busy(v) == \E k \in Callers :
    v \in Range(k) /\ pc[k] \notin {"start", "done"}
Overlap == Variant \in {"overlap", "overlapall"}
Clean(cs, p, v) ==
    /\ tlb' = [d \in CPUs |-> IF d \notin cs THEN tlb[d] ELSE
        {e \in tlb[d] : ~(asid[p] # 0 /\ e.a = asid[p] /\ e.v = v)}]
    /\ neg' = [d \in CPUs |-> IF d \notin cs THEN neg[d] ELSE
        neg[d] \ {<<asid[p], v>>}]
Map(c, p, v, g) ==
    /\ maps < Maps
    /\ tilock = None
    /\ ~Pinned(c)
    /\ g \in free
    /\ pte[p][v].pg = None
    /\ p = Pm => Overlap \/ ~Busy(v)
    /\ pte' = [pte EXCEPT ![p][v] = [pg |-> g, w |-> TRUE]]
    /\ Clean(IF Variant = "overlapall" THEN CPUs ELSE {c}, p, v)
    /\ free' = free \ {g}
    /\ maps' = maps + 1
    /\ UNCHANGED <<gen, asid, used, cur, tilock, pend, readers, writer,
                   pc, op, seg, todo, chg, sav, old, frees>>

\* The page is mapped, but c remembers otherwise and faults: pmap_enter
\* finds a valid page table entry and flushes all.
Again(c, v) ==
    /\ cur[c] # None
    /\ tilock = None
    /\ ~Pinned(c)
    /\ pte[cur[c]][v].pg # None
    /\ <<asid[cur[c]], v>> \in neg[c]
    /\ cur[c] = Pm => ~Busy(v)
    /\ Clean(IF Variant = "noflush" THEN {} ELSE CPUs, cur[c], v)
    /\ UNCHANGED <<pte, gen, free, asid, used, cur, tilock, pend, readers,
                   writer, pc, op, seg, todo, chg, sav, old, frees, maps>>

----------------------------------------------------------------------------
Next ==
    \/ \E c \in CPUs, v \in VAs : Fill(c, v) \/ Remember(c, v) \/ Again(c, v)
    \/ \E c \in CPUs, q \in Pmaps \cup {None} : Switch(c, q)
    \/ \E r \in pend : Answer(r)
    \/ \E k \in Callers : \/ Start(k) \/ Segment(k) \/ Changed(k)
                          \/ Flush(k) \/ Wait(k) \/ Return(k) \/ Dispose(k)
                          \/ \E v \in VAs : Change(k, v)
    \/ \E g \in Pages : Take(g)
    \/ Unmap \/ Release
    \/ \E c \in CPUs, p \in Pmaps, v \in VAs, g \in Pages : Map(c, p, v, g)

Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(\E r \in pend : Answer(r))
    /\ \A k \in Callers : WF_vars(\/ Start(k) \/ Segment(k) \/ Changed(k)
        \/ Flush(k) \/ Wait(k) \/ Return(k) \/ Dispose(k)
        \/ \E v \in VAs : Change(k, v))
    /\ WF_vars(Unmap \/ Release)
    /\ \A c \in CPUs, v \in VAs : SF_vars(Again(c, v))

Usable(c, e) == cur[c] # None /\ e.a = asid[cur[c]]
Returned(k) == pc[k] \in {"return", "dispose", "done"}

NoStale == \A c \in CPUs : \A e \in tlb[c] :
    Usable(c, e) => e.g = gen[e.pg] /\ e.pg \notin free

\* Entries of the pages as they were; a page mapped later is another.
Gone == \A k \in Callers : op[k] = "remove" /\ Returned(k) =>
    \A c \in CPUs : \A e \in tlb[c] : Usable(c, e) /\ e.p = Pm =>
        [v |-> e.v, pg |-> e.pg, g |-> e.g] \notin old[k]

NoWrite == \A k \in Callers : op[k] = "protect" /\ Returned(k) =>
    \A c \in CPUs : \A e \in tlb[c] : Usable(c, e) /\ e.p = Pm /\ e.w =>
        [v |-> e.v, pg |-> e.pg, g |-> e.g] \notin old[k]

NoCross == \A c \in CPUs : \A e \in tlb[c] : Usable(c, e) => e.p = cur[c]

NoOld == \A c \in CPUs : \A e \in tlb[c] :
    Usable(c, e) /\ pte[e.p][e.v].pg # None =>
        e.pg = pte[e.p][e.v].pg /\ e.g = gen[e.pg]

Stuck(c, v) == /\ cur[c] # None
               /\ pte[cur[c]][v].pg # None
               /\ <<asid[cur[c]], v>> \in neg[c]
Through == \A c \in CPUs, v \in VAs : []<>~Stuck(c, v)

\* Must be reached, or the runs say little: each must fail.
ReachRoll == ~\E k \in Callers : pc[k] = "flush" /\ sav[k] # asid[Pm]
                /\ sav[k] # 0 /\ asid[Pm] # 0
ReachReuse == ~\E p \in Pmaps \ {Pm}, v \in VAs : pte[p][v].pg # None
                /\ \E k \in Callers : pc[k] = "segment" /\ seg[k] > 1
ReachNoAsid == ~\E k \in Callers : pc[k] = "flush" /\ sav[k] # 0
                /\ asid[Pm] = 0
ReachStuck == ~\E c \in CPUs, v \in VAs : Stuck(c, v)
ReachTwo == ~(Cardinality(Callers) = 2
                /\ \A k \in Callers : pc[k] \in {"change", "flush", "wait"}
                    /\ chg[k] # {})
ReachBothFree == ~\E k \in Callers : pc[k] = "done" /\ op[k] = "remove"
                /\ frees > 0 /\ maps > 0
=============================================================================
