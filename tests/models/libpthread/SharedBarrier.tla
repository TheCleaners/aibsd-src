---------------------------- MODULE SharedBarrier ---------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The process-shared barrier of libpthread
 * (pthread__barrier_shared_wait, pthread__barrier_passed,
 * pthread__barrier_leave, pthread_barrier_destroy in
 * lib/libpthread/pthread_barrier.c), used by more threads than it
 * waits for, and destroyed by a thread that returned from the last wait.
 *
 * Every arrival draws a number.  Number n belongs to round n / Count,
 * and the last number of a round completes it: that thread advances the
 * count of completed rounds, on which the others sleep.
 *
 * Checked:
 * - a thread returns only when its round is full: Count threads for
 *   each round completed (Full);
 * - one thread of each round is the serial one (OneSerial);
 * - when the arrivals fill their rounds, everyone returns and destroy
 *   returns (Finishes);
 * - nothing touches the barrier once destroy has returned (NotAfter).
 *
 * Both counts start again from 0 after Rounds rounds, UINT_MAX / count
 * in the code.  Start sets how many rounds are behind at the beginning,
 * so that a short run passes that point.  Underway is PTB_UNDERWAY, how
 * far the rounds completed may be behind a number.  The threads share
 * out Waits waits: with a fixed number each, the last waits could all be
 * one thread's, which nobody joins.
 *
 * Labels: W1 the thread counted inside, W2 and W3 the number drawn (read,
 * compare-and-swap), W4 the last one's step of the rounds, W5 its
 * wakeup, W6 the read of the rounds, W7 the futex's compare and sleep,
 * W8 the wait for the wakeup, W9 the thread counted out, W10 the wakeup
 * of destroy; D1 the flag set, D2 the read, D3 its sleep, D4 its
 * wakeup.  A signal is a wait that ends early and looks again, as after
 * W8, and is left out.
 *
 * SharedBarrier.cfg is the code, _wrap passes the end of the numbers,
 * _three has rounds of three.  Kept outside the tree, to fail: the code
 * as it was (Variant = "old", Full: arrivals counted in a word that the
 * last one sets to 0 before it advances the generation, read before
 * arriving), the same with the generation advanced first ("oldswap",
 * Full), destroy that does not wait ("nowait", NotAfter), and a last one
 * out that does not wake it ("nowake", Finishes), and a thread that takes
 * rounds behind its own for ahead of it ("behind", Full).
 *
 * Not modelled: memory order (SharedBarrier.genmc.c), a thread killed
 * inside, and destroy giving up when nobody has left for a second, which
 * is for that case.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Threads, Count, Waits, Rounds, Underway, Start, Variant

Numbers == Rounds * Count
Old == Variant \in {"old", "oldswap"}

Passed(g, r) == LET left == (r + Rounds - g) % Rounds
                IN left > (IF Variant = "behind" THEN 0 ELSE Underway)

