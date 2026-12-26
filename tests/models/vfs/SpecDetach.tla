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
 * Size      another thread asks for the size of the device by number, as
 *           bdev_size() does: the driver opens and closes it, and no
 *           vnode knows.
 * Cancel    the driver has .d_cancel, which makes opens and reads return
 *           and fail until .d_close undoes it.
 *
 * Unit      the devsw has .d_cfdriver and .d_devtounit: an open takes a
 *           reference to the device, which it does not get once the
 *           detach is certain.
 * IoOpen    spec_open() holds an I/O reference over .d_open.
 * WaitIo    spec_close() waits for the I/O references after .d_close.
 * WaitDead  vdevgone() waits for a vnode that somebody else revokes.
 * LastOpen  an open that fails and has the last reference closes the
 *           device if another thread is still inside the driver.
 * Entry     spec_close() calls .d_close only if .d_open has succeeded or
 *           a thread is in it (sd_opened, sd_inopen), and a thread does
 *           not enter .d_open any more once its vnode is revoked.
 * Again     spec_close() calls .d_close once more if a .d_open that it
 *           did not find finished has succeeded.
 * Follow    .d_close follows .d_cancel even if by then there is nothing
 *           to close any more.
 * WaitSize  vdevgone() waits for bdev_size().
 *
 * Checked: nobody is in .d_open or .d_read after vdevgone() (Safe), and
 * so no open holds a reference to the device then (NoRefs): the wait for
 * references in config_detach() finds none.  Nobody is in .d_close
 * either, nor is it called for a unit that is gone (Closes).  A device
 * that a .d_open has opened is closed when nobody has it open any more,
 * and before the driver takes it down (Closed).  What .d_cancel did is
 * undone when the close is over (Undone).  Every open and the detach
 * return (Ends).
 *
 * The driver is one that does what it must: .d_open and .d_read fail
 * once the detach has begun, and return if they sleep then.  .d_close
 * may be called more than once, and while .d_open is going on.
 *
 * Not modelled: opens inside the kernel that go past the vnode
 * (audiobellopen()), block devices, which have one open at a time, more
 * than one minor number, devsw_detach().  A .d_open that begins to sleep
 * after the .d_close of a revoke(2) without a detach: nobody wakes it.
 *
 * Each of Unit, IoOpen, WaitIo and LastOpen turned off must fail, with
 * Revoke also WaitDead and Entry, with Revoke but not Cancel Again, with
 * both Follow, and with Size WaitSize.
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Openers, Nodes, Revoke, Size, Cancel, Unit, IoOpen, WaitIo,
    WaitDead, LastOpen, Entry, Again, Follow, WaitSize

Detach == 100
Revoker == 101
Sizer == 102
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
    inopen = [d \in Vnodes |-> 0],
    sizing = FALSE,                         \* bdev_size() is going on
    dying = FALSE,                          \* the driver's own flag
    detaching = FALSE, commit = FALSE,
    refs = 0,
    inside = {},                            \* threads in .d_open, .d_read
    closers = {},                           \* and in .d_close
    freed = FALSE,                          \* what the driver uses
    unlinked = FALSE,                       \* the unit is not found
    drvopen = FALSE, cancelled = FALSE,     \* the driver's own state
    bad = FALSE, badclose = FALSE;

define
    Safe == ~bad /\ (freed => inside = {})
    Closes == ~badclose /\ (freed => closers = {})
    NoRefs == freed => refs = 0
    Closed == drvopen =>
        /\ ~freed
        /\ \E p \in DOMAIN pc \ {Sizer} : pc[p] # "Done"
    Undone == cancelled => \E d \in Vnodes : closing[d]
    Ends == <>[](\A p \in DOMAIN pc : pc[p] = "Done")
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
        closing[dev[cvp]] := TRUE;
    end if;
C2: if ~nonblock then
        lock[cvp] := 0;
    end if;
C3: if Entry /\ ~opened[dev[cvp]] /\ inopen[dev[cvp]] = 0 then
        goto C8;                            \* nothing to close
    elsif Cancel then
        cancelled := TRUE;                  \* .d_cancel
    end if;
