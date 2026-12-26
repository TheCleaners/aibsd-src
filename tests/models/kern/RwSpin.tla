------------------------------ MODULE RwSpin ------------------------------
(*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The kernel's reader/writer lock (sys/kern/kern_rwlock.c): who comes to a
 * lock that readers hold, or that a writer wants, spins for a while before
 * it sleeps.  A writer that spins sets RW_WRITE_WANTED so that new readers
 * let it in, and is not on the turnstile.
 *
 * The lock word is cnt (readers), wr (the writer), wait (HAS_WAITERS) and
 * want (WRITE_WANTED).  Every compare-and-swap uses the value read before,
 * and the turnstile's chain lock is the variable ts.
 *
 * Checked: readers and writers never have the lock together; the word does
 * not change behind rw_swap() (the assertion in it); the assertions of
 * rw_vector_exit() and rw_downgrade(); everybody gets the lock in the end;
 * at the end the word is clear.
 *
 * Variant, fails:
 *	READERS_LAST = FALSE	the last reader takes for granted that the
 *				sleeper it finds is a writer (the old code)
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS T, Rounds, Spins, READERS_LAST

Free == [cnt |-> 0, wr |-> 0, wait |-> FALSE, want |-> FALSE]

(* --algorithm RwSpin
variables
	w = Free,
	ts = 0,				\* turnstile chain lock
	q = [t \in T |-> "no"],		\* asleep as "R", "W"
	holds = [t \in T |-> "no"];	\* what each thread thinks it has

define
	Sleepers(k) == {t \in T : q[t] = k}
	Held(x) == x.cnt > 0 \/ x.wr # 0
	NeedWait(op, x) == IF op = "R" THEN x.wr # 0 \/ x.want ELSE Held(x)
	Take(op, x, t) == IF op = "R" THEN [x EXCEPT !.cnt = @ + 1]
	    ELSE [x EXCEPT !.wr = t, !.want = FALSE]
	Drop(x, t) == IF x.wr = t THEN [x EXCEPT !.wr = 0]
	    ELSE [x EXCEPT !.cnt = @ - 1]
end define;

fair process thr \in T
variables o = Free, op = "R", n = 0, spin = 0, wasR = FALSE,
    rc = {}, wc = {}, nw = Free;
begin
loop:
	while n < Rounds do
		n := n + 1; o := Free; wasR := FALSE;
		with k \in {"R", "W"} do op := k; end with;
load:		o := w;
try:		if ~NeedWait(op, o) then
			if w = o then
				w := Take(op, o, self);
				holds[self] := op;
				goto crit;
			else
				o := w; goto try;
			end if;
		elsif o.wr = 0 /\ spin < Spins then
			(* Readers have it, or a writer wants it: spin,
			   whether others sleep or not. *)
			spin := spin + 1;
			if op = "W" /\ ~o.want then
				if w = o then
					w := [o EXCEPT !.want = TRUE];
				end if;
			end if;
			goto load;
		end if;
tslock:	await ts = 0; ts := self;
tsload:		o := w;
		if ~NeedWait(op, o) then
			ts := 0; goto try;
		end if;
mark:		if w = o then
			w := [o EXCEPT !.wait = TRUE,
			    !.want = @ \/ op = "W"];
		else
			ts := 0; goto load;
		end if;
block:		q[self] := op; ts := 0;
asleep:		await q[self] = "no";
		spin := 0;
		if op = "R" \/ w.wr = self then
			holds[self] := op;
		else
			goto load;
		end if;

crit:		o := Free; spin := 0;
change:		either
			skip;
		or	(* rw_tryupgrade *)
			await op = "R";
			if w.cnt = 1 /\ w.wr = 0 then
				w := [w EXCEPT !.cnt = 0, !.wr = self];
				holds[self] := "W"; op := "W";
			end if;
		or	(* rw_downgrade *)
			await op = "W";
			goto down;
		end either;
leave:		goto exit;

down:		o := w;
		if ~o.wait then goto downcas; else goto downts; end if;
downcas:	if w = o then
			w := [Free EXCEPT !.cnt = 1];
			holds[self] := "R"; op := "R";
			goto exit;
		else goto down; end if;
downts:		await ts = 0; ts := self;
downq:		rc := Sleepers("R"); wc := Sleepers("W");
		if rc = {} then assert wc # {} /\ w.want /\ w.wait; end if;
		nw := [cnt |-> Cardinality(rc) + 1, wr |-> 0,
		    wait |-> wc # {}, want |-> wc # {}];
downset:	if w = o then
			w := nw; holds[self] := "R"; op := "R";
			q := [t \in T |-> IF t \in rc THEN "no" ELSE q[t]];
			nw := Free; rc := {}; wc := {};
			ts := 0;
		else
			nw := Free; rc := {}; wc := {};
			ts := 0; goto down;
		end if;

exit:		o := w;
		wasR := op = "R";
		holds[self] := "no";
excas:		if Drop(o, self).wait /\ ~Held(Drop(o, self)) then
			goto exts;
		elsif w = o then
			w := Drop(o, self); goto loop;
		else
			o := w; goto excas;
		end if;
exts:		await ts = 0; ts := self;
exload:		o := w; rc := Sleepers("R"); wc := Sleepers("W");
exgive:		assert o.wait;
		if (IF READERS_LAST THEN wc # {} /\ (rc = {} \/ wasR)
		    ELSE rc = {} \/ wasR) then
			assert wc # {}; assert o.want;
			if rc # {} then
				with l \in wc do
					nw := [cnt |-> 0, wr |-> l,
					    wait |-> TRUE,
					    want |-> Cardinality(wc) > 1];
					wc := {l};
				end with;
			else
				nw := [Free EXCEPT !.want = TRUE];
			end if;
			rc := {};
		else
			assert rc # {};
			nw := [cnt |-> Cardinality(rc), wr |-> 0,
			    wait |-> wc # {}, want |-> wc # {}];
			wc := {};
		end if;
swap:		assert w = o;
		w := nw;
		q := [t \in T |-> IF t \in rc \cup wc THEN "no" ELSE q[t]];
		ts := 0; nw := Free; rc := {}; wc := {};
	end while;
end process;
end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES w, ts, q, holds, pc

(* define statement *)
Sleepers(k) == {t \in T : q[t] = k}
Held(x) == x.cnt > 0 \/ x.wr # 0
NeedWait(op, x) == IF op = "R" THEN x.wr # 0 \/ x.want ELSE Held(x)
Take(op, x, t) == IF op = "R" THEN [x EXCEPT !.cnt = @ + 1]
    ELSE [x EXCEPT !.wr = t, !.want = FALSE]
Drop(x, t) == IF x.wr = t THEN [x EXCEPT !.wr = 0]
    ELSE [x EXCEPT !.cnt = @ - 1]

VARIABLES o, op, n, spin, wasR, rc, wc, nw

vars == << w, ts, q, holds, pc, o, op, n, spin, wasR, rc, wc, nw >>

ProcSet == (T)

Init == (* Global variables *)
        /\ w = Free
        /\ ts = 0
        /\ q = [t \in T |-> "no"]
        /\ holds = [t \in T |-> "no"]
        (* Process thr *)
        /\ o = [self \in T |-> Free]
        /\ op = [self \in T |-> "R"]
        /\ n = [self \in T |-> 0]
        /\ spin = [self \in T |-> 0]
        /\ wasR = [self \in T |-> FALSE]
        /\ rc = [self \in T |-> {}]
        /\ wc = [self \in T |-> {}]
        /\ nw = [self \in T |-> Free]
        /\ pc = [self \in ProcSet |-> "loop"]

loop(self) == /\ pc[self] = "loop"
              /\ IF n[self] < Rounds
                    THEN /\ n' = [n EXCEPT ![self] = n[self] + 1]
                         /\ o' = [o EXCEPT ![self] = Free]
                         /\ wasR' = [wasR EXCEPT ![self] = FALSE]
                         /\ \E k \in {"R", "W"}:
                              op' = [op EXCEPT ![self] = k]
                         /\ pc' = [pc EXCEPT ![self] = "load"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                         /\ UNCHANGED << o, op, n, wasR >>
              /\ UNCHANGED << w, ts, q, holds, spin, rc, wc, nw >>

load(self) == /\ pc[self] = "load"
              /\ o' = [o EXCEPT ![self] = w]
              /\ pc' = [pc EXCEPT ![self] = "try"]
              /\ UNCHANGED << w, ts, q, holds, op, n, spin, wasR, rc, wc, nw >>

try(self) == /\ pc[self] = "try"
             /\ IF ~NeedWait(op[self], o[self])
                   THEN /\ IF w = o[self]
                              THEN /\ w' = Take(op[self], o[self], self)
                                   /\ holds' = [holds EXCEPT ![self] = op[self]]
                                   /\ pc' = [pc EXCEPT ![self] = "crit"]
                                   /\ o' = o
                              ELSE /\ o' = [o EXCEPT ![self] = w]
                                   /\ pc' = [pc EXCEPT ![self] = "try"]
                                   /\ UNCHANGED << w, holds >>
                        /\ spin' = spin
                   ELSE /\ IF o[self].wr = 0 /\ spin[self] < Spins
                              THEN /\ spin' = [spin EXCEPT ![self] = spin[self] + 1]
                                   /\ IF op[self] = "W" /\ ~o[self].want
                                         THEN /\ IF w = o[self]
                                                    THEN /\ w' = [o[self] EXCEPT !.want = TRUE]
                                                    ELSE /\ TRUE
                                                         /\ w' = w
                                         ELSE /\ TRUE
                                              /\ w' = w
                                   /\ pc' = [pc EXCEPT ![self] = "load"]
                              ELSE /\ pc' = [pc EXCEPT ![self] = "tslock"]
                                   /\ UNCHANGED << w, spin >>
                        /\ UNCHANGED << holds, o >>
             /\ UNCHANGED << ts, q, op, n, wasR, rc, wc, nw >>

tslock(self) == /\ pc[self] = "tslock"
                /\ ts = 0
                /\ ts' = self
                /\ pc' = [pc EXCEPT ![self] = "tsload"]
                /\ UNCHANGED << w, q, holds, o, op, n, spin, wasR, rc, wc, nw >>

tsload(self) == /\ pc[self] = "tsload"
                /\ o' = [o EXCEPT ![self] = w]
                /\ IF ~NeedWait(op[self], o'[self])
                      THEN /\ ts' = 0
                           /\ pc' = [pc EXCEPT ![self] = "try"]
                      ELSE /\ pc' = [pc EXCEPT ![self] = "mark"]
                           /\ ts' = ts
                /\ UNCHANGED << w, q, holds, op, n, spin, wasR, rc, wc, nw >>

mark(self) == /\ pc[self] = "mark"
              /\ IF w = o[self]
                    THEN /\ w' =  [o[self] EXCEPT !.wait = TRUE,
                                 !.want = @ \/ op[self] = "W"]
                         /\ pc' = [pc EXCEPT ![self] = "block"]
                         /\ ts' = ts
                    ELSE /\ ts' = 0
                         /\ pc' = [pc EXCEPT ![self] = "load"]
                         /\ w' = w
              /\ UNCHANGED << q, holds, o, op, n, spin, wasR, rc, wc, nw >>

block(self) == /\ pc[self] = "block"
               /\ q' = [q EXCEPT ![self] = op[self]]
               /\ ts' = 0
               /\ pc' = [pc EXCEPT ![self] = "asleep"]
               /\ UNCHANGED << w, holds, o, op, n, spin, wasR, rc, wc, nw >>

asleep(self) == /\ pc[self] = "asleep"
                /\ q[self] = "no"
                /\ spin' = [spin EXCEPT ![self] = 0]
                /\ IF op[self] = "R" \/ w.wr = self
                      THEN /\ holds' = [holds EXCEPT ![self] = op[self]]
                           /\ pc' = [pc EXCEPT ![self] = "crit"]
                      ELSE /\ pc' = [pc EXCEPT ![self] = "load"]
                           /\ holds' = holds
                /\ UNCHANGED << w, ts, q, o, op, n, wasR, rc, wc, nw >>

crit(self) == /\ pc[self] = "crit"
              /\ o' = [o EXCEPT ![self] = Free]
              /\ spin' = [spin EXCEPT ![self] = 0]
              /\ pc' = [pc EXCEPT ![self] = "change"]
              /\ UNCHANGED << w, ts, q, holds, op, n, wasR, rc, wc, nw >>

change(self) == /\ pc[self] = "change"
                /\ \/ /\ TRUE
                      /\ pc' = [pc EXCEPT ![self] = "leave"]
                      /\ UNCHANGED <<w, holds, op>>
                   \/ /\ op[self] = "R"
                      /\ IF w.cnt = 1 /\ w.wr = 0
                            THEN /\ w' = [w EXCEPT !.cnt = 0, !.wr = self]
                                 /\ holds' = [holds EXCEPT ![self] = "W"]
                                 /\ op' = [op EXCEPT ![self] = "W"]
                            ELSE /\ TRUE
                                 /\ UNCHANGED << w, holds, op >>
                      /\ pc' = [pc EXCEPT ![self] = "leave"]
                   \/ /\ op[self] = "W"
                      /\ pc' = [pc EXCEPT ![self] = "down"]
                      /\ UNCHANGED <<w, holds, op>>
                /\ UNCHANGED << ts, q, o, n, spin, wasR, rc, wc, nw >>

leave(self) == /\ pc[self] = "leave"
               /\ pc' = [pc EXCEPT ![self] = "exit"]
               /\ UNCHANGED << w, ts, q, holds, o, op, n, spin, wasR, rc, wc, 
                               nw >>

down(self) == /\ pc[self] = "down"
              /\ o' = [o EXCEPT ![self] = w]
              /\ IF ~o'[self].wait
                    THEN /\ pc' = [pc EXCEPT ![self] = "downcas"]
                    ELSE /\ pc' = [pc EXCEPT ![self] = "downts"]
              /\ UNCHANGED << w, ts, q, holds, op, n, spin, wasR, rc, wc, nw >>

downcas(self) == /\ pc[self] = "downcas"
                 /\ IF w = o[self]
                       THEN /\ w' = [Free EXCEPT !.cnt = 1]
                            /\ holds' = [holds EXCEPT ![self] = "R"]
                            /\ op' = [op EXCEPT ![self] = "R"]
                            /\ pc' = [pc EXCEPT ![self] = "exit"]
                       ELSE /\ pc' = [pc EXCEPT ![self] = "down"]
                            /\ UNCHANGED << w, holds, op >>
                 /\ UNCHANGED << ts, q, o, n, spin, wasR, rc, wc, nw >>

downts(self) == /\ pc[self] = "downts"
                /\ ts = 0
                /\ ts' = self
                /\ pc' = [pc EXCEPT ![self] = "downq"]
                /\ UNCHANGED << w, q, holds, o, op, n, spin, wasR, rc, wc, nw >>

downq(self) == /\ pc[self] = "downq"
               /\ rc' = [rc EXCEPT ![self] = Sleepers("R")]
               /\ wc' = [wc EXCEPT ![self] = Sleepers("W")]
               /\ IF rc'[self] = {}
                     THEN /\ Assert(wc'[self] # {} /\ w.want /\ w.wait, 
                                    "Failure of assertion at line 120, column 33.")
                     ELSE /\ TRUE
               /\ nw' = [nw EXCEPT ![self] =   [cnt |-> Cardinality(rc'[self]) + 1, wr |-> 0,
                                             wait |-> wc'[self] # {}, want |-> wc'[self] # {}]]
               /\ pc' = [pc EXCEPT ![self] = "downset"]
               /\ UNCHANGED << w, ts, q, holds, o, op, n, spin, wasR >>

downset(self) == /\ pc[self] = "downset"
                 /\ IF w = o[self]
                       THEN /\ w' = nw[self]
                            /\ holds' = [holds EXCEPT ![self] = "R"]
                            /\ op' = [op EXCEPT ![self] = "R"]
                            /\ q' = [t \in T |-> IF t \in rc[self] THEN "no" ELSE q[t]]
                            /\ nw' = [nw EXCEPT ![self] = Free]
                            /\ rc' = [rc EXCEPT ![self] = {}]
                            /\ wc' = [wc EXCEPT ![self] = {}]
                            /\ ts' = 0
                            /\ pc' = [pc EXCEPT ![self] = "exit"]
                       ELSE /\ nw' = [nw EXCEPT ![self] = Free]
                            /\ rc' = [rc EXCEPT ![self] = {}]
                            /\ wc' = [wc EXCEPT ![self] = {}]
                            /\ ts' = 0
                            /\ pc' = [pc EXCEPT ![self] = "down"]
                            /\ UNCHANGED << w, q, holds, op >>
                 /\ UNCHANGED << o, n, spin, wasR >>

exit(self) == /\ pc[self] = "exit"
              /\ o' = [o EXCEPT ![self] = w]
              /\ wasR' = [wasR EXCEPT ![self] = op[self] = "R"]
              /\ holds' = [holds EXCEPT ![self] = "no"]
              /\ pc' = [pc EXCEPT ![self] = "excas"]
              /\ UNCHANGED << w, ts, q, op, n, spin, rc, wc, nw >>

excas(self) == /\ pc[self] = "excas"
               /\ IF Drop(o[self], self).wait /\ ~Held(Drop(o[self], self))
                     THEN /\ pc' = [pc EXCEPT ![self] = "exts"]
                          /\ UNCHANGED << w, o >>
                     ELSE /\ IF w = o[self]
                                THEN /\ w' = Drop(o[self], self)
                                     /\ pc' = [pc EXCEPT ![self] = "loop"]
                                     /\ o' = o
                                ELSE /\ o' = [o EXCEPT ![self] = w]
                                     /\ pc' = [pc EXCEPT ![self] = "excas"]
                                     /\ w' = w
               /\ UNCHANGED << ts, q, holds, op, n, spin, wasR, rc, wc, nw >>

exts(self) == /\ pc[self] = "exts"
              /\ ts = 0
              /\ ts' = self
              /\ pc' = [pc EXCEPT ![self] = "exload"]
              /\ UNCHANGED << w, q, holds, o, op, n, spin, wasR, rc, wc, nw >>

exload(self) == /\ pc[self] = "exload"
                /\ o' = [o EXCEPT ![self] = w]
                /\ rc' = [rc EXCEPT ![self] = Sleepers("R")]
                /\ wc' = [wc EXCEPT ![self] = Sleepers("W")]
                /\ pc' = [pc EXCEPT ![self] = "exgive"]
                /\ UNCHANGED << w, ts, q, holds, op, n, spin, wasR, nw >>

exgive(self) == /\ pc[self] = "exgive"
                /\ Assert(o[self].wait, 
                          "Failure of assertion at line 145, column 17.")
                /\ IF (IF READERS_LAST THEN wc[self] # {} /\ (rc[self] = {} \/ wasR[self])
                       ELSE rc[self] = {} \/ wasR[self])
                      THEN /\ Assert(wc[self] # {}, 
                                     "Failure of assertion at line 148, column 25.")
                           /\ Assert(o[self].want, 
                                     "Failure of assertion at line 148, column 41.")
                           /\ IF rc[self] # {}
                                 THEN /\ \E l \in wc[self]:
                                           /\ nw' = [nw EXCEPT ![self] =   [cnt |-> 0, wr |-> l,
                                                                         wait |-> TRUE,
                                                                         want |-> Cardinality(wc[self]) > 1]]
                                           /\ wc' = [wc EXCEPT ![self] = {l}]
                                 ELSE /\ nw' = [nw EXCEPT ![self] = [Free EXCEPT !.want = TRUE]]
                                      /\ wc' = wc
                           /\ rc' = [rc EXCEPT ![self] = {}]
                      ELSE /\ Assert(rc[self] # {}, 
                                     "Failure of assertion at line 161, column 25.")
                           /\ nw' = [nw EXCEPT ![self] =   [cnt |-> Cardinality(rc[self]), wr |-> 0,
                                                         wait |-> wc[self] # {}, want |-> wc[self] # {}]]
                           /\ wc' = [wc EXCEPT ![self] = {}]
                           /\ rc' = rc
                /\ pc' = [pc EXCEPT ![self] = "swap"]
                /\ UNCHANGED << w, ts, q, holds, o, op, n, spin, wasR >>

swap(self) == /\ pc[self] = "swap"
              /\ Assert(w = o[self], 
                        "Failure of assertion at line 166, column 17.")
              /\ w' = nw[self]
              /\ q' = [t \in T |-> IF t \in rc[self] \cup wc[self] THEN "no" ELSE q[t]]
              /\ ts' = 0
              /\ nw' = [nw EXCEPT ![self] = Free]
              /\ rc' = [rc EXCEPT ![self] = {}]
              /\ wc' = [wc EXCEPT ![self] = {}]
              /\ pc' = [pc EXCEPT ![self] = "loop"]
              /\ UNCHANGED << holds, o, op, n, spin, wasR >>

thr(self) == loop(self) \/ load(self) \/ try(self) \/ tslock(self)
                \/ tsload(self) \/ mark(self) \/ block(self)
                \/ asleep(self) \/ crit(self) \/ change(self)
                \/ leave(self) \/ down(self) \/ downcas(self)
                \/ downts(self) \/ downq(self) \/ downset(self)
                \/ exit(self) \/ excas(self) \/ exts(self) \/ exload(self)
                \/ exgive(self) \/ swap(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in T: thr(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in T : WF_vars(thr(self))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

Exclusive ==
	\A a, b \in T : a # b /\ holds[a] = "W" => holds[b] = "no"
Writer == \A t \in T : holds[t] = "W" => w.wr = t
CleanEnd == (\A t \in T : pc[t] = "Done") => w = Free
=============================================================================
