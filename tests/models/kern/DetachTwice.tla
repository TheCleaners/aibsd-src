------------------------------ MODULE DetachTwice ------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Several threads that detach one device, such as drvctl(8) and the USB
 * event thread when the device is unplugged: config_detach_release() and
 * config_detach_pinned() with config_detach_enter() and _exit(), against
 * opens that hold a reference (device_lookup_acquire()).
 *
 * Detachers  the threads; each found the device and has a reference to
 *            it, and detaches it by force or not.
 * Openers    threads that take a reference and return it.
 *
 * Early      the reference is given back before waiting for the thread
 *            that is detaching the device.
 * Pin        alldevs_nwrite is raised meanwhile, so that the device is
 *            not freed.
 * Recheck    a thread that has waited looks whether the device is gone.
 *
 * Checked: the device is detached and freed no more than once, by one
 * thread at a time, and not used once freed (Safe); a detach by force
 * ends with the device gone (Gone); every thread ends (Ends), whereupon
 * the device is freed if it was detached (Freed).
 *
 * Not modelled: signals, which end the wait of a thread that has them;
 * the kernel lock, which every detach holds except while it sleeps; and
 * the driver's detach function refusing by force, which panics.
 *
 * Each of Early, Pin and Recheck turned off must fail.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Detachers, Openers, Early, Pin, Recheck

None == 0

(* --algorithm DetachTwice
variables
    refs = Cardinality(Detachers),          \* dv_localcount
    draining = FALSE,
    nwrite = 0,                             \* alldevs_nwrite
    detaching = None,                       \* dv_detaching
    commit = FALSE,                         \* dv_detach_committed
    done = FALSE,                           \* dv_detach_done
    delgen = FALSE,                         \* dv_del_gen # 0
    listed = TRUE,                          \* in alldevs
    freed = FALSE,
    ndetach = 0, running = {},
    bad = FALSE;

define
    Safe == ~bad /\ ndetach <= 1 /\ Cardinality(running) <= 1
    Quiet == \A p \in Detachers \cup Openers : pc[p] = "Done"
    Freed == Quiet => (freed <=> done)
    Ends == <>[]Quiet
end define;

\* The device_t is looked at or written to.
macro use() begin
    if freed then
        bad := TRUE;
    end if;
end macro;

macro collect() begin
    if nwrite = 0 /\ delgen /\ listed then
        listed := FALSE;
        freed := TRUE;
    end if;
end macro;

fair process detacher \in Detachers
variables force \in BOOLEAN, won = FALSE;
begin
P1: if Pin then
        use();
        nwrite := nwrite + 1;
    end if;
P2: if Early then
        use();
        refs := refs - 1;                   \* device_release()
    end if;
E1: use();                                  \* config_detach_enter()
E2: await detaching = None;
    use();
    detaching := self;
E3: if ~Early then
        use();
        refs := refs - 1;
    end if;
E4: use();
    if Recheck /\ done then
        goto X1;
    end if;
T1: running := running \cup {self};         \* .ca_detach
T2: either
        await ~force;                       \* it is busy
        running := running \ {self};
        goto X1;
    or
        commit := TRUE;                     \* vdevgone()
        running := running \ {self};
        ndetach := ndetach + 1;
    end either;
T3: use();
    done := TRUE;
T4: draining := TRUE;                       \* localcount_drain()
T5: await refs = 0;
    won := TRUE;
X1: use();                                  \* config_detach_exit()
    detaching := None;
X2: if Pin then
        nwrite := nwrite - 1;
    end if;
    if won then
        use();
        delgen := TRUE;
    end if;
    collect();
X3: assert force => done;
end process;

fair process opener \in Openers
variables mine = FALSE;
begin
O1: await ~listed \/ commit \/ detaching = None;
    if listed /\ ~commit /\ ~delgen then    \* device_lookup_acquire()
        if freed \/ done \/ draining then
            bad := TRUE;
        end if;
        refs := refs + 1;
        mine := TRUE;
    end if;
O2: if mine then
        use();
        refs := refs - 1;                   \* device_release()
    end if;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "cbb7389c" /\ chksum(tla) = "35651151")
VARIABLES refs, draining, nwrite, detaching, commit, done, delgen, listed, 
          freed, ndetach, running, bad, pc

(* define statement *)
Safe == ~bad /\ ndetach <= 1 /\ Cardinality(running) <= 1
Quiet == \A p \in Detachers \cup Openers : pc[p] = "Done"
Freed == Quiet => (freed <=> done)
Ends == <>[]Quiet

VARIABLES force, won, mine

vars == << refs, draining, nwrite, detaching, commit, done, delgen, listed, 
           freed, ndetach, running, bad, pc, force, won, mine >>

ProcSet == (Detachers) \cup (Openers)

Init == (* Global variables *)
        /\ refs = Cardinality(Detachers)
        /\ draining = FALSE
        /\ nwrite = 0
        /\ detaching = None
        /\ commit = FALSE
        /\ done = FALSE
        /\ delgen = FALSE
        /\ listed = TRUE
        /\ freed = FALSE
        /\ ndetach = 0
        /\ running = {}
        /\ bad = FALSE
        (* Process detacher *)
        /\ force \in [Detachers -> BOOLEAN]
        /\ won = [self \in Detachers |-> FALSE]
        (* Process opener *)
        /\ mine = [self \in Openers |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self \in Detachers -> "P1"
                                        [] self \in Openers -> "O1"]

P1(self) == /\ pc[self] = "P1"
            /\ IF Pin
                  THEN /\ IF freed
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ nwrite' = nwrite + 1
                  ELSE /\ TRUE
                       /\ UNCHANGED << nwrite, bad >>
            /\ pc' = [pc EXCEPT ![self] = "P2"]
            /\ UNCHANGED << refs, draining, detaching, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