C4: await ~Cancel \/ ~WaitIo \/ iocnt[dev[cvp]] = 0;
    if ~Follow /\ ~opened[dev[cvp]] /\ inopen[dev[cvp]] = 0 then
        goto C8;
    end if;
C5: opened[dev[cvp]] := FALSE;
C6: closers := closers \cup {self};         \* .d_close
    drvopen := FALSE;
    cancelled := FALSE;
    if freed then
        badclose := TRUE;
    end if;
C7: closers := closers \ {self};
C7a: await ~WaitIo \/ iocnt[dev[cvp]] = 0;    \* spec_io_drain()
    if Again /\ opened[dev[cvp]] then
        goto C5;
    end if;
C8: await ~WaitIo \/ iocnt[dev[cvp]] = 0;
    opened[dev[cvp]] := FALSE;
    closing[dev[cvp]] := FALSE;
C9: if ~nonblock then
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
O7: if Entry /\ gone[vp] then               \* spec_open_enter()
        ok := FALSE;
        goto O10;
    else
        assert ~Entry \/ ~closing[dev[vp]];
        inopen[dev[vp]] := inopen[dev[vp]] + 1;
        enter();                            \* .d_open
    end if;
O8: either                                  \* it opens the device ...
        ok := ~dying /\ ~cancelled;
        drvopen := drvopen \/ (~dying /\ ~cancelled);
    or                                      \* ... or can't ...
        ok := FALSE;
    or                                      \* ... or sleeps until told
        await dying \/ cancelled;
        ok := FALSE;
    end either;
O9: leave();                                \* spec_open_leave()
    inopen[dev[vp]] := inopen[dev[vp]] - 1;
    if ok then
        opened[dev[vp]] := TRUE;
    end if;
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
        assert ~closing[dev[vp]] /\ opened[dev[vp]];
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
        await dying \/ cancelled;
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

fair process revoker \in IF Revoke THEN {Revoker} ELSE {}
begin
V1: while \E u \in hash : state[u] = "live" do
        with x \in {u \in hash : state[u] = "live"} do
            call vgone(x);
        end with;
    end while;
end process;

fair process sizer \in IF Size THEN {Sizer} ELSE {}     \* bdev_size()
begin
S1: sizing := TRUE;
S2: if Unit then
        await commit \/ ~detaching;
        if commit then
            goto S5;
        else
            refs := refs + 1;
        end if;
    elsif unlinked then
        goto S5;
    end if;
S3: enter();                                \* .d_psize
S4: leave();
    if Unit then
        refs := refs - 1;
    end if;
S5: sizing := FALSE;
end process;

fair process detach = Detach
begin
D1: detaching := TRUE;                      \* config_detach_enter()
D2: dying := TRUE;
D3: if Unit then                            \* vdevgone()
        commit := TRUE;
    end if;
D3a: await ~WaitSize \/ ~sizing;            \* bdev_detached()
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
\* BEGIN TRANSLATION (chksum(pcal) = "87bbac7c" /\ chksum(tla) = "2879f0be")
CONSTANT defaultInitValue
VARIABLES lock, state, hash, dev, snopen, gone, sdopen, opened, closing, 
          iocnt, inopen, sizing, dying, detaching, commit, refs, inside, 
          closers, freed, unlinked, drvopen, cancelled, bad, badclose, pc, 
          stack

(* define statement *)
Safe == ~bad /\ (freed => inside = {})
Closes == ~badclose /\ (freed => closers = {})
NoRefs == freed => refs = 0
Closed == drvopen =>
    /\ ~freed
    /\ \E p \in DOMAIN pc \ {Sizer} : pc[p] # "Done"
Undone == cancelled => \E d \in Vnodes : closing[d]
Ends == <>[](\A p \in DOMAIN pc : pc[p] = "Done")

VARIABLES cvp, nonblock, gvp, vp, ok

vars == << lock, state, hash, dev, snopen, gone, sdopen, opened, closing, 
           iocnt, inopen, sizing, dying, detaching, commit, refs, inside, 
           closers, freed, unlinked, drvopen, cancelled, bad, badclose, pc, 
           stack, cvp, nonblock, gvp, vp, ok >>

