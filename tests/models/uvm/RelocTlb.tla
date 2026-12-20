----------------------------- MODULE RelocTlb -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A page that is moved to another physical page while other CPUs
 * write to it through their TLBs (uvm_page_relocate in
 * sys/uvm/uvm_relocate.c; pmap_page_protect, as in
 * sys/arch/x86/x86/pmap.c with pmap_tlb_shootnow).
 *
 * uvm_page_relocate() locks the page's owner, removes every mapping
 * of the page (pmap_page_protect(pg, VM_PROT_NONE)), works out
 * whether the page is dirty, copies it, and gives the owner the new
 * page.  ContigSpare.tla ends where the copy begins.  This model is
 * the copy: a CPU that still has the old page in its TLB writes to it
 * without asking anyone, so the copy is only right if no such entry
 * is left when pmap_page_protect() returns.  That is what a port
 * declares with PMAP_PAGE_PROTECT_SYNC, and uvm_page_relocate() moves
 * no page without it.
 *
 * A CPU's write goes through its TLB entry if it has one that is
 * marked dirty; with an entry not yet marked dirty it first sets the
 * modified bit in the page table entry, and faults if that entry is
 * gone; with no TLB entry it loads one from the page table entry, and
 * faults if there is none.  A fault waits for the owner's lock and
 * maps whatever page the owner then has.  A CPU answers a shootdown
 * request when it gets round to it, and drops its TLB entry after it
 * has answered, as pmap_tlb_intr does: between the two it is in the
 * interrupt handler and runs nothing else (x86/TlbShoot.tla).
 *
 * Checked:
 * - with the owner's lock free, every write that has completed is in
 *   the page the owner has (NoLostWrite);
 * - with the owner's lock free, a page that has been written is known
 *   to be dirty, or its state is unknown and the pmap has the
 *   modified bit (NoLostDirty);
 * - a page whose state was unknown is not made clean by the move: for
 *   a swap-backed page, unknown means its contents are also in swap,
 *   and UVM has no resident anon page that is clean (NotMadeClean);
 * - once the owner has the new page, no CPU has the old one in its
 *   TLB, unless it is in the handler and about to drop it
 *   (TlbCoherent).
 *
 * The labels follow the code.  uvm_page_relocate: R0 the owner's
 * lock, R1 pmap_page_protect -- the page table entry is removed, its
 * modified bit kept with the page, and the other CPUs are asked to
 * drop their entries -- R2 pmap_tlb_shootnow waits for them
 * (Shoot = "sync"), R3 uvm_pagegetdirty and pmap_is_modified, R3c
 * pmap_copy_page, R4 the owner gets the new page, R5 the lock is
 * given up.  A CPU: A1 one step of a write as above, A2 the fault
 * with the owner's lock, A3 pmap_enter and the lock given up.  I1: a
 * CPU answers a shootdown request, or drops its entry and returns
 * from the handler.
 *
 * RelocTlb.cfg is the code where it relocates pages (Shoot = "sync").
 * Three other pmap behaviours fail NoLostWrite and are kept outside
 * the tree: the CPUs are asked and not waited for ("nowait"), they
 * are asked only later, as by a pmap_update() ("deferred"), and they
 * are asked and waited for before the page table entry is removed
 * ("first"), so that one of them loads the entry again.
 *
 * Not modelled: more than one mapping of the page, the order in which
 * stores reach other CPUs, read-only mappings, the cache mode of the
 * page, CPUs that are not running the address space.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS CPUs,         \* the other CPUs, each writing to the page
          Writes,       \* writes per CPU
          Shoot         \* pmap_page_protect and the other CPUs' TLBs:
                        \* "sync", "nowait", "deferred", "first"

Pages == {"old", "new"}
NoEntry == [pg |-> "none", d |-> FALSE]

