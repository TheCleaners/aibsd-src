------------------------------ MODULE SpecDetach ------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Opening a device node while the device is detached, by force or
 * because nobody had it open: spec_open(), spec_close() and
 * spec_node_revoke() against vdevgone(), config_detach_commit() and
 * device_lookup_acquire().  Once a driver's detach function has called
 * vdevgone() for all of its minor numbers it frees what .d_open uses.
 *
 * Openers   threads that each open the device once, read from it if the
 *           open succeeded, and close it.
 * Nodes     vnodes of the device (one device number, character device)
 *           there are at first.  An opener that comes when the vnode it
 *           looks up is dead gets a new one.
 * Revoke    another thread revokes the device, as revoke(2) does.
 *
 * Unit      the devsw has .d_cfdriver and .d_devtounit: an open takes a
 *           reference to the device, which it does not get once the
 *           detach is certain.
 * IoOpen    spec_open() holds an I/O reference over .d_open.
 * WaitIo    spec_close() waits for the I/O references after .d_close.
 * WaitDead  vdevgone() waits for a vnode that somebody else revokes.
 * LastOpen  an open that fails and has the last reference closes the
 *           device if another thread is still inside the driver.
 *
 * Checked: nobody is in .d_open or .d_read after vdevgone() (Safe), and
 * so no open holds a reference to the device then (NoRefs): the wait for
 * references in config_detach() finds none of an open that came through
 * a vnode.  Nobody is in .d_close either (Closes), as long as nobody
 * calls revoke(2): a node opened after vdevgone() and revoked before the
 * open has failed is closed, which is why a .d_close must bear a unit
 * that is gone.  Every open and the detach return (Ends).
 *
 * The driver is one that does what it must: .d_open and .d_read fail
 * once the detach has begun, and return if they sleep then.
 *
 * Not modelled: opens inside the kernel that go past the vnode
 * (audiobellopen()), block devices, which have one open at a time, more
 * than one minor number, devsw_detach().
 *
 * Each of Unit, IoOpen, WaitIo and LastOpen turned off must fail, and
 * with Revoke also WaitDead.
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Openers, Nodes, Revoke, Unit, IoOpen, WaitIo, WaitDead, LastOpen

Detach == 100
Revoker == 101
Vnodes == 1..(Nodes + Cardinality(Openers))

