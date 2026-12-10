----------------------------- MODULE WwMutex ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A wound/wait mutex locked with acquire contexts and without, at the
 * same time (ww_mutex_lock, ww_mutex_lock_noctx, ww_mutex_lock_wait
 * and ww_mutex_unlock in sys/external/bsd/drm2/linux/linux_ww_mutex.c).
 *
 * The mutex is unlocked, owned by a thread without a context
 * (WW_OWNED), owned by a context (WW_CTX), or owned by a context with
 * a thread without one waiting (WW_WANTOWN).  A context that finds
 * the mutex owned by another context either backs off, if the owner
 * is older (-EDEADLK), or waits in a tree of waiting contexts; one
 * that finds it owned by itself is told so (-EALREADY).  An unlock by
 * a context hands the mutex to the oldest waiting context; the other
 * unlocks leave it unlocked for whoever comes.
 *
 * Two rules make that whole.  A waiting context that wakes to an
 * unlocked mutex takes it: nothing else is going to hand it over.
 * And a context treats WW_WANTOWN like WW_CTX: the mutex has an owner
 * with a context, to compare itself with.
 *
 * Checked, for contexts of different ages and threads without
 * contexts that lock, lock again (contexts only) and unlock:
 * - one owner at a time, and locking again says -EALREADY (NoAssert);
 * - every thread gets through (Finish): no thread sleeps on a mutex
 *   that is unlocked, and none waits for itself.
 *
 * The labels follow the code.  ww_mutex_lock with a context: L1 the
 * state looked at, with the mutex's internal lock, Lo and Lw the
 * waits for the state to change, Lt ww_mutex_lock_wait.  R1 locking
 * again.  U1 ww_mutex_unlock.  ww_mutex_lock_noctx: N1, Nw.  V1
 * ww_mutex_unlock.
 *
 * WwMutex.cfg is the code (Claim = TRUE, WantOwn = "ctx").  Kept
 * outside the tree, to fail: waiting contexts that wake only for a
 * hand-over (Claim = FALSE), and contexts that wait out WW_WANTOWN
 * before looking at the owner (WantOwn = "wait"); the code as it was
 * is both.
 *
 * Not modelled: more than one mutex (the cycle that -EDEADLK breaks
 * needs two; here a younger context that backs off simply tries
 * again), the interruptible variants, the slow path after backing
 * off, trylock.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Ctx,          \* threads with contexts: numbers, the lower the older
          NoCtx,        \* threads without
          Rounds,
          Claim,        \* a waiting context takes an unlocked mutex
          WantOwn       \* "ctx" or "wait"

None == 0

(* --fair algorithm WwMutex
variables
    state = "U",        \* "U", "O" (WW_OWNED), "C" (WW_CTX), "W" (WW_WANTOWN)
    own = None,
    tree = {},          \* waiting contexts
    holders = 0,
    bad = FALSE;

define
    CtxOwned == state = "C" \/ (state = "W" /\ WantOwn = "ctx")
    Oldest == CHOOSE t \in tree : \A u \in tree : t <= u
end define;

process ctx \in Ctx
variables r = 0;
begin
L0: while r < Rounds do
        r := r + 1;
L1:     if state = "U" then
            state := "C";
            own := self;
        elsif state = "O" then
Lo:         await state # "O";
            goto L1;
        elsif ~CtxOwned then            \* WW_WANTOWN, waited out
Lw:         await state # "W";
            goto L1;
        elsif own < self then           \* an older owner: -EDEADLK
            goto L1;
        else
            tree := tree \cup {self};
Lt:         await (state \in {"C", "W"} /\ own = self) \/
                (Claim /\ state = "U");
            if state = "U" then
                state := "C";
                own := self;
            end if;
            tree := tree \ {self};
        end if;
H1:     holders := holders + 1;
        if holders > 0 /\ own # self then
            bad := TRUE;
        end if;
R1:     if holders # 1 then
            bad := TRUE;                \* two owners
        end if;
        if state = "W" /\ WantOwn = "wait" then
Rw:         await state # "W";          \* waits for itself
        end if;
U1:     holders := holders - 1;
        if state = "C" /\ tree # {} then
            own := Oldest;
        else
            state := "U";
            own := None;
        end if;
    end while;
end process;

process noctx \in NoCtx
variables q = 0;
begin
N0: while q < Rounds do
        q := q + 1;
N1:     if state = "U" then
            state := "O";
            own := self;
        elsif state = "O" then
No:         await state # "O";
            goto N1;
        else
            state := "W";
Nw:         await state # "W";
            goto N1;
        end if;
G1:     holders := holders + 1;
G2:     if holders # 1 then
            bad := TRUE;
        end if;
V1:     holders := holders - 1;
        state := "U";
        own := None;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES state, own, tree, holders, bad, pc

(* define statement *)
CtxOwned == state = "C" \/ (state = "W" /\ WantOwn = "ctx")
Oldest == CHOOSE t \in tree : \A u \in tree : t <= u

VARIABLES r, q

vars == << state, own, tree, holders, bad, pc, r, q >>

ProcSet == (Ctx) \cup (NoCtx)

Init == (* Global variables *)
        /\ state = "U"
        /\ own = None
        /\ tree = {}
        /\ holders = 0
        /\ bad = FALSE
        (* Process ctx *)
        /\ r = [self \in Ctx |-> 0]
        (* Process noctx *)
        /\ q = [self \in NoCtx |-> 0]
        /\ pc = [self \in ProcSet |-> CASE self \in Ctx -> "L0"
                                        [] self \in NoCtx -> "N0"]

L0(self) == /\ pc[self] = "L0"
            /\ IF r[self] < Rounds
                  THEN /\ r' = [r EXCEPT ![self] = r[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "L1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ r' = r
            /\ UNCHANGED << state, own, tree, holders, bad, q >>

L1(self) == /\ pc[self] = "L1"
            /\ IF state = "U"
                  THEN /\ state' = "C"
                       /\ own' = self
                       /\ pc' = [pc EXCEPT ![self] = "H1"]
                       /\ tree' = tree
                  ELSE /\ IF state = "O"
                             THEN /\ pc' = [pc EXCEPT ![self] = "Lo"]
                                  /\ tree' = tree
                             ELSE /\ IF ~CtxOwned
                                        THEN /\ pc' = [pc EXCEPT ![self] = "Lw"]
                                             /\ tree' = tree
                                        ELSE /\ IF own < self
                                                   THEN /\ pc' = [pc EXCEPT ![self] = "L1"]
                                                        /\ tree' = tree
                                                   ELSE /\ tree' = (tree \cup {self})
                                                        /\ pc' = [pc EXCEPT ![self] = "Lt"]
                       /\ UNCHANGED << state, own >>
            /\ UNCHANGED << holders, bad, r, q >>

Lo(self) == /\ pc[self] = "Lo"
            /\ state # "O"
            /\ pc' = [pc EXCEPT ![self] = "L1"]
            /\ UNCHANGED << state, own, tree, holders, bad, r, q >>

Lw(self) == /\ pc[self] = "Lw"
            /\ state # "W"
            /\ pc' = [pc EXCEPT ![self] = "L1"]
            /\ UNCHANGED << state, own, tree, holders, bad, r, q >>

Lt(self) == /\ pc[self] = "Lt"
            /\   (state \in {"C", "W"} /\ own = self) \/
               (Claim /\ state = "U")
            /\ IF state = "U"
                  THEN /\ state' = "C"
                       /\ own' = self
                  ELSE /\ TRUE
                       /\ UNCHANGED << state, own >>
            /\ tree' = tree \ {self}
            /\ pc' = [pc EXCEPT ![self] = "H1"]
            /\ UNCHANGED << holders, bad, r, q >>

H1(self) == /\ pc[self] = "H1"
            /\ holders' = holders + 1
            /\ IF holders' > 0 /\ own # self
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "R1"]
            /\ UNCHANGED << state, own, tree, r, q >>

