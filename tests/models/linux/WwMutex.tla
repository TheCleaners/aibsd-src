------------------------------ MODULE WwMutex ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * Wound/wait mutexes locked with acquire contexts and without, at the
 * same time (ww_mutex_lock, ww_mutex_lock_noctx, ww_mutex_lock_wait,
 * ww_mutex_may_claim, ww_mutex_must_die and ww_mutex_unlock in
 * sys/external/bsd/drm2/linux/linux_ww_mutex.c).
 *
 * A mutex is unlocked, owned by a thread without a context
 * (WW_OWNED), owned by a context (WW_CTX), or owned by a context with
 * a thread without one waiting (WW_WANTOWN).  A context that finds
 * the mutex owned by another context either backs off, if the owner
 * is older (-EDEADLK), or waits in a tree of waiting contexts; one
 * that finds it owned by itself is told so (-EALREADY).  After backing
 * off it unlocks what it holds and waits for the mutex it could not
 * get (ww_mutex_lock_slow), then goes on.
 *
 * Four rules make that whole.
 * - A context treats WW_WANTOWN like WW_CTX: the mutex has an owner
 *   with a context, to compare itself with.
 * - Turns: after a context, the threads waiting without one, if any
 *   (mutex->wwm_nowait > 0: the mutex is left unlocked for them);
 *   after a thread without a context, the oldest waiting context.
 * - A waiting context that wakes to an unlocked mutex takes it, if
 *   no thread without a context waits and it is the oldest waiting
 *   (ww_mutex_may_claim): nothing else is going to hand it over.
 * - A waiting context looks at each new owner: if that is older and
 *   the waiter holds other mutexes, it backs off as it would have on
 *   arrival (ww_mutex_must_die).  The older one may want those next.
 *
 * Checked, for three contexts of different ages over two mutexes (the
 * oldest takes 1 then 2, the middle one 2 then 1, the youngest 1) and
 * a thread without a context on mutex 1:
 * - one owner at a time (NoAssert);
 * - while a thread without a context waits, at most one waiting
 *   context gets the mutex before it (NoStarve);
 * - every thread gets through (Finish): none sleeps on an unlocked
 *   mutex, none waits for itself, and no two wait for each other.
 *
 * The labels follow the code.  ww_mutex_lock with a context: L1 the
 * state looked at, with the mutex's internal lock, Lo and Lw the
 * waits for the state to change, Lt ww_mutex_lock_wait.  R1 locking
 * again.  U1 and B1 ww_mutex_unlock, B1 after -EDEADLK; slow is
 * ww_mutex_lock_slow.  ww_mutex_lock_noctx: N1, Nw.  V1
 * ww_mutex_unlock.
 *
 * WwMutex.cfg is the code (Claim, Die and Fair TRUE, WantOwn "ctx").
 * Kept outside the tree, to fail: waiting contexts that never look
 * at a new owner (Die = FALSE: two wait for each other); no count of
 * the waiters without a context, any woken context takes an unlocked
 * mutex and only a context hands it on (Fair = FALSE: NoStarve);
 * waiting contexts that wake only for a hand-over (Claim = FALSE);
 * contexts that wait out WW_WANTOWN before looking at the owner
 * (WantOwn = "wait").
 *
 * Not modelled: the interruptible variants (a waiter that leaves on a
 * signal), trylock, contexts that arrive at an unlocked mutex ahead
 * of those waiting (allowed, as for any mutex here), more than one
 * thread without a context per mutex.
 *)
EXTENDS Naturals, FiniteSets, Sequences, TLC

CONSTANTS Rounds,
          Claim,        \* ww_mutex_may_claim: a waiting context takes
                        \* an unlocked mutex
          WantOwn,      \* "ctx": case WW_CTX: case WW_WANTOWN: in the
                        \* context lock paths; "wait": WW_WANTOWN waited out
          Die,          \* ww_mutex_must_die, in ww_mutex_lock_wait
          Fair          \* mutex->wwm_nowait: counted, and the turns
                        \* in ww_mutex_unlock

Ctx == {1, 2, 3}        \* threads with contexts: the lower the older
NoCtx == {11}
Mutex == {1, 2}
Plan == [c \in Ctx |-> IF c = 1 THEN <<1, 2>> ELSE IF c = 2 THEN <<2, 1>>
                       ELSE <<1>>]
NMutex == [n \in NoCtx |-> 1]
None == 0

