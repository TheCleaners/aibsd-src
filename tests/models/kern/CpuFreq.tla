------------------------------ MODULE CpuFreq ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The rate of a CPU clock domain: who decides it, and who sets it
 * (cpufreq_tick, cpufreq_kick, cpufreq_thread, cpufreq_resolve and the
 * functions that change a domain's policy and requests, in
 * sys/kern/kern_cpufreq.c).
 *
 * Three things bear on the rate.  The load: each clock tick a CPU
 * stores the rate its load asks for.  The policy: follow the load, or
 * a rate the administrator fixed.  And requests by other parts of the
 * kernel: not below this (a display mode that needs the CPU), not
 * above that (heat).  The rate that follows from the three is
 * Resolve; where a floor and a ceiling cross, the ceiling wins.
 *
 * Setting a rate can take long and can sleep (a call to firmware), so
 * it is done without the domain's lock, by one thread per domain and
 * by nothing else.  Everyone else changes the inputs and kicks the
 * thread.  The rules:
 * - a change of policy or requests is made with the lock held and
 *   sets the kick flag with it;
 * - a tick stores what its CPU wants first and then looks, without
 *   the lock, at whether that changes the rate; if so it kicks,
 *   unless it sees a kick on its way already;
 * - the thread takes the kick flag down, then resolves, sets the rate
 *   without the lock, and does both again: it sleeps only when the
 *   rate it last set is the rate resolved.  The flag goes down before
 *   the resolve because a tick that sees it up does not kick: what
 *   that tick stored must be in the resolve that follows.
 *
 * Checked, for a tick, a change of policy (to a fixed rate and back)
 * and a request that comes and goes, in any order:
 * - whenever the thread sleeps and nobody is about to kick it, the
 *   hardware runs at the rate resolved from the inputs as they are
 *   (Settled): a fixed rate is not set aside by the load, and a
 *   request is honoured;
 * - that state is reached (Quiesce).
 *
 * The labels follow the code.  The thread: G1 the flag taken down,
 * G1r the resolve, Gw the wait, G2 the rate set, G3 the result
 * recorded; the model lets others in between G1 and G1r, which the
 * lock in the code does not.  A tick: T1 the store, T2 the look, T2k
 * the look at the flag, T3 cpufreq_kick.  P1, P2 and R1, R2 the
 * changes of policy and of requests, each one step with the lock.
 *
 * CpuFreq.cfg is the code (KickFirst = TRUE, Writers = "one").  Kept
 * outside the tree, to fail: a thread that resolves first and takes
 * the flag down after (KickFirst = FALSE); a change of policy that
 * sets the rate itself (Writers = "two").
 *
 * Not modelled: more than one CPU in the domain (the thread takes
 * the largest of what they want); the hold before slowing down, for
 * which a tick in the code kicks only to raise the rate and the
 * thread, while above the lowest rate allowed, looks again by itself
 * after a time; a rate set that fails; the wait while the driver's
 * devices are suspended and the rate set again afterwards
 * (CpuFreqSleep.tla).
 *)
EXTENDS Naturals, TLC

CONSTANTS KickFirst,    \* cd_kick = false before cpufreq_resolve
          Writers       \* "one": only cpufreq_thread calls ca_set

Rates == {1, 2, 3}
Lo == 1
Hi == 3

Max(a, b) == IF a > b THEN a ELSE b
Min(a, b) == IF a < b THEN a ELSE b

\* cpufreq_resolve: the policy's pick, then the floor, then the ceiling.
Resolve(pol, fix, w, flr, ceil) ==
    Min(Max(IF pol = "fixed" THEN fix ELSE w, flr), ceil)