R1(self) == /\ pc[self] = "R1"
            /\ IF holders # 1
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ IF state = "W" /\ WantOwn = "wait"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Rw"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << state, own, tree, holders, r, q >>

Rw(self) == /\ pc[self] = "Rw"
            /\ state # "W"
            /\ pc' = [pc EXCEPT ![self] = "U1"]
            /\ UNCHANGED << state, own, tree, holders, bad, r, q >>

U1(self) == /\ pc[self] = "U1"
            /\ holders' = holders - 1
            /\ IF state = "C" /\ tree # {}
                  THEN /\ own' = Oldest
                       /\ state' = state
                  ELSE /\ state' = "U"
                       /\ own' = None
            /\ pc' = [pc EXCEPT ![self] = "L0"]
            /\ UNCHANGED << tree, bad, r, q >>

ctx(self) == L0(self) \/ L1(self) \/ Lo(self) \/ Lw(self) \/ Lt(self)
                \/ H1(self) \/ R1(self) \/ Rw(self) \/ U1(self)

N0(self) == /\ pc[self] = "N0"
            /\ IF q[self] < Rounds
                  THEN /\ q' = [q EXCEPT ![self] = q[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "N1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ q' = q
            /\ UNCHANGED << state, own, tree, holders, bad, r >>

N1(self) == /\ pc[self] = "N1"
            /\ IF state = "U"
                  THEN /\ state' = "O"
                       /\ own' = self
                       /\ pc' = [pc EXCEPT ![self] = "G1"]
                  ELSE /\ IF state = "O"
                             THEN /\ pc' = [pc EXCEPT ![self] = "No"]
                                  /\ state' = state
                             ELSE /\ state' = "W"
                                  /\ pc' = [pc EXCEPT ![self] = "Nw"]
                       /\ own' = own
            /\ UNCHANGED << tree, holders, bad, r, q >>

No(self) == /\ pc[self] = "No"
            /\ state # "O"
            /\ pc' = [pc EXCEPT ![self] = "N1"]
            /\ UNCHANGED << state, own, tree, holders, bad, r, q >>

Nw(self) == /\ pc[self] = "Nw"
            /\ state # "W"
            /\ pc' = [pc EXCEPT ![self] = "N1"]
            /\ UNCHANGED << state, own, tree, holders, bad, r, q >>

G1(self) == /\ pc[self] = "G1"
            /\ holders' = holders + 1
            /\ pc' = [pc EXCEPT ![self] = "G2"]
            /\ UNCHANGED << state, own, tree, bad, r, q >>

G2(self) == /\ pc[self] = "G2"
            /\ IF holders # 1
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "V1"]
            /\ UNCHANGED << state, own, tree, holders, r, q >>

V1(self) == /\ pc[self] = "V1"
            /\ holders' = holders - 1
            /\ state' = "U"
            /\ own' = None
            /\ pc' = [pc EXCEPT ![self] = "N0"]
            /\ UNCHANGED << tree, bad, r, q >>

noctx(self) == N0(self) \/ N1(self) \/ No(self) \/ Nw(self) \/ G1(self)
                  \/ G2(self) \/ V1(self)

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == (\E self \in Ctx: ctx(self))
           \/ (\E self \in NoCtx: noctx(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION

NoAssert == ~bad

Finish == <>(\A t \in Ctx \cup NoCtx : pc[t] = "Done")

=============================================================================
