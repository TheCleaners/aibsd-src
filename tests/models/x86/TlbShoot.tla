----------------------------- MODULE TlbShoot -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * How one CPU gets the others to drop TLB entries and knows when they
 * have (pmap_tlb_shootnow, pmap_tlb_processpacket, pmap_tlb_intr in
 * sys/arch/x86/x86/x86_tlb.c).
 *
 * There is one mailbox for the whole machine: pmap_tlb_packet points
 * at the packet of the request in progress, which lives on its
 * initiator's stack, and pmap_tlb_pendcount counts the CPUs that have
 * not yet answered it.  An initiator takes the mailbox with a
 * compare-and-swap, sets the count, sends each target an interrupt,
 * and waits for the done bit in its own packet.  A target's handler
 * copies the packet, takes one off the count, and if it was the last
 * clears the mailbox and then sets the done bit; only then does it
 * drop its own TLB entries, from its copy.
 *
 * So when pmap_tlb_shootnow() returns, a target may not have dropped
 * its entries yet -- but it is then inside the handler, with
 * interrupts off, between its answer and the drop, and runs nothing
 * that could use them.  That is the sense in which the request is
 * done, and what uvm/RelocTlb.tla takes from this protocol.
 *
 * Checked, for CPUs that each issue requests to some of the others
 * while answering theirs:
 * - when an initiator returns, each of its targets has dropped the
 *   entries the request named, or is in its handler with a copy of
 *   that request, about to (Covered);
 * - nothing the code relies on fails (NoAssert): a handler finds the
 *   mailbox taken, the count above zero, and a packet whose initiator
 *   is still waiting for this very request; an interrupt is never
 *   sent to a CPU that still has one pending, which would make one of
 *   two; an initiator never finds the mailbox still holding its own
 *   earlier packet;
 * - every initiator returns (Returns): no CPU waits for the mailbox
 *   or for the done bit for ever.
 *
 * The labels follow the code.  pmap_tlb_shootnow: S1 the request and
 * its targets, S2 atomic_cas_ptr on pmap_tlb_packet, S2w the spin
 * while it is taken, S3 pmap_tlb_pendcount, S4 pmap_tlb_processpacket
 * sends the interrupts, S5 the wait for TP_DONE, S6 the return.
 * pmap_tlb_intr, as the handler state of each CPU: "copy" the private
 * copy of the packet, "dec" atomic_dec_uint_nv, "clear" the mailbox
 * emptied, "done" TP_SET_DONE, "flush" pmap_tlb_invalidate and the
 * return from the interrupt.
 *
 * TlbShoot.cfg is the code (Order = "clearfirst", Wait = TRUE, Cas =
 * TRUE).  Kept outside the tree, to fail: the done bit set before the
 * mailbox is cleared (Order = "donefirst"), an initiator that does
 * not wait for the done bit (Wait = FALSE), and a mailbox taken by a
 * test and a later store (Cas = FALSE).
 *
 * Not modelled: the contents of a packet beyond which request it is,
 * the initiator's own TLB, the per-CPU packet a request is gathered
 * in before it is issued, lazy TLB state and the CPU sets of a pmap
 * (which CPUs are targets is taken as given), Xen, the order in which
 * stores reach other CPUs (the code relies on x86 there and says so).
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS CPUs,
          Rounds,       \* requests per CPU
          Order,        \* the last handler: "clearfirst" or "donefirst"
          Wait,         \* the initiator waits for the done bit
          Cas           \* the mailbox is taken atomically

CONSTANT None

