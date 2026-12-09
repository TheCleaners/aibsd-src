--------------------------- MODULE ContigSpare ---------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The pages a request for a run of contiguous pages sets aside while it
 * waits for memory: uvm_pglistalloc_contig() and uvm_contig_take()
 * (sys/uvm/uvm_pglist.c), with the use uvm_page_relocate() makes of
 * such a page (sys/uvm/uvm_relocate.c).
 *
 * Memory is a few pages, cut into candidate runs.  Others allocate
 * pages, movable or not, and free them, in any order; several requests
 * search, move pages, set pages aside and wait, in any order.  A wait
 * returns at any time: nothing may rest on what happened meanwhile.
 *
 * Checked:
 * - a request never has more pages than the run it asked for, set aside
 *   and gathered for a run together, but for a moment under the lock
 *   (Cap);
 * - a request keeps no page of an abandoned run that it took off the
 *   free lists while that left free memory below the reserve: what it
 *   sleeps on, it did not take out of the reserve (asserted at A0);
 * - pages are gathered for a run only under the lock (OneAtATime);
 * - a request that is served has one whole candidate run, every page
 *   of which it gathered itself (Whole, and asserted at A0);
 * - a request that has returned has nothing set aside (NoLeak);
 * - a request that met a page of a request with a lower tag has
 *   nothing set aside from then until it searches again (GaveWay);
 * - a request does not take pages that cannot move for the reason of
 *   a search in which a candidate had nothing against it but another
 *   request's pages (asserted in D1); and it does not wait for
 *   another request over a candidate that has such a page as well;
 * - every page is one thing at a time, and whose it is is known
 *   (TypeOK).
 *
 * With Quiet, where nothing is in a request's way but the other
 * requests, and assuming only that a thread which can run does:
 * - every request returns (Finishes): no two wait for each other,
 *   none searches for ever, and none is kept from searching -- also
 *   when all are after the same one run (Same), where only giving
 *   way and the order of the turns keep them from it;
 * - when memory suffices for all of them at once, every request is
 *   served (AllServed, where the configuration says so).
 *
 * Not checked: that a request is served in the end when others keep
 * allocating.  That takes saying how fair they are to it.
 *
 * Where the model is not the code:
 * - the candidate runs do not overlap; the code's do;
 * - the unlocked look at a candidate and the taking of its pages are
 *   one step, so a page in use is always counted as such, where the
 *   code counts nothing when the unlocked look already finds it;
 * - the unlocked look sees a page as it is; the code can see a page
 *   that was just allocated before it has its owner;
 * - the aggressive loop, which requests fall back to where pages are
 *   not relocated, is not in it.
 *
 * Each constant names the expression in the code that it stands for;
 * the two levels of free memory, Reserve and Reserve + Margin, are
 * used where the code uses them.
 *
 * The labels follow the code.  D0-D5 and X0 are the driver,
 * uvm_pglistalloc_contig(): D0 taking a turn, D0b the search under
 * the lock, D0a giving way to another request, D1 what the search
 * said, D2 setting free pages aside, D3 giving up, D5 the wait, P0 a
 * pause.  S0 and S9 are the search over the candidates.  T1-T3 and
 * A0-A1 are uvm_contig_take(): T1 the free pages and the request's own,
 * T2 the look at free memory, T3 moving one page, A0 what becomes of
 * the pages of a run that is abandoned.
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS NPages,       \* pages of memory
          Num,          \* pages in a run
          Reserve,      \* free pages that an ordinary allocation leaves:
                        \* uvmexp.reserve_kernel, where uvm_pagealloc()
                        \* refuses
          Margin,       \* what the request leaves beyond that where it
                        \* looks at free memory itself:
                        \* uvmexp.reserve_pagedaemon
          Requests,     \* threads in uvm_pglistalloc_contig()
          Same,         \* every request is confined to the same one run
          Quiet,        \* nobody else allocates, no page is in use at the
                        \* wrong moment, and every page can be freed:
                        \* what is left is the requests and each other
          NoOne

Pages == 1..NPages
Runs == {{(i - 1) * Num + j : j \in 1..Num} : i \in 1..(NPages \div Num)}
Min(S) == CHOOSE x \in S : \A y \in S : x <= y
Cands == IF Same THEN {1..Num} ELSE Runs
Less(a, b) == IF a > b THEN a - b ELSE 0
\* The requests in the order of their tags: of two that are in each
\* other's way, the one with the higher tag gives way.
Rank == CHOOSE f \in [Requests -> 1..Cardinality(Requests)] :
    \A a, b \in Requests : a # b => f[a] # f[b]

