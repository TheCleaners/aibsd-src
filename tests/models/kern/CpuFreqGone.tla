---------------------------- MODULE CpuFreqGone ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A CPU clock domain that comes and goes (cpufreq_domain_register,
 * cpufreq_domain_unregister, cpufreq_req_add_cpu, cpufreq_req_update
 * and cpufreq_req_remove in sys/kern/kern_cpufreq.c), and what may
 * still be using it when it goes.
 *
 * Three things use a domain without holding a lock that would keep it:
 * a clock tick, which reads the CPU's pointer to its domain and then
 * works on the domain and may ask for the soft interrupt; the soft
 * interrupt, which kicks the domain's thread; and the thread itself.
 * A fourth, a request made for a CPU, is on the domain's list or, when
 * the CPU has no domain, on a list of its own.
 *
 * Unregistering:
 *   U1  with the list lock and the domain's lock: the CPU's pointer is
 *       taken away, the requests made for the CPU go back to waiting,
 *       the domain is marked dying and the thread kicked;
 *   U2  xc_barrier: every CPU has left the tick it was in;
 *   U3  softint_disestablish: a soft interrupt asked for has run;
 *   U4  kthread_join: the thread has seen the mark and left;
 *   U5  the memory is freed.
 *
 * Checked, with ticks, a request that is made, changed and removed, a
 * registration and an unregistration in any order:
 * - nothing touches the domain after it is freed, and no tick asks
 *   for a soft interrupt that is no longer there (Safe);
 * - a request is on the domain's list only while the domain is
 *   registered, and on the waiting list only while it is not (Placed);
 * - the unregistration ends (Ends).
 *
 * The labels follow the code.  A tick: T0 the interrupt begins, T1 the
 * pointer read, T2 the domain used and the soft interrupt asked for.
 * The soft interrupt: S1, S2.  The thread: G1 the wait and the flag
 * taken down, G2 the look at the mark or the work.  A request: A1
 * cpufreq_req_add_cpu, A2 cpufreq_req_update, A3 cpufreq_req_remove,
 * each one step with the list lock.
 *
 * CpuFreqGone.cfg is the code (Barrier = TRUE, Order = "code").  Kept
 * outside the tree, to fail: no xc_barrier (Barrier = FALSE): a tick
 * that read the pointer before U1 uses freed memory; the soft
 * interrupt taken away before the barrier (Order = "early"): a tick
 * still in flight asks for it afterwards.
 *
 * Not modelled: more than one CPU or domain; the sysctl nodes, which
 * are torn down first and wait for their readers.
 *)
EXTENDS Naturals, TLC

CONSTANTS Barrier, Order

(* --algorithm CpuFreqGone
variables
    registered = FALSE,     \* the CPU's cc_domain points at the domain
    alive = TRUE,           \* the domain's memory
    sih = TRUE,             \* its soft interrupt handle
    pending = FALSE,        \* the soft interrupt was asked for
    softrun = FALSE,        \* and runs
    kick = FALSE, dying = FALSE, gone = FALSE,
    intick = [t \in {"t1", "t2"} |-> FALSE],
    req = "none",           \* none, waiting, domain, removed
    bad = FALSE;

define
    Safe == ~bad
    Placed == /\ (req = "domain") => (registered /\ alive)
              /\ (req = "waiting") => ~registered
    Ends == <>(pc["unreg"] = "Done")
end define;

process reg = "reg"
begin
R1: \* cpufreq_domain_register, with the list lock
    registered := TRUE;
    if req = "waiting" then req := "domain"; end if;
end process;

process unreg = "unreg"
begin
U0: await pc["reg"] = "Done";
U1: registered := FALSE;
    if req = "domain" then req := "waiting"; end if;
    dying := TRUE;
    kick := TRUE;
U2: if Order = "early" then
        await ~pending /\ ~softrun;
        sih := FALSE;
    end if;
U2b: if Barrier then
        await \A t \in {"t1", "t2"} : ~intick[t];
    end if;
U3: if Order # "early" then
        await ~pending /\ ~softrun;
        sih := FALSE;
    end if;
U4: await gone;
U5: alive := FALSE;
end process;

process tick \in {"t1", "t2"}
variable c = FALSE;
begin
T0: intick[self] := TRUE;
T1: c := registered;
T2: if c then
        if ~alive \/ ~sih then bad := TRUE; end if;
        either pending := TRUE; or skip; end either;
    end if;
T3: intick[self] := FALSE;
end process;

process soft = "soft"
begin
S0: while TRUE do
S1:     await pending;
        pending := FALSE;
        softrun := TRUE;
S2:     if ~alive then bad := TRUE; end if;
        kick := TRUE;
        softrun := FALSE;
    end while;
end process;

process thread = "thread"
begin
G0: while ~gone do
G1:     await kick;
        kick := FALSE;
G2:     if ~alive then bad := TRUE; end if;
        if dying then gone := TRUE; end if;
    end while;
end process;

process request = "request"
begin
A1: \* cpufreq_req_add_cpu
    if registered then
        if ~alive then bad := TRUE; end if;
        req := "domain";
    else
        req := "waiting";
    end if;
A2: \* cpufreq_req_update
    if req = "domain" /\ ~alive then bad := TRUE; end if;
A3: \* cpufreq_req_remove
    if req = "domain" /\ ~alive then bad := TRUE; end if;
    req := "removed";
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "5bf2020c" /\ chksum(tla) = "22390f0f")
VARIABLES registered, alive, sih, pending, softrun, kick, dying, gone, intick,
          req, bad, pc