(* --fair algorithm TlbShoot
variables
    ptr = None,                         \* pmap_tlb_packet: the initiator
    pend = 0,                           \* pmap_tlb_pendcount
    done = [c \in CPUs |-> FALSE],      \* TP_DONE in c's packet
    irr = [c \in CPUs |-> FALSE],       \* interrupt pending for c
    cur = [c \in CPUs |-> <<c, 0>>],    \* the request c is issuing
    waiting = [c \in CPUs |-> FALSE],   \* c has not returned from it
    owes = [c \in CPUs |-> {}],         \* requests c has entries for
    hs = [c \in CPUs |-> "idle"],       \* c's handler
    hsrc = [c \in CPUs |-> None],       \* its source
    hcopy = [c \in CPUs |-> <<None, 0>>],   \* its copy of the packet
    bad = FALSE;

define
    InIntr(c) == hs[c] # "idle"
end define;

process cpu \in CPUs
variables k = 0, targets = {}, seen = None;
begin
S0: while k < Rounds do
S1:     await ~InIntr(self);
        k := k + 1;
        with t \in (SUBSET (CPUs \ {self})) \ {{}} do
            targets := t;
        end with;
        cur[self] := <<self, k>>;
        owes := [c \in CPUs |-> IF c \in targets
                                THEN owes[c] \cup {<<self, k>>}
                                ELSE owes[c]];
        waiting[self] := TRUE;
S2:     await ~InIntr(self);
        if ptr = self then
            bad := TRUE;                \* our own earlier packet
        end if;
        if Cas then
            if ptr = None then
                ptr := self;
            else
S2w:            await ~InIntr(self) /\ ptr = None;
                goto S2;
            end if;
        else
            seen := ptr;
S2n:        await ~InIntr(self);
            if seen = None then
                ptr := self;
            else
                goto S2;
            end if;
        end if;
S3:     await ~InIntr(self);
        pend := Cardinality(targets);
S4:     await ~InIntr(self);
        if \E c \in targets : irr[c] then
            bad := TRUE;                \* two interrupts would be one
        end if;
        irr := [c \in CPUs |-> irr[c] \/ c \in targets];
S5:     await ~InIntr(self) /\ (done[self] \/ ~Wait);
S6:     if \E c \in targets : cur[self] \in owes[c] /\
            ~(InIntr(c) /\ hcopy[c] = cur[self]) then
            bad := TRUE;                \* returned too early
        end if;
        done[self] := FALSE;
        waiting[self] := FALSE;
    end while;
end process;

process intr = "intr"
begin
H0: while TRUE do
H1:     with c \in {x \in CPUs : hs[x] # "idle" \/ irr[x]} do
            if hs[c] = "idle" then      \* the interrupt is taken
                irr[c] := FALSE;
                hs[c] := "copy";
            elsif hs[c] = "copy" then
                if ptr = None then
                    bad := TRUE;
                    hs[c] := "idle";
                else
                    hsrc[c] := ptr;
                    hcopy[c] := cur[ptr];
                    hs[c] := "dec";
                end if;
            elsif hs[c] = "dec" then
                if pend = 0 \/ ~waiting[hsrc[c]] \/
                    cur[hsrc[c]] # hcopy[c] then
                    bad := TRUE;
                end if;
                pend := IF pend > 0 THEN pend - 1 ELSE 0;
                hs[c] := IF pend = 0    \* the new count
                         THEN (IF Order = "clearfirst"
                               THEN "clear" ELSE "done")
                         ELSE "flush";
            elsif hs[c] = "clear" then
                ptr := None;
                hs[c] := IF Order = "clearfirst" THEN "done" ELSE "flush";
            elsif hs[c] = "done" then
                if ~waiting[hsrc[c]] \/ cur[hsrc[c]] # hcopy[c] then
                    bad := TRUE;        \* a packet no longer there
                end if;
                done[hsrc[c]] := TRUE;
                hs[c] := IF Order = "clearfirst" THEN "flush" ELSE "clear";
            else                        \* "flush"
                owes[c] := owes[c] \ {hcopy[c]};
                hs[c] := "idle";
            end if;
        end with;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES ptr, pend, done, irr, cur, waiting, owes, hs, hsrc, hcopy, bad, pc

(* define statement *)
InIntr(c) == hs[c] # "idle"

VARIABLES k, targets, seen

vars == << ptr, pend, done, irr, cur, waiting, owes, hs, hsrc, hcopy, bad, pc, 
           k, targets, seen >>

ProcSet == (CPUs) \cup {"intr"}

Init == (* Global variables *)
        /\ ptr = None
        /\ pend = 0
        /\ done = [c \in CPUs |-> FALSE]
        /\ irr = [c \in CPUs |-> FALSE]
        /\ cur = [c \in CPUs |-> <<c, 0>>]
        /\ waiting = [c \in CPUs |-> FALSE]
        /\ owes = [c \in CPUs |-> {}]
        /\ hs = [c \in CPUs |-> "idle"]
        /\ hsrc = [c \in CPUs |-> None]
        /\ hcopy = [c \in CPUs |-> <<None, 0>>]
        /\ bad = FALSE
        (* Process cpu *)
        /\ k = [self \in CPUs |-> 0]
        /\ targets = [self \in CPUs |-> {}]
        /\ seen = [self \in CPUs |-> None]
        /\ pc = [self \in ProcSet |-> CASE self \in CPUs -> "S0"
                                        [] self = "intr" -> "H0"]

S0(self) == /\ pc[self] = "S0"
            /\ IF k[self] < Rounds
                  THEN /\ pc' = [pc EXCEPT ![self] = "S1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << ptr, pend, done, irr, cur, waiting, owes, hs, hsrc, 
                            hcopy, bad, k, targets, seen >>

S1(self) == /\ pc[self] = "S1"
            /\ ~InIntr(self)
            /\ k' = [k EXCEPT ![self] = k[self] + 1]
            /\ \E t \in (SUBSET (CPUs \ {self})) \ {{}}:
                 targets' = [targets EXCEPT ![self] = t]
            /\ cur' = [cur EXCEPT ![self] = <<self, k'[self]>>]
            /\ owes' = [c \in CPUs |-> IF c \in targets'[self]
                                       THEN owes[c] \cup {<<self, k'[self]>>}
                                       ELSE owes[c]]
            /\ waiting' = [waiting EXCEPT ![self] = TRUE]
            /\ pc' = [pc EXCEPT ![self] = "S2"]
            /\ UNCHANGED << ptr, pend, done, irr, hs, hsrc, hcopy, bad, seen >>

S2(self) == /\ pc[self] = "S2"
            /\ ~InIntr(self)
            /\ IF ptr = self
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF Cas
                  THEN /\ IF ptr = None
                             THEN /\ ptr' = self
                                  /\ pc' = [pc EXCEPT ![self] = "S3"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "S2w"]
                                  /\ ptr' = ptr
                       /\ seen' = seen
                  ELSE /\ seen' = [seen EXCEPT ![self] = ptr]
                       /\ pc' = [pc EXCEPT ![self] = "S2n"]
                       /\ ptr' = ptr
            /\ UNCHANGED << pend, done, irr, cur, waiting, owes, hs, hsrc, 
                            hcopy, k, targets >>

S2n(self) == /\ pc[self] = "S2n"
             /\ ~InIntr(self)
             /\ IF seen[self] = None
                   THEN /\ ptr' = self
                        /\ pc' = [pc EXCEPT ![self] = "S3"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "S2"]
                        /\ ptr' = ptr
             /\ UNCHANGED << pend, done, irr, cur, waiting, owes, hs, hsrc, 
                             hcopy, bad, k, targets, seen >>

S2w(self) == /\ pc[self] = "S2w"
             /\ ~InIntr(self) /\ ptr = None
             /\ pc' = [pc EXCEPT ![self] = "S2"]
             /\ UNCHANGED << ptr, pend, done, irr, cur, waiting, owes, hs, 
                             hsrc, hcopy, bad, k, targets, seen >>

S3(self) == /\ pc[self] = "S3"
            /\ ~InIntr(self)
            /\ pend' = Cardinality(targets[self])
            /\ pc' = [pc EXCEPT ![self] = "S4"]
            /\ UNCHANGED << ptr, done, irr, cur, waiting, owes, hs, hsrc, 
                            hcopy, bad, k, targets, seen >>

S4(self) == /\ pc[self] = "S4"
            /\ ~InIntr(self)
            /\ IF \E c \in targets[self] : irr[c]
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ irr' = [c \in CPUs |-> irr[c] \/ c \in targets[self]]
            /\ pc' = [pc EXCEPT ![self] = "S5"]
            /\ UNCHANGED << ptr, pend, done, cur, waiting, owes, hs, hsrc, 
                            hcopy, k, targets, seen >>

S5(self) == /\ pc[self] = "S5"
            /\ ~InIntr(self) /\ (done[self] \/ ~Wait)
            /\ pc' = [pc EXCEPT ![self] = "S6"]
            /\ UNCHANGED << ptr, pend, done, irr, cur, waiting, owes, hs, hsrc, 
                            hcopy, bad, k, targets, seen >>

S6(self) == /\ pc[self] = "S6"
            /\ IF \E c \in targets[self] : cur[self] \in owes[c] /\
                   ~(InIntr(c) /\ hcopy[c] = cur[self])
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ done' = [done EXCEPT ![self] = FALSE]
            /\ waiting' = [waiting EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "S0"]
            /\ UNCHANGED << ptr, pend, irr, cur, owes, hs, hsrc, hcopy, k, 
                            targets, seen >>

cpu(self) == S0(self) \/ S1(self) \/ S2(self) \/ S2n(self) \/ S2w(self)
                \/ S3(self) \/ S4(self) \/ S5(self) \/ S6(self)

H0 == /\ pc["intr"] = "H0"
      /\ pc' = [pc EXCEPT !["intr"] = "H1"]
      /\ UNCHANGED << ptr, pend, done, irr, cur, waiting, owes, hs, hsrc, 
                      hcopy, bad, k, targets, seen >>

H1 == /\ pc["intr"] = "H1"
      /\ \E c \in {x \in CPUs : hs[x] # "idle" \/ irr[x]}:
           IF hs[c] = "idle"
              THEN /\ irr' = [irr EXCEPT ![c] = FALSE]
                   /\ hs' = [hs EXCEPT ![c] = "copy"]
                   /\ UNCHANGED << ptr, pend, done, owes, hsrc, hcopy, bad >>
              ELSE /\ IF hs[c] = "copy"
                         THEN /\ IF ptr = None
                                    THEN /\ bad' = TRUE
                                         /\ hs' = [hs EXCEPT ![c] = "idle"]
                                         /\ UNCHANGED << hsrc, hcopy >>
                                    ELSE /\ hsrc' = [hsrc EXCEPT ![c] = ptr]
                                         /\ hcopy' = [hcopy EXCEPT ![c] = cur[ptr]]
                                         /\ hs' = [hs EXCEPT ![c] = "dec"]
                                         /\ bad' = bad
                              /\ UNCHANGED << ptr, pend, done, owes >>
                         ELSE /\ IF hs[c] = "dec"
                                    THEN /\ IF pend = 0 \/ ~waiting[hsrc[c]] \/
                                                cur[hsrc[c]] # hcopy[c]
                                               THEN /\ bad' = TRUE
                                               ELSE /\ TRUE
                                                    /\ bad' = bad
                                         /\ pend' = (IF pend > 0 THEN pend - 1 ELSE 0)
                                         /\ hs' = [hs EXCEPT ![c] = IF pend' = 0
                                                                    THEN (IF Order = "clearfirst"
                                                                          THEN "clear" ELSE "done")
                                                                    ELSE "flush"]
                                         /\ UNCHANGED << ptr, done, owes >>
                                    ELSE /\ IF hs[c] = "clear"
                                               THEN /\ ptr' = None
                                                    /\ hs' = [hs EXCEPT ![c] = IF Order = "clearfirst" THEN "done" ELSE "flush"]
                                                    /\ UNCHANGED << done, owes, 
                                                                    bad >>
                                               ELSE /\ IF hs[c] = "done"
                                                          THEN /\ IF ~waiting[hsrc[c]] \/ cur[hsrc[c]] # hcopy[c]
                                                                     THEN /\ bad' = TRUE
                                                                     ELSE /\ TRUE
                                                                          /\ bad' = bad
                                                               /\ done' = [done EXCEPT ![hsrc[c]] = TRUE]
                                                               /\ hs' = [hs EXCEPT ![c] = IF Order = "clearfirst" THEN "flush" ELSE "clear"]
                                                               /\ owes' = owes
                                                          ELSE /\ owes' = [owes EXCEPT ![c] = owes[c] \ {hcopy[c]}]
                                                               /\ hs' = [hs EXCEPT ![c] = "idle"]
                                                               /\ UNCHANGED << done, 
                                                                               bad >>
                                                    /\ ptr' = ptr
                                         /\ pend' = pend
                              /\ UNCHANGED << hsrc, hcopy >>
                   /\ irr' = irr
      /\ pc' = [pc EXCEPT !["intr"] = "H0"]
      /\ UNCHANGED << cur, waiting, k, targets, seen >>

intr == H0 \/ H1

Next == intr
           \/ (\E self \in CPUs: cpu(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

NoAssert == ~bad

Covered == \A i \in CPUs : ~waiting[i] =>
    \A c \in CPUs : cur[i] \in owes[c] =>
        hs[c] # "idle" /\ hcopy[c] = cur[i]

Returns == \A i \in CPUs : <>(pc[i] = "Done")

=============================================================================