(* --algorithm SpecDetach
variables
    lock = [v \in Vnodes |-> 0],            \* vnode locks
    state = [v \in Vnodes |-> IF v <= Nodes THEN "live" ELSE "none"],
    hash = 1..Nodes,                        \* specfs_hash
    dev = [v \in Vnodes |-> 1],             \* the vnode's specdev
    snopen = [v \in Vnodes |-> 0],
    gone = [v \in Vnodes |-> FALSE],
    sdopen = [d \in Vnodes |-> 0],          \* one specdev per vnode at most
    opened = [d \in Vnodes |-> FALSE],
    closing = [d \in Vnodes |-> FALSE],
    iocnt = [d \in Vnodes |-> 0],
    dying = FALSE,                          \* the driver's own flag
    detaching = FALSE, commit = FALSE,
    refs = 0,
    inside = {},                            \* threads in .d_open, .d_read
    closers = {},                           \* and in .d_close
    freed = FALSE,                          \* what the driver uses
    unlinked = FALSE,                       \* the unit is not found
    bad = FALSE, badclose = FALSE;

define
    Safe == ~bad /\ (freed => inside = {})
    Closes == ~badclose /\ (freed => closers = {})
    NoRefs == freed => refs = 0
    Ends == <>[](\A p \in Openers \cup {Detach, Revoker} : pc[p] = "Done")
end define;

macro enter() begin
    inside := inside \cup {self};
    if freed then
        bad := TRUE;
    end if;
end macro;

macro leave() begin
    inside := inside \ {self};
end macro;

\* spec_close(), with cvp locked by the caller
procedure close(cvp, nonblock)
begin
C1: snopen[cvp] := snopen[cvp] - 1 ||
    sdopen[dev[cvp]] := sdopen[dev[cvp]] - 1;
    if sdopen[dev[cvp]] # 0 then
        return;
    else
        assert ~closing[dev[cvp]];
        opened[dev[cvp]] := FALSE;
        closing[dev[cvp]] := TRUE;
    end if;
C2: if ~nonblock then
        lock[cvp] := 0;
    end if;
C3: closers := closers \cup {self};         \* .d_close
    if freed then
        badclose := TRUE;
    end if;
C4: closers := closers \ {self};
C5: await ~WaitIo \/ iocnt[dev[cvp]] = 0;     \* spec_io_drain()
C6: closing[dev[cvp]] := FALSE;
C7: if ~nonblock then
        await lock[cvp] = 0;
        lock[cvp] := self;
    end if;
    return;
end procedure;

\* vgone() of a vnode found in the hash
procedure vgone(gvp)
begin
G1: await lock[gvp] = 0;
    if state[gvp] # "live" then
        return;
    else
        lock[gvp] := self;
        state[gvp] := "dying";
    end if;
G2: gone[gvp] := TRUE;                        \* spec_node_revoke()
    if snopen[gvp] # 0 then
        sdopen[dev[gvp]] := sdopen[dev[gvp]] - (snopen[gvp] - 1) ||
        snopen[gvp] := 1;
        call close(gvp, TRUE);
    end if;
G3: await ~closing[dev[gvp]];
    assert snopen[gvp] = 0;
    hash := hash \ {gvp};
G4: state[gvp] := "dead";
    lock[gvp] := 0;
    return;
end procedure;

fair process opener \in Openers
variables vp = 0, ok = FALSE;
begin
O1: with n \in {x \in 1..Nodes : TRUE} do   \* namei()
        if state[n] = "dead" then
            vp := Nodes + self;
            state[Nodes + self] := "live";
            if hash # {} then
                dev[Nodes + self] := dev[CHOOSE x \in hash : TRUE];
            else
                dev[Nodes + self] := Nodes + self;
            end if;
            hash := hash \cup {Nodes + self};
        else
            vp := n;
        end if;
    end with;
O2: await lock[vp] = 0;
    if state[vp] # "live" then
        goto Done;
    else
        lock[vp] := self;
    end if;
O3: await ~closing[dev[vp]];                \* with the vnode locked
    snopen[vp] := snopen[vp] + 1 ||
    sdopen[dev[vp]] := sdopen[dev[vp]] + 1;
O4: lock[vp] := 0;
O5: if state[vp] # "live" then              \* spec_io_enter()
        goto Done;
    elsif IoOpen then
        iocnt[dev[vp]] := iocnt[dev[vp]] + 1;
    end if;
O6: if Unit then                            \* device_lookup_acquire()
        await commit \/ ~detaching;
        if commit then
            ok := FALSE;
            goto O11;
        else
            refs := refs + 1;
        end if;
    elsif unlinked then
        ok := FALSE;
        goto O11;
    end if;
O7: enter();                                \* .d_open
O8: either                                  \* it opens the device ...
        ok := ~dying;
    or                                      \* ... or can't ...
        ok := FALSE;
    or                                      \* ... or sleeps until told
        await dying;
        ok := FALSE;
    end either;
O9: leave();
O10: if Unit then
        refs := refs - 1;
    end if;
O11: if IoOpen then
        iocnt[dev[vp]] := iocnt[dev[vp]] - 1;
    end if;
O12: await lock[vp] = 0;
    lock[vp] := self;
O13: if gone[vp] then
        ok := FALSE;
    elsif ok then
        assert ~closing[dev[vp]];
        opened[dev[vp]] := TRUE;
    elsif sdopen[dev[vp]] = 1 /\ (opened[dev[vp]] \/
        (LastOpen /\ iocnt[dev[vp]] > 0)) then
        assert snopen[vp] = 1;
        call close(vp, TRUE);
    else
        snopen[vp] := snopen[vp] - 1 ||
        sdopen[dev[vp]] := sdopen[dev[vp]] - 1;
    end if;
O14: lock[vp] := 0;
    if ~ok then
        goto Done;
    end if;
R1: if state[vp] # "live" then              \* spec_read()
        goto X1;
    else
        iocnt[dev[vp]] := iocnt[dev[vp]] + 1;
    end if;
R2: enter();
R3: either
        skip;
    or
        await dying;
    end either;
    leave();
R4: iocnt[dev[vp]] := iocnt[dev[vp]] - 1;
X1: await lock[vp] = 0;                     \* close(2)
    if state[vp] # "live" then
        goto Done;
    else
        lock[vp] := self;
    end if;
X2: call close(vp, FALSE);
X3: lock[vp] := 0;
end process;

fair process revoker = Revoker
begin
V1: while Revoke /\ \E u \in hash : state[u] = "live" do
        with x \in {u \in hash : state[u] = "live"} do
            call vgone(x);
        end with;
    end while;
end process;

fair process detach = Detach
begin
D1: detaching := TRUE;                      \* config_detach_enter()
D2: dying := TRUE;
D3: if Unit then                            \* vdevgone()
        commit := TRUE;
    end if;
D4: while \E u \in hash : WaitDead \/ state[u] = "live" do
        with x \in hash do
            if state[x] = "live" then
                call vgone(x);
            else
                await ~WaitDead \/ x \notin hash \/ state[x] = "dead";
            end if;
        end with;
    end while;
D5: freed := TRUE;
D6: await refs = 0;                         \* config_detach()
    unlinked := TRUE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "ca0b7008" /\ chksum(tla) = "fc614525")