ProcSet == (Openers) \cup (IF Revoke THEN {Revoker} ELSE {}) \cup (IF Size THEN {Sizer} ELSE {}) \cup {Detach}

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
        /\ inopen = [d \in Vnodes |-> 0]
        /\ sizing = FALSE
        /\ dying = FALSE
        /\ detaching = FALSE
        /\ commit = FALSE
        /\ refs = 0
        /\ inside = {}
        /\ closers = {}
        /\ freed = FALSE
        /\ unlinked = FALSE
        /\ drvopen = FALSE
        /\ cancelled = FALSE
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
                                        [] self \in IF Revoke THEN {Revoker} ELSE {} -> "V1"
                                        [] self \in IF Size THEN {Sizer} ELSE {} -> "S1"
                                        [] self = Detach -> "D1"]

C1(self) == /\ pc[self] = "C1"
            /\ /\ sdopen' = [sdopen EXCEPT ![dev[cvp[self]]] = sdopen[dev[cvp[self]]] - 1]
               /\ snopen' = [snopen EXCEPT ![cvp[self]] = snopen[cvp[self]] - 1]
            /\ IF sdopen'[dev[cvp[self]]] # 0
                  THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ cvp' = [cvp EXCEPT ![self] = Head(stack[self]).cvp]
                       /\ nonblock' = [nonblock EXCEPT ![self] = Head(stack[self]).nonblock]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED closing
                  ELSE /\ Assert(~closing[dev[cvp[self]]], 
                                 "Failure of assertion at line 130, column 9.")
                       /\ closing' = [closing EXCEPT ![dev[cvp[self]]] = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "C2"]
                       /\ UNCHANGED << stack, cvp, nonblock >>
            /\ UNCHANGED << lock, state, hash, dev, gone, opened, iocnt, 
                            inopen, sizing, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, gvp, vp, ok >>

C2(self) == /\ pc[self] = "C2"
            /\ IF ~nonblock[self]
                  THEN /\ lock' = [lock EXCEPT ![cvp[self]] = 0]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = "C3"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

C3(self) == /\ pc[self] = "C3"
            /\ IF Entry /\ ~opened[dev[cvp[self]]] /\ inopen[dev[cvp[self]]] = 0
                  THEN /\ pc' = [pc EXCEPT ![self] = "C8"]
                       /\ UNCHANGED cancelled
                  ELSE /\ IF Cancel
                             THEN /\ cancelled' = TRUE
                             ELSE /\ TRUE
                                  /\ UNCHANGED cancelled
                       /\ pc' = [pc EXCEPT ![self] = "C4"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, closers, freed, 
                            unlinked, drvopen, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

C4(self) == /\ pc[self] = "C4"
            /\ ~Cancel \/ ~WaitIo \/ iocnt[dev[cvp[self]]] = 0
            /\ IF ~Follow /\ ~opened[dev[cvp[self]]] /\ inopen[dev[cvp[self]]] = 0
                  THEN /\ pc' = [pc EXCEPT ![self] = "C8"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "C5"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, closers, freed, 
                            unlinked, drvopen, cancelled, bad, badclose, stack, 
                            cvp, nonblock, gvp, vp, ok >>

C5(self) == /\ pc[self] = "C5"
            /\ opened' = [opened EXCEPT ![dev[cvp[self]]] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "C6"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

C6(self) == /\ pc[self] = "C6"
            /\ closers' = (closers \cup {self})
            /\ drvopen' = FALSE
            /\ cancelled' = FALSE
            /\ IF freed
                  THEN /\ badclose' = TRUE
                  ELSE /\ TRUE
                       /\ UNCHANGED badclose
            /\ pc' = [pc EXCEPT ![self] = "C7"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, freed, unlinked, 
                            bad, stack, cvp, nonblock, gvp, vp, ok >>

C7(self) == /\ pc[self] = "C7"
            /\ closers' = closers \ {self}
            /\ pc' = [pc EXCEPT ![self] = "C7a"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

C7a(self) == /\ pc[self] = "C7a"
             /\ ~WaitIo \/ iocnt[dev[cvp[self]]] = 0
             /\ IF Again /\ opened[dev[cvp[self]]]
                   THEN /\ pc' = [pc EXCEPT ![self] = "C5"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "C8"]
             /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                             opened, closing, iocnt, inopen, sizing, dying, 
                             detaching, commit, refs, inside, closers, freed, 
                             unlinked, drvopen, cancelled, bad, badclose, 
                             stack, cvp, nonblock, gvp, vp, ok >>

