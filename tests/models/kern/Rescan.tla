------------------------------- MODULE Rescan -------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * One device whose children are looked for by several threads at a time
 * (config_rescan_enter(), config_rescan_exit(), config_rescan()), while
 * it is attached and detached.
 *
 * Attacher  the thread that attaches the device, and is not done yet.
 * Waiters   threads such as drvctl(8) -r, that wait for their turn; each
 *           found the device and has a reference to it.
 * Loader    a thread that adds a table with a driver for one more child,
 *           as for a module, and rescans the device, which it must not
 *           wait for.
 * Detacher  detaches the device, by force or not.
 *
 * A rescan looks which children are there, sleeps, and attaches those
 * that were not.
 *
 * Excl      one rescan at a time.
 * Block     a detach waits until no rescan is going on.
 * Refuse    a waiter gives up when the device is being detached.
 * Note      a loader that finds the device busy leaves the rescan to the
 *           thread that has it.
 *
 * Checked: no child is attached twice, nor to a device whose detach has
 * begun, and none is left when that is done (Safe); every thread ends,
 * and then the loader's child is there or the device is gone (Ends).
 *
 * Not modelled: signals, which end the wait of a waiter; dv_pending.
 *
 * Each of the four switches turned off must fail.
 *)
EXTENDS Naturals, Sequences, FiniteSets, TLC

CONSTANTS Waiters, Excl, Block, Refuse, Note

None == 0
Attacher == 1
Loader == 2
Detacher == 3
Kids == {"old", "new"}

(* --algorithm Rescan
variables
    refs = Cardinality(Waiters) + 1,        \* dv_localcount
    attaching = Attacher,                   \* dv_attaching
    detaching = None,                       \* dv_detaching
    commit = FALSE,                         \* dv_detach_committed
    rescanning = {},                        \* dv_rescanning
    again = FALSE,                          \* dv_rescan_again
    table = {"old"},                        \* drivers that are there
    kids = {},
    inside = FALSE,                         \* in .ca_detach
    done = FALSE,
    bad = FALSE;

define
    Safe == ~bad /\ (done => kids = {})
    Quiet == \A p \in Waiters \cup {Attacher, Loader, Detacher} :
        pc[p] = "Done"
    Ends == <>[](Quiet /\ (done \/ kids = Kids))
end define;

\* .ca_rescan
procedure scan()
variables want = {};
begin
S1: want := table \ kids;
S2: if inside \/ done \/ want \cap kids # {} then
        bad := TRUE;
    end if;
    kids := kids \cup want;
    return;
end procedure;

\* config_rescan_exit()
procedure leave()
begin
L1: if again then
        again := FALSE;
        call scan();
        goto L1;
    else
        rescanning := rescanning \ {self};
        return;
    end if;
end procedure;

\* config_rescan_left()
procedure left()
begin
F1: if again /\ attaching = None /\ detaching = None /\ rescanning = {}
        /\ ~commit then
        rescanning := {self};
        call leave();
    end if;
F2: return;
end procedure;

fair process attacher \in {Attacher}
begin
A1: call scan();                            \* its attach function
A2: attaching := None;
    call left();
end process;

fair process waiter \in Waiters
begin
W1: await \/ (Refuse /\ (detaching # None \/ commit))
          \/ /\ detaching = None
             /\ attaching = None
             /\ ~Excl \/ rescanning = {};
    if detaching = None /\ ~commit then
        rescanning := rescanning \cup {self};
        call scan();
    else
        goto W3;
    end if;
W2: call leave();
W3: refs := refs - 1;
end process;

fair process loader \in {Loader}
begin
M1: table := table \cup {"new"};
M2: if attaching # None \/ detaching # None \/
        (Excl /\ rescanning # {}) then
        if Note then
            again := TRUE;
        end if;
        goto M4;
    elsif commit then
        goto M4;
    else
        rescanning := rescanning \cup {self};
        call scan();
    end if;
M3: call leave();
M4: refs := refs - 1;
end process;

fair process detacher \in {Detacher}
variables force \in BOOLEAN;
begin
D1: await attaching = None /\ (~Block \/ rescanning = {});
    detaching := self;
D2: inside := TRUE;
D3: either
        await ~force;                       \* it is busy
        inside := FALSE;
D4:     detaching := None;
        call left();
D5:     goto Done;
    or
        kids := {};
        commit := TRUE;
    end either;
D6: await refs = 0;                         \* localcount_drain()
    inside := FALSE;
    done := TRUE;
D7: detaching := None;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "fc554f86" /\ chksum(tla) = "c1b5903b")
VARIABLES refs, attaching, detaching, commit, rescanning, again, table, kids, 
          inside, done, bad, pc, stack

(* define statement *)
Safe == ~bad /\ (done => kids = {})
Quiet == \A p \in Waiters \cup {Attacher, Loader, Detacher} :
    pc[p] = "Done"
Ends == <>[](Quiet /\ (done \/ kids = Kids))

VARIABLES want, force

vars == << refs, attaching, detaching, commit, rescanning, again, table, kids, 
           inside, done, bad, pc, stack, want, force >>

ProcSet == ({Attacher}) \cup (Waiters) \cup ({Loader}) \cup ({Detacher})

Init == (* Global variables *)
        /\ refs = Cardinality(Waiters) + 1
        /\ attaching = Attacher
        /\ detaching = None
        /\ commit = FALSE
        /\ rescanning = {}
        /\ again = FALSE
        /\ table = {"old"}
        /\ kids = {}
        /\ inside = FALSE
        /\ done = FALSE
        /\ bad = FALSE
        (* Procedure scan *)
        /\ want = [ self \in ProcSet |-> {}]
        (* Process detacher *)
        /\ force \in [{Detacher} -> BOOLEAN]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in {Attacher} -> "A1"
                                        [] self \in Waiters -> "W1"
                                        [] self \in {Loader} -> "M1"
                                        [] self \in {Detacher} -> "D1"]

S1(self) == /\ pc[self] = "S1"
            /\ want' = [want EXCEPT ![self] = table \ kids]
            /\ pc' = [pc EXCEPT ![self] = "S2"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, inside, done, bad, stack, 
                            force >>

S2(self) == /\ pc[self] = "S2"
            /\ IF inside \/ done \/ want[self] \cap kids # {}
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ kids' = (kids \cup want[self])
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ want' = [want EXCEPT ![self] = Head(stack[self]).want]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, inside, done, force >>

scan(self) == S1(self) \/ S2(self)

L1(self) == /\ pc[self] = "L1"
            /\ IF again
                  THEN /\ again' = FALSE
                       /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "scan",
                                                                pc        |->  "L1",
                                                                want      |->  want[self] ] >>
                                                            \o stack[self]]
                       /\ want' = [want EXCEPT ![self] = {}]
                       /\ pc' = [pc EXCEPT ![self] = "S1"]
                       /\ UNCHANGED rescanning
                  ELSE /\ rescanning' = rescanning \ {self}
                       /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << again, want >>
            /\ UNCHANGED << refs, attaching, detaching, commit, table, kids, 
                            inside, done, bad, force >>

