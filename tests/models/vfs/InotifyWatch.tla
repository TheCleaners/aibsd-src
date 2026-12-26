----------------------------- MODULE InotifyWatch -----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The end of an inotify watch (vfs_inotify.c).  A watch is in the tree of
 * its descriptor and on the list of its vnode, and has a reference to
 * both.  It ends when it is used up (IN_ONESHOT), when its file is
 * removed, when the file system is unmounted by force, by
 * inotify_rm_watch(), and by the last close of the descriptor, and these
 * meet.  Also the queue of the descriptor: an event that is lost leaves
 * the overflow record, of which there is one, and a reader takes it out
 * while more events are lost.
 *
 * There is one descriptor, a directory and a file in it.  Watch 1 is on
 * the directory from the start, watch 2 is added to the file.
 *
 * Threads   those that run:
 *   op      something happens to the file, which it has open: reported to
 *           the watch of the directory and to that of the file, with the
 *           file locked
 *   delete  removes the file: the directory is locked first, then the file
 *   unmount revokes both vnodes: once as vfs_inotify_unmount() does, with
 *           a reference only, and again as vcache_reclaim() does, with
 *           the vnode locked, after which the vnode is dead
 *   add     adds watch 2
 *   rm      removes one of the watches by number
 *   read    reads events; copying one out can fail, and then it stays
 *   close   the last close, which waits for the calls above to leave the
 *           descriptor
 *   "drain" releases the vnodes given to vrele_async(), always there
 * Oneshot   the watches with IN_ONESHOT
 * Max       events the queue takes; memory for one may lack at any time
 * Reads     events that read tries to read
 *
 * Switches, all TRUE in the code:
 * Active    a report looks whether the watch is still in the tree, with
 *           the lock of the descriptor held
 * Unlink    inotify_rm_watch() and close take the watch off the list of
 *           the vnode before they free it
 * Leave     the end of a vnode takes a watch that is not in the tree off
 *           the list, and leaves it to its owner
 * Owner     a report that takes a watch out of the tree frees it
 * ScRef     a watch has a reference to its descriptor
 * Defer     reports release vnodes through vrele_async()
 * AddLock   a watch is added with the vnode locked, and not to a dead one
 * OneRec    a lost event looks whether the overflow record is in use
 * Clear     read lets the overflow record be used again before it copies
 *           it out, not after
 *
 * Each turned off must fail:
 * Active LastIsLast and FreedOnce, Unlink NoUse, Leave NoUse and
 * FreedOnce (with unmount), Owner Gone, ScRef ScHeld, Defer by deadlock,
 * AddLock NoneOnDead (with unmount), OneRec OneRecord and Clear Told
 * (with read).
 *
 * Labels.  R1 inotify_report() with the lock of the descriptor, R2 the
 * list; V1 vtryrele(), V2 and V3 the last reference; F1 and F2
 * inotify_reap() and inotify_watch_free().  O2 to O5 the two lists, O6
 * what was used up.  D2 and D3 the locks VOP_REMOVE() wants, D4 to D8
 * vn_inotify_remove().  U3 and U4 vn_inotify_revoke(), U5 the vnode is
 * dead.  A2 vn_lock(), A3 inotify_add_vnode().  M3 the tree, M4
 * inotify_watch_destroy().  E2 inotify_dequeue(), E3 uiomove().  C2 to C4
 * the tree, C5 the queue, C6 inotify_rele().
 *
 * Not modelled: the lock of the descriptor, whose sections are single
 * steps here; several descriptors, which share only the list; layered
 * vnodes; the name cache, whose lock keeps the directory while its watch
 * gets a report (op skips a directory that is gone); changing the mask.
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Threads, Oneshot, Max, Reads, Active, Unlink, Leave, Owner, ScRef,
    Defer, AddLock, OneRec, Clear

Dir == 1                                    \* and the watch on it
File == 2
Both == {Dir, File}
Ovf == 0                                    \* the overflow record

\* The queue q with one more event, overflowed as o, and untold as u.
Put(s, w, mem) ==
    IF mem /\ Len(s.q) < Max THEN
        [s EXCEPT !.q = Append(s.q, w)]
    ELSE
        [q |-> IF s.o /\ OneRec THEN s.q ELSE Append(s.q, Ovf),
         o |-> TRUE, u |-> TRUE]

