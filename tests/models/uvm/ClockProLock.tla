---------------------------- MODULE ClockProLock ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The locks of the CLOCK-Pro page daemon policy
 * (sys/uvm/uvm_pdpolicy_clockpro.c) where a page's reference bit is
 * moved from the pmap to the page, clockpro_movereferencebit(): the
 * policy's lock, the pages' locks and their owners' locks, taken by
 *
 * - a fault, which holds the lock of the object it faults on, shared
 *   or exclusive, and hands a page to the policy (uvm_pageunlock(),
 *   uvmpdpol_pagerealize()): the policy's lock, then the page's, and
 *   then, as the queue of new pages is rotated, another page's
 *   reference bit is moved;
 * - the page daemon, which looks for a victim
 *   (uvmpdpol_selectvictim(): the policy's lock, the page's, then,
 *   with the policy's lock released, its owner's, for which it may
 *   sleep) and whose hands move reference bits as well;
 * - anyone taking two pages' locks in the order of their addresses
 *   (uvm_pagelock2()).
 *
 * Checked: no deadlock; no thread takes a lock it holds; the policy's
 * lock is never taken with a page's lock held; nobody sleeps for an
 * owner's lock holding the policy's lock or a page's, nor, but for
 * the page daemon, holding another owner's (the assertions in the
 * macros); every thread finishes with all locks released (LocksFree,
 * AllDone).
 *
 * The labels follow the code: F0 the fault's own lock, F1-F2
 * uvmpdpol_pagerealize(), F3 clockpro___newqrotate(), M0-M3
 * clockpro_movereferencebit() with uvmpd_tryownerlock() (M1), D1-D8
 * uvmpdpol_selectvictim() with uvmpd_trylockowner() (D4-D5), P0-P3
 * uvm_pagelock2().
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Pages,        \* pages on the policy's queues
          SameObject,   \* those of them that belong to the first object
          Faulters,     \* threads taking a fault
          Rounds,       \* how often the page daemon looks
          PairLo, PairHi \* the two pages uvm_pagelock2() is called for

\* Two objects; the pages of SameObject belong to the first.
Objects == {"x", "y"}
Owner == [p \in Pages |-> IF p \in SameObject THEN "x" ELSE "y"]

Free == "free"
Daemon == "daemon"
Pairer == "pairer"
Procs == Faulters \cup {Daemon, Pairer}

