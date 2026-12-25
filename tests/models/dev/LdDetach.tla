------------------------------ MODULE LdDetach ------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The forced detach of a disk that is in use: transfers and opens that
 * begin while it goes on, against dk_start()'s queue, the handler that
 * completes transfers, and the teardown.
 *
 * Users     each does transfers on a descriptor that is open already.
 * Openers   each opens the device once.
 * Max       places in the hardware queue.
 *
 * Fail      after ldbegindetach() transfers fail; else the queue limit
 *           is 0 and they wait.
 * Kick      ldbegindetach() runs the queue: if the device is suspended
 *           no completion would.
 * Order     "revoke": descriptors are revoked, then the queue is freed;
 *           "free": the other way round.
 * Barrier   the teardown waits for a handler that is still at work
 *           after it gave its place back.
 * Hold      an open holds a reference to the device, and gets none once
 *           the detach is certain (bdevsw's and cdevsw's d_devtounit).
 * OpenIo    an open in progress counts as a use of the vnode
 *           (spec_open() holds an I/O reference over bdev_open() and
 *           cdev_open()), so vdevgone() waits for it.
 *
 * Checked: the queue and its locks are not used once they are gone
 * (Safe); no open has a reference to the device then, so that the
 * teardown need not wait for these (NoRefs); every transfer and open
 * returns, and detach ends (Ends).
 *
 * An open that begins after the revoke has a new vnode, for which
 * vdevgone() does not wait any more: Hold keeps it out.  One that began
 * before has its vnode revoked: OpenIo has it waited for.  How specfs
 * counts opens, with several vnodes of a device: vfs/SpecDetach.tla.
 *
 * Not modelled: a device that never completes a transfer (ReqLife), the
 * close, wedges, more than one hardware queue, resume.
 *
 * Each of Fail, Kick, Barrier, Hold and OpenIo turned off, and Order
 * "free", must fail.
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Users, Openers, Rounds, Max, Fail, Kick, Order, Barrier, Hold,
          OpenIo

(* --algorithm LdDetach
variables
    dying = FALSE, limit = Max,
    suspended = FALSE,
    queue = {}, deferred = 0, hw = {}, busy = 0,
    fin = [u \in Users |-> FALSE],
    inside = {},            \* vnodes in use: spec_io_enter()
    revoked = FALSE,
    detaching = FALSE, commit = FALSE, refs = {},
    handlers = 0,           \* completions between "place free" and return
    freed = FALSE,          \* bufq, dk_iolock, dk_openlock
    gone = FALSE,           \* the unit is no longer found
    bad = FALSE;

define
    Safe == ~bad
    NoRefs == freed => refs = {}
    Ends == <>[](\A p \in Users \cup Openers \cup {100} : pc[p] = "Done")
end define;

macro touch() begin
    if freed then
        bad := TRUE;
    end if;
end macro;

\* dk_start()
procedure start(b)
variables cur = 0;
begin
K1: touch();
    if b # 0 then
        queue := queue \cup {b};
    end if;
    if busy > 0 then
        busy := 2;
        goto K5;
    else
        busy := 1;
    end if;
K2: touch();
    if deferred # 0 then
        cur := deferred;
        deferred := 0;
    elsif queue # {} then
        with x \in queue do
            cur := x;
            queue := queue \ {x};
        end with;
    else
        cur := 0;
        busy := busy - 1;
        if busy = 0 then
            goto K5;
        else
            goto K2;
        end if;
    end if;
K3: touch();                        \* ld_diskstart(), under sc_mutex
    if cur # 0 then
        if dying /\ Fail then
            fin[cur] := TRUE;
            goto K2;
        elsif Cardinality(hw) < limit /\ ~suspended then
            hw := hw \cup {cur};
            goto K2;
        end if;
    else
        goto K2;
    end if;
K4: touch();                        \* EAGAIN
    deferred := cur;
    cur := 0;
    busy := busy - 1;
    if busy # 0 then
        goto K2;
    end if;
K5: return;
end procedure;

fair process user \in Users
variables n = 0;
begin
U1: while n < Rounds do
        if revoked then
            goto Done;
        else
            inside := inside \cup {self};
            fin[self] := FALSE;
            call start(self);
        end if;
U2:     await fin[self];
        inside := inside \ {self};
        n := n + 1;
    end while;
end process;

fair process opener \in Openers
begin
O0: if OpenIo /\ ~revoked then      \* spec_open()
        inside := inside \cup {self};
    end if;
O1: if Hold then                    \* device_lookup_acquire()
        await ~detaching \/ commit;
        if commit \/ gone then
            goto O5;
        else
            refs := refs \cup {self};
        end if;
    elsif gone then
        goto O5;
    end if;
O2: touch();                        \* dk_open()
O3: touch();
O4: refs := refs \ {self};
O5: inside := inside \ {self};
end process;

\* lddone(), on whichever CPU
fair process handler \in {200, 201}
begin
H1: while TRUE do
        await hw # {};
        with r \in hw do
            fin[r] := TRUE;
            hw := hw \ {r};
            handlers := handlers + 1;
        end with;
        call start(0);
H2:     handlers := handlers - 1;
    end while;
end process;

fair process detach = 100
begin
D0: either
        suspended := TRUE;
    or
        skip;
    end either;
D1: detaching := TRUE;              \* config_detach_enter()
D2: if Fail then                    \* ldbegindetach()
        dying := TRUE;
    else
        limit := 0;
    end if;
    if Kick then
        call start(0);
    end if;
D3: await hw = {};                  \* ldenddetach()
D4: await ~Barrier \/ handlers = 0;
    if Order = "free" then
        fin := [u \in Users |-> fin[u] \/ u \in queue \/ u = deferred];
        queue := {};
        deferred := 0;
        freed := TRUE;
    end if;
D5: commit := TRUE;                 \* vdevgone()
D6: revoked := TRUE;
D7: await inside = {};
D8: fin := [u \in Users |-> fin[u] \/ u \in queue \/ u = deferred];
    queue := {};
    deferred := 0;
    freed := TRUE;
D9: await refs = {};                \* config_detach()
    gone := TRUE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "3b09edc4" /\ chksum(tla) = "904b2a60")