(* --algorithm InotifyWatch
variables
    lock = [v \in Both |-> "none"],         \* vnode locks
    ilock = [v \in Both |-> "none"],        \* v_interlock
    state = [v \in Both |-> "live"],
    vref = [v \in Both |->
        IF v = Dir \/ "op" \in Threads THEN 1 ELSE 0],
    deferred = [v \in Both |-> 0],          \* given to vrele_async()
    active = [w \in Both |-> w = Dir],      \* w_active
    linked = [w \in Both |-> w = Dir],      \* w_linked
    freed = [w \in Both |-> FALSE],
    ended = [w \in Both |-> FALSE],         \* IN_IGNORED was sent, or lost
    queue = <<>>,                           \* is_pending
    overflowed = FALSE,                     \* is_overflowed
    untold = FALSE,                         \* lost, nobody knows yet
    scref = IF ScRef THEN 2 ELSE 1,         \* is_refcnt
    scfreed = FALSE,
    users = {},                             \* calls that use the descriptor
    closed = FALSE,
    dead = [p \in Threads |-> {}],          \* watches a thread has to free
    late = FALSE, twice = FALSE, use = FALSE, scuse = FALSE;

define
    LastIsLast == ~late
    FreedOnce == ~twice
    NoUse == ~use /\ \A w \in Both : linked[w] \/ active[w] => ~freed[w]
    ScHeld == ~scuse /\ (scfreed => queue = <<>>)
    NoneOnDead == \A v \in Both : state[v] # "live" => ~linked[v]
    OneRecord == Cardinality({i \in DOMAIN queue : queue[i] = Ovf}) <= 1
    Told == untold => \E i \in DOMAIN queue : queue[i] = Ovf
    Rest == \A p \in DOMAIN pc \ {"drain"} : pc[p] = "Done"
    Gone == <>[](/\ Rest
                 /\ \A w \in Both : ~active[w] /\ ~linked[w]
                 /\ freed[Dir] /\ (freed[File] \/ ~ended[File])
                 /\ scfreed
                 /\ \A v \in Both : vref[v] = 0)
end define;

\* inotify_queue() for watch w: an event, IN_IGNORED, or both
macro queue_events(w, event, last) begin
    if ended[w] then
        late := TRUE;
    end if;
    if scfreed then
        scuse := TRUE;
    end if;
    with mem \in BOOLEAN, mem2 \in BOOLEAN,
         old = [q |-> queue, o |-> overflowed, u |-> untold],
         one = IF event THEN Put(old, w, mem) ELSE old,
         two = IF last THEN Put(one, w, mem2) ELSE one do
        queue := two.q;
        overflowed := two.o;
        untold := two.u;
    end with;
    ended[w] := ended[w] \/ last;
end macro;

\* inotify_report(), with v_interlock held
procedure report(rw, gone)
begin
R1: if freed[rw] then
        use := TRUE;
    end if;
    if ~active[rw] /\ Active then
        return;
    elsif gone \/ rw \in Oneshot then
        queue_events(rw, TRUE, TRUE);
        active[rw] := FALSE;
    else
        queue_events(rw, TRUE, FALSE);
        return;
    end if;
R2: linked[rw] := FALSE;
    if Owner then
        dead[self] := dead[self] \cup {rw};
    end if;
    return;
end procedure;

\* vrele() or vrele_async()
procedure release(lv, async)
begin
V1: if vref[lv] > 1 then
        vref[lv] := vref[lv] - 1;
        return;
    elsif async then
        deferred[lv] := deferred[lv] + 1;
        return;
    end if;
V2: await lock[lv] = "none";
    lock[lv] := self;
V3: vref[lv] := vref[lv] - 1;
    if vref[lv] = 0 then
        state[lv] := "gone";
    end if;
    lock[lv] := "none";
    return;
end procedure;

\* inotify_reap(): each watch as inotify_watch_free()
procedure reap(asy)
variables fw = Dir;
begin
F1: if dead[self] = {} then
        return;
    else
        fw := CHOOSE x \in dead[self] : TRUE;
        dead[self] := dead[self] \ {fw};
        call release(fw, asy);
    end if;
F2: if scfreed then
        scuse := TRUE;
    end if;
    if freed[fw] then
        twice := TRUE;
    end if;
    freed[fw] := TRUE;
    if ScRef then
        scref := scref - 1;
        scfreed := scref = 0;
    end if;
    goto F1;
end procedure;

\* vn_inotify() for a file that is open, by the thread that has it open
fair process op \in {"op"} \cap Threads
begin
O1: await lock[File] = "none";
    lock[File] := self;
    if state[File] = "live" then
O2:     if state[Dir] # "gone" then
            await ilock[Dir] = "none";
            if linked[Dir] then
                ilock[Dir] := self;
                call report(Dir, FALSE);
            else
                goto O4;
            end if;
        else
            goto O4;
        end if;
O3:     ilock[Dir] := "none";
O4:     await ilock[File] = "none";
        if linked[File] then
            ilock[File] := self;
            call report(File, FALSE);
        else
            goto O6;
        end if;
O5:     ilock[File] := "none";
O6:     call reap(Defer);
    end if;
O7: lock[File] := "none";
    call release(File, FALSE);
end process;

\* vn_inotify_remove()
fair process delete \in {"delete"} \cap Threads
begin
D1: if state[Dir] # "live" \/ state[File] # "live" then
        goto Done;
    else
        vref := [v \in Both |-> vref[v] + 1];
    end if;
D2: await lock[Dir] = "none";
    lock[Dir] := self;
D3: await lock[File] = "none";
    if state[Dir] # "live" \/ state[File] # "live" then
        goto D9;
    else
        lock[File] := self;
    end if;
D4: lock[File] := "none";                   \* VOP_REMOVE() has unlocked it
D4a: await ilock[Dir] = "none";
    if linked[Dir] then
        ilock[Dir] := self;
        call report(Dir, FALSE);
    else
        goto D6;
    end if;
D5: ilock[Dir] := "none";
D6: await ilock[File] = "none";
    if linked[File] then
        ilock[File] := self;
        call report(File, TRUE);
    else
        goto D8;
    end if;
D7: ilock[File] := "none";
D8: call reap(Defer);
D9: lock[Dir] := "none";
    call release(File, FALSE);
D10: call release(Dir, FALSE);
end process;

\* vfs_inotify_unmount(), then vgone(): vn_inotify_revoke() in both
fair process unmount \in {"unmount"} \cap Threads
variables uv = File, last = FALSE;
begin
U1: if state[uv] # "live" then
        goto U9;
    else
        vref[uv] := vref[uv] + 1;
    end if;
U2: if last then
        await lock[uv] = "none";
        lock[uv] := self;
    end if;
U3: await ilock[uv] = "none";
    if linked[uv] then
        ilock[uv] := self;
        call report(uv, TRUE);
    else
        goto U5;
    end if;
U4: if linked[uv] then
        linked[uv] := FALSE;
        if ~Leave then
            dead[self] := dead[self] \cup {uv};
        end if;
    end if;
    ilock[uv] := "none";
U5: if last then
        state[uv] := "dead";
    end if;
U6: call reap(FALSE);
U7: if last then
        lock[uv] := "none";
    end if;
U8: call release(uv, FALSE);
U9: if uv = File then
        uv := Dir;
        goto U1;
    elsif ~last then
        last := TRUE;
        uv := File;
        goto U1;
    end if;
end process;

\* inotify_add_watch()
fair process add \in {"add"} \cap Threads
variables alive = FALSE;
begin
A1: if closed \/ state[File] # "live" then
        goto Done;
    else
        users := users \cup {self};
        vref[File] := vref[File] + 1;
    end if;
A2: if AddLock then
        await lock[File] = "none";
        lock[File] := self;
    end if;
    alive := state[File] = "live";
A3: if alive then
        await ilock[File] = "none";
        vref[File] := vref[File] + 1;
        if ScRef then
            scref := scref + 1;
        end if;
        active[File] := TRUE;
        linked[File] := TRUE;
    end if;
A4: if AddLock then
        lock[File] := "none";
    end if;
    call release(File, FALSE);
A5: users := users \ {self};
end process;

\* inotify_rm_watch()
fair process rm \in {"rm"} \cap Threads
variables mw = Dir;
begin
M1: if closed then
        goto Done;
    else
        users := users \cup {self};
    end if;
M2: with w \in Both do
        mw := w;
    end with;
M3: if ~active[mw] then
        goto M6;
    else
        active[mw] := FALSE;
        queue_events(mw, FALSE, TRUE);
        dead[self] := {mw};
    end if;
M4: await ilock[mw] = "none";               \* inotify_watch_destroy()
    if freed[mw] then
        use := TRUE;
    end if;
    if Unlink then
        linked[mw] := FALSE;
    end if;
M5: call reap(FALSE);
M6: users := users \ {self};
end process;

\* inotify_fop_read()
fair process read \in {"read"} \cap Threads
variables n = 0, rec = Ovf, told = FALSE;
begin
E1: if closed then
        goto Done;
    else
        users := users \cup {self};
    end if;
E2: while n < Reads /\ queue # <<>> do
        rec := Head(queue);
        queue := Tail(queue);
        n := n + 1;
        if rec = Ovf then
            told := untold;
            untold := FALSE;
            if Clear then
                overflowed := FALSE;
            end if;
        end if;
E3:     either                              \* uiomove()
            if rec = Ovf /\ ~Clear then
                overflowed := FALSE;
            end if;
        or
            if rec # Ovf then
                queue := <<rec>> \o queue;
            else
                untold := untold \/ told;
                if ~overflowed \/ ~Clear then
                    overflowed := TRUE;
                    queue := <<rec>> \o queue;
                end if;
            end if;
        end either;
    end while;
E4: users := users \ {self};
end process;

\* inotify_fop_close()
fair process close \in {"close"} \cap Threads
variables cw = Dir;
begin
C1: await users = {};
    closed := TRUE;
C2: if \E w \in Both : active[w] then
        cw := CHOOSE w \in Both : active[w];
        active[cw] := FALSE;
        ended[cw] := TRUE;
        dead[self] := {cw};
    else
        goto C5;
    end if;
C3: await ilock[cw] = "none";
    if freed[cw] then
        use := TRUE;
    end if;
    if Unlink then
        linked[cw] := FALSE;
    end if;
C4: call reap(FALSE);
    goto C2;
C5: queue := <<>>;
    overflowed := FALSE;
    untold := FALSE;
C6: scref := scref - 1;
    scfreed := scref = 0;
end process;

\* the thread behind vrele_async()
fair process drain = "drain"
variables dv = Dir;
begin
W1: while \/ ~Rest
          \/ \E v \in Both : deferred[v] > 0 do
        await (\E v \in Both : deferred[v] > 0) \/ Rest;
        if \E v \in Both : deferred[v] > 0 then
            with v \in {x \in Both : deferred[x] > 0} do
                deferred[v] := deferred[v] - 1;
                dv := v;
            end with;
            call release(dv, FALSE);
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "6bb47132" /\ chksum(tla) = "d106053d")
CONSTANT defaultInitValue
VARIABLES lock, ilock, state, vref, deferred, active, linked, freed, ended, 
          queue, overflowed, untold, scref, scfreed, users, closed, dead, 
          late, twice, use, scuse, pc, stack