(* --algorithm ContigSpare {

variables
    \* free; used: someone's, movable and reclaimable; fixed: someone's,
    \* not movable; spare: set aside by own[p]; held: gathered for the
    \* run own[p] is making; run: part of the run own[p] was given
    kind \in [Pages -> IF Quiet THEN {"free", "used"}
        ELSE {"free", "used", "fixed"}],
    own = [p \in Pages |-> NoOne],
    lock = NoOne,               \* uvm_pglistalloc_contig_lock
    turn = << >>;               \* who waits to search, in the order they
                                \* came: uvm_contig_turn_next and _now

define {
    Free == {p \in Pages : kind[p] = "free"}
    Used == {p \in Pages : kind[p] = "used"}
    Spare(r) == {p \in Pages : kind[p] = "spare" /\ own[p] = r}
    Held(r) == {p \in Pages : kind[p] = "held" /\ own[p] = r}
    Run(r) == {p \in Pages : kind[p] = "run" /\ own[p] = r}
    NFree == Cardinality(Free)
    NSpare(r) == Cardinality(Spare(r))
    NHeld(r) == Cardinality(Held(r))
    Pick(S, n) == {X \in SUBSET S : Cardinality(X) = n}
    \* pages of c that another request has set aside
    Foreign(r, C) == {p \in C : kind[p] = "spare" /\ own[p] # r}
    \* c has a page of the kernel's own, which will not move
    Stuck(C) == \E p \in C : kind[p] \in {"fixed", "run"}
}

macro set(S, k, o) {
    kind := [z \in Pages |-> IF z \in S THEN k ELSE kind[z]] ||
    own := [z \in Pages |-> IF z \in S THEN o ELSE own[z]];
}

\* Loose pages give way to the pages of a run: free what is set aside
\* beyond what the run can still use.
\* what a search found is of no use after the driver has looked at it
macro forget() {
    oth := FALSE;
    lck := FALSE;
    met := FALSE;
}

macro trim(r) {
    with (T \in Pick(Spare(r), Less(NSpare(r) + NHeld(r), Num))) {
        set(T, "free", NoOne);
    }
}

\* Everything but the requests.
fair process (others = "others") {
E0: while (TRUE) {
        either {
            \* an allocation, not out of the reserve
            await ~Quiet /\ NFree > Reserve;
            with (p \in Free; k \in {"used", "fixed"}) {
                kind[p] := k;
            }
        } or {
            \* the page daemon, or an owner, frees a page
            with (p \in {q \in Pages : kind[q] \in {"used", "fixed"}}) {
                kind[p] := "free";
            }
        }
    }
}

\* Weakly fair, and that is all that is assumed: a request that can
\* take a step does so in the end.  That each gets to search does not
\* rest on the lock, which is handed to nobody, but on the turns.
fair process (req \in Requests)
    variables c = {}, tried = {}, res = "none", keep = FALSE,
        got = FALSE, outcome = "none",
        fresh = {},     \* pages of the run that were taken off the free lists
        yld = FALSE,    \* met a page of a request with a lower tag
        oth = FALSE,    \* why->other: lost a candidate to another request
        lck = FALSE,    \* why->transient: ... to a page in use just then
        met = FALSE,    \* not in the code: a candidate of this search
                        \* had nothing against it but another request's
                        \* pages
        drained = FALSE,
        again = FALSE;
{
D0: \* uvm_contig_turn_enter(): behind those that wait
    turn := Append(turn, self);
D0b: \* the search, one request at a time
    await Head(turn) = self /\ lock = NoOne;
    lock := self;
    tried := {};
    res := "none";
    yld := FALSE;
    oth := FALSE;
    lck := FALSE;
    met := FALSE;
S0: \* the next candidate; which, a hint decides, so: any
    if (Cands \ tried = {}) {
        goto S9;
    } else {
        with (x \in Cands \ tried) {
            c := x;
            tried := tried \cup {x};
        };
        res := "none";
    };
T1: \* the free pages and this request's own, under the free list lock,
    \* up to a page that is another request's: that one is in use for
    \* now, as a page whose owner is locked is -- unless the candidate
    \* has a page of the kernel's own as well, which will not move: that
    \* one is not worth waiting for (uvm_contig_scan_ps)
    met := met \/ (Foreign(self, c) # {} /\ ~Stuck(c));
    if (Foreign(self, c) # {} /\ Stuck(c)) {
        res := "unmovable";
        goto A1;
    } else {
        if (Foreign(self, c) # {}) {
            res := "other";
            oth := TRUE;
            if (Rank[own[Min(Foreign(self, c))]] < Rank[self]) {
                yld := TRUE;
            };
        };
        with (f = IF Foreign(self, c) # {} THEN Min(Foreign(self, c))
            ELSE NPages + 1) {
            fresh := {p \in c : p < f /\ kind[p] = "free"};
            set({p \in c : p < f /\ (kind[p] = "free" \/
                (kind[p] = "spare" /\ own[p] = self))}, "held", self);
        };
    };
T1a:
    trim(self);
T1b:
    if (res = "other") {
        goto A0;
    };
T2: \* too little memory to move the rest of the run to -- what is set
    \* aside, and what is free beyond the reserve: do not begin
    if (NHeld(self) + NSpare(self) < Num /\
        NFree < (Num - NHeld(self) - NSpare(self)) + Reserve + Margin) {
        res := "nomem";
        goto A0;
    };
T3: \* the next page that is not ours yet
    if (c \subseteq Held(self)) {
        res := "ok";
        goto A0;
    } else {
        with (p = Min(c \ Held(self))) {
            if (kind[p] = "free") {
                \* freed since we looked
                fresh := fresh \cup {p};
                set({p}, "held", self);
            } else if (kind[p] = "spare") {
                \* set aside by another request since we looked; ours
                \* were all taken at T1, and we set none aside here
                res := "other";
                oth := TRUE;
                met := met \/ ~Stuck(c);
                if (Rank[own[p]] < Rank[self]) {
                    yld := TRUE;
                };
            } else if (kind[p] # "used") {
                res := "unmovable";
            } else {
                either {
                    \* its owner is locked, or it is busy
                    await ~Quiet;
                    res := "locked";
                    lck := TRUE;
                } or {
                    \* uvm_page_relocate: to a free page, not out of the
                    \* reserve; failing that, to one set aside
                    if (NFree > Reserve) {
                        with (q \in Free) {
                            kind := [x \in Pages |-> IF x = q THEN "used"
                                ELSE IF x = p THEN "held" ELSE kind[x]] ||
                            own := [own EXCEPT ![p] = self];
                        }
                    } else if (Spare(self) # {}) {
                        with (q \in Spare(self)) {
                            kind := [x \in Pages |-> IF x = q THEN "used"
                                ELSE IF x = p THEN "held" ELSE kind[x]] ||
                            own := [own EXCEPT ![p] = self, ![q] = NoOne];
                        }
                    } else {
                        res := "nomem";
                    }
                }
            }
        }
    };
T3a:
    if (res # "none") {
        goto A0;
    } else {
        trim(self);
        goto T3;
    };
A0: \* the run is made, or abandoned: what becomes of its pages
    if (res = "ok") {
        assert c \subseteq Held(self);
        fresh := {};
        set(c, "run", self);
        goto S9;
    } else if (res = "nomem" \/
        (keep /\ ~yld /\ res \in {"locked", "other"})) {
        \* kept -- but for as many of the pages taken off the free
        \* lists as free memory is below the reserve by
        with (B \in Pick(Held(self) \cap fresh,
            IF Less(Reserve, NFree) < Cardinality(Held(self) \cap fresh)
            THEN Less(Reserve, NFree)
            ELSE Cardinality(Held(self) \cap fresh))) {
            assert NFree + Cardinality(B) >= Reserve \/
                (Held(self) \cap fresh) \ B = {};
            kind := [z \in Pages |-> IF z \in B THEN "free"
                ELSE IF z \in Held(self) THEN "spare" ELSE kind[z]] ||
            own := [z \in Pages |-> IF z \in B THEN NoOne ELSE own[z]];
        };
    } else {
        set(Held(self), "free", NoOne);
    };
A1: \* a shortage ends the search
    fresh := {};
    if (res = "nomem") {
        goto S9;
    } else {
        goto S0;
    };
S9: \* uvm_contig_turn_exit()
    lock := NoOne;
    turn := Tail(turn);
    c := {};
    tried := {};
D0a: \* gave way: what is set aside is the other request's to have, and
    \* nothing is set aside again before the next search
    if (yld /\ res # "ok") {
        set(Spare(self), "free", NoOne);
        forget();
        goto P0;
    };
D1: \* what the search said; its reasons are not kept beyond this
    if (res = "ok") {
        outcome := "served";
        forget();
        goto X0;
    } else if (res = "nomem") {
        keep := TRUE;
        got := FALSE;
        forget();
    } else if (oth) {
        \* another request's pages: again after a pause, for as long
        \* as it is there
        forget();
        goto P0;
    } else {
        \* no request gives up, or takes its candidates for ones that
        \* cannot be had, when all that was against one of them was
        \* another request
        assert ~met;
        if (lck) {
            \* pages in use: again after a pause, or give up (the
            \* rule that decides which, and that it ends, is not
            \* part of this model)
            forget();
            either {
                goto P0;
            } or {
                outcome := "failed";
                goto X0;
            }
        } else if (~drained) {
            \* pages that cannot move: the pools are drained, once
            drained := TRUE;
            forget();
            goto D0;
        } else {
            outcome := "failed";
            forget();
            goto X0;
        }
    };
D2: \* set aside what free pages there are
    if (NSpare(self) < Num /\ NFree > Reserve + Margin) {
        with (p \in Free) {
            set({p}, "spare", self);
        };
        got := TRUE;
        again := FALSE;
        goto D2;
    } else if (got) {
        goto D0;
    };
D3: \* nothing to wait for -- unless memory was freed since D2 looked
    \* for it: then search once more
    if (Used = {} \/
        Num + Reserve + Margin >
            NFree + NSpare(self) + Cardinality(Used)) {
        if (~again /\ NSpare(self) < Num /\ NFree > Reserve + Margin) {
            again := TRUE;
            goto D0;
        } else {
            outcome := "failed";
            goto X0;
        }
    };
D5: \* uvm_wait(): returns when the page daemon has run, or for no
    \* reason; a sleep all the same
    goto D0;
P0: \* kpause()
    goto D0;
X0: \* what was set aside and not used; and nothing of the request's
    \* own state outlives it (which also keeps the states few)
    set(Spare(self), "free", NoOne);
    res := "none";
    yld := FALSE;
    keep := FALSE;
    got := FALSE;
    drained := FALSE;
    again := FALSE;
}

} *)
\* BEGIN TRANSLATION
VARIABLES kind, own, lock, turn, pc

(* define statement *)
Free == {p \in Pages : kind[p] = "free"}
Used == {p \in Pages : kind[p] = "used"}
Spare(r) == {p \in Pages : kind[p] = "spare" /\ own[p] = r}
Held(r) == {p \in Pages : kind[p] = "held" /\ own[p] = r}
Run(r) == {p \in Pages : kind[p] = "run" /\ own[p] = r}
NFree == Cardinality(Free)
NSpare(r) == Cardinality(Spare(r))
NHeld(r) == Cardinality(Held(r))
Pick(S, n) == {X \in SUBSET S : Cardinality(X) = n}

Foreign(r, C) == {p \in C : kind[p] = "spare" /\ own[p] # r}

Stuck(C) == \E p \in C : kind[p] \in {"fixed", "run"}

VARIABLES c, tried, res, keep, got, outcome, fresh, yld, oth, lck, met, 
          drained, again

vars == << kind, own, lock, turn, pc, c, tried, res, keep, got, outcome, 
           fresh, yld, oth, lck, met, drained, again >>

ProcSet == {"others"} \cup (Requests)

Init == (* Global variables *)
        /\ kind \in      [Pages -> IF Quiet THEN {"free", "used"}
                    ELSE {"free", "used", "fixed"}]
        /\ own = [p \in Pages |-> NoOne]
        /\ lock = NoOne
        /\ turn = << >>
        (* Process req *)
        /\ c = [self \in Requests |-> {}]
        /\ tried = [self \in Requests |-> {}]
        /\ res = [self \in Requests |-> "none"]
        /\ keep = [self \in Requests |-> FALSE]
        /\ got = [self \in Requests |-> FALSE]
        /\ outcome = [self \in Requests |-> "none"]
        /\ fresh = [self \in Requests |-> {}]
        /\ yld = [self \in Requests |-> FALSE]
        /\ oth = [self \in Requests |-> FALSE]
        /\ lck = [self \in Requests |-> FALSE]
        /\ met = [self \in Requests |-> FALSE]
        /\ drained = [self \in Requests |-> FALSE]
        /\ again = [self \in Requests |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self = "others" -> "E0"
                                        [] self \in Requests -> "D0"]

E0 == /\ pc["others"] = "E0"
      /\ \/ /\ ~Quiet /\ NFree > Reserve
            /\ \E p \in Free:
                 \E k \in {"used", "fixed"}:
                   kind' = [kind EXCEPT ![p] = k]
         \/ /\ \E p \in {q \in Pages : kind[q] \in {"used", "fixed"}}:
                 kind' = [kind EXCEPT ![p] = "free"]
      /\ pc' = [pc EXCEPT !["others"] = "E0"]
      /\ UNCHANGED << own, lock, turn, c, tried, res, keep, got, outcome, 
                      fresh, yld, oth, lck, met, drained, again >>

others == E0

D0(self) == /\ pc[self] = "D0"
            /\ turn' = Append(turn, self)
            /\ pc' = [pc EXCEPT ![self] = "D0b"]
            /\ UNCHANGED << kind, own, lock, c, tried, res, keep, got, outcome, 
                            fresh, yld, oth, lck, met, drained, again >>

D0b(self) == /\ pc[self] = "D0b"
             /\ Head(turn) = self /\ lock = NoOne
             /\ lock' = self
             /\ tried' = [tried EXCEPT ![self] = {}]
             /\ res' = [res EXCEPT ![self] = "none"]
             /\ yld' = [yld EXCEPT ![self] = FALSE]
             /\ oth' = [oth EXCEPT ![self] = FALSE]
             /\ lck' = [lck EXCEPT ![self] = FALSE]
             /\ met' = [met EXCEPT ![self] = FALSE]
             /\ pc' = [pc EXCEPT ![self] = "S0"]
             /\ UNCHANGED << kind, own, turn, c, keep, got, outcome, fresh, 
                             drained, again >>

S0(self) == /\ pc[self] = "S0"
            /\ IF Cands \ tried[self] = {}
                  THEN /\ pc' = [pc EXCEPT ![self] = "S9"]
                       /\ UNCHANGED << c, tried, res >>
                  ELSE /\ \E x \in Cands \ tried[self]:
                            /\ c' = [c EXCEPT ![self] = x]
                            /\ tried' = [tried EXCEPT ![self] = tried[self] \cup {x}]
                       /\ res' = [res EXCEPT ![self] = "none"]
                       /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << kind, own, lock, turn, keep, got, outcome, fresh, 
                            yld, oth, lck, met, drained, again >>

T1(self) == /\ pc[self] = "T1"
            /\ met' = [met EXCEPT ![self] = met[self] \/ (Foreign(self, c[self]) # {} /\ ~Stuck(c[self]))]
            /\ IF Foreign(self, c[self]) # {} /\ Stuck(c[self])
                  THEN /\ res' = [res EXCEPT ![self] = "unmovable"]
                       /\ pc' = [pc EXCEPT ![self] = "A1"]
                       /\ UNCHANGED << kind, own, fresh, yld, oth >>
                  ELSE /\ IF Foreign(self, c[self]) # {}
                             THEN /\ res' = [res EXCEPT ![self] = "other"]
                                  /\ oth' = [oth EXCEPT ![self] = TRUE]
                                  /\ IF Rank[own[Min(Foreign(self, c[self]))]] < Rank[self]
                                        THEN /\ yld' = [yld EXCEPT ![self] = TRUE]
                                        ELSE /\ TRUE
                                             /\ yld' = yld
                             ELSE /\ TRUE
                                  /\ UNCHANGED << res, yld, oth >>
                       /\ LET f ==       IF Foreign(self, c[self]) # {} THEN Min(Foreign(self, c[self]))
                                   ELSE NPages + 1 IN
                            /\ fresh' = [fresh EXCEPT ![self] = {p \in c[self] : p < f /\ kind[p] = "free"}]
                            /\ /\ kind' = [z \in Pages |-> IF z \in ({p \in c[self] : p < f /\ (kind[p] = "free" \/
                                                                     (kind[p] = "spare" /\ own[p] = self))}) THEN "held" ELSE kind[z]]
                               /\ own' = [z \in Pages |-> IF z \in ({p \in c[self] : p < f /\ (kind[p] = "free" \/
                                                                    (kind[p] = "spare" /\ own[p] = self))}) THEN self ELSE own[z]]
                       /\ pc' = [pc EXCEPT ![self] = "T1a"]
            /\ UNCHANGED << lock, turn, c, tried, keep, got, outcome, lck, 
                            drained, again >>

