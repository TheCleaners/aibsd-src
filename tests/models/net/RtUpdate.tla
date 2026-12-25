------------------------------ MODULE RtUpdate ------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Several updates of one route (rt_update_prepare, rt_update_finish in
 * sys/net/route.c, NET_MPSAFE) against lookups of it.
 *
 * An updater comes with a reference.  It marks the route RTF_UPDATING,
 * waits for its turn (rt_update_global.ongoing) and until the others
 * have dropped their references, changes the route, and clears mark and
 * turn.  A lookup gives up on a marked route.
 *
 * MarkLate  the mark is set when it is one's turn; else before that.
 * Count     references of updaters that wait for their turn are not
 *           waited for (rt_update_global.waiters).
 *
 * Sleeps are modelled with their wakeups: an updater that waits for
 * references looks again only after a broadcast on rt_cv, from
 * rt_unref of a marked route or from an updater that starts to wait.
 *
 * Checked: nobody has a reference from a lookup while the route changes
 * (Safe); all updaters return (Ends).
 *
 * Not modelled: routes deleted meanwhile, more than one route, psrefs.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Updaters, Readers, MarkLate, Count

(* --algorithm RtUpdate
variables
    marked = FALSE, ongoing = FALSE,
    refs = 0,
    waiters = {},
    woken = FALSE,                  \* rt_cv was broadcast
    reading = {}, changing = {};

define
    Safe == (changing # {} => reading = {}) /\ Cardinality(changing) <= 1
    Ends == <>(\A u \in Updaters : pc[u] = "Done")
end define;

fair process updater \in Updaters
begin
U0: await ~marked;                  \* the lookup
    refs := refs + 1;
U1: if ~MarkLate then
        marked := TRUE;
    end if;
U2: waiters := waiters \cup {self};
    if Count /\ ongoing then
        woken := TRUE;
    end if;
U3: await ~ongoing;
    ongoing := TRUE;
    waiters := waiters \ {self};
U4: if MarkLate then
        marked := TRUE;
    end if;
U5: while refs > 1 + (IF Count THEN Cardinality(waiters) ELSE 0) do
        woken := FALSE;             \* looked and sleeps, in one step
U6:     await woken;
    end while;
U7: changing := changing \cup {self};
U8: changing := changing \ {self};
U9: marked := FALSE;
UA: ongoing := FALSE;
UB: refs := refs - 1;               \* rt_unref
UC: if marked then
        woken := TRUE;
    end if;
end process;

fair process reader \in Readers
variables n = 2;
begin
R1: while n > 0 do
        n := n - 1;
        if ~marked then
            refs := refs + 1;
            reading := reading \cup {self};
R2:         reading := reading \ {self};
            refs := refs - 1;
R3:         if marked then
                woken := TRUE;
            end if;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES marked, ongoing, refs, waiters, woken, reading, changing, pc

(* define statement *)
Safe == (changing # {} => reading = {}) /\ Cardinality(changing) <= 1
Ends == <>(\A u \in Updaters : pc[u] = "Done")

VARIABLE n

vars == << marked, ongoing, refs, waiters, woken, reading, changing, pc, n >>

ProcSet == (Updaters) \cup (Readers)

Init == (* Global variables *)
        /\ marked = FALSE
        /\ ongoing = FALSE
        /\ refs = 0
        /\ waiters = {}
        /\ woken = FALSE
        /\ reading = {}
        /\ changing = {}
        (* Process reader *)
        /\ n = [self \in Readers |-> 2]
        /\ pc = [self \in ProcSet |-> CASE self \in Updaters -> "U0"
                                        [] self \in Readers -> "R1"]

U0(self) == /\ pc[self] = "U0"
            /\ ~marked
            /\ refs' = refs + 1
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << marked, ongoing, waiters, woken, reading, changing, 
                            n >>

U1(self) == /\ pc[self] = "U1"
            /\ IF ~MarkLate
                  THEN /\ marked' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED marked
            /\ pc' = [pc EXCEPT ![self] = "U2"]
            /\ UNCHANGED << ongoing, refs, waiters, woken, reading, changing, 
                            n >>

U2(self) == /\ pc[self] = "U2"
            /\ waiters' = (waiters \cup {self})
            /\ IF Count /\ ongoing
                  THEN /\ woken' = TRUE
                  ELSE /\ TRUE
                       /\ woken' = woken
            /\ pc' = [pc EXCEPT ![self] = "U3"]
            /\ UNCHANGED << marked, ongoing, refs, reading, changing, n >>

U3(self) == /\ pc[self] = "U3"
            /\ ~ongoing
            /\ ongoing' = TRUE
            /\ waiters' = waiters \ {self}
            /\ pc' = [pc EXCEPT ![self] = "U4"]
            /\ UNCHANGED << marked, refs, woken, reading, changing, n >>

U4(self) == /\ pc[self] = "U4"
            /\ IF MarkLate
                  THEN /\ marked' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED marked
            /\ pc' = [pc EXCEPT ![self] = "U5"]
            /\ UNCHANGED << ongoing, refs, waiters, woken, reading, changing, 
                            n >>

U5(self) == /\ pc[self] = "U5"
            /\ IF refs > 1 + (IF Count THEN Cardinality(waiters) ELSE 0)
                  THEN /\ woken' = FALSE
                       /\ pc' = [pc EXCEPT ![self] = "U6"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "U7"]
                       /\ woken' = woken
            /\ UNCHANGED << marked, ongoing, refs, waiters, reading, changing, 
                            n >>

U6(self) == /\ pc[self] = "U6"
            /\ woken
            /\ pc' = [pc EXCEPT ![self] = "U5"]
            /\ UNCHANGED << marked, ongoing, refs, waiters, woken, reading, 
                            changing, n >>

U7(self) == /\ pc[self] = "U7"
            /\ changing' = (changing \cup {self})
            /\ pc' = [pc EXCEPT ![self] = "U8"]
            /\ UNCHANGED << marked, ongoing, refs, waiters, woken, reading, n >>

U8(self) == /\ pc[self] = "U8"
            /\ changing' = changing \ {self}
            /\ pc' = [pc EXCEPT ![self] = "U9"]
            /\ UNCHANGED << marked, ongoing, refs, waiters, woken, reading, n >>

U9(self) == /\ pc[self] = "U9"
            /\ marked' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "UA"]
            /\ UNCHANGED << ongoing, refs, waiters, woken, reading, changing, 
                            n >>

UA(self) == /\ pc[self] = "UA"
            /\ ongoing' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "UB"]
            /\ UNCHANGED << marked, refs, waiters, woken, reading, changing, n >>

UB(self) == /\ pc[self] = "UB"
            /\ refs' = refs - 1
            /\ pc' = [pc EXCEPT ![self] = "UC"]
            /\ UNCHANGED << marked, ongoing, waiters, woken, reading, changing, 
                            n >>

UC(self) == /\ pc[self] = "UC"
            /\ IF marked
                  THEN /\ woken' = TRUE
                  ELSE /\ TRUE
                       /\ woken' = woken
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << marked, ongoing, refs, waiters, reading, changing, 
                            n >>

updater(self) == U0(self) \/ U1(self) \/ U2(self) \/ U3(self) \/ U4(self)
                    \/ U5(self) \/ U6(self) \/ U7(self) \/ U8(self)
                    \/ U9(self) \/ UA(self) \/ UB(self) \/ UC(self)

R1(self) == /\ pc[self] = "R1"
            /\ IF n[self] > 0
                  THEN /\ n' = [n EXCEPT ![self] = n[self] - 1]
                       /\ IF ~marked
                             THEN /\ refs' = refs + 1
                                  /\ reading' = (reading \cup {self})
                                  /\ pc' = [pc EXCEPT ![self] = "R2"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "R1"]
                                  /\ UNCHANGED << refs, reading >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << refs, reading, n >>
            /\ UNCHANGED << marked, ongoing, waiters, woken, changing >>

R2(self) == /\ pc[self] = "R2"
            /\ reading' = reading \ {self}
            /\ refs' = refs - 1
            /\ pc' = [pc EXCEPT ![self] = "R3"]
            /\ UNCHANGED << marked, ongoing, waiters, woken, changing, n >>

R3(self) == /\ pc[self] = "R3"
            /\ IF marked
                  THEN /\ woken' = TRUE
                  ELSE /\ TRUE
                       /\ woken' = woken
            /\ pc' = [pc EXCEPT ![self] = "R1"]
            /\ UNCHANGED << marked, ongoing, refs, waiters, reading, changing, 
                            n >>

reader(self) == R1(self) \/ R2(self) \/ R3(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Updaters: updater(self))
           \/ (\E self \in Readers: reader(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Updaters : WF_vars(updater(self))
        /\ \A self \in Readers : WF_vars(reader(self))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION
=============================================================================