(* define statement *)
LastIsLast == ~late
FreedOnce == ~twice
NoUse == ~use /\ \A w \in Both : linked[w] \/ active[w] => ~freed[w]
ScHeld == ~scuse /\ (scfreed => queue = <<>>)
NoneOnDead == \A v \in Both : state[v] # "live" => ~linked[v]
OneRecord == Cardinality({i \in DOMAIN queue : queue[i] = Ovf}) <= 1
Told == untold => \E i \in DOMAIN queue : queue[i] = Ovf
Rest == \A p \in DOMAIN pc \ {"drain"} : pc[p] = "Done"
Gone == <>[](/\ Rest
             /\ \A w \in Both : ~active[w] /\ ~linked[w]
             /\ freed[Dir] /\ (freed[File] \/ ~ended[File])
             /\ scfreed
             /\ \A v \in Both : vref[v] = 0)

VARIABLES rw, gone, lv, async, asy, fw, uv, last, alive, mw, n, rec, told, cw, 
          dv

vars == << lock, ilock, state, vref, deferred, active, linked, freed, ended, 
           queue, overflowed, untold, scref, scfreed, users, closed, dead, 
           late, twice, use, scuse, pc, stack, rw, gone, lv, async, asy, fw, 
           uv, last, alive, mw, n, rec, told, cw, dv >>

ProcSet == ({"op"} \cap Threads) \cup ({"delete"} \cap Threads) \cup ({"unmount"} \cap Threads) \cup ({"add"} \cap Threads) \cup ({"rm"} \cap Threads) \cup ({"read"} \cap Threads) \cup ({"close"} \cap Threads) \cup {"drain"}

Init == (* Global variables *)
        /\ lock = [v \in Both |-> "none"]
        /\ ilock = [v \in Both |-> "none"]
        /\ state = [v \in Both |-> "live"]
        /\ vref =    [v \in Both |->
                  IF v = Dir \/ "op" \in Threads THEN 1 ELSE 0]
        /\ deferred = [v \in Both |-> 0]
        /\ active = [w \in Both |-> w = Dir]
        /\ linked = [w \in Both |-> w = Dir]
        /\ freed = [w \in Both |-> FALSE]
        /\ ended = [w \in Both |-> FALSE]
        /\ queue = <<>>
        /\ overflowed = FALSE
        /\ untold = FALSE
        /\ scref = IF ScRef THEN 2 ELSE 1
        /\ scfreed = FALSE
        /\ users = {}
        /\ closed = FALSE
        /\ dead = [p \in Threads |-> {}]
        /\ late = FALSE
        /\ twice = FALSE
        /\ use = FALSE
        /\ scuse = FALSE
        (* Procedure report *)
        /\ rw = [ self \in ProcSet |-> defaultInitValue]
        /\ gone = [ self \in ProcSet |-> defaultInitValue]
        (* Procedure release *)
        /\ lv = [ self \in ProcSet |-> defaultInitValue]
        /\ async = [ self \in ProcSet |-> defaultInitValue]
        (* Procedure reap *)
        /\ asy = [ self \in ProcSet |-> defaultInitValue]
        /\ fw = [ self \in ProcSet |-> Dir]
        (* Process unmount *)
        /\ uv = [self \in {"unmount"} \cap Threads |-> File]
        /\ last = [self \in {"unmount"} \cap Threads |-> FALSE]
        (* Process add *)
        /\ alive = [self \in {"add"} \cap Threads |-> FALSE]
        (* Process rm *)
        /\ mw = [self \in {"rm"} \cap Threads |-> Dir]
        (* Process read *)
        /\ n = [self \in {"read"} \cap Threads |-> 0]
        /\ rec = [self \in {"read"} \cap Threads |-> Ovf]
        /\ told = [self \in {"read"} \cap Threads |-> FALSE]
        (* Process close *)
        /\ cw = [self \in {"close"} \cap Threads |-> Dir]
        (* Process drain *)
        /\ dv = Dir
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in {"op"} \cap Threads -> "O1"
                                        [] self \in {"delete"} \cap Threads -> "D1"
                                        [] self \in {"unmount"} \cap Threads -> "U1"
                                        [] self \in {"add"} \cap Threads -> "A1"
                                        [] self \in {"rm"} \cap Threads -> "M1"
                                        [] self \in {"read"} \cap Threads -> "E1"
                                        [] self \in {"close"} \cap Threads -> "C1"
                                        [] self = "drain" -> "W1"]