CONSTANT defaultInitValue
VARIABLES lock, state, hash, dev, snopen, gone, sdopen, opened, closing, 
          iocnt, dying, detaching, commit, refs, inside, closers, freed, 
          unlinked, bad, badclose, pc, stack

(* define statement *)
Safe == ~bad /\ (freed => inside = {})
Closes == ~badclose /\ (freed => closers = {})
NoRefs == freed => refs = 0
Ends == <>[](\A p \in Openers \cup {Detach, Revoker} : pc[p] = "Done")

VARIABLES cvp, nonblock, gvp, vp, ok

vars == << lock, state, hash, dev, snopen, gone, sdopen, opened, closing, 
           iocnt, dying, detaching, commit, refs, inside, closers, freed, 
           unlinked, bad, badclose, pc, stack, cvp, nonblock, gvp, vp, ok >>

ProcSet == (Openers) \cup {Revoker} \cup {Detach}

Init == (* Global variables *)
        /\ lock = [v \in Vnodes |-> 0]
        /\ state = [v \in Vnodes |-> IF v <= Nodes THEN "live" ELSE "none"]
        /\ hash = 1..Nodes
        /\ dev = [v \in Vnodes |-> 1]
        /\ snopen = [v \in Vnodes |-> 0]
        /\ gone = [v \in Vnodes |-> FALSE]
        /\ sdopen = [d \in Vnodes |-> 0]
        /\ opened = [d \in Vnodes |-> FALSE]
        /\ closing = [d \in Vnodes |-> FALSE]
        /\ iocnt = [d \in Vnodes |-> 0]
        /\ dying = FALSE
        /\ detaching = FALSE
        /\ commit = FALSE
        /\ refs = 0
        /\ inside = {}
        /\ closers = {}
        /\ freed = FALSE
        /\ unlinked = FALSE
        /\ bad = FALSE
        /\ badclose = FALSE
        (* Procedure close *)
        /\ cvp = [ self \in ProcSet |-> defaultInitValue]
        /\ nonblock = [ self \in ProcSet |-> defaultInitValue]
        (* Procedure vgone *)
        /\ gvp = [ self \in ProcSet |-> defaultInitValue]
        (* Process opener *)
        /\ vp = [self \in Openers |-> 0]
        /\ ok = [self \in Openers |-> FALSE]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in Openers -> "O1"
                                        [] self = Revoker -> "V1"
                                        [] self = Detach -> "D1"]