CONSTANT defaultInitValue
VARIABLES dying, limit, suspended, queue, deferred, hw, busy, fin, inside, 
          revoked, detaching, commit, refs, handlers, freed, gone, bad, pc, 
          stack

(* define statement *)
Safe == ~bad
NoRefs == freed => refs = {}
Ends == <>[](\A p \in Users \cup Openers \cup {100} : pc[p] = "Done")

VARIABLES b, cur, n

vars == << dying, limit, suspended, queue, deferred, hw, busy, fin, inside, 
           revoked, detaching, commit, refs, handlers, freed, gone, bad, pc, 
           stack, b, cur, n >>

ProcSet == (Users) \cup (Openers) \cup ({200, 201}) \cup {100}

Init == (* Global variables *)
        /\ dying = FALSE
        /\ limit = Max
        /\ suspended = FALSE
        /\ queue = {}
        /\ deferred = 0
        /\ hw = {}
        /\ busy = 0
        /\ fin = [u \in Users |-> FALSE]
        /\ inside = {}
        /\ revoked = FALSE
        /\ detaching = FALSE
        /\ commit = FALSE
        /\ refs = {}
        /\ handlers = 0
        /\ freed = FALSE
        /\ gone = FALSE
        /\ bad = FALSE
        (* Procedure start *)
        /\ b = [ self \in ProcSet |-> defaultInitValue]
        /\ cur = [ self \in ProcSet |-> 0]
        (* Process user *)
        /\ n = [self \in Users |-> 0]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in Users -> "U1"
                                        [] self \in Openers -> "O0"
                                        [] self \in {200, 201} -> "H1"
                                        [] self = 100 -> "D0"]

K1(self) == /\ pc[self] = "K1"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF b[self] # 0
                  THEN /\ queue' = (queue \cup {b[self]})
                  ELSE /\ TRUE
                       /\ queue' = queue
            /\ IF busy > 0
                  THEN /\ busy' = 2
                       /\ pc' = [pc EXCEPT ![self] = "K5"]
                  ELSE /\ busy' = 1
                       /\ pc' = [pc EXCEPT ![self] = "K2"]
            /\ UNCHANGED << dying, limit, suspended, deferred, hw, fin, inside, 
                            revoked, detaching, commit, refs, handlers, freed, 
                            gone, stack, b, cur, n >>