(* --algorithm ClockProLock
variables
    plock = Free,                           \* clockpro.lock
    ilk = [p \in Pages |-> Free],           \* pg->interlock
    obj = [o \in Objects |-> [w |-> Free, r |-> {}]],  \* the owner's lock
    cleared = {};                           \* ghost

define
    HeldInterlocks(me) == {p \in Pages : ilk[p] = me}
    HoldsOwner(me) == \E o \in Objects : obj[o].w = me \/ me \in obj[o].r
end define;

macro policy_lock() begin
    assert plock # self;                 \* locking against myself
    assert HeldInterlocks(self) = {};    \* order: policy, then page
    await plock = Free; plock := self;
end macro;
macro ilock(p) begin
    assert ilk[p] # self;
    await ilk[p] = Free; ilk[p] := self;
end macro;
macro iunlock(p) begin ilk[p] := Free; end macro;
macro owner_sleep(o) begin
    assert obj[o].w # self /\ self \notin obj[o].r; \* against myself
    assert plock # self /\ HeldInterlocks(self) = {};
    assert self = Daemon \/ ~HoldsOwner(self);       \* one owner at a time
    await obj[o].w = Free /\ obj[o].r = {}; obj[o].w := self;
end macro;

procedure rotate(q)
variables mine = FALSE, ok = FALSE;
begin

        \* clockpro_movereferencebit(q, false): the policy's lock stays
        \* held; the page's lock and its owner's are tried, never
        \* waited for.
M0:     if ilk[q] # Free then               \* mutex_tryenter()
            goto M9;
        else
            ilk[q] := self;
        end if;
M1:     if obj[Owner[q]].w = self then
            mine := FALSE; ok := TRUE;      \* rw_write_held(): ours
        elsif obj[Owner[q]].w = Free /\ obj[Owner[q]].r = {} then
            obj[Owner[q]].w := self;        \* rw_tryenter(RW_WRITER)
            mine := TRUE; ok := TRUE;
        else
            mine := FALSE; ok := FALSE;     \* lockfail: next time
        end if;
M2:     iunlock(q);
M3:     if ok then
            cleared := cleared \cup {q};    \* pmap_clear_reference()
            if mine then obj[Owner[q]].w := Free; end if;
        end if;

M9:     return;
end procedure;

\* A fault: its object locked, it hands a page to the policy
\* (uvm_pageunlock() -> uvmpdpol_pagerealize()).
fair process faulter \in Faulters
variables pg \in Pages, rd \in BOOLEAN;
begin
F0:     if rd then                          \* rw_enter() of the fault
            await obj[Owner[pg]].w = Free;
            obj[Owner[pg]].r := obj[Owner[pg]].r \cup {self};
        else
            await obj[Owner[pg]].w = Free /\ obj[Owner[pg]].r = {};
            obj[Owner[pg]].w := self;
        end if;
F1:     policy_lock();                      \* uvmpdpol_pagerealize()
F2:     ilock(pg);
F3:     either skip;                        \* clockpro___newqrotate()
        or with o \in Pages \ {pg} do call rotate(o); end with;
        end either;
F4:     iunlock(pg);
F5:     plock := Free;
F6:     if rd then obj[Owner[pg]].r := obj[Owner[pg]].r \ {self};
        else obj[Owner[pg]].w := Free; end if;
end process;

\* The page daemon: the search for a victim (uvmpdpol_selectvictim()),
\* whose hands also move reference bits.
fair process daemon \in {Daemon}
variables n = 0, v \in Pages;
begin
D0:     while n < Rounds do
            n := n + 1;
            with p \in Pages do v := p; end with;
D1:         policy_lock();
D2:         either
                with o \in Pages do call rotate(o); end with;
D2a:            plock := Free;
            or
                ilock(v);
D3:             plock := Free;
D4:             if obj[Owner[v]].w = Free /\ obj[Owner[v]].r = {} then
                    obj[Owner[v]].w := self; iunlock(v);
                else
                    iunlock(v);
D5:                 owner_sleep(Owner[v]);  \* uvmpd_trylockowner()
                end if;
D6:             ilock(v);
D7:             iunlock(v);
D8:             obj[Owner[v]].w := Free;
            end either;
        end while;
end process;

\* uvm_pagelock2(): two pages' locks, in the order of their addresses,
\* by someone who holds nothing of the policy's.
fair process pairer \in {Pairer}
begin
P0:     ilock(PairLo);
P1:     ilock(PairHi);
P2:     iunlock(PairHi);
P3:     iunlock(PairLo);
end process;
end algorithm; *)
\* BEGIN TRANSLATION
CONSTANT defaultInitValue
VARIABLES plock, ilk, obj, cleared, pc, stack

(* define statement *)
HeldInterlocks(me) == {p \in Pages : ilk[p] = me}
HoldsOwner(me) == \E o \in Objects : obj[o].w = me \/ me \in obj[o].r

VARIABLES q, mine, ok, pg, rd, n, v

vars == << plock, ilk, obj, cleared, pc, stack, q, mine, ok, pg, rd, n, v >>

ProcSet == (Faulters) \cup ({Daemon}) \cup ({Pairer})

Init == (* Global variables *)
        /\ plock = Free
        /\ ilk = [p \in Pages |-> Free]
        /\ obj = [o \in Objects |-> [w |-> Free, r |-> {}]]
        /\ cleared = {}
        (* Procedure rotate *)
        /\ q = [ self \in ProcSet |-> defaultInitValue]
        /\ mine = [ self \in ProcSet |-> FALSE]
        /\ ok = [ self \in ProcSet |-> FALSE]
        (* Process faulter *)
        /\ pg \in [Faulters -> Pages]
        /\ rd \in [Faulters -> BOOLEAN]
        (* Process daemon *)
        /\ n = [self \in {Daemon} |-> 0]
        /\ v \in [{Daemon} -> Pages]
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self \in Faulters -> "F0"
                                        [] self \in {Daemon} -> "D0"
                                        [] self \in {Pairer} -> "P0"]

M0(self) == /\ pc[self] = "M0"
            /\ IF ilk[q[self]] # Free
                  THEN /\ pc' = [pc EXCEPT ![self] = "M9"]
                       /\ ilk' = ilk
                  ELSE /\ ilk' = [ilk EXCEPT ![q[self]] = self]
                       /\ pc' = [pc EXCEPT ![self] = "M1"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