C1(self) == /\ pc[self] = "C1"
            /\ /\ sdopen' = [sdopen EXCEPT ![dev[cvp[self]]] = sdopen[dev[cvp[self]]] - 1]
               /\ snopen' = [snopen EXCEPT ![cvp[self]] = snopen[cvp[self]] - 1]
            /\ IF sdopen'[dev[cvp[self]]] # 0
                  THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ cvp' = [cvp EXCEPT ![self] = Head(stack[self]).cvp]
                       /\ nonblock' = [nonblock EXCEPT ![self] = Head(stack[self]).nonblock]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << opened, closing >>
                  ELSE /\ Assert(~closing[dev[cvp[self]]], 
                                 "Failure of assertion at line 101, column 9.")
                       /\ opened' = [opened EXCEPT ![dev[cvp[self]]] = FALSE]
                       /\ closing' = [closing EXCEPT ![dev[cvp[self]]] = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "C2"]
                       /\ UNCHANGED << stack, cvp, nonblock >>
            /\ UNCHANGED << lock, state, hash, dev, gone, iocnt, dying, 
                            detaching, commit, refs, inside, closers, freed, 
                            unlinked, bad, badclose, gvp, vp, ok >>

C2(self) == /\ pc[self] = "C2"
            /\ IF ~nonblock[self]
                  THEN /\ lock' = [lock EXCEPT ![cvp[self]] = 0]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = "C3"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

C3(self) == /\ pc[self] = "C3"
            /\ closers' = (closers \cup {self})
            /\ IF freed
                  THEN /\ badclose' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED badclose
            /\ pc' = [pc EXCEPT ![self] = "C4"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, inside, freed, unlinked, bad, stack, cvp, 
                            nonblock, gvp, vp, ok >>

C4(self) == /\ pc[self] = "C4"
            /\ closers' = closers \ {self}
            /\ pc' = [pc EXCEPT ![self] = "C5"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, inside, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

C5(self) == /\ pc[self] = "C5"
            /\ ~WaitIo \/ iocnt[dev[cvp[self]]] = 0
            /\ pc' = [pc EXCEPT ![self] = "C6"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, bad, 
                            badclose, stack, cvp, nonblock, gvp, vp, ok >>

C6(self) == /\ pc[self] = "C6"
            /\ closing' = [closing EXCEPT ![dev[cvp[self]]] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "C7"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

C7(self) == /\ pc[self] = "C7"
            /\ IF ~nonblock[self]
                  THEN /\ lock[cvp[self]] = 0
                       /\ lock' = [lock EXCEPT ![cvp[self]] = self]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ cvp' = [cvp EXCEPT ![self] = Head(stack[self]).cvp]
            /\ nonblock' = [nonblock EXCEPT ![self] = Head(stack[self]).nonblock]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            gvp, vp, ok >>

close(self) == C1(self) \/ C2(self) \/ C3(self) \/ C4(self) \/ C5(self)
                  \/ C6(self) \/ C7(self)

G1(self) == /\ pc[self] = "G1"
            /\ lock[gvp[self]] = 0
            /\ IF state[gvp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ gvp' = [gvp EXCEPT ![self] = Head(stack[self]).gvp]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << lock, state >>
                  ELSE /\ lock' = [lock EXCEPT ![gvp[self]] = self]
                       /\ state' = [state EXCEPT ![gvp[self]] = "dying"]
                       /\ pc' = [pc EXCEPT ![self] = "G2"]
                       /\ UNCHANGED << stack, gvp >>
            /\ UNCHANGED << hash, dev, snopen, gone, sdopen, opened, closing, 
                            iocnt, dying, detaching, commit, refs, inside, 
                            closers, freed, unlinked, bad, badclose, cvp, 
                            nonblock, vp, ok >>

G2(self) == /\ pc[self] = "G2"
            /\ gone' = [gone EXCEPT ![gvp[self]] = TRUE]
            /\ IF snopen[gvp[self]] # 0
                  THEN /\ /\ sdopen' = [sdopen EXCEPT ![dev[gvp[self]]] = sdopen[dev[gvp[self]]] - (snopen[gvp[self]] - 1)]
                          /\ snopen' = [snopen EXCEPT ![gvp[self]] = 1]
                       /\ /\ cvp' = [cvp EXCEPT ![self] = gvp[self]]
                          /\ nonblock' = [nonblock EXCEPT ![self] = TRUE]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "close",
                                                                   pc        |->  "G3",
                                                                   cvp       |->  cvp[self],
                                                                   nonblock  |->  nonblock[self] ] >>
                                                               \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "C1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "G3"]
                       /\ UNCHANGED << snopen, sdopen, stack, cvp, nonblock >>
            /\ UNCHANGED << lock, state, hash, dev, opened, closing, iocnt, 
                            dying, detaching, commit, refs, inside, closers, 
                            freed, unlinked, bad, badclose, gvp, vp, ok >>