R1(self) == /\ pc[self] = "R1"
            /\ IF freed[rw[self]]
                  THEN /\ use' = TRUE
                  ELSE /\ TRUE
                       /\ use' = use
            /\ IF ~active[rw[self]] /\ Active
                  THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ rw' = [rw EXCEPT ![self] = Head(stack[self]).rw]
                       /\ gone' = [gone EXCEPT ![self] = Head(stack[self]).gone]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << active, ended, queue, overflowed, 
                                       untold, late, scuse >>
                  ELSE /\ IF gone[self] \/ rw[self] \in Oneshot
                             THEN /\ IF ended[rw[self]]
                                        THEN /\ late' = TRUE
                                        ELSE /\ TRUE
                                             /\ late' = late
                                  /\ IF scfreed
                                        THEN /\ scuse' = TRUE
                                        ELSE /\ TRUE
                                             /\ scuse' = scuse
                                  /\ \E mem \in BOOLEAN:
                                       \E mem2 \in BOOLEAN:
                                         LET old == [q |-> queue, o |-> overflowed, u |-> untold] IN
                                           LET one == IF TRUE THEN Put(old, rw[self], mem) ELSE old IN
                                             LET two == IF TRUE THEN Put(one, rw[self], mem2) ELSE one IN
                                               /\ queue' = two.q
                                               /\ overflowed' = two.o
                                               /\ untold' = two.u
                                  /\ ended' = [ended EXCEPT ![rw[self]] = ended[rw[self]] \/ TRUE]
                                  /\ active' = [active EXCEPT ![rw[self]] = FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = "R2"]
                                  /\ UNCHANGED << stack, rw, gone >>
                             ELSE /\ IF ended[rw[self]]
                                        THEN /\ late' = TRUE
                                        ELSE /\ TRUE
                                             /\ late' = late
                                  /\ IF scfreed
                                        THEN /\ scuse' = TRUE
                                        ELSE /\ TRUE
                                             /\ scuse' = scuse
                                  /\ \E mem \in BOOLEAN:
                                       \E mem2 \in BOOLEAN:
                                         LET old == [q |-> queue, o |-> overflowed, u |-> untold] IN
                                           LET one == IF TRUE THEN Put(old, rw[self], mem) ELSE old IN
                                             LET two == IF FALSE THEN Put(one, rw[self], mem2) ELSE one IN
                                               /\ queue' = two.q
                                               /\ overflowed' = two.o
                                               /\ untold' = two.u
                                  /\ ended' = [ended EXCEPT ![rw[self]] = ended[rw[self]] \/ FALSE]
                                  /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                                  /\ rw' = [rw EXCEPT ![self] = Head(stack[self]).rw]
                                  /\ gone' = [gone EXCEPT ![self] = Head(stack[self]).gone]
                                  /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                                  /\ UNCHANGED active
            /\ UNCHANGED << lock, ilock, state, vref, deferred, linked, freed, 
                            scref, scfreed, users, closed, dead, twice, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

R2(self) == /\ pc[self] = "R2"
            /\ linked' = [linked EXCEPT ![rw[self]] = FALSE]
            /\ IF Owner
                  THEN /\ dead' = [dead EXCEPT ![self] = dead[self] \cup {rw[self]}]
                  ELSE /\ TRUE
                       /\ dead' = dead
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ rw' = [rw EXCEPT ![self] = Head(stack[self]).rw]
            /\ gone' = [gone EXCEPT ![self] = Head(stack[self]).gone]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, late, twice, use, scuse, lv, async, 
                            asy, fw, uv, last, alive, mw, n, rec, told, cw, dv >>

report(self) == R1(self) \/ R2(self)

V1(self) == /\ pc[self] = "V1"
            /\ IF vref[lv[self]] > 1
                  THEN /\ vref' = [vref EXCEPT ![lv[self]] = vref[lv[self]] - 1]
                       /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ lv' = [lv EXCEPT ![self] = Head(stack[self]).lv]
                       /\ async' = [async EXCEPT ![self] = Head(stack[self]).async]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED deferred
                  ELSE /\ IF async[self]
                             THEN /\ deferred' = [deferred EXCEPT ![lv[self]] = deferred[lv[self]] + 1]
                                  /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                                  /\ lv' = [lv EXCEPT ![self] = Head(stack[self]).lv]
                                  /\ async' = [async EXCEPT ![self] = Head(stack[self]).async]
                                  /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "V2"]
                                  /\ UNCHANGED << deferred, stack, lv, async >>
                       /\ vref' = vref
            /\ UNCHANGED << lock, ilock, state, active, linked, freed, ended, 
                            queue, overflowed, untold, scref, scfreed, users, 
                            closed, dead, late, twice, use, scuse, rw, gone, 
                            asy, fw, uv, last, alive, mw, n, rec, told, cw, dv >>

V2(self) == /\ pc[self] = "V2"
            /\ lock[lv[self]] = "none"
            /\ lock' = [lock EXCEPT ![lv[self]] = self]
            /\ pc' = [pc EXCEPT ![self] = "V3"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

V3(self) == /\ pc[self] = "V3"
            /\ vref' = [vref EXCEPT ![lv[self]] = vref[lv[self]] - 1]
            /\ IF vref'[lv[self]] = 0
                  THEN /\ state' = [state EXCEPT ![lv[self]] = "gone"]
                  ELSE /\ TRUE
                       /\ state' = state
            /\ lock' = [lock EXCEPT ![lv[self]] = "none"]
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ lv' = [lv EXCEPT ![self] = Head(stack[self]).lv]
            /\ async' = [async EXCEPT ![self] = Head(stack[self]).async]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << ilock, deferred, active, linked, freed, ended, 
                            queue, overflowed, untold, scref, scfreed, users, 
                            closed, dead, late, twice, use, scuse, rw, gone, 
                            asy, fw, uv, last, alive, mw, n, rec, told, cw, dv >>

release(self) == V1(self) \/ V2(self) \/ V3(self)

F1(self) == /\ pc[self] = "F1"
            /\ IF dead[self] = {}
                  THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ fw' = [fw EXCEPT ![self] = Head(stack[self]).fw]
                       /\ asy' = [asy EXCEPT ![self] = Head(stack[self]).asy]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << dead, lv, async >>
                  ELSE /\ fw' = [fw EXCEPT ![self] = CHOOSE x \in dead[self] : TRUE]
                       /\ dead' = [dead EXCEPT ![self] = dead[self] \ {fw'[self]}]
                       /\ /\ async' = [async EXCEPT ![self] = asy[self]]
                          /\ lv' = [lv EXCEPT ![self] = fw'[self]]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "release",
                                                                   pc        |->  "F2",
                                                                   lv        |->  lv[self],
                                                                   async     |->  async[self] ] >>
                                                               \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "V1"]
                       /\ asy' = asy
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, late, twice, use, scuse, 
                            rw, gone, uv, last, alive, mw, n, rec, told, cw, 
                            dv >>

F2(self) == /\ pc[self] = "F2"
            /\ IF scfreed
                  THEN /\ scuse' = TRUE
                  ELSE /\ TRUE
                       /\ scuse' = scuse
            /\ IF freed[fw[self]]
                  THEN /\ twice' = TRUE
                  ELSE /\ TRUE
                       /\ twice' = twice
            /\ freed' = [freed EXCEPT ![fw[self]] = TRUE]
            /\ IF ScRef
                  THEN /\ scref' = scref - 1
                       /\ scfreed' = (scref' = 0)
                  ELSE /\ TRUE
                       /\ UNCHANGED << scref, scfreed >>
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            ended, queue, overflowed, untold, users, closed, 
                            dead, late, use, stack, rw, gone, lv, async, asy, 
                            fw, uv, last, alive, mw, n, rec, told, cw, dv >>