K2(self) == /\ pc[self] = "K2"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF deferred # 0
                  THEN /\ cur' = [cur EXCEPT ![self] = deferred]
                       /\ deferred' = 0
                       /\ pc' = [pc EXCEPT ![self] = "K3"]
                       /\ UNCHANGED << queue, busy >>
                  ELSE /\ IF queue # {}
                             THEN /\ \E x \in queue:
                                       /\ cur' = [cur EXCEPT ![self] = x]
                                       /\ queue' = queue \ {x}
                                  /\ pc' = [pc EXCEPT ![self] = "K3"]
                                  /\ busy' = busy
                             ELSE /\ cur' = [cur EXCEPT ![self] = 0]
                                  /\ busy' = busy - 1
                                  /\ IF busy' = 0
                                        THEN /\ pc' = [pc EXCEPT ![self] = "K5"]
                                        ELSE /\ pc' = [pc EXCEPT ![self] = "K2"]
                                  /\ queue' = queue
                       /\ UNCHANGED deferred
            /\ UNCHANGED << dying, limit, suspended, hw, fin, inside, revoked, 
                            detaching, commit, refs, handlers, freed, gone, 
                            stack, b, n >>

K3(self) == /\ pc[self] = "K3"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF cur[self] # 0
                  THEN /\ IF dying /\ Fail
                             THEN /\ fin' = [fin EXCEPT ![cur[self]] = TRUE]
                                  /\ pc' = [pc EXCEPT ![self] = "K2"]
                                  /\ hw' = hw
                             ELSE /\ IF Cardinality(hw) < limit /\ ~suspended
                                        THEN /\ hw' = (hw \cup {cur[self]})
                                             /\ pc' = [pc EXCEPT ![self] = "K2"]
                                        ELSE /\ pc' = [pc EXCEPT ![self] = "K4"]
                                             /\ hw' = hw
                                  /\ fin' = fin
                  ELSE /\ pc' = [pc EXCEPT ![self] = "K2"]
                       /\ UNCHANGED << hw, fin >>
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, busy, 
                            inside, revoked, detaching, commit, refs, handlers, 
                            freed, gone, stack, b, cur, n >>

K4(self) == /\ pc[self] = "K4"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ deferred' = cur[self]
            /\ cur' = [cur EXCEPT ![self] = 0]
            /\ busy' = busy - 1
            /\ IF busy' # 0
                  THEN /\ pc' = [pc EXCEPT ![self] = "K2"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "K5"]
            /\ UNCHANGED << dying, limit, suspended, queue, hw, fin, inside, 
                            revoked, detaching, commit, refs, handlers, freed, 
                            gone, stack, b, n >>

K5(self) == /\ pc[self] = "K5"
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ cur' = [cur EXCEPT ![self] = Head(stack[self]).cur]
            /\ b' = [b EXCEPT ![self] = Head(stack[self]).b]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, inside, revoked, detaching, commit, refs, 
                            handlers, freed, gone, bad, n >>

start(self) == K1(self) \/ K2(self) \/ K3(self) \/ K4(self) \/ K5(self)

U1(self) == /\ pc[self] = "U1"
            /\ IF n[self] < Rounds
                  THEN /\ IF revoked
                             THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                                  /\ UNCHANGED << fin, inside, stack, b, cur >>
                             ELSE /\ inside' = (inside \cup {self})
                                  /\ fin' = [fin EXCEPT ![self] = FALSE]
                                  /\ /\ b' = [b EXCEPT ![self] = self]
                                     /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "start",
                                                                              pc        |->  "U2",
                                                                              cur       |->  cur[self],
                                                                              b         |->  b[self] ] >>
                                                                          \o stack[self]]
                                  /\ cur' = [cur EXCEPT ![self] = 0]
                                  /\ pc' = [pc EXCEPT ![self] = "K1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << fin, inside, stack, b, cur >>
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            revoked, detaching, commit, refs, handlers, freed, 
                            gone, bad, n >>