leave(self) == L1(self)

F1(self) == /\ pc[self] = "F1"
            /\ IF again /\ attaching = None /\ detaching = None /\ rescanning = {}
                   /\ ~commit
                  THEN /\ rescanning' = {self}
                       /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "leave",
                                                                pc        |->  "F2" ] >>
                                                            \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "L1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "F2"]
                       /\ UNCHANGED << rescanning, stack >>
            /\ UNCHANGED << refs, attaching, detaching, commit, again, table, 
                            kids, inside, done, bad, want, force >>

F2(self) == /\ pc[self] = "F2"
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, inside, done, bad, want, force >>

left(self) == F1(self) \/ F2(self)

A1(self) == /\ pc[self] = "A1"
            /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "scan",
                                                     pc        |->  "A2",
                                                     want      |->  want[self] ] >>
                                                 \o stack[self]]
            /\ want' = [want EXCEPT ![self] = {}]
            /\ pc' = [pc EXCEPT ![self] = "S1"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, inside, done, bad, force >>

A2(self) == /\ pc[self] = "A2"
            /\ attaching' = None
            /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "left",
                                                     pc        |->  "Done" ] >>
                                                 \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << refs, detaching, commit, rescanning, again, table, 
                            kids, inside, done, bad, want, force >>

attacher(self) == A1(self) \/ A2(self)

W1(self) == /\ pc[self] = "W1"
            /\ \/ (Refuse /\ (detaching # None \/ commit))
               \/ /\ detaching = None
                  /\ attaching = None
                  /\ ~Excl \/ rescanning = {}
            /\ IF detaching = None /\ ~commit
                  THEN /\ rescanning' = (rescanning \cup {self})
                       /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "scan",
                                                                pc        |->  "W2",
                                                                want      |->  want[self] ] >>
                                                            \o stack[self]]
                       /\ want' = [want EXCEPT ![self] = {}]
                       /\ pc' = [pc EXCEPT ![self] = "S1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "W3"]
                       /\ UNCHANGED << rescanning, stack, want >>
            /\ UNCHANGED << refs, attaching, detaching, commit, again, table, 
                            kids, inside, done, bad, force >>

W2(self) == /\ pc[self] = "W2"
            /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "leave",
                                                     pc        |->  "W3" ] >>
                                                 \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "L1"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, inside, done, bad, want, force >>

W3(self) == /\ pc[self] = "W3"
            /\ refs' = refs - 1
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << attaching, detaching, commit, rescanning, again, 
                            table, kids, inside, done, bad, stack, want, force >>