T1a(self) == /\ pc[self] = "T1a"
             /\ \E T \in Pick(Spare(self), Less(NSpare(self) + NHeld(self), Num)):
                  /\ kind' = [z \in Pages |-> IF z \in T THEN "free" ELSE kind[z]]
                  /\ own' = [z \in Pages |-> IF z \in T THEN NoOne ELSE own[z]]
             /\ pc' = [pc EXCEPT ![self] = "T1b"]
             /\ UNCHANGED << lock, turn, c, tried, res, keep, got, outcome, 
                             fresh, yld, oth, lck, met, drained, again >>

T1b(self) == /\ pc[self] = "T1b"
             /\ IF res[self] = "other"
                   THEN /\ pc' = [pc EXCEPT ![self] = "A0"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "T2"]
             /\ UNCHANGED << kind, own, lock, turn, c, tried, res, keep, got, 
                             outcome, fresh, yld, oth, lck, met, drained, 
                             again >>

T2(self) == /\ pc[self] = "T2"
            /\ IF NHeld(self) + NSpare(self) < Num /\
                  NFree < (Num - NHeld(self) - NSpare(self)) + Reserve + Margin
                  THEN /\ res' = [res EXCEPT ![self] = "nomem"]
                       /\ pc' = [pc EXCEPT ![self] = "A0"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "T3"]
                       /\ res' = res
            /\ UNCHANGED << kind, own, lock, turn, c, tried, keep, got, 
                            outcome, fresh, yld, oth, lck, met, drained, again >>