U2(self) == /\ pc[self] = "U2"
            /\ fin[self]
            /\ inside' = inside \ {self}
            /\ n' = [n EXCEPT ![self] = n[self] + 1]
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, revoked, detaching, commit, refs, handlers, 
                            freed, gone, bad, stack, b, cur >>

user(self) == U1(self) \/ U2(self)

O0(self) == /\ pc[self] = "O0"
            /\ IF OpenIo /\ ~revoked
                  THEN /\ inside' = (inside \cup {self})
                  ELSE /\ TRUE
                       /\ UNCHANGED inside
            /\ pc' = [pc EXCEPT ![self] = "O1"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, revoked, detaching, commit, refs, handlers, 
                            freed, gone, bad, stack, b, cur, n >>

O1(self) == /\ pc[self] = "O1"
            /\ IF Hold
                  THEN /\ ~detaching \/ commit
                       /\ IF commit \/ gone
                             THEN /\ pc' = [pc EXCEPT ![self] = "O5"]
                                  /\ refs' = refs
                             ELSE /\ refs' = (refs \cup {self})
                                  /\ pc' = [pc EXCEPT ![self] = "O2"]
                  ELSE /\ IF gone
                             THEN /\ pc' = [pc EXCEPT ![self] = "O5"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "O2"]
                       /\ refs' = refs
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, inside, revoked, detaching, commit, handlers, 
                            freed, gone, bad, stack, b, cur, n >>

O2(self) == /\ pc[self] = "O2"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "O3"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, inside, revoked, detaching, commit, refs, 
                            handlers, freed, gone, stack, b, cur, n >>

O3(self) == /\ pc[self] = "O3"
            /\ IF freed
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "O4"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, inside, revoked, detaching, commit, refs, 
                            handlers, freed, gone, stack, b, cur, n >>

O4(self) == /\ pc[self] = "O4"
            /\ refs' = refs \ {self}
            /\ pc' = [pc EXCEPT ![self] = "O5"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, inside, revoked, detaching, commit, handlers, 
                            freed, gone, bad, stack, b, cur, n >>

O5(self) == /\ pc[self] = "O5"
            /\ inside' = inside \ {self}
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, revoked, detaching, commit, refs, handlers, 
                            freed, gone, bad, stack, b, cur, n >>

opener(self) == O0(self) \/ O1(self) \/ O2(self) \/ O3(self) \/ O4(self)
                   \/ O5(self)

H1(self) == /\ pc[self] = "H1"
            /\ hw # {}
            /\ \E r \in hw:
                 /\ fin' = [fin EXCEPT ![r] = TRUE]
                 /\ hw' = hw \ {r}
                 /\ handlers' = handlers + 1
            /\ /\ b' = [b EXCEPT ![self] = 0]
               /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "start",
                                                        pc        |->  "H2",
                                                        cur       |->  cur[self],
                                                        b         |->  b[self] ] >>
                                                    \o stack[self]]
            /\ cur' = [cur EXCEPT ![self] = 0]
            /\ pc' = [pc EXCEPT ![self] = "K1"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, busy, 
                            inside, revoked, detaching, commit, refs, freed, 
                            gone, bad, n >>

H2(self) == /\ pc[self] = "H2"
            /\ handlers' = handlers - 1
            /\ pc' = [pc EXCEPT ![self] = "H1"]
            /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, 
                            fin, inside, revoked, detaching, commit, refs, 
                            freed, gone, bad, stack, b, cur, n >>

handler(self) == H1(self) \/ H2(self)

D0 == /\ pc[100] = "D0"
      /\ \/ /\ suspended' = TRUE
         \/ /\ TRUE
            /\ UNCHANGED suspended
      /\ pc' = [pc EXCEPT ![100] = "D1"]
      /\ UNCHANGED << dying, limit, queue, deferred, hw, busy, fin, inside, 
                      revoked, detaching, commit, refs, handlers, freed, gone, 
                      bad, stack, b, cur, n >>

D1 == /\ pc[100] = "D1"
      /\ detaching' = TRUE
      /\ pc' = [pc EXCEPT ![100] = "D2"]
      /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, fin, 
                      inside, revoked, commit, refs, handlers, freed, gone, 
                      bad, stack, b, cur, n >>