G3(self) == /\ pc[self] = "G3"
            /\ ~closing[dev[gvp[self]]]
            /\ Assert(snopen[gvp[self]] = 0, 
                      "Failure of assertion at line 139, column 5.")
            /\ hash' = hash \ {gvp[self]}
            /\ pc' = [pc EXCEPT ![self] = "G4"]
            /\ UNCHANGED << lock, state, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

G4(self) == /\ pc[self] = "G4"
            /\ state' = [state EXCEPT ![gvp[self]] = "dead"]
            /\ lock' = [lock EXCEPT ![gvp[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ gvp' = [gvp EXCEPT ![self] = Head(stack[self]).gvp]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << hash, dev, snopen, gone, sdopen, opened, closing, 
                            iocnt, dying, detaching, commit, refs, inside, 
                            closers, freed, unlinked, bad, badclose, cvp, 
                            nonblock, vp, ok >>

vgone(self) == G1(self) \/ G2(self) \/ G3(self) \/ G4(self)

O1(self) == /\ pc[self] = "O1"
            /\ \E n \in {x \in 1..Nodes : TRUE}:
                 IF state[n] = "dead"
                    THEN /\ vp' = [vp EXCEPT ![self] = Nodes + self]
                         /\ state' = [state EXCEPT ![Nodes + self] = "live"]
                         /\ IF hash # {}
                               THEN /\ dev' = [dev EXCEPT ![Nodes + self] = dev[CHOOSE x \in hash : TRUE]]
                               ELSE /\ dev' = [dev EXCEPT ![Nodes + self] = Nodes + self]
                         /\ hash' = (hash \cup {Nodes + self})
                    ELSE /\ vp' = [vp EXCEPT ![self] = n]
                         /\ UNCHANGED << state, hash, dev >>
            /\ pc' = [pc EXCEPT ![self] = "O2"]
            /\ UNCHANGED << lock, snopen, gone, sdopen, opened, closing, iocnt, 
                            dying, detaching, commit, refs, inside, closers, 
                            freed, unlinked, bad, badclose, stack, cvp, 
                            nonblock, gvp, ok >>

O2(self) == /\ pc[self] = "O2"
            /\ lock[vp[self]] = 0
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ lock' = lock
                  ELSE /\ lock' = [lock EXCEPT ![vp[self]] = self]
                       /\ pc' = [pc EXCEPT ![self] = "O3"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

O3(self) == /\ pc[self] = "O3"
            /\ ~closing[dev[vp[self]]]
            /\ /\ sdopen' = [sdopen EXCEPT ![dev[vp[self]]] = sdopen[dev[vp[self]]] + 1]
               /\ snopen' = [snopen EXCEPT ![vp[self]] = snopen[vp[self]] + 1]
            /\ pc' = [pc EXCEPT ![self] = "O4"]
            /\ UNCHANGED << lock, state, hash, dev, gone, opened, closing, 
                            iocnt, dying, detaching, commit, refs, inside, 
                            closers, freed, unlinked, bad, badclose, stack, 
                            cvp, nonblock, gvp, vp, ok >>