M1(self) == /\ pc[self] = "M1"
            /\ IF obj[Owner[q[self]]].w = self
                  THEN /\ mine' = [mine EXCEPT ![self] = FALSE]
                       /\ ok' = [ok EXCEPT ![self] = TRUE]
                       /\ obj' = obj
                  ELSE /\ IF obj[Owner[q[self]]].w = Free /\ obj[Owner[q[self]]].r = {}
                             THEN /\ obj' = [obj EXCEPT ![Owner[q[self]]].w = self]
                                  /\ mine' = [mine EXCEPT ![self] = TRUE]
                                  /\ ok' = [ok EXCEPT ![self] = TRUE]
                             ELSE /\ mine' = [mine EXCEPT ![self] = FALSE]
                                  /\ ok' = [ok EXCEPT ![self] = FALSE]
                                  /\ obj' = obj
            /\ pc' = [pc EXCEPT ![self] = "M2"]
            /\ UNCHANGED << plock, ilk, cleared, stack, q, pg, rd, n, v >>

M2(self) == /\ pc[self] = "M2"
            /\ ilk' = [ilk EXCEPT ![q[self]] = Free]
            /\ pc' = [pc EXCEPT ![self] = "M3"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

M3(self) == /\ pc[self] = "M3"
            /\ IF ok[self]
                  THEN /\ cleared' = (cleared \cup {q[self]})
                       /\ IF mine[self]
                             THEN /\ obj' = [obj EXCEPT ![Owner[q[self]]].w = Free]
                             ELSE /\ TRUE
                                  /\ obj' = obj
                  ELSE /\ TRUE
                       /\ UNCHANGED << obj, cleared >>
            /\ pc' = [pc EXCEPT ![self] = "M9"]
            /\ UNCHANGED << plock, ilk, stack, q, mine, ok, pg, rd, n, v >>

M9(self) == /\ pc[self] = "M9"
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ mine' = [mine EXCEPT ![self] = Head(stack[self]).mine]
            /\ ok' = [ok EXCEPT ![self] = Head(stack[self]).ok]
            /\ q' = [q EXCEPT ![self] = Head(stack[self]).q]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << plock, ilk, obj, cleared, pg, rd, n, v >>

rotate(self) == M0(self) \/ M1(self) \/ M2(self) \/ M3(self) \/ M9(self)

F0(self) == /\ pc[self] = "F0"
            /\ IF rd[self]
                  THEN /\ obj[Owner[pg[self]]].w = Free
                       /\ obj' = [obj EXCEPT ![Owner[pg[self]]].r = obj[Owner[pg[self]]].r \cup {self}]
                  ELSE /\ obj[Owner[pg[self]]].w = Free /\ obj[Owner[pg[self]]].r = {}
                       /\ obj' = [obj EXCEPT ![Owner[pg[self]]].w = self]
            /\ pc' = [pc EXCEPT ![self] = "F1"]
            /\ UNCHANGED << plock, ilk, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

F1(self) == /\ pc[self] = "F1"
            /\ Assert(plock # self, 
                      "Failure of assertion at line 71, column 5 of macro called at line 128, column 9.")
            /\ Assert(HeldInterlocks(self) = {}, 
                      "Failure of assertion at line 72, column 5 of macro called at line 128, column 9.")
            /\ plock = Free
            /\ plock' = self
            /\ pc' = [pc EXCEPT ![self] = "F2"]
            /\ UNCHANGED << ilk, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

F2(self) == /\ pc[self] = "F2"
            /\ Assert(ilk[pg[self]] # self, 
                      "Failure of assertion at line 76, column 5 of macro called at line 129, column 9.")
            /\ ilk[pg[self]] = Free
            /\ ilk' = [ilk EXCEPT ![pg[self]] = self]
            /\ pc' = [pc EXCEPT ![self] = "F3"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