reap(self) == F1(self) \/ F2(self)

O1(self) == /\ pc[self] = "O1"
            /\ lock[File] = "none"
            /\ lock' = [lock EXCEPT ![File] = self]
            /\ IF state[File] = "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "O2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "O7"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

O2(self) == /\ pc[self] = "O2"
            /\ IF state[Dir] # "gone"
                  THEN /\ ilock[Dir] = "none"
                       /\ IF linked[Dir]
                             THEN /\ ilock' = [ilock EXCEPT ![Dir] = self]
                                  /\ /\ gone' = [gone EXCEPT ![self] = FALSE]
                                     /\ rw' = [rw EXCEPT ![self] = Dir]
                                     /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "report",
                                                                              pc        |->  "O3",
                                                                              rw        |->  rw[self],
                                                                              gone      |->  gone[self] ] >>
                                                                          \o stack[self]]
                                  /\ pc' = [pc EXCEPT ![self] = "R1"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "O4"]
                                  /\ UNCHANGED << ilock, stack, rw, gone >>
                  ELSE /\ pc' = [pc EXCEPT ![self] = "O4"]
                       /\ UNCHANGED << ilock, stack, rw, gone >>
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

O3(self) == /\ pc[self] = "O3"
            /\ ilock' = [ilock EXCEPT ![Dir] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "O4"]
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

O4(self) == /\ pc[self] = "O4"
            /\ ilock[File] = "none"
            /\ IF linked[File]
                  THEN /\ ilock' = [ilock EXCEPT ![File] = self]
                       /\ /\ gone' = [gone EXCEPT ![self] = FALSE]
                          /\ rw' = [rw EXCEPT ![self] = File]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "report",
                                                                   pc        |->  "O5",
                                                                   rw        |->  rw[self],
                                                                   gone      |->  gone[self] ] >>
                                                               \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "R1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "O6"]
                       /\ UNCHANGED << ilock, stack, rw, gone >>
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

O5(self) == /\ pc[self] = "O5"
            /\ ilock' = [ilock EXCEPT ![File] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "O6"]
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

O6(self) == /\ pc[self] = "O6"
            /\ /\ asy' = [asy EXCEPT ![self] = Defer]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "reap",
                                                        pc        |->  "O7",
                                                        fw        |->  fw[self],
                                                        asy       |->  asy[self] ] >>
                                                    \o stack[self]]
            /\ fw' = [fw EXCEPT ![self] = Dir]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, lv, async, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

O7(self) == /\ pc[self] = "O7"
            /\ lock' = [lock EXCEPT ![File] = "none"]
            /\ /\ async' = [async EXCEPT ![self] = FALSE]
               /\ lv' = [lv EXCEPT ![self] = File]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "release",
                                                        pc        |->  "Done",
                                                        lv        |->  lv[self],
                                                        async     |->  async[self] ] >>
                                                    \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "V1"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

op(self) == O1(self) \/ O2(self) \/ O3(self) \/ O4(self) \/ O5(self)
               \/ O6(self) \/ O7(self)

D1(self) == /\ pc[self] = "D1"
            /\ IF state[Dir] # "live" \/ state[File] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ vref' = vref
                  ELSE /\ vref' = [v \in Both |-> vref[v] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "D2"]
            /\ UNCHANGED << lock, ilock, state, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

D2(self) == /\ pc[self] = "D2"
            /\ lock[Dir] = "none"
            /\ lock' = [lock EXCEPT ![Dir] = self]
            /\ pc' = [pc EXCEPT ![self] = "D3"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

D3(self) == /\ pc[self] = "D3"
            /\ lock[File] = "none"
            /\ IF state[Dir] # "live" \/ state[File] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "D9"]
                       /\ lock' = lock
                  ELSE /\ lock' = [lock EXCEPT ![File] = self]
                       /\ pc' = [pc EXCEPT ![self] = "D4"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

D4(self) == /\ pc[self] = "D4"
            /\ lock' = [lock EXCEPT ![File] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "D4a"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

D4a(self) == /\ pc[self] = "D4a"
             /\ ilock[Dir] = "none"
             /\ IF linked[Dir]
                   THEN /\ ilock' = [ilock EXCEPT ![Dir] = self]
                        /\ /\ gone' = [gone EXCEPT ![self] = FALSE]
                           /\ rw' = [rw EXCEPT ![self] = Dir]
                           /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "report",
                                                                    pc        |->  "D5",
                                                                    rw        |->  rw[self],
                                                                    gone      |->  gone[self] ] >>
                                                                \o stack[self]]
                        /\ pc' = [pc EXCEPT ![self] = "R1"]
                   ELSE /\ pc' = [pc EXCEPT ![self] = "D6"]
                        /\ UNCHANGED << ilock, stack, rw, gone >>
             /\ UNCHANGED << lock, state, vref, deferred, active, linked, 
                             freed, ended, queue, overflowed, untold, scref, 
                             scfreed, users, closed, dead, late, twice, use, 
                             scuse, lv, async, asy, fw, uv, last, alive, mw, n, 
                             rec, told, cw, dv >>

D5(self) == /\ pc[self] = "D5"
            /\ ilock' = [ilock EXCEPT ![Dir] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "D6"]
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

D6(self) == /\ pc[self] = "D6"
            /\ ilock[File] = "none"
            /\ IF linked[File]
                  THEN /\ ilock' = [ilock EXCEPT ![File] = self]
                       /\ /\ gone' = [gone EXCEPT ![self] = TRUE]
                          /\ rw' = [rw EXCEPT ![self] = File]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "report",
                                                                   pc        |->  "D7",
                                                                   rw        |->  rw[self],
                                                                   gone      |->  gone[self] ] >>
                                                               \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "R1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "D8"]
                       /\ UNCHANGED << ilock, stack, rw, gone >>
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

D7(self) == /\ pc[self] = "D7"
            /\ ilock' = [ilock EXCEPT ![File] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "D8"]
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

D8(self) == /\ pc[self] = "D8"
            /\ /\ asy' = [asy EXCEPT ![self] = Defer]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "reap",
                                                        pc        |->  "D9",
                                                        fw        |->  fw[self],
                                                        asy       |->  asy[self] ] >>
                                                    \o stack[self]]
            /\ fw' = [fw EXCEPT ![self] = Dir]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, lv, async, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