O4(self) == /\ pc[self] = "O4"
            /\ lock' = [lock EXCEPT ![vp[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = "O5"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

O5(self) == /\ pc[self] = "O5"
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ iocnt' = iocnt
                  ELSE /\ IF IoOpen
                             THEN /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] + 1]
                             ELSE /\ TRUE
                                  /\ iocnt' = iocnt
                       /\ pc' = [pc EXCEPT ![self] = "O6"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

O6(self) == /\ pc[self] = "O6"
            /\ IF Unit
                  THEN /\ commit \/ ~detaching
                       /\ IF commit
                             THEN /\ ok' = [ok EXCEPT ![self] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = "O11"]
                                  /\ refs' = refs
                             ELSE /\ refs' = refs + 1
                                  /\ pc' = [pc EXCEPT ![self] = "O7"]
                                  /\ ok' = ok
                  ELSE /\ IF unlinked
                             THEN /\ ok' = [ok EXCEPT ![self] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = "O11"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "O7"]
                                  /\ ok' = ok
                       /\ refs' = refs
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp >>

O7(self) == /\ pc[self] = "O7"
            /\ inside' = (inside \cup {self})
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "O8"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, closers, freed, unlinked, badclose, stack, 
                            cvp, nonblock, gvp, vp, ok >>

O8(self) == /\ pc[self] = "O8"
            /\ \/ /\ ok' = [ok EXCEPT ![self] = ~dying]
               \/ /\ ok' = [ok EXCEPT ![self] = FALSE]
               \/ /\ dying
                  /\ ok' = [ok EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "O9"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, bad, 
                            badclose, stack, cvp, nonblock, gvp, vp >>

O9(self) == /\ pc[self] = "O9"
            /\ inside' = inside \ {self}
            /\ pc' = [pc EXCEPT ![self] = "O10"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

O10(self) == /\ pc[self] = "O10"
             /\ IF Unit
                   THEN /\ refs' = refs - 1
                   ELSE /\ TRUE
                        /\ refs' = refs
             /\ pc' = [pc EXCEPT ![self] = "O11"]
             /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                             opened, closing, iocnt, dying, detaching, commit, 
                             inside, closers, freed, unlinked, bad, badclose, 
                             stack, cvp, nonblock, gvp, vp, ok >>

O11(self) == /\ pc[self] = "O11"
             /\ IF IoOpen
                   THEN /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] - 1]
                   ELSE /\ TRUE
                        /\ iocnt' = iocnt
             /\ pc' = [pc EXCEPT ![self] = "O12"]
             /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                             opened, closing, dying, detaching, commit, refs, 
                             inside, closers, freed, unlinked, bad, badclose, 
                             stack, cvp, nonblock, gvp, vp, ok >>

O12(self) == /\ pc[self] = "O12"
             /\ lock[vp[self]] = 0
             /\ lock' = [lock EXCEPT ![vp[self]] = self]
             /\ pc' = [pc EXCEPT ![self] = "O13"]
             /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                             closing, iocnt, dying, detaching, commit, refs, 
                             inside, closers, freed, unlinked, bad, badclose, 
                             stack, cvp, nonblock, gvp, vp, ok >>