(* --algorithm RelocTlb
variables
    lock = "free",                      \* the owner's lock
    owner = "old",                      \* the page the owner has
    present = TRUE,                     \* the page table entry
    mapped = "old",                     \* the page it names
    ptemod = FALSE,                     \* its modified bit
    tlb = [c \in CPUs |-> NoEntry],
    pend = [c \in CPUs |-> FALSE],      \* shootdown asked of c
    inintr = [c \in CPUs |-> FALSE],    \* c has answered, not yet dropped
    content = [p \in Pages |-> {}],     \* the writes a page holds
    attrmod = [p \in Pages |-> FALSE],  \* modified, kept with the page
    status = [p \in Pages |-> "unknown"],   \* uvm_pagegetdirty
    done = {};                          \* ghost: writes completed

macro acquire(me) begin await lock = "free"; lock := me; end macro;
macro release() begin lock := "free"; end macro;

process reloc = "reloc"
variables st = "unknown";
begin
R0: acquire("reloc");
R0f: if Shoot = "first" then
        pend := [c \in CPUs |-> TRUE];
R0w:    await \A c \in CPUs : ~pend[c];
    end if;
R1: if present then                     \* pmap_page_protect
        attrmod[mapped] := attrmod[mapped] \/ ptemod;
        present := FALSE;
        ptemod := FALSE;
    end if;
    if Shoot \in {"sync", "nowait"} then
        pend := [c \in CPUs |-> TRUE];
    end if;
R2: if Shoot = "sync" then              \* pmap_tlb_shootnow
        await \A c \in CPUs : ~pend[c];
    end if;
R3: st := IF status["old"] # "unknown" THEN status["old"]
          ELSE IF attrmod["old"] THEN "dirty" ELSE "unknown";
R3c: content["new"] := content["old"];  \* pmap_copy_page
R4: status["new"] := st;
    owner := "new";
R5: release();
    if Shoot = "deferred" then
        pend := [c \in CPUs |-> TRUE];
    end if;
end process;

process cpu \in CPUs
variables i = 0;
begin
A0: while i < Writes do
A1:     await ~inintr[self];
        if tlb[self].pg # "none" /\ tlb[self].d then
            content[tlb[self].pg] := content[tlb[self].pg]
                \cup {<<self, i>>};
            done := done \cup {<<self, i>>};
            i := i + 1;
        elsif tlb[self].pg # "none" then
            if present /\ mapped = tlb[self].pg then
                ptemod := TRUE;         \* the CPU sets the modified bit
                tlb[self] := [pg |-> tlb[self].pg, d |-> TRUE];
            else
                tlb[self] := NoEntry;   \* and faults if it cannot
            end if;
        elsif present then              \* the CPU loads its TLB
            tlb[self] := [pg |-> mapped, d |-> ptemod];
        else                            \* a fault
A2:         await ~inintr[self];
            acquire(self);
A3:         await ~inintr[self];
            if ~present then            \* pmap_enter
                present := TRUE;
                mapped := owner;
                ptemod := FALSE;
            end if;
            if status[owner] = "clean" then
                status[owner] := "unknown";
            end if;
            release();
        end if;
    end while;
end process;

process ipi = "ipi"
begin
I0: while TRUE do
I1:     with c \in {x \in CPUs : pend[x] \/ inintr[x]} do
            if ~inintr[c] then          \* the answer: pmap_tlb_intr
                pend[c] := FALSE;
                inintr[c] := TRUE;
            else                        \* pmap_tlb_invalidate, return
                tlb[c] := NoEntry;
                inintr[c] := FALSE;
            end if;
        end with;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES lock, owner, present, mapped, ptemod, tlb, pend, inintr, content, 
          attrmod, status, done, pc, st, i

vars == << lock, owner, present, mapped, ptemod, tlb, pend, inintr, content, 
           attrmod, status, done, pc, st, i >>

ProcSet == {"reloc"} \cup (CPUs) \cup {"ipi"}

Init == (* Global variables *)
        /\ lock = "free"
        /\ owner = "old"
        /\ present = TRUE
        /\ mapped = "old"
        /\ ptemod = FALSE
        /\ tlb = [c \in CPUs |-> NoEntry]
        /\ pend = [c \in CPUs |-> FALSE]
        /\ inintr = [c \in CPUs |-> FALSE]
        /\ content = [p \in Pages |-> {}]
        /\ attrmod = [p \in Pages |-> FALSE]
        /\ status = [p \in Pages |-> "unknown"]
        /\ done = {}
        (* Process reloc *)
        /\ st = "unknown"
        (* Process cpu *)
        /\ i = [self \in CPUs |-> 0]
        /\ pc = [self \in ProcSet |-> CASE self = "reloc" -> "R0"
                                        [] self \in CPUs -> "A0"
                                        [] self = "ipi" -> "I0"]

R0 == /\ pc["reloc"] = "R0"
      /\ lock = "free"
      /\ lock' = "reloc"
      /\ pc' = [pc EXCEPT !["reloc"] = "R0f"]
      /\ UNCHANGED << owner, present, mapped, ptemod, tlb, pend, inintr, 
                      content, attrmod, status, done, st, i >>

R0f == /\ pc["reloc"] = "R0f"
       /\ IF Shoot = "first"
             THEN /\ pend' = [c \in CPUs |-> TRUE]
                  /\ pc' = [pc EXCEPT !["reloc"] = "R0w"]
             ELSE /\ pc' = [pc EXCEPT !["reloc"] = "R1"]
                  /\ pend' = pend
       /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, inintr, 
                       content, attrmod, status, done, st, i >>

R0w == /\ pc["reloc"] = "R0w"
       /\ \A c \in CPUs : ~pend[c]
       /\ pc' = [pc EXCEPT !["reloc"] = "R1"]
       /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, pend, inintr, 
                       content, attrmod, status, done, st, i >>

R1 == /\ pc["reloc"] = "R1"
      /\ IF present
            THEN /\ attrmod' = [attrmod EXCEPT ![mapped] = attrmod[mapped] \/ ptemod]
                 /\ present' = FALSE
                 /\ ptemod' = FALSE
            ELSE /\ TRUE
                 /\ UNCHANGED << present, ptemod, attrmod >>
      /\ IF Shoot \in {"sync", "nowait"}
            THEN /\ pend' = [c \in CPUs |-> TRUE]
            ELSE /\ TRUE
                 /\ pend' = pend
      /\ pc' = [pc EXCEPT !["reloc"] = "R2"]
      /\ UNCHANGED << lock, owner, mapped, tlb, inintr, content, status, done, 
                      st, i >>

R2 == /\ pc["reloc"] = "R2"
      /\ IF Shoot = "sync"
            THEN /\ \A c \in CPUs : ~pend[c]
            ELSE /\ TRUE
      /\ pc' = [pc EXCEPT !["reloc"] = "R3"]
      /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, pend, inintr, 
                      content, attrmod, status, done, st, i >>

R3 == /\ pc["reloc"] = "R3"
      /\ st' = (IF status["old"] # "unknown" THEN status["old"]
                ELSE IF attrmod["old"] THEN "dirty" ELSE "unknown")
      /\ pc' = [pc EXCEPT !["reloc"] = "R3c"]
      /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, pend, inintr, 
                      content, attrmod, status, done, i >>