P2(self) == /\ pc[self] = "P2"
            /\ IF Early
                  THEN /\ IF freed
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ refs' = refs - 1
                  ELSE /\ TRUE
                       /\ UNCHANGED << refs, bad >>
            /\ pc' = [pc EXCEPT ![self] = "E1"]
            /\ UNCHANGED << draining, nwrite, detaching, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

E1(self) == /\ pc[self] = "E1"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "E2"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, commit, done, 
                            delgen, listed, freed, ndetach, running, force, 
                            won, mine >>

E2(self) == /\ pc[self] = "E2"
            /\ detaching = None
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ detaching' = self
            /\ pc' = [pc EXCEPT ![self] = "E3"]
            /\ UNCHANGED << refs, draining, nwrite, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

E3(self) == /\ pc[self] = "E3"
            /\ IF ~Early
                  THEN /\ IF freed
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ refs' = refs - 1
                  ELSE /\ TRUE
                       /\ UNCHANGED << refs, bad >>
            /\ pc' = [pc EXCEPT ![self] = "E4"]
            /\ UNCHANGED << draining, nwrite, detaching, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

E4(self) == /\ pc[self] = "E4"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF Recheck /\ done
                  THEN /\ pc' = [pc EXCEPT ![self] = "X1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, commit, done, 
                            delgen, listed, freed, ndetach, running, force, 
                            won, mine >>

T1(self) == /\ pc[self] = "T1"
            /\ running' = (running \cup {self})
            /\ pc' = [pc EXCEPT ![self] = "T2"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, commit, done, 
                            delgen, listed, freed, ndetach, bad, force, won, 
                            mine >>

T2(self) == /\ pc[self] = "T2"
            /\ \/ /\ ~force[self]
                  /\ running' = running \ {self}
                  /\ pc' = [pc EXCEPT ![self] = "X1"]
                  /\ UNCHANGED <<commit, ndetach>>
               \/ /\ commit' = TRUE
                  /\ running' = running \ {self}
                  /\ ndetach' = ndetach + 1
                  /\ pc' = [pc EXCEPT ![self] = "T3"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, done, delgen, 
                            listed, freed, bad, force, won, mine >>

T3(self) == /\ pc[self] = "T3"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ done' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "T4"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, commit, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

T4(self) == /\ pc[self] = "T4"
            /\ draining' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "T5"]
            /\ UNCHANGED << refs, nwrite, detaching, commit, done, delgen, 
                            listed, freed, ndetach, running, bad, force, won, 
                            mine >>

T5(self) == /\ pc[self] = "T5"
            /\ refs = 0
            /\ won' = [won EXCEPT ![self] = TRUE]
            /\ pc' = [pc EXCEPT ![self] = "X1"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, commit, done, 
                            delgen, listed, freed, ndetach, running, bad, 
                            force, mine >>

X1(self) == /\ pc[self] = "X1"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ detaching' = None
            /\ pc' = [pc EXCEPT ![self] = "X2"]
            /\ UNCHANGED << refs, draining, nwrite, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

X2(self) == /\ pc[self] = "X2"
            /\ IF Pin
                  THEN /\ nwrite' = nwrite - 1
                  ELSE /\ TRUE
                       /\ UNCHANGED nwrite
            /\ IF won[self]
                  THEN /\ IF freed
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ delgen' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED << delgen, bad >>
            /\ IF nwrite' = 0 /\ delgen' /\ listed
                  THEN /\ listed' = FALSE
                       /\ freed' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED << listed, freed >>
            /\ pc' = [pc EXCEPT ![self] = "X3"]
            /\ UNCHANGED << refs, draining, detaching, commit, done, ndetach, 
                            running, force, won, mine >>

X3(self) == /\ pc[self] = "X3"
            /\ Assert(force[self] => done, 
                      "Failure of assertion at line 122, column 5.")
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << refs, draining, nwrite, detaching, commit, done, 
                            delgen, listed, freed, ndetach, running, bad, 
                            force, won, mine >>

detacher(self) == P1(self) \/ P2(self) \/ E1(self) \/ E2(self) \/ E3(self)
                     \/ E4(self) \/ T1(self) \/ T2(self) \/ T3(self)
                     \/ T4(self) \/ T5(self) \/ X1(self) \/ X2(self)
                     \/ X3(self)

O1(self) == /\ pc[self] = "O1"
            /\ ~listed \/ commit \/ detaching = None
            /\ IF listed /\ ~commit /\ ~delgen
                  THEN /\ IF freed \/ done \/ draining
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ refs' = refs + 1
                       /\ mine' = [mine EXCEPT ![self] = TRUE]
                  ELSE /\ TRUE
                       /\ UNCHANGED << refs, bad, mine >>
            /\ pc' = [pc EXCEPT ![self] = "O2"]
            /\ UNCHANGED << draining, nwrite, detaching, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won >>

O2(self) == /\ pc[self] = "O2"
            /\ IF mine[self]
                  THEN /\ IF freed
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ refs' = refs - 1
                  ELSE /\ TRUE
                       /\ UNCHANGED << refs, bad >>
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << draining, nwrite, detaching, commit, done, delgen, 
                            listed, freed, ndetach, running, force, won, mine >>

opener(self) == O1(self) \/ O2(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Detachers: detacher(self))
           \/ (\E self \in Openers: opener(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Detachers : WF_vars(detacher(self))
        /\ \A self \in Openers : WF_vars(opener(self))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