C8(self) == /\ pc[self] = "C8"
            /\ ~WaitIo \/ iocnt[dev[cvp[self]]] = 0
            /\ opened' = [opened EXCEPT ![dev[cvp[self]]] = FALSE]
            /\ closing' = [closing EXCEPT ![dev[cvp[self]]] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "C9"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            iocnt, inopen, sizing, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, stack, cvp, nonblock, 
                            gvp, vp, ok >>

C9(self) == /\ pc[self] = "C9"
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
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, gvp, vp, ok >>

close(self) == C1(self) \/ C2(self) \/ C3(self) \/ C4(self) \/ C5(self)
                  \/ C6(self) \/ C7(self) \/ C7a(self) \/ C8(self)
                  \/ C9(self)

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
                            iocnt, inopen, sizing, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, cvp, nonblock, vp, ok >>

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
                            inopen, sizing, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, gvp, vp, ok >>

G3(self) == /\ pc[self] = "G3"
            /\ ~closing[dev[gvp[self]]]
            /\ Assert(snopen[gvp[self]] = 0, 
                      "Failure of assertion at line 184, column 5.")
            /\ hash' = hash \ {gvp[self]}
            /\ pc' = [pc EXCEPT ![self] = "G4"]
            /\ UNCHANGED << lock, state, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

G4(self) == /\ pc[self] = "G4"
            /\ state' = [state EXCEPT ![gvp[self]] = "dead"]
            /\ lock' = [lock EXCEPT ![gvp[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ gvp' = [gvp EXCEPT ![self] = Head(stack[self]).gvp]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << hash, dev, snopen, gone, sdopen, opened, closing, 
                            iocnt, inopen, sizing, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, cvp, nonblock, vp, ok >>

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
                            inopen, sizing, dying, detaching, commit, refs, 
                            inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, stack, cvp, nonblock, 
                            gvp, ok >>

O2(self) == /\ pc[self] = "O2"
            /\ lock[vp[self]] = 0
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ lock' = lock
                  ELSE /\ lock' = [lock EXCEPT ![vp[self]] = self]
                       /\ pc' = [pc EXCEPT ![self] = "O3"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

O3(self) == /\ pc[self] = "O3"
            /\ ~closing[dev[vp[self]]]
            /\ /\ sdopen' = [sdopen EXCEPT ![dev[vp[self]]] = sdopen[dev[vp[self]]] + 1]
               /\ snopen' = [snopen EXCEPT ![vp[self]] = snopen[vp[self]] + 1]
            /\ pc' = [pc EXCEPT ![self] = "O4"]
            /\ UNCHANGED << lock, state, hash, dev, gone, opened, closing, 
                            iocnt, inopen, sizing, dying, detaching, commit, 
                            refs, inside, closers, freed, unlinked, drvopen, 
                            cancelled, bad, badclose, stack, cvp, nonblock, 
                            gvp, vp, ok >>

O4(self) == /\ pc[self] = "O4"
            /\ lock' = [lock EXCEPT ![vp[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = "O5"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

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
                            opened, closing, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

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
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, inside, closers, freed, 
                            unlinked, drvopen, cancelled, bad, badclose, stack, 
                            cvp, nonblock, gvp, vp >>

O7(self) == /\ pc[self] = "O7"
            /\ IF Entry /\ gone[vp[self]]
                  THEN /\ ok' = [ok EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "O10"]
                       /\ UNCHANGED << inopen, inside, bad >>
                  ELSE /\ Assert(~Entry \/ ~closing[dev[vp[self]]], 
                                 "Failure of assertion at line 239, column 9.")
                       /\ inopen' = [inopen EXCEPT ![dev[vp[self]]] = inopen[dev[vp[self]]] + 1]
                       /\ inside' = (inside \cup {self})
                       /\ IF freed
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ pc' = [pc EXCEPT ![self] = "O8"]
                       /\ ok' = ok
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, sizing, dying, detaching, 
                            commit, refs, closers, freed, unlinked, drvopen, 
                            cancelled, badclose, stack, cvp, nonblock, gvp, vp >>