T3(self) == /\ pc[self] = "T3"
            /\ IF c[self] \subseteq Held(self)
                  THEN /\ res' = [res EXCEPT ![self] = "ok"]
                       /\ pc' = [pc EXCEPT ![self] = "A0"]
                       /\ UNCHANGED << kind, own, fresh, yld, oth, lck, met >>
                  ELSE /\ LET p == Min(c[self] \ Held(self)) IN
                            IF kind[p] = "free"
                               THEN /\ fresh' = [fresh EXCEPT ![self] = fresh[self] \cup {p}]
                                    /\ /\ kind' = [z \in Pages |-> IF z \in ({p}) THEN "held" ELSE kind[z]]
                                       /\ own' = [z \in Pages |-> IF z \in ({p}) THEN self ELSE own[z]]
                                    /\ UNCHANGED << res, yld, oth, lck, met >>
                               ELSE /\ IF kind[p] = "spare"
                                          THEN /\ res' = [res EXCEPT ![self] = "other"]
                                               /\ oth' = [oth EXCEPT ![self] = TRUE]
                                               /\ met' = [met EXCEPT ![self] = met[self] \/ ~Stuck(c[self])]
                                               /\ IF Rank[own[p]] < Rank[self]
                                                     THEN /\ yld' = [yld EXCEPT ![self] = TRUE]
                                                     ELSE /\ TRUE
                                                          /\ yld' = yld
                                               /\ UNCHANGED << kind, own, lck >>
                                          ELSE /\ IF kind[p] # "used"
                                                     THEN /\ res' = [res EXCEPT ![self] = "unmovable"]
                                                          /\ UNCHANGED << kind, 
                                                                          own, 
                                                                          lck >>
                                                     ELSE /\ \/ /\ ~Quiet
                                                                /\ res' = [res EXCEPT ![self] = "locked"]
                                                                /\ lck' = [lck EXCEPT ![self] = TRUE]
                                                                /\ UNCHANGED <<kind, own>>
                                                             \/ /\ IF NFree > Reserve
                                                                      THEN /\ \E q \in Free:
                                                                                /\ kind' =     [x \in Pages |-> IF x = q THEN "used"
                                                                                           ELSE IF x = p THEN "held" ELSE kind[x]]
                                                                                /\ own' = [own EXCEPT ![p] = self]
                                                                           /\ res' = res
                                                                      ELSE /\ IF Spare(self) # {}
                                                                                 THEN /\ \E q \in Spare(self):
                                                                                           /\ kind' =     [x \in Pages |-> IF x = q THEN "used"
                                                                                                      ELSE IF x = p THEN "held" ELSE kind[x]]
                                                                                           /\ own' = [own EXCEPT ![p] = self, ![q] = NoOne]
                                                                                      /\ res' = res
                                                                                 ELSE /\ res' = [res EXCEPT ![self] = "nomem"]
                                                                                      /\ UNCHANGED << kind, 
                                                                                                      own >>
                                                                /\ lck' = lck
                                               /\ UNCHANGED << yld, oth, met >>
                                    /\ fresh' = fresh
                       /\ pc' = [pc EXCEPT ![self] = "T3a"]
            /\ UNCHANGED << lock, turn, c, tried, keep, got, outcome, drained, 
                            again >>