D9(self) == /\ pc[self] = "D9"
            /\ lock' = [lock EXCEPT ![Dir] = "none"]
            /\ /\ async' = [async EXCEPT ![self] = FALSE]
               /\ lv' = [lv EXCEPT ![self] = File]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "release",
                                                        pc        |->  "D10",
                                                        lv        |->  lv[self],
                                                        async     |->  async[self] ] >>
                                                    \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "V1"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

D10(self) == /\ pc[self] = "D10"
             /\ /\ async' = [async EXCEPT ![self] = FALSE]
                /\ lv' = [lv EXCEPT ![self] = Dir]
                /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "release",
                                                         pc        |->  "Done",
                                                         lv        |->  lv[self],
                                                         async     |->  async[self] ] >>
                                                     \o stack[self]]
             /\ pc' = [pc EXCEPT ![self] = "V1"]
             /\ UNCHANGED << lock, ilock, state, vref, deferred, active, 
                             linked, freed, ended, queue, overflowed, untold, 
                             scref, scfreed, users, closed, dead, late, twice, 
                             use, scuse, rw, gone, asy, fw, uv, last, alive, 
                             mw, n, rec, told, cw, dv >>

delete(self) == D1(self) \/ D2(self) \/ D3(self) \/ D4(self) \/ D4a(self)
                   \/ D5(self) \/ D6(self) \/ D7(self) \/ D8(self)
                   \/ D9(self) \/ D10(self)

U1(self) == /\ pc[self] = "U1"
            /\ IF state[uv[self]] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "U9"]
                       /\ vref' = vref
                  ELSE /\ vref' = [vref EXCEPT ![uv[self]] = vref[uv[self]] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "U2"]
            /\ UNCHANGED << lock, ilock, state, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

U2(self) == /\ pc[self] = "U2"
            /\ IF last[self]
                  THEN /\ lock[uv[self]] = "none"
                       /\ lock' = [lock EXCEPT ![uv[self]] = self]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = "U3"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

U3(self) == /\ pc[self] = "U3"
            /\ ilock[uv[self]] = "none"
            /\ IF linked[uv[self]]
                  THEN /\ ilock' = [ilock EXCEPT ![uv[self]] = self]
                       /\ /\ gone' = [gone EXCEPT ![self] = TRUE]
                          /\ rw' = [rw EXCEPT ![self] = uv[self]]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "report",
                                                                   pc        |->  "U4",
                                                                   rw        |->  rw[self],
                                                                   gone      |->  gone[self] ] >>
                                                               \o stack[self]]
                       /\ pc' = [pc EXCEPT ![self] = "R1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "U5"]
                       /\ UNCHANGED << ilock, stack, rw, gone >>
            /\ UNCHANGED << lock, state, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

U4(self) == /\ pc[self] = "U4"
            /\ IF linked[uv[self]]
                  THEN /\ linked' = [linked EXCEPT ![uv[self]] = FALSE]
                       /\ IF ~Leave
                             THEN /\ dead' = [dead EXCEPT ![self] = dead[self] \cup {uv[self]}]
                             ELSE /\ TRUE
                                  /\ dead' = dead
                  ELSE /\ TRUE
                       /\ UNCHANGED << linked, dead >>
            /\ ilock' = [ilock EXCEPT ![uv[self]] = "none"]
            /\ pc' = [pc EXCEPT ![self] = "U5"]
            /\ UNCHANGED << lock, state, vref, deferred, active, freed, ended, 
                            queue, overflowed, untold, scref, scfreed, users, 
                            closed, late, twice, use, scuse, stack, rw, gone, 
                            lv, async, asy, fw, uv, last, alive, mw, n, rec, 
                            told, cw, dv >>

U5(self) == /\ pc[self] = "U5"
            /\ IF last[self]
                  THEN /\ state' = [state EXCEPT ![uv[self]] = "dead"]
                  ELSE /\ TRUE
                       /\ state' = state
            /\ pc' = [pc EXCEPT ![self] = "U6"]
            /\ UNCHANGED << lock, ilock, vref, deferred, active, linked, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

U6(self) == /\ pc[self] = "U6"
            /\ /\ asy' = [asy EXCEPT ![self] = FALSE]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "reap",
                                                        pc        |->  "U7",
                                                        fw        |->  fw[self],
                                                        asy       |->  asy[self] ] >>
                                                    \o stack[self]]
            /\ fw' = [fw EXCEPT ![self] = Dir]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, lv, async, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

U7(self) == /\ pc[self] = "U7"
            /\ IF last[self]
                  THEN /\ lock' = [lock EXCEPT ![uv[self]] = "none"]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ pc' = [pc EXCEPT ![self] = "U8"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, mw, n, rec, told, cw, dv >>

U8(self) == /\ pc[self] = "U8"
            /\ /\ async' = [async EXCEPT ![self] = FALSE]
               /\ lv' = [lv EXCEPT ![self] = uv[self]]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "release",
                                                        pc        |->  "U9",
                                                        lv        |->  lv[self],
                                                        async     |->  async[self] ] >>
                                                    \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "V1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

U9(self) == /\ pc[self] = "U9"
            /\ IF uv[self] = File
                  THEN /\ uv' = [uv EXCEPT ![self] = Dir]
                       /\ pc' = [pc EXCEPT ![self] = "U1"]
                       /\ last' = last
                  ELSE /\ IF ~last[self]
                             THEN /\ last' = [last EXCEPT ![self] = TRUE]
                                  /\ uv' = [uv EXCEPT ![self] = File]
                                  /\ pc' = [pc EXCEPT ![self] = "U1"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                                  /\ UNCHANGED << uv, last >>
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, alive, 
                            mw, n, rec, told, cw, dv >>

unmount(self) == U1(self) \/ U2(self) \/ U3(self) \/ U4(self) \/ U5(self)
                    \/ U6(self) \/ U7(self) \/ U8(self) \/ U9(self)

A1(self) == /\ pc[self] = "A1"
            /\ IF closed \/ state[File] # "live"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << vref, users >>
                  ELSE /\ users' = (users \cup {self})
                       /\ vref' = [vref EXCEPT ![File] = vref[File] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "A2"]
            /\ UNCHANGED << lock, ilock, state, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

A2(self) == /\ pc[self] = "A2"
            /\ IF AddLock
                  THEN /\ lock[File] = "none"
                       /\ lock' = [lock EXCEPT ![File] = self]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ alive' = [alive EXCEPT ![self] = state[File] = "live"]
            /\ pc' = [pc EXCEPT ![self] = "A3"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, mw, n, rec, told, cw, dv >>

A3(self) == /\ pc[self] = "A3"
            /\ IF alive[self]
                  THEN /\ ilock[File] = "none"
                       /\ vref' = [vref EXCEPT ![File] = vref[File] + 1]
                       /\ IF ScRef
                             THEN /\ scref' = scref + 1
                             ELSE /\ TRUE
                                  /\ scref' = scref
                       /\ active' = [active EXCEPT ![File] = TRUE]
                       /\ linked' = [linked EXCEPT ![File] = TRUE]
                  ELSE /\ TRUE
                       /\ UNCHANGED << vref, active, linked, scref >>
            /\ pc' = [pc EXCEPT ![self] = "A4"]
            /\ UNCHANGED << lock, ilock, state, deferred, freed, ended, queue, 
                            overflowed, untold, scfreed, users, closed, dead, 
                            late, twice, use, scuse, stack, rw, gone, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