(* --fair algorithm SharedBarrier
variables
    arr = IF Old THEN 0 ELSE (Start * Count) % Numbers,  \* ptb_curcount
    gen = Start % Rounds,               \* ptb_generation
    insiders = 0, leaving = FALSE,      \* PTB_INSIDE, PTB_DESTROY
    sleepers = {}, dsleep = FALSE,
    waits = Waits,                      \* not yet begun
    arrived = 0, returned = 0, serials = 0,
    dead = FALSE, after = FALSE;

define
    Full == returned <= (arrived \div Count) * Count
    OneSerial == serials <= arrived \div Count
    NotAfter == ~after
end define;

macro touch() begin
    if dead then after := TRUE; end if;
end macro;

process thread \in Threads
variables v = 0, g = 0, w = 0, serial = FALSE;
begin
W0: while waits > 0 do
        waits := waits - 1;
W1:     insiders := insiders + 1;
        touch();
        if Old then
O1:         g := gen;
O2:         arr := arr + 1;
            v := arr + 1;
            arrived := arrived + 1;
            serial := arr = Count;
            if serial then
O3:             if Variant = "old" then arr := 0;
                else gen := (gen + 1) % Rounds; end if;
O4:             if Variant = "old" then gen := (gen + 1) % Rounds;
                else arr := 0; end if;
                goto W5;
            else
                goto W6;
            end if;
        end if;
W2:     v := arr;
        touch();
W3:     if arr # v then
            goto W2;
        else
            arr := (v + 1) % Numbers;
            arrived := arrived + 1;
            serial := v % Count = Count - 1;
            if ~serial then
                goto W6;
            end if;
        end if;
W4:     gen := (gen + 1) % Rounds;
        touch();
W5:     sleepers := {};
        goto W9;
W6:     w := gen;
        touch();
        if (Old /\ w # g) \/ (~Old /\ Passed(w, v \div Count)) then
            goto W9;
        end if;
W7:     if gen = w then
            sleepers := sleepers \union {self};
        end if;
        touch();
W8:     await self \notin sleepers;
        goto W6;
W9:     insiders := insiders - 1;
        touch();
        if ~(leaving /\ insiders = 0) \/ Variant = "nowake" then
            goto R;
        end if;
W10:    dsleep := FALSE;
R:      returned := returned + 1;
        if serial then
            serials := serials + 1;
        end if;
    end while;
end process;

\* Whoever returns from the last wait, while others are on their way out.
process destroyer = "destroyer"
variables d = 0;
begin
D0: await arrived = Waits /\ returned > 0 /\
        gen = (Start + arrived \div Count) % Rounds;
D1: leaving := TRUE;
    if Variant = "nowait" then
        goto D5;
    end if;
D2: d := insiders;
    if d = 0 then
        goto D5;
    end if;
D3: if insiders = d then
        dsleep := TRUE;
    end if;
D4: await ~dsleep;
    goto D2;
D5: dead := TRUE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES arr, gen, insiders, leaving, sleepers, dsleep, waits, arrived, 
          returned, serials, dead, after, pc

(* define statement *)
Full == returned <= (arrived \div Count) * Count
OneSerial == serials <= arrived \div Count
NotAfter == ~after

VARIABLES v, g, w, serial, d

vars == << arr, gen, insiders, leaving, sleepers, dsleep, waits, arrived, 
           returned, serials, dead, after, pc, v, g, w, serial, d >>

ProcSet == (Threads) \cup {"destroyer"}

Init == (* Global variables *)
        /\ arr = IF Old THEN 0 ELSE (Start * Count) % Numbers
        /\ gen = Start % Rounds
        /\ insiders = 0
        /\ leaving = FALSE
        /\ sleepers = {}
        /\ dsleep = FALSE
        /\ waits = Waits
        /\ arrived = 0
        /\ returned = 0
        /\ serials = 0
        /\ dead = FALSE
        /\ after = FALSE
        (* Process thread *)
        /\ v = [self \in Threads |-> 0]
        /\ g = [self \in Threads |-> 0]
        /\ w = [self \in Threads |-> 0]
        /\ serial = [self \in Threads |-> FALSE]
        (* Process destroyer *)
        /\ d = 0
        /\ pc = [self \in ProcSet |-> CASE self \in Threads -> "W0"
                                        [] self = "destroyer" -> "D0"]

W0(self) == /\ pc[self] = "W0"
            /\ IF waits > 0
                  THEN /\ waits' = waits - 1
                       /\ pc' = [pc EXCEPT ![self] = "W1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ waits' = waits
            /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, 
                            arrived, returned, serials, dead, after, v, g, w, 
                            serial, d >>

W1(self) == /\ pc[self] = "W1"
            /\ insiders' = insiders + 1
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ IF Old
                  THEN /\ pc' = [pc EXCEPT ![self] = "O1"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "W2"]
            /\ UNCHANGED << arr, gen, leaving, sleepers, dsleep, waits, 
                            arrived, returned, serials, dead, v, g, w, serial, 
                            d >>

O1(self) == /\ pc[self] = "O1"
            /\ g' = [g EXCEPT ![self] = gen]
            /\ pc' = [pc EXCEPT ![self] = "O2"]
            /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, 
                            waits, arrived, returned, serials, dead, after, v, 
                            w, serial, d >>

O2(self) == /\ pc[self] = "O2"
            /\ arr' = arr + 1
            /\ v' = [v EXCEPT ![self] = arr' + 1]
            /\ arrived' = arrived + 1
            /\ serial' = [serial EXCEPT ![self] = arr' = Count]
            /\ IF serial'[self]
                  THEN /\ pc' = [pc EXCEPT ![self] = "O3"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "W6"]
            /\ UNCHANGED << gen, insiders, leaving, sleepers, dsleep, waits, 
                            returned, serials, dead, after, g, w, d >>