(* define statement *)
Safe == ~bad
Placed == /\ (req = "domain") => (registered /\ alive)
          /\ (req = "waiting") => ~registered
Ends == <>(pc["unreg"] = "Done")

VARIABLE c

vars == << registered, alive, sih, pending, softrun, kick, dying, gone,
           intick, req, bad, pc, c >>

ProcSet == {"reg"} \cup {"unreg"} \cup ({"t1", "t2"}) \cup {"soft"} \cup {"thread"} \cup {"request"}

Init == (* Global variables *)
        /\ registered = FALSE
        /\ alive = TRUE
        /\ sih = TRUE
        /\ pending = FALSE
        /\ softrun = FALSE
        /\ kick = FALSE
        /\ dying = FALSE
        /\ gone = FALSE
        /\ intick = [t \in {"t1", "t2"} |-> FALSE]
        /\ req = "none"
        /\ bad = FALSE
        (* Process tick *)
        /\ c = [self \in {"t1", "t2"} |-> FALSE]
        /\ pc = [self \in ProcSet |-> CASE self = "reg" -> "R1"
                                        [] self = "unreg" -> "U0"
                                        [] self \in {"t1", "t2"} -> "T0"
                                        [] self = "soft" -> "S0"
                                        [] self = "thread" -> "G0"
                                        [] self = "request" -> "A1"]

R1 == /\ pc["reg"] = "R1"
      /\ registered' = TRUE
      /\ IF req = "waiting"
            THEN /\ req' = "domain"
            ELSE /\ TRUE
                 /\ req' = req
      /\ pc' = [pc EXCEPT !["reg"] = "Done"]
      /\ UNCHANGED << alive, sih, pending, softrun, kick, dying, gone, intick,
                      bad, c >>

reg == R1

U0 == /\ pc["unreg"] = "U0"
      /\ pc["reg"] = "Done"
      /\ pc' = [pc EXCEPT !["unreg"] = "U1"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, req, bad, c >>

U1 == /\ pc["unreg"] = "U1"
      /\ registered' = FALSE
      /\ IF req = "domain"
            THEN /\ req' = "waiting"
            ELSE /\ TRUE
                 /\ req' = req
      /\ dying' = TRUE
      /\ kick' = TRUE
      /\ pc' = [pc EXCEPT !["unreg"] = "U2"]
      /\ UNCHANGED << alive, sih, pending, softrun, gone, intick, bad, c >>

U2 == /\ pc["unreg"] = "U2"
      /\ IF Order = "early"
            THEN /\ ~pending /\ ~softrun
                 /\ sih' = FALSE
            ELSE /\ TRUE
                 /\ sih' = sih
      /\ pc' = [pc EXCEPT !["unreg"] = "U2b"]
      /\ UNCHANGED << registered, alive, pending, softrun, kick, dying, gone,
                      intick, req, bad, c >>

U2b == /\ pc["unreg"] = "U2b"
       /\ IF Barrier
             THEN /\ \A t \in {"t1", "t2"} : ~intick[t]
             ELSE /\ TRUE
       /\ pc' = [pc EXCEPT !["unreg"] = "U3"]
       /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                       gone, intick, req, bad, c >>

U3 == /\ pc["unreg"] = "U3"
      /\ IF Order # "early"
            THEN /\ ~pending /\ ~softrun
                 /\ sih' = FALSE
            ELSE /\ TRUE
                 /\ sih' = sih
      /\ pc' = [pc EXCEPT !["unreg"] = "U4"]
      /\ UNCHANGED << registered, alive, pending, softrun, kick, dying, gone,
                      intick, req, bad, c >>

U4 == /\ pc["unreg"] = "U4"
      /\ gone
      /\ pc' = [pc EXCEPT !["unreg"] = "U5"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, req, bad, c >>