F3(self) == /\ pc[self] = "F3"
            /\ \/ /\ TRUE
                  /\ pc' = [pc EXCEPT ![self] = "F4"]
                  /\ UNCHANGED <<stack, q, mine, ok>>
               \/ /\ \E o \in Pages \ {pg[self]}:
                       /\ /\ q' = [q EXCEPT ![self] = o]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "rotate",
                                                                   pc        |->  "F4",
                                                                   mine      |->  mine[self],
                                                                   ok        |->  ok[self],
                                                                   q         |->  q[self] ] >>
                                                               \o stack[self]]
                       /\ mine' = [mine EXCEPT ![self] = FALSE]
                       /\ ok' = [ok EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "M0"]
            /\ UNCHANGED << plock, ilk, obj, cleared, pg, rd, n, v >>

F4(self) == /\ pc[self] = "F4"
            /\ ilk' = [ilk EXCEPT ![pg[self]] = Free]
            /\ pc' = [pc EXCEPT ![self] = "F5"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

F5(self) == /\ pc[self] = "F5"
            /\ plock' = Free
            /\ pc' = [pc EXCEPT ![self] = "F6"]
            /\ UNCHANGED << ilk, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

F6(self) == /\ pc[self] = "F6"
            /\ IF rd[self]
                  THEN /\ obj' = [obj EXCEPT ![Owner[pg[self]]].r = obj[Owner[pg[self]]].r \ {self}]
                  ELSE /\ obj' = [obj EXCEPT ![Owner[pg[self]]].w = Free]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << plock, ilk, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

faulter(self) == F0(self) \/ F1(self) \/ F2(self) \/ F3(self) \/ F4(self)
                    \/ F5(self) \/ F6(self)

D0(self) == /\ pc[self] = "D0"
            /\ IF n[self] < Rounds
                  THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                       /\ \E p \in Pages:
                            v' = [v EXCEPT ![self] = p]
                       /\ pc' = [pc EXCEPT ![self] = "D1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << n, v >>
            /\ UNCHANGED << plock, ilk, obj, cleared, stack, q, mine, ok, pg, 
                            rd >>

D1(self) == /\ pc[self] = "D1"
            /\ Assert(plock # self, 
                      "Failure of assertion at line 71, column 5 of macro called at line 147, column 13.")
            /\ Assert(HeldInterlocks(self) = {}, 
                      "Failure of assertion at line 72, column 5 of macro called at line 147, column 13.")
            /\ plock = Free
            /\ plock' = self
            /\ pc' = [pc EXCEPT ![self] = "D2"]
            /\ UNCHANGED << ilk, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

D2(self) == /\ pc[self] = "D2"
            /\ \/ /\ \E o \in Pages:
                       /\ /\ q' = [q EXCEPT ![self] = o]
                          /\ stack' = [stack EXCEPT ![self] = << [ procedure |->  "rotate",
                                                                   pc        |->  "D2a",
                                                                   mine      |->  mine[self],
                                                                   ok        |->  ok[self],
                                                                   q         |->  q[self] ] >>
                                                               \o stack[self]]
                       /\ mine' = [mine EXCEPT ![self] = FALSE]
                       /\ ok' = [ok EXCEPT ![self] = FALSE]
                       /\ pc' = [pc EXCEPT ![self] = "M0"]
                  /\ ilk' = ilk
               \/ /\ Assert(ilk[v[self]] # self, 
                            "Failure of assertion at line 76, column 5 of macro called at line 152, column 17.")
                  /\ ilk[v[self]] = Free
                  /\ ilk' = [ilk EXCEPT ![v[self]] = self]
                  /\ pc' = [pc EXCEPT ![self] = "D3"]
                  /\ UNCHANGED <<stack, q, mine, ok>>
            /\ UNCHANGED << plock, obj, cleared, pg, rd, n, v >>

D2a(self) == /\ pc[self] = "D2a"
             /\ plock' = Free
             /\ pc' = [pc EXCEPT ![self] = "D0"]
             /\ UNCHANGED << ilk, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                             v >>

D3(self) == /\ pc[self] = "D3"
            /\ plock' = Free
            /\ pc' = [pc EXCEPT ![self] = "D4"]
            /\ UNCHANGED << ilk, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

D4(self) == /\ pc[self] = "D4"
            /\ IF obj[Owner[v[self]]].w = Free /\ obj[Owner[v[self]]].r = {}
                  THEN /\ obj' = [obj EXCEPT ![Owner[v[self]]].w = self]
                       /\ ilk' = [ilk EXCEPT ![v[self]] = Free]
                       /\ pc' = [pc EXCEPT ![self] = "D6"]
                  ELSE /\ ilk' = [ilk EXCEPT ![v[self]] = Free]
                       /\ pc' = [pc EXCEPT ![self] = "D5"]
                       /\ obj' = obj
            /\ UNCHANGED << plock, cleared, stack, q, mine, ok, pg, rd, n, v >>