O3(self) == /\ pc[self] = "O3"
            /\ IF Variant = "old"
                  THEN /\ arr' = 0
                       /\ gen' = gen
                  ELSE /\ gen' = (gen + 1) % Rounds
                       /\ arr' = arr
            /\ pc' = [pc EXCEPT ![self] = "O4"]
            /\ UNCHANGED << insiders, leaving, sleepers, dsleep, waits, 
                            arrived, returned, serials, dead, after, v, g, w, 
                            serial, d >>

O4(self) == /\ pc[self] = "O4"
            /\ IF Variant = "old"
                  THEN /\ gen' = (gen + 1) % Rounds
                       /\ arr' = arr
                  ELSE /\ arr' = 0
                       /\ gen' = gen
            /\ pc' = [pc EXCEPT ![self] = "W5"]
            /\ UNCHANGED << insiders, leaving, sleepers, dsleep, waits, 
                            arrived, returned, serials, dead, after, v, g, w, 
                            serial, d >>

W2(self) == /\ pc[self] = "W2"
            /\ v' = [v EXCEPT ![self] = arr]
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ pc' = [pc EXCEPT ![self] = "W3"]
            /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, 
                            waits, arrived, returned, serials, dead, g, w, 
                            serial, d >>

W3(self) == /\ pc[self] = "W3"
            /\ IF arr # v[self]
                  THEN /\ pc' = [pc EXCEPT ![self] = "W2"]
                       /\ UNCHANGED << arr, arrived, serial >>
                  ELSE /\ arr' = (v[self] + 1) % Numbers
                       /\ arrived' = arrived + 1
                       /\ serial' = [serial EXCEPT ![self] = v[self] % Count = Count - 1]
                       /\ IF ~serial'[self]
                             THEN /\ pc' = [pc EXCEPT ![self] = "W6"]
                             ELSE /\ pc' = [pc EXCEPT ![self] = "W4"]
            /\ UNCHANGED << gen, insiders, leaving, sleepers, dsleep, waits, 
                            returned, serials, dead, after, v, g, w, d >>

W4(self) == /\ pc[self] = "W4"
            /\ gen' = (gen + 1) % Rounds
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ pc' = [pc EXCEPT ![self] = "W5"]
            /\ UNCHANGED << arr, insiders, leaving, sleepers, dsleep, waits, 
                            arrived, returned, serials, dead, v, g, w, serial, 
                            d >>

W5(self) == /\ pc[self] = "W5"
            /\ sleepers' = {}
            /\ pc' = [pc EXCEPT ![self] = "W9"]
            /\ UNCHANGED << arr, gen, insiders, leaving, dsleep, waits, 
                            arrived, returned, serials, dead, after, v, g, w, 
                            serial, d >>

W6(self) == /\ pc[self] = "W6"
            /\ w' = [w EXCEPT ![self] = gen]
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ IF (Old /\ w'[self] # g[self]) \/ (~Old /\ Passed(w'[self], v[self] \div Count))
                  THEN /\ pc' = [pc EXCEPT ![self] = "W9"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "W7"]
            /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, 
                            waits, arrived, returned, serials, dead, v, g, 
                            serial, d >>

W7(self) == /\ pc[self] = "W7"
            /\ IF gen = w[self]
                  THEN /\ sleepers' = (sleepers \union {self})
                  ELSE /\ TRUE
                       /\ UNCHANGED sleepers
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ pc' = [pc EXCEPT ![self] = "W8"]
            /\ UNCHANGED << arr, gen, insiders, leaving, dsleep, waits, 
                            arrived, returned, serials, dead, v, g, w, serial, 
                            d >>