T3a(self) == /\ pc[self] = "T3a"
             /\ IF res[self] # "none"
                   THEN /\ pc' = [pc EXCEPT ![self] = "A0"]
                        /\ UNCHANGED << kind, own >>
                   ELSE /\ \E T \in Pick(Spare(self), Less(NSpare(self) + NHeld(self), Num)):
                             /\ kind' = [z \in Pages |-> IF z \in T THEN "free" ELSE kind[z]]
                             /\ own' = [z \in Pages |-> IF z \in T THEN NoOne ELSE own[z]]
                        /\ pc' = [pc EXCEPT ![self] = "T3"]
             /\ UNCHANGED << lock, turn, c, tried, res, keep, got, outcome, 
                             fresh, yld, oth, lck, met, drained, again >>

A0(self) == /\ pc[self] = "A0"
            /\ IF res[self] = "ok"
                  THEN /\ Assert(c[self] \subseteq Held(self), 
                                 "Failure of assertion at line 291, column 9.")
                       /\ fresh' = [fresh EXCEPT ![self] = {}]
                       /\ /\ kind' = [z \in Pages |-> IF z \in c[self] THEN "run" ELSE kind[z]]
                          /\ own' = [z \in Pages |-> IF z \in c[self] THEN self ELSE own[z]]
                       /\ pc' = [pc EXCEPT ![self] = "S9"]
                  ELSE /\ IF        res[self] = "nomem" \/
                             (keep[self] /\ ~yld[self] /\ res[self] \in {"locked", "other"})
                             THEN /\ \E B \in         Pick(Held(self) \cap fresh[self],
                                              IF Less(Reserve, NFree) < Cardinality(Held(self) \cap fresh[self])
                                              THEN Less(Reserve, NFree)
                                              ELSE Cardinality(Held(self) \cap fresh[self])):
                                       /\ Assert(   NFree + Cardinality(B) >= Reserve \/
                                                 (Held(self) \cap fresh[self]) \ B = {}, 
                                                 "Failure of assertion at line 303, column 13.")
                                       /\ /\ kind' =     [z \in Pages |-> IF z \in B THEN "free"
                                                     ELSE IF z \in Held(self) THEN "spare" ELSE kind[z]]
                                          /\ own' = [z \in Pages |-> IF z \in B THEN NoOne ELSE own[z]]
                             ELSE /\ /\ kind' = [z \in Pages |-> IF z \in (Held(self)) THEN "free" ELSE kind[z]]
                                     /\ own' = [z \in Pages |-> IF z \in (Held(self)) THEN NoOne ELSE own[z]]
                       /\ pc' = [pc EXCEPT ![self] = "A1"]
                       /\ fresh' = fresh
            /\ UNCHANGED << lock, turn, c, tried, res, keep, got, outcome, yld, 
                            oth, lck, met, drained, again >>