R3c == /\ pc["reloc"] = "R3c"
       /\ content' = [content EXCEPT !["new"] = content["old"]]
       /\ pc' = [pc EXCEPT !["reloc"] = "R4"]
       /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, pend, inintr, 
                       attrmod, status, done, st, i >>

R4 == /\ pc["reloc"] = "R4"
      /\ status' = [status EXCEPT !["new"] = st]
      /\ owner' = "new"
      /\ pc' = [pc EXCEPT !["reloc"] = "R5"]
      /\ UNCHANGED << lock, present, mapped, ptemod, tlb, pend, inintr, 
                      content, attrmod, done, st, i >>

R5 == /\ pc["reloc"] = "R5"
      /\ lock' = "free"
      /\ IF Shoot = "deferred"
            THEN /\ pend' = [c \in CPUs |-> TRUE]
            ELSE /\ TRUE
                 /\ pend' = pend
      /\ pc' = [pc EXCEPT !["reloc"] = "Done"]
      /\ UNCHANGED << owner, present, mapped, ptemod, tlb, inintr, content, 
                      attrmod, status, done, st, i >>

reloc == R0 \/ R0f \/ R0w \/ R1 \/ R2 \/ R3 \/ R3c \/ R4 \/ R5

A0(self) == /\ pc[self] = "A0"
            /\ IF i[self] < Writes
                  THEN /\ pc' = [pc EXCEPT ![self] = "A1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, pend, 
                            inintr, content, attrmod, status, done, st, i >>