waiter(self) == W1(self) \/ W2(self) \/ W3(self)

M1(self) == /\ pc[self] = "M1"
            /\ table' = (table \cup {"new"})
            /\ pc' = [pc EXCEPT ![self] = "M2"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, kids, inside, done, bad, stack, want, force >>

M2(self) == /\ pc[self] = "M2"
            /\ IF attaching # None \/ detaching # None \/
                   (Excl /\ rescanning # {})
                  THEN /\ IF Note
                             THEN /\ again' = TRUE
                             ELSE /\ TRUE
                                  /\ again' = again
                       /\ pc' = [pc EXCEPT ![self] = "M4"]
                       /\ UNCHANGED << rescanning, stack, want >>
                  ELSE /\ IF commit
                             THEN /\ pc' = [pc EXCEPT ![self] = "M4"]
                                  /\ UNCHANGED << rescanning, stack, want >>
                             ELSE /\ rescanning' = (rescanning \cup {self})
                                  /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "scan",
                                                                           pc        |->  "M3",
                                                                           want      |->  want[self] ] >>
                                                                       \o stack[self]]
                                  /\ want' = [want EXCEPT ![self] = {}]
                                  /\ pc' = [pc EXCEPT ![self] = "S1"]
                       /\ again' = again
            /\ UNCHANGED << refs, attaching, detaching, commit, table, kids, 
                            inside, done, bad, force >>

M3(self) == /\ pc[self] = "M3"
            /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "leave",
                                                     pc        |->  "M4" ] >>
                                                 \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "L1"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, inside, done, bad, want, force >>

M4(self) == /\ pc[self] = "M4"
            /\ refs' = refs - 1
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << attaching, detaching, commit, rescanning, again, 
                            table, kids, inside, done, bad, stack, want, force >>

loader(self) == M1(self) \/ M2(self) \/ M3(self) \/ M4(self)

D1(self) == /\ pc[self] = "D1"
            /\ attaching = None /\ (~Block \/ rescanning = {})
            /\ detaching' = self
            /\ pc' = [pc EXCEPT ![self] = "D2"]
            /\ UNCHANGED << refs, attaching, commit, rescanning, again, table, 
                            kids, inside, done, bad, stack, want, force >>

D2(self) == /\ pc[self] = "D2"
            /\ inside' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "D3"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, done, bad, stack, want, force >>

D3(self) == /\ pc[self] = "D3"
            /\ \/ /\ ~force[self]
                  /\ inside' = FALSE
                  /\ pc' = [pc EXCEPT ![self] = "D4"]
                  /\ UNCHANGED <<commit, kids>>
               \/ /\ kids' = {}
                  /\ commit' = TRUE
                  /\ pc' = [pc EXCEPT ![self] = "D6"]
                  /\ UNCHANGED inside
            /\ UNCHANGED << refs, attaching, detaching, rescanning, again, 
                            table, done, bad, stack, want, force >>

D4(self) == /\ pc[self] = "D4"
            /\ detaching' = None
            /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "left",
                                                     pc        |->  "D5" ] >>
                                                 \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << refs, attaching, commit, rescanning, again, table, 
                            kids, inside, done, bad, want, force >>

D5(self) == /\ pc[self] = "D5"
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, inside, done, bad, stack, want, 
                            force >>

D6(self) == /\ pc[self] = "D6"
            /\ refs = 0
            /\ inside' = FALSE
            /\ done' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "D7"]
            /\ UNCHANGED << refs, attaching, detaching, commit, rescanning, 
                            again, table, kids, bad, stack, want, force >>

D7(self) == /\ pc[self] = "D7"
            /\ detaching' = None
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << refs, attaching, commit, rescanning, again, table, 
                            kids, inside, done, bad, stack, want, force >>

detacher(self) == D1(self) \/ D2(self) \/ D3(self) \/ D4(self) \/ D5(self)
                     \/ D6(self) \/ D7(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in ProcSet: scan(self) \/ leave(self) \/ left(self))
           \/ (\E self \in {Attacher}: attacher(self))
           \/ (\E self \in Waiters: waiter(self))
           \/ (\E self \in {Loader}: loader(self))
           \/ (\E self \in {Detacher}: detacher(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in {Attacher} : /\ WF_vars(attacher(self))
                                    /\ WF_vars(scan(self))
                                    /\ WF_vars(left(self))
                                    /\ WF_vars(leave(self))
        /\ \A self \in Waiters : WF_vars(waiter(self)) /\ WF_vars(scan(self)) /\ WF_vars(leave(self))
        /\ \A self \in {Loader} : WF_vars(loader(self)) /\ WF_vars(scan(self)) /\ WF_vars(leave(self))
        /\ \A self \in {Detacher} : /\ WF_vars(detacher(self))
                                    /\ WF_vars(left(self))
                                    /\ WF_vars(scan(self))
                                    /\ WF_vars(leave(self))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