W8(self) == /\ pc[self] = "W8"
            /\ self \notin sleepers
            /\ pc' = [pc EXCEPT ![self] = "W6"]
            /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, 
                            waits, arrived, returned, serials, dead, after, v, 
                            g, w, serial, d >>

W9(self) == /\ pc[self] = "W9"
            /\ insiders' = insiders - 1
            /\ IF dead
                  THEN /\ after' = TRUE
                  ELSE /\ TRUE
                       /\ after' = after
            /\ IF ~(leaving /\ insiders' = 0) \/ Variant = "nowake"
                  THEN /\ pc' = [pc EXCEPT ![self] = "R"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "W10"]
            /\ UNCHANGED << arr, gen, leaving, sleepers, dsleep, waits, 
                            arrived, returned, serials, dead, v, g, w, serial, 
                            d >>

W10(self) == /\ pc[self] = "W10"
             /\ dsleep' = FALSE
             /\ pc' = [pc EXCEPT ![self] = "R"]
             /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, waits, 
                             arrived, returned, serials, dead, after, v, g, w, 
                             serial, d >>

R(self) == /\ pc[self] = "R"
           /\ returned' = returned + 1
           /\ IF serial[self]
                 THEN /\ serials' = serials + 1
                 ELSE /\ TRUE
                      /\ UNCHANGED serials
           /\ pc' = [pc EXCEPT ![self] = "W0"]
           /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, 
                           waits, arrived, dead, after, v, g, w, serial, d >>

thread(self) == W0(self) \/ W1(self) \/ O1(self) \/ O2(self) \/ O3(self)
                   \/ O4(self) \/ W2(self) \/ W3(self) \/ W4(self)
                   \/ W5(self) \/ W6(self) \/ W7(self) \/ W8(self)
                   \/ W9(self) \/ W10(self) \/ R(self)

D0 == /\ pc["destroyer"] = "D0"
      /\   arrived = Waits /\ returned > 0 /\
         gen = (Start + arrived \div Count) % Rounds
      /\ pc' = [pc EXCEPT !["destroyer"] = "D1"]
      /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, waits, 
                      arrived, returned, serials, dead, after, v, g, w, serial, 
                      d >>

D1 == /\ pc["destroyer"] = "D1"
      /\ leaving' = TRUE
      /\ IF Variant = "nowait"
            THEN /\ pc' = [pc EXCEPT !["destroyer"] = "D5"]
            ELSE /\ pc' = [pc EXCEPT !["destroyer"] = "D2"]
      /\ UNCHANGED << arr, gen, insiders, sleepers, dsleep, waits, arrived, 
                      returned, serials, dead, after, v, g, w, serial, d >>

D2 == /\ pc["destroyer"] = "D2"
      /\ d' = insiders
      /\ IF d' = 0
            THEN /\ pc' = [pc EXCEPT !["destroyer"] = "D5"]
            ELSE /\ pc' = [pc EXCEPT !["destroyer"] = "D3"]
      /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, waits, 
                      arrived, returned, serials, dead, after, v, g, w, serial >>

D3 == /\ pc["destroyer"] = "D3"
      /\ IF insiders = d
            THEN /\ dsleep' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED dsleep
      /\ pc' = [pc EXCEPT !["destroyer"] = "D4"]
      /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, waits, arrived, 
                      returned, serials, dead, after, v, g, w, serial, d >>

D4 == /\ pc["destroyer"] = "D4"
      /\ ~dsleep
      /\ pc' = [pc EXCEPT !["destroyer"] = "D2"]
      /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, waits, 
                      arrived, returned, serials, dead, after, v, g, w, serial, 
                      d >>

D5 == /\ pc["destroyer"] = "D5"
      /\ dead' = TRUE
      /\ pc' = [pc EXCEPT !["destroyer"] = "Done"]
      /\ UNCHANGED << arr, gen, insiders, leaving, sleepers, dsleep, waits, 
                      arrived, returned, serials, after, v, g, w, serial, d >>

destroyer == D0 \/ D1 \/ D2 \/ D3 \/ D4 \/ D5

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == destroyer
           \/ (\E self \in Threads: thread(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION
Finishes == <>(\A p \in ProcSet: pc[p] = "Done")

=============================================================================