O13(self) == /\ pc[self] = "O13"
             /\ IF gone[vp[self]]
                   THEN /\ ok' = [ok EXCEPT ![self] = FALSE]
                        /\ pc' = [pc EXCEPT ![self] = "O14"]
                        /\ UNCHANGED << snopen, sdopen, opened, stack, cvp, 
                                        nonblock >>
                   ELSE /\ IF ok[self]
                              THEN /\ Assert(~closing[dev[vp[self]]], 
                                             "Failure of assertion at line 211, column 9.")
                                   /\ opened' = [opened EXCEPT ![dev[vp[self]]] = TRUE]
                                   /\ pc' = [pc EXCEPT ![self] = "O14"]
                                   /\ UNCHANGED << snopen, sdopen, stack, cvp, 
                                                   nonblock >>
                              ELSE /\ IF   sdopen[dev[vp[self]]] = 1 /\ (opened[dev[vp[self]]] \/
                                         (LastOpen /\ iocnt[dev[vp[self]]] > 0))
                                         THEN /\ Assert(snopen[vp[self]] = 1, 
                                                        "Failure of assertion at line 215, column 9.")
                                              /\ /\ cvp' = [cvp EXCEPT ![self] = vp[self]]
                                                 /\ nonblock' = [nonblock EXCEPT ![self] = TRUE]
                                                 /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "close",
                                                                                          pc        |->  "O14",
                                                                                          cvp       |->  cvp[self],
                                                                                          nonblock  |->  nonblock[self] ] >>
                                                                                      \o stack[self]]
                                              /\ pc' = [pc EXCEPT ![self] = "C1"]
                                              /\ UNCHANGED << snopen, sdopen >>
                                         ELSE /\ /\ sdopen' = [sdopen EXCEPT ![dev[vp[self]]] = sdopen[dev[vp[self]]] - 1]
                                                 /\ snopen' = [snopen EXCEPT ![vp[self]] = snopen[vp[self]] - 1]
                                              /\ pc' = [pc EXCEPT ![self] = "O14"]
                                              /\ UNCHANGED << stack, cvp, 
                                                              nonblock >>
                                   /\ UNCHANGED opened
                        /\ ok' = ok
             /\ UNCHANGED << lock, state, hash, dev, gone, closing, iocnt, 
                             dying, detaching, commit, refs, inside, closers, 
                             freed, unlinked, bad, badclose, gvp, vp >>

O14(self) == /\ pc[self] = "O14"
             /\ lock' = [lock EXCEPT ![vp[self]] = 0]
             /\ IF ~ok[self]
                   THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "R1"]
             /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                             closing, iocnt, dying, detaching, commit, refs, 
                             inside, closers, freed, unlinked, bad, badclose, 
                             stack, cvp, nonblock, gvp, vp, ok >>

R1(self) == /\ pc[self] = "R1"
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "X1"]
                       /\ iocnt' = iocnt
                  ELSE /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "R2"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

R2(self) == /\ pc[self] = "R2"
            /\ inside' = (inside \cup {self})
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "R3"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, closers, freed, unlinked, badclose, stack, 
                            cvp, nonblock, gvp, vp, ok >>

R3(self) == /\ pc[self] = "R3"
            /\ \/ /\ TRUE
               \/ /\ dying
            /\ inside' = inside \ {self}
            /\ pc' = [pc EXCEPT ![self] = "R4"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

R4(self) == /\ pc[self] = "R4"
            /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] - 1]
            /\ pc' = [pc EXCEPT ![self] = "X1"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

X1(self) == /\ pc[self] = "X1"
            /\ lock[vp[self]] = 0
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ lock' = lock
                  ELSE /\ lock' = [lock EXCEPT ![vp[self]] = self]
                       /\ pc' = [pc EXCEPT ![self] = "X2"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

X2(self) == /\ pc[self] = "X2"
            /\ /\ cvp' = [cvp EXCEPT ![self] = vp[self]]
               /\ nonblock' = [nonblock EXCEPT ![self] = FALSE]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "close",
                                                        pc        |->  "X3",
                                                        cvp       |->  cvp[self],
                                                        nonblock  |->  nonblock[self] ] >>
                                                    \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "C1"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, bad, 
                            badclose, gvp, vp, ok >>

X3(self) == /\ pc[self] = "X3"
            /\ lock' = [lock EXCEPT ![vp[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, bad, badclose, 
                            stack, cvp, nonblock, gvp, vp, ok >>

opener(self) == O1(self) \/ O2(self) \/ O3(self) \/ O4(self) \/ O5(self)
                   \/ O6(self) \/ O7(self) \/ O8(self) \/ O9(self)
                   \/ O10(self) \/ O11(self) \/ O12(self) \/ O13(self)
                   \/ O14(self) \/ R1(self) \/ R2(self) \/ R3(self)
                   \/ R4(self) \/ X1(self) \/ X2(self) \/ X3(self)