A4(self) == /\ pc[self] = "A4"
            /\ IF AddLock
                  THEN /\ lock' = [lock EXCEPT ![File] = "none"]
                  ELSE /\ TRUE
                       /\ lock' = lock
            /\ /\ async' = [async EXCEPT ![self] = FALSE]
               /\ lv' = [lv EXCEPT ![self] = File]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "release",
                                                        pc        |->  "A5",
                                                        lv        |->  lv[self],
                                                        async     |->  async[self] ] >>
                                                    \o stack[self]]
            /\ pc' = [pc EXCEPT ![self] = "V1"]
            /\ UNCHANGED << ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

A5(self) == /\ pc[self] = "A5"
            /\ users' = users \ {self}
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

add(self) == A1(self) \/ A2(self) \/ A3(self) \/ A4(self) \/ A5(self)

M1(self) == /\ pc[self] = "M1"
            /\ IF closed
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ users' = users
                  ELSE /\ users' = (users \cup {self})
                       /\ pc' = [pc EXCEPT ![self] = "M2"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

M2(self) == /\ pc[self] = "M2"
            /\ \E w \in Both:
                 mw' = [mw EXCEPT ![self] = w]
            /\ pc' = [pc EXCEPT ![self] = "M3"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, stack, rw, gone, lv, async, asy, fw, uv, 
                            last, alive, n, rec, told, cw, dv >>

M3(self) == /\ pc[self] = "M3"
            /\ IF ~active[mw[self]]
                  THEN /\ pc' = [pc EXCEPT ![self] = "M6"]
                       /\ UNCHANGED << active, ended, queue, overflowed, 
                                       untold, dead, late, scuse >>
                  ELSE /\ active' = [active EXCEPT ![mw[self]] = FALSE]
                       /\ IF ended[mw[self]]
                             THEN /\ late' = TRUE
                             ELSE /\ TRUE
                                  /\ late' = late
                       /\ IF scfreed
                             THEN /\ scuse' = TRUE
                             ELSE /\ TRUE
                                  /\ scuse' = scuse
                       /\ \E mem \in BOOLEAN:
                            \E mem2 \in BOOLEAN:
                              LET old == [q |-> queue, o |-> overflowed, u |-> untold] IN
                                LET one == IF FALSE THEN Put(old, mw[self], mem) ELSE old IN
                                  LET two == IF TRUE THEN Put(one, mw[self], mem2) ELSE one IN
                                    /\ queue' = two.q
                                    /\ overflowed' = two.o
                                    /\ untold' = two.u
                       /\ ended' = [ended EXCEPT ![mw[self]] = ended[mw[self]] \/ TRUE]
                       /\ dead' = [dead EXCEPT ![self] = {mw[self]}]
                       /\ pc' = [pc EXCEPT ![self] = "M4"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, linked, freed, 
                            scref, scfreed, users, closed, twice, use, stack, 
                            rw, gone, lv, async, asy, fw, uv, last, alive, mw, 
                            n, rec, told, cw, dv >>

M4(self) == /\ pc[self] = "M4"
            /\ ilock[mw[self]] = "none"
            /\ IF freed[mw[self]]
                  THEN /\ use' = TRUE
                  ELSE /\ TRUE
                       /\ use' = use
            /\ IF Unlink
                  THEN /\ linked' = [linked EXCEPT ![mw[self]] = FALSE]
                  ELSE /\ TRUE
                       /\ UNCHANGED linked
            /\ pc' = [pc EXCEPT ![self] = "M5"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, scuse, stack, rw, 
                            gone, lv, async, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

M5(self) == /\ pc[self] = "M5"
            /\ /\ asy' = [asy EXCEPT ![self] = FALSE]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "reap",
                                                        pc        |->  "M6",
                                                        fw        |->  fw[self],
                                                        asy       |->  asy[self] ] >>
                                                    \o stack[self]]
            /\ fw' = [fw EXCEPT ![self] = Dir]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, lv, async, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

M6(self) == /\ pc[self] = "M6"
            /\ users' = users \ {self}
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

rm(self) == M1(self) \/ M2(self) \/ M3(self) \/ M4(self) \/ M5(self)
               \/ M6(self)

E1(self) == /\ pc[self] = "E1"
            /\ IF closed
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ users' = users
                  ELSE /\ users' = (users \cup {self})
                       /\ pc' = [pc EXCEPT ![self] = "E2"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

E2(self) == /\ pc[self] = "E2"
            /\ IF n[self] < Reads /\ queue # <<>>
                  THEN /\ rec' = [rec EXCEPT ![self] = Head(queue)]
                       /\ queue' = Tail(queue)
                       /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ IF rec'[self] = Ovf
                             THEN /\ told' = [told EXCEPT ![self] = untold]
                                  /\ untold' = FALSE
                                  /\ IF Clear
                                        THEN /\ overflowed' = FALSE
                                        ELSE /\ TRUE
                                             /\ UNCHANGED overflowed
                             ELSE /\ TRUE
                                  /\ UNCHANGED << overflowed, untold, told >>
                       /\ pc' = [pc EXCEPT ![self] = "E3"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "E4"]
                       /\ UNCHANGED << queue, overflowed, untold, n, rec, told >>
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, scref, scfreed, users, closed, dead, 
                            late, twice, use, scuse, stack, rw, gone, lv, 
                            async, asy, fw, uv, last, alive, mw, cw, dv >>

E3(self) == /\ pc[self] = "E3"
            /\ \/ /\ IF rec[self] = Ovf /\ ~Clear
                        THEN /\ overflowed' = FALSE
                        ELSE /\ TRUE
                             /\ UNCHANGED overflowed
                  /\ UNCHANGED <<queue, untold>>
               \/ /\ IF rec[self] # Ovf
                        THEN /\ queue' = <<rec[self]>> \o queue
                             /\ UNCHANGED << overflowed, untold >>
                        ELSE /\ untold' = (untold \/ told[self])
                             /\ IF ~overflowed \/ ~Clear
                                   THEN /\ overflowed' = TRUE
                                        /\ queue' = <<rec[self]>> \o queue
                                   ELSE /\ TRUE
                                        /\ UNCHANGED << queue, overflowed >>
            /\ pc' = [pc EXCEPT ![self] = "E2"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, scref, scfreed, users, closed, dead, 
                            late, twice, use, scuse, stack, rw, gone, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

E4(self) == /\ pc[self] = "E4"
            /\ users' = users \ {self}
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, closed, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