U5 == /\ pc["unreg"] = "U5"
      /\ alive' = FALSE
      /\ pc' = [pc EXCEPT !["unreg"] = "Done"]
      /\ UNCHANGED << registered, sih, pending, softrun, kick, dying, gone,
                      intick, req, bad, c >>

unreg == U0 \/ U1 \/ U2 \/ U2b \/ U3 \/ U4 \/ U5

T0(self) == /\ pc[self] = "T0"
            /\ intick' = [intick EXCEPT ![self] = TRUE]
            /\ pc' = [pc EXCEPT ![self] = "T1"]
            /\ UNCHANGED << registered, alive, sih, pending, softrun, kick,
                            dying, gone, req, bad, c >>

T1(self) == /\ pc[self] = "T1"
            /\ c' = [c EXCEPT ![self] = registered]
            /\ pc' = [pc EXCEPT ![self] = "T2"]
            /\ UNCHANGED << registered, alive, sih, pending, softrun, kick,
                            dying, gone, intick, req, bad >>

T2(self) == /\ pc[self] = "T2"
            /\ IF c[self]
                  THEN /\ IF ~alive \/ ~sih
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ \/ /\ pending' = TRUE
                          \/ /\ TRUE
                             /\ UNCHANGED pending
                  ELSE /\ TRUE
                       /\ UNCHANGED << pending, bad >>
            /\ pc' = [pc EXCEPT ![self] = "T3"]
            /\ UNCHANGED << registered, alive, sih, softrun, kick, dying, gone,
                            intick, req, c >>

T3(self) == /\ pc[self] = "T3"
            /\ intick' = [intick EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << registered, alive, sih, pending, softrun, kick,
                            dying, gone, req, bad, c >>

tick(self) == T0(self) \/ T1(self) \/ T2(self) \/ T3(self)

S0 == /\ pc["soft"] = "S0"
      /\ pc' = [pc EXCEPT !["soft"] = "S1"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, req, bad, c >>

S1 == /\ pc["soft"] = "S1"
      /\ pending
      /\ pending' = FALSE
      /\ softrun' = TRUE
      /\ pc' = [pc EXCEPT !["soft"] = "S2"]
      /\ UNCHANGED << registered, alive, sih, kick, dying, gone, intick, req,
                      bad, c >>

S2 == /\ pc["soft"] = "S2"
      /\ IF ~alive
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ kick' = TRUE
      /\ softrun' = FALSE
      /\ pc' = [pc EXCEPT !["soft"] = "S0"]
      /\ UNCHANGED << registered, alive, sih, pending, dying, gone, intick,
                      req, c >>

soft == S0 \/ S1 \/ S2

G0 == /\ pc["thread"] = "G0"
      /\ IF ~gone
            THEN /\ pc' = [pc EXCEPT !["thread"] = "G1"]
            ELSE /\ pc' = [pc EXCEPT !["thread"] = "Done"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, req, bad, c >>

G1 == /\ pc["thread"] = "G1"
      /\ kick
      /\ kick' = FALSE
      /\ pc' = [pc EXCEPT !["thread"] = "G2"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, dying, gone,
                      intick, req, bad, c >>

G2 == /\ pc["thread"] = "G2"
      /\ IF ~alive
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ IF dying
            THEN /\ gone' = TRUE
            ELSE /\ TRUE
                 /\ gone' = gone
      /\ pc' = [pc EXCEPT !["thread"] = "G0"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      intick, req, c >>

thread == G0 \/ G1 \/ G2

A1 == /\ pc["request"] = "A1"
      /\ IF registered
            THEN /\ IF ~alive
                       THEN /\ bad' = TRUE
                       ELSE /\ TRUE
                            /\ bad' = bad
                 /\ req' = "domain"
            ELSE /\ req' = "waiting"
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["request"] = "A2"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, c >>

A2 == /\ pc["request"] = "A2"
      /\ IF req = "domain" /\ ~alive
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["request"] = "A3"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, req, c >>

A3 == /\ pc["request"] = "A3"
      /\ IF req = "domain" /\ ~alive
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ req' = "removed"
      /\ pc' = [pc EXCEPT !["request"] = "Done"]
      /\ UNCHANGED << registered, alive, sih, pending, softrun, kick, dying,
                      gone, intick, c >>

request == A1 \/ A2 \/ A3

Next == reg \/ unreg \/ soft \/ thread \/ request
           \/ (\E self \in {"t1", "t2"}: tick(self))

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

(* Everything that can go on does: the unregistration waits for all. *)
FairSpec == /\ Spec
            /\ WF_vars(reg) /\ WF_vars(unreg) /\ WF_vars(soft)
            /\ WF_vars(thread)
            /\ \A t \in {"t1", "t2"} : WF_vars(tick(t))

=============================================================================
