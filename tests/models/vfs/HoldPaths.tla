---------------------------- MODULE HoldPaths -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A design model, for code not yet written: a disk reached over one
 * or more paths that reset and come back, requests held meanwhile,
 * and the software that brings a path back.  (HoldReplay.tla is what
 * must be kept and written again; this is who can still run.)
 *
 * While no path is usable, writes are held: their pages stay dirty
 * and cannot be cleaned.  A path that comes back is not usable until
 * the restorer has looked at what answers on it: it may be another
 * device.  The restorer is ordinary software with needs of its own:
 * its code must be in memory, and it needs memory to work with.  The
 * page daemon, short of memory, takes clean pages first -- and the
 * restorer's code is clean pages, read from the very disk that is
 * held.
 *
 * Checked:
 * - no request is ever sent to a device other than ours (NoAssert);
 * - once the paths stay up, the held requests are written and every
 *   writer finishes (Resumes).
 *
 * It holds for a restorer that is resident, that has memory set
 * aside which writers cannot take, and that checks the identity of
 * what answers before it lets a path be used.  Kept outside the tree,
 * to fail: a restorer whose code can be paged out (Resident = FALSE;
 * with two paths it gets through as long as one stays usable, and
 * stalls when both were down at once), no memory set aside (Reserve
 * = 0), no identity check (Check = FALSE).
 *
 * Labels.  E1 a path resets, E2 a path comes back, with our device
 * or another behind it, E3 the paths stay up from here.  W1 a page
 * is dirtied, W2 its write is sent or held.  D1 the page daemon
 * takes the restorer's code.  R1 a path wants looking at, R1p the
 * restorer's code is paged in, R2 it takes memory to work with, R3
 * the identity check, R4 the held requests are sent.
 *
 * Not modelled: which writes must be kept and repeated
 * (HoldReplay.tla), more than one disk, the page daemon's own
 * progress for other devices while this one is held, time limits
 * after which holding gives up.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Paths, Writers,
          Pages,        \* page frames
          Resets,       \* path resets
          Writes,       \* writes per writer
          Swap,         \* another device may answer on a path
          Resident,     \* the restorer's code cannot be paged out
          Reserve,      \* frames writers cannot take
          Check         \* the restorer checks identity