(* --fair algorithm CpuFreq
variables
    hw = Lo,            \* the rate the hardware runs at
    cur = Lo,           \* cd_cur: the rate last set
    want = Lo,          \* what the CPU's load asks for
    policy = "auto",
    fixed = Lo,
    floor = Lo,         \* the largest "not below"
    ceil = Hi,          \* the smallest "not above"
    kick = FALSE;       \* cd_kick

define
    Target == Resolve(policy, fixed, want, floor, ceil)
end define;

process thread = "thread"
variables t = Lo;
begin
G1: while TRUE do
        if KickFirst then
            kick := FALSE;
        end if;
G1r:    t := Target;                    \* cpufreq_resolve
G1c:    if ~KickFirst then
            kick := FALSE;
        end if;
G1d:    if t = cur then
Gw:         await kick;                 \* cv_wait
        else
G2:         hw := t;                    \* ca_set, asleep
G3:         cur := t;
        end if;
    end while;
end process;

process tick = "tick"
variables n = 0, c = Lo, p = "auto", f = Lo, fl = Lo, ce = Hi;
begin
T0: while n < 2 do
        n := n + 1;
T1:     with v \in Rates do
            want := v;
        end with;
T2a:    c := cur;
T2b:    p := policy; f := fixed;
T2c:    fl := floor; ce := ceil;
T2:     if Resolve(p, f, want, fl, ce) # c then
T2k:        if ~kick then               \* one on its way is enough
T3:             kick := TRUE;           \* cpufreq_kick, later
            end if;
        end if;
    end while;
end process;

process admin = "admin"
begin
P1: skip;
    policy := "fixed";
    with v \in Rates do
        fixed := v;
    end with;
    if Writers = "two" then
        hw := fixed;                    \* sets the rate itself
        cur := fixed;
    else
        kick := TRUE;
    end if;
P2: either
        policy := "auto";
        kick := TRUE;
    or
        skip;
    end either;
end process;

process request = "request"
begin
R1: skip;
    either
        with v \in Rates do floor := v; end with;
    or
        with v \in Rates do ceil := v; end with;
    end either;
    kick := TRUE;
R2: either
        floor := Lo;
        ceil := Hi;
        kick := TRUE;
    or
        skip;
    end either;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES hw, cur, want, policy, fixed, floor, ceil, kick, pc

(* define statement *)
Target == Resolve(policy, fixed, want, floor, ceil)

VARIABLES t, n, c, p, f, fl, ce

vars == << hw, cur, want, policy, fixed, floor, ceil, kick, pc, t, n, c, p, f, 
           fl, ce >>

ProcSet == {"thread"} \cup {"tick"} \cup {"admin"} \cup {"request"}

Init == (* Global variables *)
        /\ hw = Lo
        /\ cur = Lo
        /\ want = Lo
        /\ policy = "auto"
        /\ fixed = Lo
        /\ floor = Lo
        /\ ceil = Hi
        /\ kick = FALSE
        (* Process thread *)
        /\ t = Lo
        (* Process tick *)
        /\ n = 0
        /\ c = Lo
        /\ p = "auto"
        /\ f = Lo
        /\ fl = Lo
        /\ ce = Hi
        /\ pc = [self \in ProcSet |-> CASE self = "thread" -> "G1"
                                        [] self = "tick" -> "T0"
                                        [] self = "admin" -> "P1"
                                        [] self = "request" -> "R1"]

G1 == /\ pc["thread"] = "G1"
      /\ IF KickFirst
            THEN /\ kick' = FALSE
            ELSE /\ TRUE
                 /\ kick' = kick
      /\ pc' = [pc EXCEPT !["thread"] = "G1r"]
      /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, t, n, c, p, f, 
                      fl, ce >>

G1r == /\ pc["thread"] = "G1r"
       /\ t' = Target
       /\ pc' = [pc EXCEPT !["thread"] = "G1c"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, n, c, 
                       p, f, fl, ce >>

G1c == /\ pc["thread"] = "G1c"
       /\ IF ~KickFirst
             THEN /\ kick' = FALSE
             ELSE /\ TRUE
                  /\ kick' = kick
       /\ pc' = [pc EXCEPT !["thread"] = "G1d"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, t, n, c, p, 
                       f, fl, ce >>

G1d == /\ pc["thread"] = "G1d"
       /\ IF t = cur
             THEN /\ pc' = [pc EXCEPT !["thread"] = "Gw"]
             ELSE /\ pc' = [pc EXCEPT !["thread"] = "G2"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, 
                       c, p, f, fl, ce >>

Gw == /\ pc["thread"] = "Gw"
      /\ kick
      /\ pc' = [pc EXCEPT !["thread"] = "G1"]
      /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, c, 
                      p, f, fl, ce >>

G2 == /\ pc["thread"] = "G2"
      /\ hw' = t
      /\ pc' = [pc EXCEPT !["thread"] = "G3"]
      /\ UNCHANGED << cur, want, policy, fixed, floor, ceil, kick, t, n, c, p, 
                      f, fl, ce >>

G3 == /\ pc["thread"] = "G3"
      /\ cur' = t
      /\ pc' = [pc EXCEPT !["thread"] = "G1"]
      /\ UNCHANGED << hw, want, policy, fixed, floor, ceil, kick, t, n, c, p, 
                      f, fl, ce >>

thread == G1 \/ G1r \/ G1c \/ G1d \/ Gw \/ G2 \/ G3

T0 == /\ pc["tick"] = "T0"
      /\ IF n < 2
            THEN /\ n' = n + 1
                 /\ pc' = [pc EXCEPT !["tick"] = "T1"]
            ELSE /\ pc' = [pc EXCEPT !["tick"] = "Done"]
                 /\ n' = n
      /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, c, p, 
                      f, fl, ce >>

T1 == /\ pc["tick"] = "T1"
      /\ \E v \in Rates:
           want' = v
      /\ pc' = [pc EXCEPT !["tick"] = "T2a"]
      /\ UNCHANGED << hw, cur, policy, fixed, floor, ceil, kick, t, n, c, p, f, 
                      fl, ce >>

T2a == /\ pc["tick"] = "T2a"
       /\ c' = cur
       /\ pc' = [pc EXCEPT !["tick"] = "T2b"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, 
                       p, f, fl, ce >>

T2b == /\ pc["tick"] = "T2b"
       /\ p' = policy
       /\ f' = fixed
       /\ pc' = [pc EXCEPT !["tick"] = "T2c"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, 
                       c, fl, ce >>

T2c == /\ pc["tick"] = "T2c"
       /\ fl' = floor
       /\ ce' = ceil
       /\ pc' = [pc EXCEPT !["tick"] = "T2"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, 
                       c, p, f >>

T2 == /\ pc["tick"] = "T2"
      /\ IF Resolve(p, f, want, fl, ce) # c
            THEN /\ pc' = [pc EXCEPT !["tick"] = "T2k"]
            ELSE /\ pc' = [pc EXCEPT !["tick"] = "T0"]
      /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, c, 
                      p, f, fl, ce >>

T2k == /\ pc["tick"] = "T2k"
       /\ IF ~kick
             THEN /\ pc' = [pc EXCEPT !["tick"] = "T3"]
             ELSE /\ pc' = [pc EXCEPT !["tick"] = "T0"]
       /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, kick, t, n, 
                       c, p, f, fl, ce >>

T3 == /\ pc["tick"] = "T3"
      /\ kick' = TRUE
      /\ pc' = [pc EXCEPT !["tick"] = "T0"]
      /\ UNCHANGED << hw, cur, want, policy, fixed, floor, ceil, t, n, c, p, f, 
                      fl, ce >>

tick == T0 \/ T1 \/ T2a \/ T2b \/ T2c \/ T2 \/ T2k \/ T3

P1 == /\ pc["admin"] = "P1"
      /\ TRUE
      /\ policy' = "fixed"
      /\ \E v \in Rates:
           fixed' = v
      /\ IF Writers = "two"
            THEN /\ hw' = fixed'
                 /\ cur' = fixed'
                 /\ kick' = kick
            ELSE /\ kick' = TRUE
                 /\ UNCHANGED << hw, cur >>
      /\ pc' = [pc EXCEPT !["admin"] = "P2"]
      /\ UNCHANGED << want, floor, ceil, t, n, c, p, f, fl, ce >>

P2 == /\ pc["admin"] = "P2"
      /\ \/ /\ policy' = "auto"
            /\ kick' = TRUE
         \/ /\ TRUE
            /\ UNCHANGED <<policy, kick>>
      /\ pc' = [pc EXCEPT !["admin"] = "Done"]
      /\ UNCHANGED << hw, cur, want, fixed, floor, ceil, t, n, c, p, f, fl, ce >>

admin == P1 \/ P2

R1 == /\ pc["request"] = "R1"
      /\ TRUE
      /\ \/ /\ \E v \in Rates:
                 floor' = v
            /\ ceil' = ceil
         \/ /\ \E v \in Rates:
                 ceil' = v
            /\ floor' = floor
      /\ kick' = TRUE
      /\ pc' = [pc EXCEPT !["request"] = "R2"]
      /\ UNCHANGED << hw, cur, want, policy, fixed, t, n, c, p, f, fl, ce >>

R2 == /\ pc["request"] = "R2"
      /\ \/ /\ floor' = Lo
            /\ ceil' = Hi
            /\ kick' = TRUE
         \/ /\ TRUE
            /\ UNCHANGED <<floor, ceil, kick>>
      /\ pc' = [pc EXCEPT !["request"] = "Done"]
      /\ UNCHANGED << hw, cur, want, policy, fixed, t, n, c, p, f, fl, ce >>

request == R1 \/ R2

Next == thread \/ tick \/ admin \/ request

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

Others == {"tick", "admin", "request"}
Quiet == /\ \A o \in Others : pc[o] = "Done"
         /\ pc["thread"] = "Gw"
         /\ ~kick
Settled == Quiet => (hw = Target /\ cur = hw)
Quiesce == <>[]Quiet

=============================================================================