D5(self) == /\ pc[self] = "D5"
            /\ Assert(obj[(Owner[v[self]])].w # self /\ self \notin obj[(Owner[v[self]])].r, 
                      "Failure of assertion at line 81, column 5 of macro called at line 158, column 21.")
            /\ Assert(plock # self /\ HeldInterlocks(self) = {}, 
                      "Failure of assertion at line 82, column 5 of macro called at line 158, column 21.")
            /\ Assert(self = Daemon \/ ~HoldsOwner(self), 
                      "Failure of assertion at line 83, column 5 of macro called at line 158, column 21.")
            /\ obj[(Owner[v[self]])].w = Free /\ obj[(Owner[v[self]])].r = {}
            /\ obj' = [obj EXCEPT ![(Owner[v[self]])].w = self]
            /\ pc' = [pc EXCEPT ![self] = "D6"]
            /\ UNCHANGED << plock, ilk, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

D6(self) == /\ pc[self] = "D6"
            /\ Assert(ilk[v[self]] # self, 
                      "Failure of assertion at line 76, column 5 of macro called at line 160, column 17.")
            /\ ilk[v[self]] = Free
            /\ ilk' = [ilk EXCEPT ![v[self]] = self]
            /\ pc' = [pc EXCEPT ![self] = "D7"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

D7(self) == /\ pc[self] = "D7"
            /\ ilk' = [ilk EXCEPT ![v[self]] = Free]
            /\ pc' = [pc EXCEPT ![self] = "D8"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

D8(self) == /\ pc[self] = "D8"
            /\ obj' = [obj EXCEPT ![Owner[v[self]]].w = Free]
            /\ pc' = [pc EXCEPT ![self] = "D0"]
            /\ UNCHANGED << plock, ilk, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

daemon(self) == D0(self) \/ D1(self) \/ D2(self) \/ D2a(self) \/ D3(self)
                   \/ D4(self) \/ D5(self) \/ D6(self) \/ D7(self)
                   \/ D8(self)

P0(self) == /\ pc[self] = "P0"
            /\ Assert(ilk[PairLo] # self, 
                      "Failure of assertion at line 76, column 5 of macro called at line 171, column 9.")
            /\ ilk[PairLo] = Free
            /\ ilk' = [ilk EXCEPT ![PairLo] = self]
            /\ pc' = [pc EXCEPT ![self] = "P1"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

P1(self) == /\ pc[self] = "P1"
            /\ Assert(ilk[PairHi] # self, 
                      "Failure of assertion at line 76, column 5 of macro called at line 172, column 9.")
            /\ ilk[PairHi] = Free
            /\ ilk' = [ilk EXCEPT ![PairHi] = self]
            /\ pc' = [pc EXCEPT ![self] = "P2"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

P2(self) == /\ pc[self] = "P2"
            /\ ilk' = [ilk EXCEPT ![PairHi] = Free]
            /\ pc' = [pc EXCEPT ![self] = "P3"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

P3(self) == /\ pc[self] = "P3"
            /\ ilk' = [ilk EXCEPT ![PairLo] = Free]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << plock, obj, cleared, stack, q, mine, ok, pg, rd, n, 
                            v >>

pairer(self) == P0(self) \/ P1(self) \/ P2(self) \/ P3(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in ProcSet: rotate(self))
           \/ (\E self \in Faulters: faulter(self))
           \/ (\E self \in {Daemon}: daemon(self))
           \/ (\E self \in {Pairer}: pairer(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Faulters : WF_vars(faulter(self)) /\ WF_vars(rotate(self))
        /\ \A self \in {Daemon} : WF_vars(daemon(self)) /\ WF_vars(rotate(self))
        /\ \A self \in {Pairer} : WF_vars(pairer(self))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

LocksFree == (\A self \in Procs : pc[self] = "Done") =>
    /\ plock = Free /\ \A p \in Pages : ilk[p] = Free
    /\ \A o \in Objects : obj[o].w = Free /\ obj[o].r = {}
AllDone == <>(\A self \in Procs : pc[self] = "Done")
=============================================================================