(* --fair algorithm HoldPaths
variables
    up = [p \in Paths |-> TRUE],
    ours = [p \in Paths |-> TRUE],      \* what answers on the path
    ok = [p \in Paths |-> TRUE],        \* looked at and let in
    held = 0,                           \* writes held
    free = Pages,
    evicted = FALSE,                    \* the restorer's code
    stay = FALSE,
    bad = FALSE;

define
    Usable == {p \in Paths : up[p] /\ ok[p]}
    Fresh == {p \in Paths : up[p] /\ ~ok[p]}
end define;

process env = "env"
variables r = 0;
begin
E0: while r < Resets do
E1:     if \E p \in Paths : up[p] then
            with p \in {q \in Paths : up[q]} do
                up[p] := FALSE;
                ok[p] := FALSE;
            end with;
        end if;
E2:     if \E p \in Paths : ~up[p] then
            with p \in {q \in Paths : ~up[q]},
                 o \in (IF Swap THEN BOOLEAN ELSE {TRUE}) do
                up[p] := TRUE;
                ours[p] := o;
            end with;
        end if;
        r := r + 1;
    end while;
E3: up := [p \in Paths |-> TRUE];
    ours := [p \in Paths |-> IF ok[p] THEN ours[p] ELSE TRUE];
    stay := TRUE;
end process;

process writer \in Writers
variables w = 0;
begin
W0: while w < Writes do
W1:     await free > Reserve;
        free := free - 1;
W2:     if Usable # {} then
            with p \in Usable do
                if ~ours[p] then
                    bad := TRUE;
                end if;
            end with;
            free := free + 1;
        else
            held := held + 1;
        end if;
        w := w + 1;
    end while;
end process;

process daemon = "daemon"
begin
D0: while TRUE do
D1:     await ~Resident /\ ~evicted /\ free <= Reserve;
        evicted := TRUE;
        free := free + 1;
    end while;
end process;

process restorer = "restorer"
begin
R0: while TRUE do
R1:     await Fresh # {};
        if evicted then
R1p:        await Usable # {} /\ free > 0;
            evicted := FALSE;
            free := free - 1;
        end if;
R2:     await free > 0;
        free := free - 1;
R3:     if Fresh # {} then
            with p \in Fresh do
                if ours[p] \/ ~Check then
                    ok[p] := TRUE;
                else
                    up[p] := FALSE;     \* not ours: refused
                end if;
            end with;
        end if;
        free := free + 1;
R4:     if Usable # {} /\ held > 0 then
            with p \in Usable do
                if ~ours[p] then
                    bad := TRUE;
                end if;
            end with;
            free := free + held;
            held := 0;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES up, ours, ok, held, free, evicted, stay, bad, pc

(* define statement *)
Usable == {p \in Paths : up[p] /\ ok[p]}
Fresh == {p \in Paths : up[p] /\ ~ok[p]}

VARIABLES r, w

vars == << up, ours, ok, held, free, evicted, stay, bad, pc, r, w >>

ProcSet == {"env"} \cup (Writers) \cup {"daemon"} \cup {"restorer"}

Init == (* Global variables *)
        /\ up = [p \in Paths |-> TRUE]
        /\ ours = [p \in Paths |-> TRUE]
        /\ ok = [p \in Paths |-> TRUE]
        /\ held = 0
        /\ free = Pages
        /\ evicted = FALSE
        /\ stay = FALSE
        /\ bad = FALSE
        (* Process env *)
        /\ r = 0
        (* Process writer *)
        /\ w = [self \in Writers |-> 0]
        /\ pc = [self \in ProcSet |-> CASE self = "env" -> "E0"
                                        [] self \in Writers -> "W0"
                                        [] self = "daemon" -> "D0"
                                        [] self = "restorer" -> "R0"]

E0 == /\ pc["env"] = "E0"
      /\ IF r < Resets
            THEN /\ pc' = [pc EXCEPT !["env"] = "E1"]
            ELSE /\ pc' = [pc EXCEPT !["env"] = "E3"]
      /\ UNCHANGED << up, ours, ok, held, free, evicted, stay, bad, r, w >>

E1 == /\ pc["env"] = "E1"
      /\ IF \E p \in Paths : up[p]
            THEN /\ \E p \in {q \in Paths : up[q]}:
                      /\ up' = [up EXCEPT ![p] = FALSE]
                      /\ ok' = [ok EXCEPT ![p] = FALSE]
            ELSE /\ TRUE
                 /\ UNCHANGED << up, ok >>
      /\ pc' = [pc EXCEPT !["env"] = "E2"]
      /\ UNCHANGED << ours, held, free, evicted, stay, bad, r, w >>

E2 == /\ pc["env"] = "E2"
      /\ IF \E p \in Paths : ~up[p]
            THEN /\ \E p \in {q \in Paths : ~up[q]}:
                      \E o \in (IF Swap THEN BOOLEAN ELSE {TRUE}):
                        /\ up' = [up EXCEPT ![p] = TRUE]
                        /\ ours' = [ours EXCEPT ![p] = o]
            ELSE /\ TRUE
                 /\ UNCHANGED << up, ours >>
      /\ r' = r + 1
      /\ pc' = [pc EXCEPT !["env"] = "E0"]
      /\ UNCHANGED << ok, held, free, evicted, stay, bad, w >>

E3 == /\ pc["env"] = "E3"
      /\ up' = [p \in Paths |-> TRUE]
      /\ ours' = [p \in Paths |-> IF ok[p] THEN ours[p] ELSE TRUE]
      /\ stay' = TRUE
      /\ pc' = [pc EXCEPT !["env"] = "Done"]
      /\ UNCHANGED << ok, held, free, evicted, bad, r, w >>

env == E0 \/ E1 \/ E2 \/ E3

W0(self) == /\ pc[self] = "W0"
            /\ IF w[self] < Writes
                  THEN /\ pc' = [pc EXCEPT ![self] = "W1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << up, ours, ok, held, free, evicted, stay, bad, r, w >>

W1(self) == /\ pc[self] = "W1"
            /\ free > Reserve
            /\ free' = free - 1
            /\ pc' = [pc EXCEPT ![self] = "W2"]
            /\ UNCHANGED << up, ours, ok, held, evicted, stay, bad, r, w >>

W2(self) == /\ pc[self] = "W2"
            /\ IF Usable # {}
                  THEN /\ \E p \in Usable:
                            IF ~ours[p]
                               THEN /\ bad' = TRUE
                               ELSE /\ TRUE
                                    /\ bad' = bad
                       /\ free' = free + 1
                       /\ held' = held
                  ELSE /\ held' = held + 1
                       /\ UNCHANGED << free, bad >>
            /\ w' = [w EXCEPT ![self] = w[self] + 1]
            /\ pc' = [pc EXCEPT ![self] = "W0"]
            /\ UNCHANGED << up, ours, ok, evicted, stay, r >>

writer(self) == W0(self) \/ W1(self) \/ W2(self)

D0 == /\ pc["daemon"] = "D0"
      /\ pc' = [pc EXCEPT !["daemon"] = "D1"]
      /\ UNCHANGED << up, ours, ok, held, free, evicted, stay, bad, r, w >>

D1 == /\ pc["daemon"] = "D1"
      /\ ~Resident /\ ~evicted /\ free <= Reserve
      /\ evicted' = TRUE
      /\ free' = free + 1
      /\ pc' = [pc EXCEPT !["daemon"] = "D0"]
      /\ UNCHANGED << up, ours, ok, held, stay, bad, r, w >>

daemon == D0 \/ D1

R0 == /\ pc["restorer"] = "R0"
      /\ pc' = [pc EXCEPT !["restorer"] = "R1"]
      /\ UNCHANGED << up, ours, ok, held, free, evicted, stay, bad, r, w >>

R1 == /\ pc["restorer"] = "R1"
      /\ Fresh # {}
      /\ IF evicted
            THEN /\ pc' = [pc EXCEPT !["restorer"] = "R1p"]
            ELSE /\ pc' = [pc EXCEPT !["restorer"] = "R2"]
      /\ UNCHANGED << up, ours, ok, held, free, evicted, stay, bad, r, w >>

R1p == /\ pc["restorer"] = "R1p"
       /\ Usable # {} /\ free > 0
       /\ evicted' = FALSE
       /\ free' = free - 1
       /\ pc' = [pc EXCEPT !["restorer"] = "R2"]
       /\ UNCHANGED << up, ours, ok, held, stay, bad, r, w >>

R2 == /\ pc["restorer"] = "R2"
      /\ free > 0
      /\ free' = free - 1
      /\ pc' = [pc EXCEPT !["restorer"] = "R3"]
      /\ UNCHANGED << up, ours, ok, held, evicted, stay, bad, r, w >>

R3 == /\ pc["restorer"] = "R3"
      /\ IF Fresh # {}
            THEN /\ \E p \in Fresh:
                      IF ours[p] \/ ~Check
                         THEN /\ ok' = [ok EXCEPT ![p] = TRUE]
                              /\ up' = up
                         ELSE /\ up' = [up EXCEPT ![p] = FALSE]
                              /\ ok' = ok
            ELSE /\ TRUE
                 /\ UNCHANGED << up, ok >>
      /\ free' = free + 1
      /\ pc' = [pc EXCEPT !["restorer"] = "R4"]
      /\ UNCHANGED << ours, held, evicted, stay, bad, r, w >>

R4 == /\ pc["restorer"] = "R4"
      /\ IF Usable # {} /\ held > 0
            THEN /\ \E p \in Usable:
                      IF ~ours[p]
                         THEN /\ bad' = TRUE
                         ELSE /\ TRUE
                              /\ bad' = bad
                 /\ free' = free + held
                 /\ held' = 0
            ELSE /\ TRUE
                 /\ UNCHANGED << held, free, bad >>
      /\ pc' = [pc EXCEPT !["restorer"] = "R0"]
      /\ UNCHANGED << up, ours, ok, evicted, stay, r, w >>

restorer == R0 \/ R1 \/ R1p \/ R2 \/ R3 \/ R4

Next == env \/ daemon \/ restorer
           \/ (\E self \in Writers: writer(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

NoAssert == ~bad

Resumes == /\ <>[](held = 0)
           /\ <>(\A x \in Writers : pc[x] = "Done")

=============================================================================