A1(self) == /\ pc[self] = "A1"
            /\ ~inintr[self]
            /\ IF tlb[self].pg # "none" /\ tlb[self].d
                  THEN /\ content' = [content EXCEPT ![tlb[self].pg] =                      content[tlb[self].pg]
                                                                       \cup {<<self, i[self]>>}]
                       /\ done' = (done \cup {<<self, i[self]>>})
                       /\ i' = [i EXCEPT ![self] = i[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "A0"]
                       /\ UNCHANGED << ptemod, tlb >>
                  ELSE /\ IF tlb[self].pg # "none"
                             THEN /\ IF present /\ mapped = tlb[self].pg
                                        THEN /\ ptemod' = TRUE
                                             /\ tlb' = [tlb EXCEPT ![self] = [pg |-> tlb[self].pg, d |-> TRUE]]
                                        ELSE /\ tlb' = [tlb EXCEPT ![self] = NoEntry]
                                             /\ UNCHANGED ptemod
                                  /\ pc' = [pc EXCEPT ![self] = "A0"]
                             ELSE /\ IF present
                                        THEN /\ tlb' = [tlb EXCEPT ![self] = [pg |-> mapped, d |-> ptemod]]
                                             /\ pc' = [pc EXCEPT ![self] = "A0"]
                                        ELSE /\ pc' = [pc EXCEPT ![self] = "A2"]
                                             /\ tlb' = tlb
                                  /\ UNCHANGED ptemod
                       /\ UNCHANGED << content, done, i >>
            /\ UNCHANGED << lock, owner, present, mapped, pend, inintr, 
                            attrmod, status, st >>

A2(self) == /\ pc[self] = "A2"
            /\ ~inintr[self]
            /\ lock = "free"
            /\ lock' = self
            /\ pc' = [pc EXCEPT ![self] = "A3"]
            /\ UNCHANGED << owner, present, mapped, ptemod, tlb, pend, inintr, 
                            content, attrmod, status, done, st, i >>

A3(self) == /\ pc[self] = "A3"
            /\ ~inintr[self]
            /\ IF ~present
                  THEN /\ present' = TRUE
                       /\ mapped' = owner
                       /\ ptemod' = FALSE
                  ELSE /\ TRUE
                       /\ UNCHANGED << present, mapped, ptemod >>
            /\ IF status[owner] = "clean"
                  THEN /\ status' = [status EXCEPT ![owner] = "unknown"]
                  ELSE /\ TRUE
                       /\ UNCHANGED status
            /\ lock' = "free"
            /\ pc' = [pc EXCEPT ![self] = "A0"]
            /\ UNCHANGED << owner, tlb, pend, inintr, content, attrmod, done, 
                            st, i >>

cpu(self) == A0(self) \/ A1(self) \/ A2(self) \/ A3(self)

I0 == /\ pc["ipi"] = "I0"
      /\ pc' = [pc EXCEPT !["ipi"] = "I1"]
      /\ UNCHANGED << lock, owner, present, mapped, ptemod, tlb, pend, inintr, 
                      content, attrmod, status, done, st, i >>

I1 == /\ pc["ipi"] = "I1"
      /\ \E c \in {x \in CPUs : pend[x] \/ inintr[x]}:
           IF ~inintr[c]
              THEN /\ pend' = [pend EXCEPT ![c] = FALSE]
                   /\ inintr' = [inintr EXCEPT ![c] = TRUE]
                   /\ tlb' = tlb
              ELSE /\ tlb' = [tlb EXCEPT ![c] = NoEntry]
                   /\ inintr' = [inintr EXCEPT ![c] = FALSE]
                   /\ pend' = pend
      /\ pc' = [pc EXCEPT !["ipi"] = "I0"]
      /\ UNCHANGED << lock, owner, present, mapped, ptemod, content, attrmod, 
                      status, done, st, i >>

ipi == I0 \/ I1

Next == reloc \/ ipi
           \/ (\E self \in CPUs: cpu(self))

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

NoLostWrite == lock = "free" => done \subseteq content[owner]

NoLostDirty == lock = "free" /\ content[owner] # {} =>
    \/ status[owner] = "dirty"
    \/ /\ status[owner] = "unknown"
       /\ \/ attrmod[owner]
          \/ present /\ mapped = owner /\ ptemod

NotMadeClean == owner = "new" /\ status["new"] = "clean" =>
    status["old"] = "clean"

TlbCoherent == owner = "new" =>
    \A c \in CPUs : tlb[c].pg \in {"none", "new"} \/ inintr[c]

=============================================================================