A1(self) == /\ pc[self] = "A1"
            /\ fresh' = [fresh EXCEPT ![self] = {}]
            /\ IF res[self] = "nomem"
                  THEN /\ pc' = [pc EXCEPT ![self] = "S9"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "S0"]
            /\ UNCHANGED << kind, own, lock, turn, c, tried, res, keep, got, 
                            outcome, yld, oth, lck, met, drained, again >>

S9(self) == /\ pc[self] = "S9"
            /\ lock' = NoOne
            /\ turn' = Tail(turn)
            /\ c' = [c EXCEPT ![self] = {}]
            /\ tried' = [tried EXCEPT ![self] = {}]
            /\ pc' = [pc EXCEPT ![self] = "D0a"]
            /\ UNCHANGED << kind, own, res, keep, got, outcome, fresh, yld, 
                            oth, lck, met, drained, again >>

D0a(self) == /\ pc[self] = "D0a"
             /\ IF yld[self] /\ res[self] # "ok"
                   THEN /\ /\ kind' = [z \in Pages |-> IF z \in (Spare(self)) THEN "free" ELSE kind[z]]
                           /\ own' = [z \in Pages |-> IF z \in (Spare(self)) THEN NoOne ELSE own[z]]
                        /\ oth' = [oth EXCEPT ![self] = FALSE]
                        /\ lck' = [lck EXCEPT ![self] = FALSE]
                        /\ met' = [met EXCEPT ![self] = FALSE]
                        /\ pc' = [pc EXCEPT ![self] = "P0"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "D1"]
                        /\ UNCHANGED << kind, own, oth, lck, met >>
             /\ UNCHANGED << lock, turn, c, tried, res, keep, got, outcome, 
                             fresh, yld, drained, again >>