O8(self) == /\ pc[self] = "O8"
            /\ \/ /\ ok' = [ok EXCEPT ![self] = ~dying /\ ~cancelled]
                  /\ drvopen' = (drvopen \/ (~dying /\ ~cancelled))
               \/ /\ ok' = [ok EXCEPT ![self] = FALSE]
                  /\ UNCHANGED drvopen
               \/ /\ dying \/ cancelled
                  /\ ok' = [ok EXCEPT ![self] = FALSE]
                  /\ UNCHANGED drvopen
            /\ pc' = [pc EXCEPT ![self] = "O9"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, closers, freed, 
                            unlinked, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp >>

O9(self) == /\ pc[self] = "O9"
            /\ inside' = inside \ {self}
            /\ inopen' = [inopen EXCEPT ![dev[vp[self]]] = inopen[dev[vp[self]]] - 1]
            /\ IF ok[self]
                  THEN /\ opened' = [opened EXCEPT ![dev[vp[self]]] = TRUE]
                  ELSE /\ TRUE
                       /\ UNCHANGED opened
            /\ pc' = [pc EXCEPT ![self] = "O10"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            closing, iocnt, sizing, dying, detaching, commit, 
                            refs, closers, freed, unlinked, drvopen, cancelled, 
                            bad, badclose, stack, cvp, nonblock, gvp, vp, ok >>

O10(self) == /\ pc[self] = "O10"
             /\ IF Unit
                   THEN /\ refs' = refs - 1
                   ELSE /\ TRUE
                        /\ refs' = refs
             /\ pc' = [pc EXCEPT ![self] = "O11"]
             /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                             opened, closing, iocnt, inopen, sizing, dying, 
                             detaching, commit, inside, closers, freed, 
                             unlinked, drvopen, cancelled, bad, badclose, 
                             stack, cvp, nonblock, gvp, vp, ok >>

O11(self) == /\ pc[self] = "O11"
             /\ IF IoOpen
                   THEN /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] - 1]
                   ELSE /\ TRUE
                        /\ iocnt' = iocnt
             /\ pc' = [pc EXCEPT ![self] = "O12"]
             /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                             opened, closing, inopen, sizing, dying, detaching, 
                             commit, refs, inside, closers, freed, unlinked, 
                             drvopen, cancelled, bad, badclose, stack, cvp, 
                             nonblock, gvp, vp, ok >>

O12(self) == /\ pc[self] = "O12"
             /\ lock[vp[self]] = 0
             /\ lock' = [lock EXCEPT ![vp[self]] = self]
             /\ pc' = [pc EXCEPT ![self] = "O13"]
             /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                             closing, iocnt, inopen, sizing, dying, detaching, 
                             commit, refs, inside, closers, freed, unlinked, 
                             drvopen, cancelled, bad, badclose, stack, cvp, 
                             nonblock, gvp, vp, ok >>

O13(self) == /\ pc[self] = "O13"
             /\ IF gone[vp[self]]
                   THEN /\ ok' = [ok EXCEPT ![self] = FALSE]
                        /\ pc' = [pc EXCEPT ![self] = "O14"]
                        /\ UNCHANGED << snopen, sdopen, stack, cvp, nonblock >>
                   ELSE /\ IF ok[self]
                              THEN /\ Assert(~closing[dev[vp[self]]] /\ opened[dev[vp[self]]], 
                                             "Failure of assertion at line 268, column 9.")
                                   /\ pc' = [pc EXCEPT ![self] = "O14"]
                                   /\ UNCHANGED << snopen, sdopen, stack, cvp, 
                                                   nonblock >>
                              ELSE /\ IF   sdopen[dev[vp[self]]] = 1 /\ (opened[dev[vp[self]]] \/
                                         (LastOpen /\ iocnt[dev[vp[self]]] > 0))
                                         THEN /\ Assert(snopen[vp[self]] = 1, 
                                                        "Failure of assertion at line 271, column 9.")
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
                        /\ ok' = ok
             /\ UNCHANGED << lock, state, hash, dev, gone, opened, closing, 
                             iocnt, inopen, sizing, dying, detaching, commit, 
                             refs, inside, closers, freed, unlinked, drvopen, 
                             cancelled, bad, badclose, gvp, vp >>