(* --fair algorithm WwMutex
variables
    state = [x \in Mutex |-> "U"],
    own = [x \in Mutex |-> None],
    tree = [x \in Mutex |-> {}],
    nowait = [x \in Mutex |-> 0],
    over = [x \in Mutex |-> 0],
    bad = FALSE;

define
    CtxOwned(x) == state[x] = "C" \/ (state[x] = "W" /\ WantOwn = "ctx")
    Oldest(x) == CHOOSE t \in tree[x] : \A u \in tree[x] : t <= u
    NextM(c, h) == LET i == CHOOSE j \in 1..Len(Plan[c]) :
                        /\ Plan[c][j] \notin h
                        /\ \A k \in 1..(j - 1) : Plan[c][k] \in h
                  IN Plan[c][i]
    Want(c) == {Plan[c][j] : j \in 1..Len(Plan[c])}
end define;

macro ctx_unlock(x) begin
    if Fair then
        if nowait[x] > 0 \/ tree[x] = {} then
            state[x] := "U" || own[x] := None;
        else
            state[x] := "C" || own[x] := Oldest(x);
        end if;
    elsif state[x] = "C" /\ tree[x] # {} then
        own[x] := Oldest(x);
    else
        state[x] := "U" || own[x] := None;
    end if;
end macro;

process ctx \in Ctx
variables r = 0, held = {}, m = 0, slow = FALSE;
begin
A0: while r < Rounds do
        r := r + 1;
A1:     while Want(self) \ held # {} do
            if ~slow then
                m := NextM(self, held);
            end if;
L1:         if state[m] = "U" then
                state[m] := "C" || own[m] := self;
            elsif state[m] = "O" then
Lo:             await state[m] # "O";
                goto L1;
            elsif ~CtxOwned(m) then
Lw:             await state[m] # "W";
                goto L1;
            elsif own[m] < self /\ ~slow then   \* -EDEADLK
                goto B1;
            else
                tree[m] := tree[m] \cup {self};
Lt:             await \/ (CtxOwned(m) /\ own[m] = self)
                      \/ (state[m] = "W" /\ own[m] = self)
                      \/ (Claim /\ state[m] = "U" /\
                          (Fair => nowait[m] = 0 /\ self = Oldest(m)))
                      \/ (Die /\ ~slow /\ held # {} /\ CtxOwned(m) /\
                          own[m] # self /\ own[m] < self);
                tree[m] := tree[m] \ {self};
                if state[m] = "U" then
                    state[m] := "C" || own[m] := self;
                    if nowait[m] > 0 then
                        over[m] := over[m] + 1;
                    end if;
                elsif own[m] = self then
                    if nowait[m] > 0 then
                        over[m] := over[m] + 1;
                    end if;
                else
                    goto B1;                    \* -EDEADLK, from the tree
                end if;
            end if;
H1:         if own[m] # self \/ state[m] \notin {"C", "W"} then
                bad := TRUE;
            end if;
            held := held \cup {m};
            slow := FALSE;
R1:         if state[m] = "W" /\ WantOwn = "wait" then
Rw:             await state[m] # "W";           \* locking again: waits for itself
            end if;
        end while;
U1:     while held # {} do
            with x \in held do
                ctx_unlock(x);
                held := held \ {x};
            end with;
        end while;
    end while;
    goto Done;
B1: while held # {} do
        with x \in held do
            ctx_unlock(x);
            held := held \ {x};
        end with;
    end while;
    slow := TRUE;
    goto A1;
end process;

process noctx \in NoCtx
variables q = 0, st = "";
begin
N0: while q < Rounds do
        q := q + 1;
N1:     if state[NMutex[self]] = "U" then
            state[NMutex[self]] := "O" || own[NMutex[self]] := self;
            goto G1;
        else
            nowait[NMutex[self]] := nowait[NMutex[self]] + 1;
            st := IF state[NMutex[self]] = "C" THEN "W"
                  ELSE state[NMutex[self]];
            state[NMutex[self]] := IF state[NMutex[self]] = "C" THEN "W"
                                   ELSE state[NMutex[self]];
        end if;
Nw:     await state[NMutex[self]] # st;
        if state[NMutex[self]] = "U" then
            state[NMutex[self]] := "O" || own[NMutex[self]] := self;
            nowait[NMutex[self]] := nowait[NMutex[self]] - 1;
            over[NMutex[self]] := 0;
        else
            st := IF state[NMutex[self]] = "C" THEN "W"
                  ELSE state[NMutex[self]];
            state[NMutex[self]] := IF state[NMutex[self]] = "C" THEN "W"
                                   ELSE state[NMutex[self]];
            goto Nw;
        end if;
G1:     if own[NMutex[self]] # self \/ state[NMutex[self]] # "O" then
            bad := TRUE;
        end if;
V1:     if Fair /\ tree[NMutex[self]] # {} then
            state[NMutex[self]] := "C" ||
            own[NMutex[self]] := Oldest(NMutex[self]);
        else
            state[NMutex[self]] := "U" || own[NMutex[self]] := None;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES state, own, tree, nowait, over, bad, pc

(* define statement *)
CtxOwned(x) == state[x] = "C" \/ (state[x] = "W" /\ WantOwn = "ctx")
Oldest(x) == CHOOSE t \in tree[x] : \A u \in tree[x] : t <= u
NextM(c, h) == LET i == CHOOSE j \in 1..Len(Plan[c]) :
                    /\ Plan[c][j] \notin h
                    /\ \A k \in 1..(j - 1) : Plan[c][k] \in h
              IN Plan[c][i]
Want(c) == {Plan[c][j] : j \in 1..Len(Plan[c])}

VARIABLES r, held, m, slow, q, st

vars == << state, own, tree, nowait, over, bad, pc, r, held, m, slow, q, st
        >>

ProcSet == (Ctx) \cup (NoCtx)

Init == (* Global variables *)
        /\ state = [x \in Mutex |-> "U"]
        /\ own = [x \in Mutex |-> None]
        /\ tree = [x \in Mutex |-> {}]
        /\ nowait = [x \in Mutex |-> 0]
        /\ over = [x \in Mutex |-> 0]
        /\ bad = FALSE
        (* Process ctx *)
        /\ r = [self \in Ctx |-> 0]
        /\ held = [self \in Ctx |-> {}]
        /\ m = [self \in Ctx |-> 0]
        /\ slow = [self \in Ctx |-> FALSE]
        (* Process noctx *)
        /\ q = [self \in NoCtx |-> 0]
        /\ st = [self \in NoCtx |-> ""]
        /\ pc = [self \in ProcSet |-> CASE self \in Ctx -> "A0"
                                        [] self \in NoCtx -> "N0"]

A0(self) == /\ pc[self] = "A0"
            /\ IF r[self] < Rounds
                  THEN /\ r' = [r EXCEPT ![self] = r[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "A1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ r' = r
            /\ UNCHANGED << state, own, tree, nowait, over, bad, held, m, slow, 
                            q, st >>

A1(self) == /\ pc[self] = "A1"
            /\ IF Want(self) \ held[self] # {}
                  THEN /\ IF ~slow[self]
                             THEN /\ m' = [m EXCEPT ![self] = NextM(self, held[self])]
                             ELSE /\ TRUE
                                  /\ m' = m
                       /\ pc' = [pc EXCEPT ![self] = "L1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "U1"]
                       /\ m' = m
            /\ UNCHANGED << state, own, tree, nowait, over, bad, r, held, slow, 
                            q, st >>

L1(self) == /\ pc[self] = "L1"
            /\ IF state[m[self]] = "U"
                  THEN /\ /\ own' = [own EXCEPT ![m[self]] = self]
                          /\ state' = [state EXCEPT ![m[self]] = "C"]
                       /\ pc' = [pc EXCEPT ![self] = "H1"]
                       /\ tree' = tree
                  ELSE /\ IF state[m[self]] = "O"
                             THEN /\ pc' = [pc EXCEPT ![self] = "Lo"]
                                  /\ tree' = tree
                             ELSE /\ IF ~CtxOwned(m[self])
                                        THEN /\ pc' = [pc EXCEPT ![self] = "Lw"]
                                             /\ tree' = tree
                                        ELSE /\ IF own[m[self]] < self /\ ~slow[self]
                                                   THEN /\ pc' = [pc EXCEPT ![self] = "B1"]
                                                        /\ tree' = tree
                                                   ELSE /\ tree' = [tree EXCEPT ![m[self]] = tree[m[self]] \cup {self}]
                                                        /\ pc' = [pc EXCEPT ![self] = "Lt"]
                       /\ UNCHANGED << state, own >>
            /\ UNCHANGED << nowait, over, bad, r, held, m, slow, q, st >>

Lo(self) == /\ pc[self] = "Lo"
            /\ state[m[self]] # "O"
            /\ pc' = [pc EXCEPT ![self] = "L1"]
            /\ UNCHANGED << state, own, tree, nowait, over, bad, r, held, m, 
                            slow, q, st >>

Lw(self) == /\ pc[self] = "Lw"
            /\ state[m[self]] # "W"
            /\ pc' = [pc EXCEPT ![self] = "L1"]
            /\ UNCHANGED << state, own, tree, nowait, over, bad, r, held, m, 
                            slow, q, st >>

Lt(self) == /\ pc[self] = "Lt"
            /\ \/ (CtxOwned(m[self]) /\ own[m[self]] = self)
               \/ (state[m[self]] = "W" /\ own[m[self]] = self)
               \/ (Claim /\ state[m[self]] = "U" /\
                   (Fair => nowait[m[self]] = 0 /\ self = Oldest(m[self])))
               \/ (Die /\ ~slow[self] /\ held[self] # {} /\ CtxOwned(m[self]) /\
                   own[m[self]] # self /\ own[m[self]] < self)
            /\ tree' = [tree EXCEPT ![m[self]] = tree[m[self]] \ {self}]
            /\ IF state[m[self]] = "U"
                  THEN /\ /\ own' = [own EXCEPT ![m[self]] = self]
                          /\ state' = [state EXCEPT ![m[self]] = "C"]
                       /\ IF nowait[m[self]] > 0
                             THEN /\ over' = [over EXCEPT ![m[self]] = over[m[self]] + 1]
                             ELSE /\ TRUE
                                  /\ over' = over
                       /\ pc' = [pc EXCEPT ![self] = "H1"]
                  ELSE /\ IF own[m[self]] = self
                             THEN /\ IF nowait[m[self]] > 0
                                        THEN /\ over' = [over EXCEPT ![m[self]] = over[m[self]] + 1]
                                        ELSE /\ TRUE
                                             /\ over' = over
                                  /\ pc' = [pc EXCEPT ![self] = "H1"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "B1"]
                                  /\ over' = over
                       /\ UNCHANGED << state, own >>
            /\ UNCHANGED << nowait, bad, r, held, m, slow, q, st >>

H1(self) == /\ pc[self] = "H1"
            /\ IF own[m[self]] # self \/ state[m[self]] \notin {"C", "W"}
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ held' = [held EXCEPT ![self] = held[self] \cup {m[self]}]
            /\ slow' = [slow EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "R1"]
            /\ UNCHANGED << state, own, tree, nowait, over, r, m, q, st >>

R1(self) == /\ pc[self] = "R1"
            /\ IF state[m[self]] = "W" /\ WantOwn = "wait"
                  THEN /\ pc' = [pc EXCEPT ![self] = "Rw"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "A1"]
            /\ UNCHANGED << state, own, tree, nowait, over, bad, r, held, m, 
                            slow, q, st >>

Rw(self) == /\ pc[self] = "Rw"
            /\ state[m[self]] # "W"
            /\ pc' = [pc EXCEPT ![self] = "A1"]
            /\ UNCHANGED << state, own, tree, nowait, over, bad, r, held, m, 
                            slow, q, st >>

U1(self) == /\ pc[self] = "U1"
            /\ IF held[self] # {}
                  THEN /\ \E x \in held[self]:
                            /\ IF Fair
                                  THEN /\ IF nowait[x] > 0 \/ tree[x] = {}
                                             THEN /\ /\ own' = [own EXCEPT ![x] = None]
                                                     /\ state' = [state EXCEPT ![x] = "U"]
                                             ELSE /\ /\ own' = [own EXCEPT ![x] = Oldest(x)]
                                                     /\ state' = [state EXCEPT ![x] = "C"]
                                  ELSE /\ IF state[x] = "C" /\ tree[x] # {}
                                             THEN /\ own' = [own EXCEPT ![x] = Oldest(x)]
                                                  /\ state' = state
                                             ELSE /\ /\ own' = [own EXCEPT ![x] = None]
                                                     /\ state' = [state EXCEPT ![x] = "U"]
                            /\ held' = [held EXCEPT ![self] = held[self] \ {x}]
                       /\ pc' = [pc EXCEPT ![self] = "U1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "A0"]
                       /\ UNCHANGED << state, own, held >>
            /\ UNCHANGED << tree, nowait, over, bad, r, m, slow, q, st >>

B1(self) == /\ pc[self] = "B1"
            /\ IF held[self] # {}
                  THEN /\ \E x \in held[self]:
                            /\ IF Fair
                                  THEN /\ IF nowait[x] > 0 \/ tree[x] = {}
                                             THEN /\ /\ own' = [own EXCEPT ![x] = None]
                                                     /\ state' = [state EXCEPT ![x] = "U"]
                                             ELSE /\ /\ own' = [own EXCEPT ![x] = Oldest(x)]
                                                     /\ state' = [state EXCEPT ![x] = "C"]
                                  ELSE /\ IF state[x] = "C" /\ tree[x] # {}
                                             THEN /\ own' = [own EXCEPT ![x] = Oldest(x)]
                                                  /\ state' = state
                                             ELSE /\ /\ own' = [own EXCEPT ![x] = None]
                                                     /\ state' = [state EXCEPT ![x] = "U"]
                            /\ held' = [held EXCEPT ![self] = held[self] \ {x}]
                       /\ pc' = [pc EXCEPT ![self] = "B1"]
                       /\ slow' = slow
                  ELSE /\ slow' = [slow EXCEPT ![self] = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "A1"]
                       /\ UNCHANGED << state, own, held >>
            /\ UNCHANGED << tree, nowait, over, bad, r, m, q, st >>

ctx(self) == A0(self) \/ A1(self) \/ L1(self) \/ Lo(self) \/ Lw(self)
                \/ Lt(self) \/ H1(self) \/ R1(self) \/ Rw(self) \/ U1(self)
                \/ B1(self)

N0(self) == /\ pc[self] = "N0"
            /\ IF q[self] < Rounds
                  THEN /\ q' = [q EXCEPT ![self] = q[self] + 1]
                       /\ pc' = [pc EXCEPT ![self] = "N1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ q' = q
            /\ UNCHANGED << state, own, tree, nowait, over, bad, r, held, m, 
                            slow, st >>

N1(self) == /\ pc[self] = "N1"
            /\ IF state[NMutex[self]] = "U"
                  THEN /\ /\ own' = [own EXCEPT ![NMutex[self]] = self]
                          /\ state' = [state EXCEPT ![NMutex[self]] = "O"]
                       /\ pc' = [pc EXCEPT ![self] = "G1"]
                       /\ UNCHANGED << nowait, st >>
                  ELSE /\ nowait' = [nowait EXCEPT ![NMutex[self]] = nowait[NMutex[self]] + 1]
                       /\ st' = [st EXCEPT ![self] = IF state[NMutex[self]] = "C" THEN "W"
                                                     ELSE state[NMutex[self]]]
                       /\ state' = [state EXCEPT ![NMutex[self]] = IF state[NMutex[self]] = "C" THEN "W"
                                                                   ELSE state[NMutex[self]]]
                       /\ pc' = [pc EXCEPT ![self] = "Nw"]
                       /\ own' = own
            /\ UNCHANGED << tree, over, bad, r, held, m, slow, q >>

Nw(self) == /\ pc[self] = "Nw"
            /\ state[NMutex[self]] # st[self]
            /\ IF state[NMutex[self]] = "U"
                  THEN /\ /\ own' = [own EXCEPT ![NMutex[self]] = self]
                          /\ state' = [state EXCEPT ![NMutex[self]] = "O"]
                       /\ nowait' = [nowait EXCEPT ![NMutex[self]] = nowait[NMutex[self]] - 1]
                       /\ over' = [over EXCEPT ![NMutex[self]] = 0]
                       /\ pc' = [pc EXCEPT ![self] = "G1"]
                       /\ st' = st
                  ELSE /\ st' = [st EXCEPT ![self] = IF state[NMutex[self]] = "C" THEN "W"
                                                     ELSE state[NMutex[self]]]
                       /\ state' = [state EXCEPT ![NMutex[self]] = IF state[NMutex[self]] = "C" THEN "W"
                                                                   ELSE state[NMutex[self]]]
                       /\ pc' = [pc EXCEPT ![self] = "Nw"]
                       /\ UNCHANGED << own, nowait, over >>
            /\ UNCHANGED << tree, bad, r, held, m, slow, q >>

G1(self) == /\ pc[self] = "G1"
            /\ IF own[NMutex[self]] # self \/ state[NMutex[self]] # "O"
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "V1"]
            /\ UNCHANGED << state, own, tree, nowait, over, r, held, m, slow, 
                            q, st >>

V1(self) == /\ pc[self] = "V1"
            /\ IF Fair /\ tree[NMutex[self]] # {}
                  THEN /\ /\ own' = [own EXCEPT ![NMutex[self]] = Oldest(NMutex[self])]
                          /\ state' = [state EXCEPT ![NMutex[self]] = "C"]
                  ELSE /\ /\ own' = [own EXCEPT ![NMutex[self]] = None]
                          /\ state' = [state EXCEPT ![NMutex[self]] = "U"]
            /\ pc' = [pc EXCEPT ![self] = "N0"]
            /\ UNCHANGED << tree, nowait, over, bad, r, held, m, slow, q, st >>

noctx(self) == N0(self) \/ N1(self) \/ Nw(self) \/ G1(self) \/ V1(self)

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
NoStarve == \A x \in Mutex : over[x] <= 1
Finish == <>(\A p \in Ctx \cup NoCtx : pc[p] = "Done")

=============================================================================