D1(self) == /\ pc[self] = "D1"
            /\ IF res[self] = "ok"
                  THEN /\ outcome' = [outcome EXCEPT ![self] = "served"]
                       /\ oth' = [oth EXCEPT ![self] = FALSE]
                       /\ lck' = [lck EXCEPT ![self] = FALSE]
                       /\ met' = [met EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "X0"]
                       /\ UNCHANGED << keep, got, drained >>
                  ELSE /\ IF res[self] = "nomem"
                             THEN /\ keep' = [keep EXCEPT ![self] = TRUE]
                                  /\ got' = [got EXCEPT ![self] = FALSE]
                                  /\ oth' = [oth EXCEPT ![self] = FALSE]
                                  /\ lck' = [lck EXCEPT ![self] = FALSE]
                                  /\ met' = [met EXCEPT ![self] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = "D2"]
                                  /\ UNCHANGED << outcome, drained >>
                             ELSE /\ IF oth[self]
                                        THEN /\ oth' = [oth EXCEPT ![self] = FALSE]
                                             /\ lck' = [lck EXCEPT ![self] = FALSE]
                                             /\ met' = [met EXCEPT ![self] = FALSE]
                                             /\ pc' = [pc EXCEPT ![self] = "P0"]
                                             /\ UNCHANGED << outcome, drained >>
                                        ELSE /\ Assert(~met[self], 
                                                       "Failure of assertion at line 349, column 9.")
                                             /\ IF lck[self]
                                                   THEN /\ oth' = [oth EXCEPT ![self] = FALSE]
                                                        /\ lck' = [lck EXCEPT ![self] = FALSE]
                                                        /\ met' = [met EXCEPT ![self] = FALSE]
                                                        /\ \/ /\ pc' = [pc EXCEPT ![self] = "P0"]
                                                              /\ UNCHANGED outcome
                                                           \/ /\ outcome' = [outcome EXCEPT ![self] = "failed"]
                                                              /\ pc' = [pc EXCEPT ![self] = "X0"]
                                                        /\ UNCHANGED drained
                                                   ELSE /\ IF ~drained[self]
                                                              THEN /\ drained' = [drained EXCEPT ![self] = TRUE]
                                                                   /\ oth' = [oth EXCEPT ![self] = FALSE]
                                                                   /\ lck' = [lck EXCEPT ![self] = FALSE]
                                                                   /\ met' = [met EXCEPT ![self] = FALSE]
                                                                   /\ pc' = [pc EXCEPT ![self] = "D0"]
                                                                   /\ UNCHANGED outcome
                                                              ELSE /\ outcome' = [outcome EXCEPT ![self] = "failed"]
                                                                   /\ oth' = [oth EXCEPT ![self] = FALSE]
                                                                   /\ lck' = [lck EXCEPT ![self] = FALSE]
                                                                   /\ met' = [met EXCEPT ![self] = FALSE]
                                                                   /\ pc' = [pc EXCEPT ![self] = "X0"]
                                                                   /\ UNCHANGED drained
                                  /\ UNCHANGED << keep, got >>
            /\ UNCHANGED << kind, own, lock, turn, c, tried, res, fresh, yld, 
                            again >>