V1 == /\ pc[Revoker] = "V1"
      /\ IF Revoke /\ \E u \in hash : state[u] = "live"
            THEN /\ \E x \in {u \in hash : state[u] = "live"}:
                      /\ /\ gvp' = [gvp EXCEPT ![Revoker] = x]
                         /\ stack' = [stack EXCEPT ![Revoker] = << [ procedure |->  "vgone",
                                                                     pc        |->  "V1",
                                                                     gvp       |->  gvp[Revoker] ] >>
                                                                 \o stack[Revoker]]
                      /\ pc' = [pc EXCEPT ![Revoker] = "G1"]
            ELSE /\ pc' = [pc EXCEPT ![Revoker] = "Done"]
                 /\ UNCHANGED << stack, gvp >>
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, dying, detaching, commit, refs, inside, 
                      closers, freed, unlinked, bad, badclose, cvp, nonblock, 
                      vp, ok >>

revoker == V1

D1 == /\ pc[Detach] = "D1"
      /\ detaching' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "D2"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, dying, commit, refs, inside, closers, 
                      freed, unlinked, bad, badclose, stack, cvp, nonblock, 
                      gvp, vp, ok >>

D2 == /\ pc[Detach] = "D2"
      /\ dying' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "D3"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, detaching, commit, refs, inside, closers, 
                      freed, unlinked, bad, badclose, stack, cvp, nonblock, 
                      gvp, vp, ok >>

D3 == /\ pc[Detach] = "D3"
      /\ IF Unit
            THEN /\ commit' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED commit
      /\ pc' = [pc EXCEPT ![Detach] = "D4"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, dying, detaching, refs, inside, closers, 
                      freed, unlinked, bad, badclose, stack, cvp, nonblock, 
                      gvp, vp, ok >>

D4 == /\ pc[Detach] = "D4"
      /\ IF \E u \in hash : WaitDead \/ state[u] = "live"
            THEN /\ \E x \in hash:
                      IF state[x] = "live"
                         THEN /\ /\ gvp' = [gvp EXCEPT ![Detach] = x]
                                 /\ stack' = [stack EXCEPT ![Detach] = << [ procedure |->  "vgone",
                                                                            pc        |->  "D4",
                                                                            gvp       |->  gvp[Detach] ] >>
                                                                        \o stack[Detach]]
                              /\ pc' = [pc EXCEPT ![Detach] = "G1"]
                         ELSE /\ ~WaitDead \/ x \notin hash \/ state[x] = "dead"
                              /\ pc' = [pc EXCEPT ![Detach] = "D4"]
                              /\ UNCHANGED << stack, gvp >>
            ELSE /\ pc' = [pc EXCEPT ![Detach] = "D5"]
                 /\ UNCHANGED << stack, gvp >>
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, dying, detaching, commit, refs, inside, 
                      closers, freed, unlinked, bad, badclose, cvp, nonblock, 
                      vp, ok >>

D5 == /\ pc[Detach] = "D5"
      /\ freed' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "D6"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, dying, detaching, commit, refs, inside, 
                      closers, unlinked, bad, badclose, stack, cvp, nonblock, 
                      gvp, vp, ok >>

D6 == /\ pc[Detach] = "D6"
      /\ refs = 0
      /\ unlinked' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "Done"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, dying, detaching, commit, refs, inside, 
                      closers, freed, bad, badclose, stack, cvp, nonblock, gvp, 
                      vp, ok >>

detach == D1 \/ D2 \/ D3 \/ D4 \/ D5 \/ D6

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == revoker \/ detach
           \/ (\E self \in ProcSet: close(self) \/ vgone(self))
           \/ (\E self \in Openers: opener(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Openers : WF_vars(opener(self)) /\ WF_vars(close(self))
        /\ WF_vars(revoker) /\ WF_vars(vgone(Revoker)) /\ WF_vars(close(Revoker))
        /\ WF_vars(detach) /\ WF_vars(vgone(Detach)) /\ WF_vars(close(Detach))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