read(self) == E1(self) \/ E2(self) \/ E3(self) \/ E4(self)

C1(self) == /\ pc[self] = "C1"
            /\ users = {}
            /\ closed' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "C2"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, dead, late, twice, use, scuse, 
                            stack, rw, gone, lv, async, asy, fw, uv, last, 
                            alive, mw, n, rec, told, cw, dv >>

C2(self) == /\ pc[self] = "C2"
            /\ IF \E w \in Both : active[w]
                  THEN /\ cw' = [cw EXCEPT ![self] = CHOOSE w \in Both : active[w]]
                       /\ active' = [active EXCEPT ![cw'[self]] = FALSE]
                       /\ ended' = [ended EXCEPT ![cw'[self]] = TRUE]
                       /\ dead' = [dead EXCEPT ![self] = {cw'[self]}]
                       /\ pc' = [pc EXCEPT ![self] = "C3"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "C5"]
                       /\ UNCHANGED << active, ended, dead, cw >>
            /\ UNCHANGED << lock, ilock, state, vref, deferred, linked, freed, 
                            queue, overflowed, untold, scref, scfreed, users, 
                            closed, late, twice, use, scuse, stack, rw, gone, 
                            lv, async, asy, fw, uv, last, alive, mw, n, rec, 
                            told, dv >>

C3(self) == /\ pc[self] = "C3"
            /\ ilock[cw[self]] = "none"
            /\ IF freed[cw[self]]
                  THEN /\ use' = TRUE
                  ELSE /\ TRUE
                       /\ use' = use
            /\ IF Unlink
                  THEN /\ linked' = [linked EXCEPT ![cw[self]] = FALSE]
                  ELSE /\ TRUE
                       /\ UNCHANGED linked
            /\ pc' = [pc EXCEPT ![self] = "C4"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, freed, 
                            ended, queue, overflowed, untold, scref, scfreed, 
                            users, closed, dead, late, twice, scuse, stack, rw, 
                            gone, lv, async, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

C4(self) == /\ pc[self] = "C4"
            /\ /\ asy' = [asy EXCEPT ![self] = FALSE]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "reap",
                                                        pc        |->  "C2",
                                                        fw        |->  fw[self],
                                                        asy       |->  asy[self] ] >>
                                                    \o stack[self]]
            /\ fw' = [fw EXCEPT ![self] = Dir]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, scref, 
                            scfreed, users, closed, dead, late, twice, use, 
                            scuse, rw, gone, lv, async, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

C5(self) == /\ pc[self] = "C5"
            /\ queue' = <<>>
            /\ overflowed' = FALSE
            /\ untold' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "C6"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, scref, scfreed, users, closed, dead, 
                            late, twice, use, scuse, stack, rw, gone, lv, 
                            async, asy, fw, uv, last, alive, mw, n, rec, told, 
                            cw, dv >>

C6(self) == /\ pc[self] = "C6"
            /\ scref' = scref - 1
            /\ scfreed' = (scref' = 0)
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << lock, ilock, state, vref, deferred, active, linked, 
                            freed, ended, queue, overflowed, untold, users, 
                            closed, dead, late, twice, use, scuse, stack, rw, 
                            gone, lv, async, asy, fw, uv, last, alive, mw, n, 
                            rec, told, cw, dv >>

close(self) == C1(self) \/ C2(self) \/ C3(self) \/ C4(self) \/ C5(self)
                  \/ C6(self)

W1 == /\ pc["drain"] = "W1"
      /\ IF \/ ~Rest
            \/ \E v \in Both : deferred[v] > 0
            THEN /\ (\E v \in Both : deferred[v] > 0) \/ Rest
                 /\ IF \E v \in Both : deferred[v] > 0
                       THEN /\ \E v \in {x \in Both : deferred[x] > 0}:
                                 /\ deferred' = [deferred EXCEPT ![v] = deferred[v] - 1]
                                 /\ dv' = v
                            /\ /\ async' = [async EXCEPT !["drain"] = FALSE]
                               /\ lv' = [lv EXCEPT !["drain"] = dv']
                               /\ stack' = [stack EXCEPT !["drain"] = << [ procedure |->  "release",
                                                                           pc        |->  "W1",
                                                                           lv        |->  lv["drain"],
                                                                           async     |->  async["drain"] ] >>
                                                                       \o stack["drain"]]
                            /\ pc' = [pc EXCEPT !["drain"] = "V1"]
                       ELSE /\ pc' = [pc EXCEPT !["drain"] = "W1"]
                            /\ UNCHANGED << deferred, stack, lv, async, dv >>
            ELSE /\ pc' = [pc EXCEPT !["drain"] = "Done"]
                 /\ UNCHANGED << deferred, stack, lv, async, dv >>
      /\ UNCHANGED << lock, ilock, state, vref, active, linked, freed, ended, 
                      queue, overflowed, untold, scref, scfreed, users, closed, 
                      dead, late, twice, use, scuse, rw, gone, asy, fw, uv, 
                      last, alive, mw, n, rec, told, cw >>

drain == W1

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == drain
           \/ (\E self \in ProcSet:  \/ report(self) \/ release(self)
                                     \/ reap(self))
           \/ (\E self \in {"op"} \cap Threads: op(self))
           \/ (\E self \in {"delete"} \cap Threads: delete(self))
           \/ (\E self \in {"unmount"} \cap Threads: unmount(self))
           \/ (\E self \in {"add"} \cap Threads: add(self))
           \/ (\E self \in {"rm"} \cap Threads: rm(self))
           \/ (\E self \in {"read"} \cap Threads: read(self))
           \/ (\E self \in {"close"} \cap Threads: close(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in {"op"} \cap Threads : /\ WF_vars(op(self))
                                             /\ WF_vars(report(self))
                                             /\ WF_vars(reap(self))
                                             /\ WF_vars(release(self))
        /\ \A self \in {"delete"} \cap Threads : /\ WF_vars(delete(self))
                                                 /\ WF_vars(report(self))
                                                 /\ WF_vars(reap(self))
                                                 /\ WF_vars(release(self))
        /\ \A self \in {"unmount"} \cap Threads : /\ WF_vars(unmount(self))
                                                  /\ WF_vars(report(self))
                                                  /\ WF_vars(reap(self))
                                                  /\ WF_vars(release(self))
        /\ \A self \in {"add"} \cap Threads : WF_vars(add(self)) /\ WF_vars(release(self))
        /\ \A self \in {"rm"} \cap Threads : WF_vars(rm(self)) /\ WF_vars(reap(self)) /\ WF_vars(release(self))
        /\ \A self \in {"read"} \cap Threads : WF_vars(read(self))
        /\ \A self \in {"close"} \cap Threads : WF_vars(close(self)) /\ WF_vars(reap(self)) /\ WF_vars(release(self))
        /\ WF_vars(drain) /\ WF_vars(release("drain"))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