D2(self) == /\ pc[self] = "D2"
            /\ IF NSpare(self) < Num /\ NFree > Reserve + Margin
                  THEN /\ \E p \in Free:
                            /\ kind' = [z \in Pages |-> IF z \in ({p}) THEN "spare" ELSE kind[z]]
                            /\ own' = [z \in Pages |-> IF z \in ({p}) THEN self ELSE own[z]]
                       /\ got' = [got EXCEPT ![self] = TRUE]
                       /\ again' = [again EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "D2"]
                  ELSE /\ IF got[self]
                             THEN /\ pc' = [pc EXCEPT ![self] = "D0"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "D3"]
                       /\ UNCHANGED << kind, own, got, again >>
            /\ UNCHANGED << lock, turn, c, tried, res, keep, outcome, fresh, 
                            yld, oth, lck, met, drained >>

D3(self) == /\ pc[self] = "D3"
            /\ IF Used = {} \/
                  Num + Reserve + Margin >
                      NFree + NSpare(self) + Cardinality(Used)
                  THEN /\ IF ~again[self] /\ NSpare(self) < Num /\ NFree > Reserve + Margin
                             THEN /\ again' = [again EXCEPT ![self] = TRUE]
                                  /\ pc' = [pc EXCEPT ![self] = "D0"]
                                  /\ UNCHANGED outcome
                             ELSE /\ outcome' = [outcome EXCEPT ![self] = "failed"]
                                  /\ pc' = [pc EXCEPT ![self] = "X0"]
                                  /\ again' = again
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D5"]
                       /\ UNCHANGED << outcome, again >>
            /\ UNCHANGED << kind, own, lock, turn, c, tried, res, keep, got, 
                            fresh, yld, oth, lck, met, drained >>

D5(self) == /\ pc[self] = "D5"
            /\ pc' = [pc EXCEPT ![self] = "D0"]
            /\ UNCHANGED << kind, own, lock, turn, c, tried, res, keep, got, 
                            outcome, fresh, yld, oth, lck, met, drained, again >>

P0(self) == /\ pc[self] = "P0"
            /\ pc' = [pc EXCEPT ![self] = "D0"]
            /\ UNCHANGED << kind, own, lock, turn, c, tried, res, keep, got, 
                            outcome, fresh, yld, oth, lck, met, drained, again >>

X0(self) == /\ pc[self] = "X0"
            /\ /\ kind' = [z \in Pages |-> IF z \in (Spare(self)) THEN "free" ELSE kind[z]]
               /\ own' = [z \in Pages |-> IF z \in (Spare(self)) THEN NoOne ELSE own[z]]
            /\ res' = [res EXCEPT ![self] = "none"]
            /\ yld' = [yld EXCEPT ![self] = FALSE]
            /\ keep' = [keep EXCEPT ![self] = FALSE]
            /\ got' = [got EXCEPT ![self] = FALSE]
            /\ drained' = [drained EXCEPT ![self] = FALSE]
            /\ again' = [again EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, turn, c, tried, outcome, fresh, oth, lck, 
                            met >>

req(self) == D0(self) \/ D0b(self) \/ S0(self) \/ T1(self) \/ T1a(self)
                \/ T1b(self) \/ T2(self) \/ T3(self) \/ T3a(self)
                \/ A0(self) \/ A1(self) \/ S9(self) \/ D0a(self)
                \/ D1(self) \/ D2(self) \/ D3(self) \/ D5(self) \/ P0(self)
                \/ X0(self)

Next == others
           \/ (\E self \in Requests: req(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(others)
        /\ \A self \in Requests : WF_vars(req(self))

\* END TRANSLATION

TypeOK ==
    /\ kind \in [Pages -> {"free", "used", "fixed", "spare", "held", "run"}]
    /\ \A p \in Pages :
        (own[p] = NoOne) <=> (kind[p] \in {"free", "used", "fixed"})
    /\ \A p \in Pages : own[p] \in Requests \cup {NoOne}

\* Between taking pages for a run and letting loose pages go for them
\* (T1a, T3a) a request has more for a moment, under the lock.
Cap == \A r \in Requests :
    /\ pc[r] \notin {"T1a", "T3a"} => NSpare(r) + NHeld(r) <= Num
    /\ NSpare(r) + NHeld(r) <= 2 * Num

OneAtATime == /\ \A r \in Requests : Held(r) # {} => lock = r
              /\ lock # NoOne => (turn # << >> /\ Head(turn) = lock)

Whole == \A r \in Requests :
    /\ Run(r) # {} => Run(r) \in Runs
    /\ outcome[r] = "served" => Run(r) \in Runs
    /\ outcome[r] = "failed" => Run(r) = {}

\* From giving way to the next search, nothing is set aside: not what
\* was, and nothing new.
GaveWay == \A r \in Requests :
    yld[r] /\ res[r] # "ok" /\ pc[r] \in {"D1", "D2", "D3", "D5", "P0", "D0", "D0b"}
        => Spare(r) = {}

Finishes == \A r \in Requests : <>(outcome[r] # "none")

AllServed == <>(\A r \in Requests : outcome[r] = "served")

NoLeak == \A r \in Requests :
    pc[r] = "Done" => Spare(r) = {} /\ Held(r) = {}

==========================================================================