O14(self) == /\ pc[self] = "O14"
             /\ lock' = [lock EXCEPT ![vp[self]] = 0]
             /\ IF ~ok[self]
                   THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "R1"]
             /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                             closing, iocnt, inopen, sizing, dying, detaching, 
                             commit, refs, inside, closers, freed, unlinked, 
                             drvopen, cancelled, bad, badclose, stack, cvp, 
                             nonblock, gvp, vp, ok >>

R1(self) == /\ pc[self] = "R1"
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "X1"]
                       /\ iocnt' = iocnt
                  ELSE /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "R2"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

R2(self) == /\ pc[self] = "R2"
            /\ inside' = (inside \cup {self})
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "R3"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, closers, freed, unlinked, 
                            drvopen, cancelled, badclose, stack, cvp, nonblock, 
                            gvp, vp, ok >>

R3(self) == /\ pc[self] = "R3"
            /\ \/ /\ TRUE
               \/ /\ dying \/ cancelled
            /\ inside' = inside \ {self}
            /\ pc' = [pc EXCEPT ![self] = "R4"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

R4(self) == /\ pc[self] = "R4"
            /\ iocnt' = [iocnt EXCEPT ![dev[vp[self]]] = iocnt[dev[vp[self]]] - 1]
            /\ pc' = [pc EXCEPT ![self] = "X1"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

X1(self) == /\ pc[self] = "X1"
            /\ lock[vp[self]] = 0
            /\ IF state[vp[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ lock' = lock
                  ELSE /\ lock' = [lock EXCEPT ![vp[self]] = self]
                       /\ pc' = [pc EXCEPT ![self] = "X2"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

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
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, closers, freed, 
                            unlinked, drvopen, cancelled, bad, badclose, gvp, 
                            vp, ok >>

X3(self) == /\ pc[self] = "X3"
            /\ lock' = [lock EXCEPT ![vp[self]] = 0]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << state, hash, dev, snopen, gone, sdopen, opened, 
                            closing, iocnt, inopen, sizing, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

opener(self) == O1(self) \/ O2(self) \/ O3(self) \/ O4(self) \/ O5(self)
                   \/ O6(self) \/ O7(self) \/ O8(self) \/ O9(self)
                   \/ O10(self) \/ O11(self) \/ O12(self) \/ O13(self)
                   \/ O14(self) \/ R1(self) \/ R2(self) \/ R3(self)
                   \/ R4(self) \/ X1(self) \/ X2(self) \/ X3(self)

V1(self) == /\ pc[self] = "V1"
            /\ IF \E u \in hash : state[u] = "live"
                  THEN /\ \E x \in {u \in hash : state[u] = "live"}:
                            /\ /\ gvp' = [gvp EXCEPT ![self] = x]
                               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "vgone",
                                                                        pc        |->  "V1",
                                                                        gvp       |->  gvp[self] ] >>
                                                                    \o stack[self]]
                            /\ pc' = [pc EXCEPT ![self] = "G1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << stack, gvp >>
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, inside, closers, freed, 
                            unlinked, drvopen, cancelled, bad, badclose, cvp, 
                            nonblock, vp, ok >>

revoker(self) == V1(self)

S1(self) == /\ pc[self] = "S1"
            /\ sizing' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "S2"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

S2(self) == /\ pc[self] = "S2"
            /\ IF Unit
                  THEN /\ commit \/ ~detaching
                       /\ IF commit
                             THEN /\ pc' = [pc EXCEPT ![self] = "S5"]
                                  /\ refs' = refs
                             ELSE /\ refs' = refs + 1
                                  /\ pc' = [pc EXCEPT ![self] = "S3"]
                  ELSE /\ IF unlinked
                             THEN /\ pc' = [pc EXCEPT ![self] = "S5"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "S3"]
                       /\ refs' = refs
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, inside, closers, freed, 
                            unlinked, drvopen, cancelled, bad, badclose, stack, 
                            cvp, nonblock, gvp, vp, ok >>

S3(self) == /\ pc[self] = "S3"
            /\ inside' = (inside \cup {self})
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "S4"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, refs, closers, freed, unlinked, 
                            drvopen, cancelled, badclose, stack, cvp, nonblock, 
                            gvp, vp, ok >>