D2 == /\ pc[100] = "D2"
      /\ IF Fail
            THEN /\ dying' = TRUE
                 /\ limit' = limit
            ELSE /\ limit' = 0
                 /\ dying' = dying
      /\ IF Kick
            THEN /\ /\ b' = [b EXCEPT ![100] = 0]
                    /\ stack' = [stack EXCEPT ![100] = << [ procedure |->  "start",
                                                            pc        |->  "D3",
                                                            cur       |->  cur[100],
                                                            b         |->  b[100] ] >>
                                                        \o stack[100]]
                 /\ cur' = [cur EXCEPT ![100] = 0]
                 /\ pc' = [pc EXCEPT ![100] = "K1"]
            ELSE /\ pc' = [pc EXCEPT ![100] = "D3"]
                 /\ UNCHANGED << stack, b, cur >>
      /\ UNCHANGED << suspended, queue, deferred, hw, busy, fin, inside, 
                      revoked, detaching, commit, refs, handlers, freed, gone, 
                      bad, n >>

D3 == /\ pc[100] = "D3"
      /\ hw = {}
      /\ pc' = [pc EXCEPT ![100] = "D4"]
      /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, fin, 
                      inside, revoked, detaching, commit, refs, handlers, 
                      freed, gone, bad, stack, b, cur, n >>

D4 == /\ pc[100] = "D4"
      /\ ~Barrier \/ handlers = 0
      /\ IF Order = "free"
            THEN /\ fin' = [u \in Users |-> fin[u] \/ u \in queue \/ u = deferred]
                 /\ queue' = {}
                 /\ deferred' = 0
                 /\ freed' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED << queue, deferred, fin, freed >>
      /\ pc' = [pc EXCEPT ![100] = "D5"]
      /\ UNCHANGED << dying, limit, suspended, hw, busy, inside, revoked, 
                      detaching, commit, refs, handlers, gone, bad, stack, b, 
                      cur, n >>

D5 == /\ pc[100] = "D5"
      /\ commit' = TRUE
      /\ pc' = [pc EXCEPT ![100] = "D6"]
      /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, fin, 
                      inside, revoked, detaching, refs, handlers, freed, gone, 
                      bad, stack, b, cur, n >>

D6 == /\ pc[100] = "D6"
      /\ revoked' = TRUE
      /\ pc' = [pc EXCEPT ![100] = "D7"]
      /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, fin, 
                      inside, detaching, commit, refs, handlers, freed, gone, 
                      bad, stack, b, cur, n >>

D7 == /\ pc[100] = "D7"
      /\ inside = {}
      /\ pc' = [pc EXCEPT ![100] = "D8"]
      /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, fin, 
                      inside, revoked, detaching, commit, refs, handlers, 
                      freed, gone, bad, stack, b, cur, n >>

D8 == /\ pc[100] = "D8"
      /\ fin' = [u \in Users |-> fin[u] \/ u \in queue \/ u = deferred]
      /\ queue' = {}
      /\ deferred' = 0
      /\ freed' = TRUE
      /\ pc' = [pc EXCEPT ![100] = "D9"]
      /\ UNCHANGED << dying, limit, suspended, hw, busy, inside, revoked, 
                      detaching, commit, refs, handlers, gone, bad, stack, b, 
                      cur, n >>

D9 == /\ pc[100] = "D9"
      /\ refs = {}
      /\ gone' = TRUE
      /\ pc' = [pc EXCEPT ![100] = "Done"]
      /\ UNCHANGED << dying, limit, suspended, queue, deferred, hw, busy, fin, 
                      inside, revoked, detaching, commit, refs, handlers, 
                      freed, bad, stack, b, cur, n >>

detach == D0 \/ D1 \/ D2 \/ D3 \/ D4 \/ D5 \/ D6 \/ D7 \/ D8 \/ D9

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == detach
           \/ (\E self \in ProcSet: start(self))
           \/ (\E self \in Users: user(self))
           \/ (\E self \in Openers: opener(self))
           \/ (\E self \in {200, 201}: handler(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Users : WF_vars(user(self)) /\ WF_vars(start(self))
        /\ \A self \in Openers : WF_vars(opener(self))
        /\ \A self \in {200, 201} : WF_vars(handler(self)) /\ WF_vars(start(self))
        /\ WF_vars(detach) /\ WF_vars(start(100))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