S4(self) == /\ pc[self] = "S4"
            /\ inside' = inside \ {self}
            /\ IF Unit
                  THEN /\ refs' = refs - 1
                  ELSE /\ TRUE
                       /\ refs' = refs
            /\ pc' = [pc EXCEPT ![self] = "S5"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, sizing, dying, 
                            detaching, commit, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

S5(self) == /\ pc[self] = "S5"
            /\ sizing' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, 
                            opened, closing, iocnt, inopen, dying, detaching, 
                            commit, refs, inside, closers, freed, unlinked, 
                            drvopen, cancelled, bad, badclose, stack, cvp, 
                            nonblock, gvp, vp, ok >>

sizer(self) == S1(self) \/ S2(self) \/ S3(self) \/ S4(self) \/ S5(self)

D1 == /\ pc[Detach] = "D1"
      /\ detaching' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "D2"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, inopen, sizing, dying, commit, refs, 
                      inside, closers, freed, unlinked, drvopen, cancelled, 
                      bad, badclose, stack, cvp, nonblock, gvp, vp, ok >>

D2 == /\ pc[Detach] = "D2"
      /\ dying' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "D3"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, inopen, sizing, detaching, commit, refs, 
                      inside, closers, freed, unlinked, drvopen, cancelled, 
                      bad, badclose, stack, cvp, nonblock, gvp, vp, ok >>

D3 == /\ pc[Detach] = "D3"
      /\ IF Unit
            THEN /\ commit' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED commit
      /\ pc' = [pc EXCEPT ![Detach] = "D3a"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, inopen, sizing, dying, detaching, refs, 
                      inside, closers, freed, unlinked, drvopen, cancelled, 
                      bad, badclose, stack, cvp, nonblock, gvp, vp, ok >>

D3a == /\ pc[Detach] = "D3a"
       /\ ~WaitSize \/ ~sizing
       /\ pc' = [pc EXCEPT ![Detach] = "D4"]
       /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                       closing, iocnt, inopen, sizing, dying, detaching, 
                       commit, refs, inside, closers, freed, unlinked, drvopen, 
                       cancelled, bad, badclose, stack, cvp, nonblock, gvp, vp, 
                       ok >>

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
                      closing, iocnt, inopen, sizing, dying, detaching, commit, 
                      refs, inside, closers, freed, unlinked, drvopen, 
                      cancelled, bad, badclose, cvp, nonblock, vp, ok >>

D5 == /\ pc[Detach] = "D5"
      /\ freed' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "D6"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, inopen, sizing, dying, detaching, commit, 
                      refs, inside, closers, unlinked, drvopen, cancelled, bad, 
                      badclose, stack, cvp, nonblock, gvp, vp, ok >>

D6 == /\ pc[Detach] = "D6"
      /\ refs = 0
      /\ unlinked' = TRUE
      /\ pc' = [pc EXCEPT ![Detach] = "Done"]
      /\ UNCHANGED << lock, state, hash, dev, snopen, gone, sdopen, opened, 
                      closing, iocnt, inopen, sizing, dying, detaching, commit, 
                      refs, inside, closers, freed, drvopen, cancelled, bad, 
                      badclose, stack, cvp, nonblock, gvp, vp, ok >>

detach == D1 \/ D2 \/ D3 \/ D3a \/ D4 \/ D5 \/ D6

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == detach
           \/ (\E self \in ProcSet: close(self) \/ vgone(self))
           \/ (\E self \in Openers: opener(self))
           \/ (\E self \in IF Revoke THEN {Revoker} ELSE {}: revoker(self))
           \/ (\E self \in IF Size THEN {Sizer} ELSE {}: sizer(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Openers : WF_vars(opener(self)) /\ WF_vars(close(self))
        /\ \A self \in IF Revoke THEN {Revoker} ELSE {} : WF_vars(revoker(self)) /\ WF_vars(vgone(self)) /\ WF_vars(close(self))
        /\ \A self \in IF Size THEN {Sizer} ELSE {} : WF_vars(sizer(self))
        /\ WF_vars(detach) /\ WF_vars(vgone(Detach)) /\ WF_vars(close(Detach))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
