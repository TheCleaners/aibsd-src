---------------------------- MODULE CpuFreqSleep ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A CPU clock domain across a suspend (cpufreq_domain_suspend,
 * cpufreq_domain_resume, cpufreq_thread, cpufreq_range_thread and
 * cpufreq_domain_rate in sys/kern/kern_cpufreq.c, and the drivers
 * that call the first two from their power handlers).
 *
 * While the machine sleeps the hardware forgets: the rate or the range
 * it was given, and with some hardware that it was switched on at all.
 * Until a CPU's driver has switched it on again, a write to it is lost
 * or is a fault, and what is read from it means nothing.  Each CPU has
 * a device of its own, and the power handlers are called for one
 * device after another, so the CPUs of a domain come back one by one.
 * Meanwhile the domain's thread is kicked as ever (a limit the
 * firmware changed over the sleep, the administrator), and the rate is
 * read (sysctl).
 *
 * The rules:
 * - a driver's suspend handler calls cpufreq_domain_suspend: with the
 *   domain's lock it counts the device in (cd_suspended) and waits
 *   until nobody is in the driver (cd_busy == 0);
 * - the thread does not go into the driver while cd_suspended != 0,
 *   and neither does a reader of the rate; whoever goes in counts
 *   itself in cd_busy with the lock held;
 * - a driver's resume handler switches its CPU on again and then calls
 *   cpufreq_domain_resume: with the lock it marks what the hardware
 *   was given as gone (cd_stale; for a range, cd_range_set = false),
 *   counts the device out, and kicks the thread once none is left;
 * - the thread hands the rate or range down again when it is marked
 *   gone, even where it is the one last set;
 * - a set the driver refuses may have reached some of the CPUs: the
 *   thread keeps the old rate as cd_cur and marks it gone (cd_stale),
 *   so that a rate is handed down again whatever is wanted next;
 * - the refused rate itself is not offered again for a while
 *   (cd_denied, until cd_denied_until): while it is what is wanted,
 *   cpufreq_resolve gives cd_cur instead and the thread waits, with a
 *   timeout; any other rate is handed down at once, the old one too.
 *
 * Checked, for two CPUs, two suspends (each of which may stop early:
 * a device refused), two sets refused after any of the CPUs took
 * them, changes of what is wanted and readers of the rate, in any
 * order:
 * - nothing is written to or read from a CPU that is not on (Safe);
 * - whenever the thread sleeps with nothing on its way, every CPU
 *   holds what is wanted (Settled), unless what is wanted is the
 *   refused rate and its wait is not over: a limit that drops below
 *   what some CPUs took is handed down at once, not after the wait;
 * - that state is reached and stays (Ends).
 *
 * The labels follow the code.  The thread: G1 the flag taken down and
 * the look, one hold of the lock; Gs the wait while suspended; Gw the
 * wait for a kick; G2 the driver; G3 the result recorded.  The power
 * handlers: M1 cpufreq_domain_suspend, M1w its wait; M2 the machine
 * sleeps and wakes; M3a the driver switches its CPU on, M3b
 * cpufreq_domain_resume.  A1 a change of what is wanted.  E1 to E3 a
 * reader (cpufreq_domain_rate).
 *
 * CpuFreqSleep.cfg is the code (all six TRUE).  Kept outside the
 * tree, to fail: a thread that does not look at cd_suspended (Gate =
 * FALSE): it writes to a CPU that is not on yet; a suspend that does
 * not wait (Wait = FALSE): a write under way lands after the sleep;
 * a resume that marks nothing (Stale = FALSE): the hardware is never
 * given the rate again; a flag where the count is (Count = FALSE):
 * the first device back lets the thread at the others; a refused set
 * that keeps the old rate as it is (Refused = FALSE): wanted back, the
 * old rate is taken as set while some CPUs hold the refused one; a
 * marked rate that waits out the refused rate's time whatever is wanted
 * (Prompt = FALSE): a ceiling that drops back to the old rate waits
 * up to the whole deny time while some CPUs run above it.
 *
 * The range thread is the same with a range for the rate: a refused
 * range forgets the range set (cd_range_set = false) and only the
 * refused range itself waits.  The thread's timed wait is modelled by
 * its end: the refused rate's time is over (Td) or a kick (Gt).
 *
 * Not modelled: the domain going away (CpuFreqGone.tla); the load
 * (CpuFreq.tla).
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Gate,     \* the threads and cpufreq_domain_rate test cd_suspended
          Wait,     \* cpufreq_domain_suspend: while (cd_busy != 0) cv_wait
          Stale,    \* cpufreq_domain_resume: cd_stale = true
          Count,    \* cd_suspended++ and --, not a flag
          Refused,  \* cpufreq_thread, a set that failed: cd_stale = true
          Prompt    \* a marked rate waits only if it is the refused one

CPUs == {1, 2}
Vals == {1, 2}

(* --fair algorithm CpuFreqSleep
variables
    on = [c \in CPUs |-> TRUE],     \* the CPU's hardware is switched on
    hw = [c \in CPUs |-> 0],        \* what it was given; 0: nothing
    cur = 0,            \* cd_cur, cd_lo/cd_hi: what was last handed down
    want = 1,           \* what the policy and the requests resolve to
    kick = TRUE,        \* cd_kick
    suspended = 0,      \* cd_suspended
    busy = 0,           \* cd_busy
    stale = FALSE,      \* cd_stale, !cd_range_set
    fails = 0,          \* sets refused so far
    denied = 0,         \* cd_denied: the rate last refused; 0: none
    waiting = FALSE,    \* now < cd_denied_until
    hold = FALSE,       \* the thread waits for the refused rate's time
    bad = FALSE;

define
    Safe == ~bad
    AllOn == \A c \in CPUs : on[c]
    \* cpufreq_resolve: the refused rate, while it waits, is cd_cur.
    Held == waiting /\ want = denied
    Target == IF Held THEN cur ELSE want
    \* Asleep with nothing on its way, and not for the refused rate.
    Settled == ((pc["thread"] = "Gw" \/ (pc["thread"] = "Gt" /\ ~hold))
                   /\ ~kick /\ suspended = 0) =>
                   \A c \in CPUs : hw[c] = want
    Ends == <>[](\A c \in CPUs : on[c] /\ hw[c] = want)
end define;

process thread = "thread"
variables t = 0, ok = TRUE, was = FALSE;
begin
G1: while TRUE do
        kick := FALSE;
        if Gate /\ suspended # 0 then
Gs:         await kick;                 \* cv_wait: the resume kicks
        elsif Target = cur /\ ~stale /\ ~waiting then
Gw:         await kick;                 \* cv_wait
        elsif Target = cur /\ (~stale \/ IF Prompt THEN Held ELSE waiting)
        then
            hold := Held;
Gt:         await kick \/ ~waiting;    \* cv_timedwait
        else
            t := Target;
            was := stale;
            stale := FALSE;
            busy := busy + 1;
G2:         \* ca_set or ca_range: every CPU of the domain, asleep
            if ~AllOn then
                bad := TRUE;
            end if;
            either
                hw := [c \in CPUs |-> IF on[c] THEN t ELSE hw[c]];
                ok := TRUE;
            or
                await fails < 2;        \* refused, after some CPUs
                with S \in SUBSET CPUs do
                    hw := [c \in CPUs |->
                              IF c \in S /\ on[c] THEN t ELSE hw[c]];
                end with;
                fails := fails + 1;
                ok := FALSE;
            end either;
G3:         busy := busy - 1;
            if ok then
                cur := t;
                denied := 0;
                waiting := FALSE;
            else
                if Refused \/ was then
                    stale := TRUE;
                end if;
                denied := t;
                waiting := TRUE;
            end if;
        end if;
    end while;
end process;

process pmf = "pmf"
variables n = 0, done = {}, slept = FALSE;
begin
M0: while n < 2 do
        n := n + 1;
        slept := FALSE;
M1:     while done # CPUs /\ ~slept do
            either
                with c \in CPUs \ done do
                    suspended := IF Count THEN suspended + 1 ELSE 1;
                    done := done \cup {c};
                end with;
M1w:            await ~Wait \/ busy = 0;
            or
                slept := TRUE;          \* a device refused: back up
            end either;
        end while;
M2:     if done = CPUs /\ ~slept then
            \* The machine sleeps and wakes.
            on := [c \in CPUs |-> FALSE];
            hw := [c \in CPUs |-> 0];
        end if;
M3:     while done # {} do
            with c \in done do
                on[c] := TRUE;          \* the driver: the CPU on again
                done := done \ {c};
            end with;
M3b:        \* cpufreq_domain_resume
            if Stale then
                stale := TRUE;
            end if;
            if Count then
                if suspended = 1 then
                    kick := TRUE;
                end if;
                suspended := suspended - 1;
            else
                suspended := 0;
                kick := TRUE;
            end if;
        end while;
    end while;
end process;

process admin = "admin"
variables k = 0;
begin
A0: while k < 2 do
        k := k + 1;
A1:     with v \in Vals do              \* with the lock, and the kick
            want := v;
        end with;
        kick := TRUE;
    end while;
end process;

process timer = "timer"
begin
Td: while TRUE do
        await waiting;                  \* now reaches cd_denied_until
        waiting := FALSE;
    end while;
end process;

process reader = "reader"
variables r = 0;
begin
E0: while r < 2 do
        r := r + 1;
E1:     if ~Gate \/ suspended = 0 then
            busy := busy + 1;
E2:         if ~AllOn then              \* ca_get, asleep
                bad := TRUE;
            end if;
E3:         busy := busy - 1;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "cc3f3749" /\ chksum(tla) = "2046f363")
VARIABLES on, hw, cur, want, kick, suspended, busy, stale, fails, denied,
          waiting, hold, bad, pc

(* define statement *)
Safe == ~bad
AllOn == \A c \in CPUs : on[c]

Held == waiting /\ want = denied
Target == IF Held THEN cur ELSE want

Settled == ((pc["thread"] = "Gw" \/ (pc["thread"] = "Gt" /\ ~hold))
               /\ ~kick /\ suspended = 0) =>
               \A c \in CPUs : hw[c] = want
Ends == <>[](\A c \in CPUs : on[c] /\ hw[c] = want)

VARIABLES t, ok, was, n, done, slept, k, r

vars == << on, hw, cur, want, kick, suspended, busy, stale, fails, denied,
           waiting, hold, bad, pc, t, ok, was, n, done, slept, k, r >>

ProcSet == {"thread"} \cup {"pmf"} \cup {"admin"} \cup {"timer"} \cup {"reader"}

Init == (* Global variables *)
        /\ on = [c \in CPUs |-> TRUE]
        /\ hw = [c \in CPUs |-> 0]
        /\ cur = 0
        /\ want = 1
        /\ kick = TRUE
        /\ suspended = 0
        /\ busy = 0
        /\ stale = FALSE
        /\ fails = 0
        /\ denied = 0
        /\ waiting = FALSE
        /\ hold = FALSE
        /\ bad = FALSE
        (* Process thread *)
        /\ t = 0
        /\ ok = TRUE
        /\ was = FALSE
        (* Process pmf *)
        /\ n = 0
        /\ done = {}
        /\ slept = FALSE
        (* Process admin *)
        /\ k = 0
        (* Process reader *)
        /\ r = 0
        /\ pc = [self \in ProcSet |-> CASE self = "thread" -> "G1"
                                        [] self = "pmf" -> "M0"
                                        [] self = "admin" -> "A0"
                                        [] self = "timer" -> "Td"
                                        [] self = "reader" -> "E0"]

G1 == /\ pc["thread"] = "G1"
      /\ kick' = FALSE
      /\ IF Gate /\ suspended # 0
            THEN /\ pc' = [pc EXCEPT !["thread"] = "Gs"]
                 /\ UNCHANGED << busy, stale, hold, t, was >>
            ELSE /\ IF Target = cur /\ ~stale /\ ~waiting
                       THEN /\ pc' = [pc EXCEPT !["thread"] = "Gw"]
                            /\ UNCHANGED << busy, stale, hold, t, was >>
                       ELSE /\ IF Target = cur /\ (~stale \/ IF Prompt THEN Held ELSE waiting)
                                  THEN /\ hold' = Held
                                       /\ pc' = [pc EXCEPT !["thread"] = "Gt"]
                                       /\ UNCHANGED << busy, stale, t, was >>
                                  ELSE /\ t' = Target
                                       /\ was' = stale
                                       /\ stale' = FALSE
                                       /\ busy' = busy + 1
                                       /\ pc' = [pc EXCEPT !["thread"] = "G2"]
                                       /\ hold' = hold
      /\ UNCHANGED << on, hw, cur, want, suspended, fails, denied, waiting,
                      bad, ok, n, done, slept, k, r >>

Gs == /\ pc["thread"] = "Gs"
      /\ kick
      /\ pc' = [pc EXCEPT !["thread"] = "G1"]
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, n, done, slept,
                      k, r >>

Gw == /\ pc["thread"] = "Gw"
      /\ kick
      /\ pc' = [pc EXCEPT !["thread"] = "G1"]
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, n, done, slept,
                      k, r >>

Gt == /\ pc["thread"] = "Gt"
      /\ kick \/ ~waiting
      /\ pc' = [pc EXCEPT !["thread"] = "G1"]
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, n, done, slept,
                      k, r >>

G2 == /\ pc["thread"] = "G2"
      /\ IF ~AllOn
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ \/ /\ hw' = [c \in CPUs |-> IF on[c] THEN t ELSE hw[c]]
            /\ ok' = TRUE
            /\ fails' = fails
         \/ /\ fails < 2
            /\ \E S \in SUBSET CPUs:
                 hw' = [c \in CPUs |->
                           IF c \in S /\ on[c] THEN t ELSE hw[c]]
            /\ fails' = fails + 1
            /\ ok' = FALSE
      /\ pc' = [pc EXCEPT !["thread"] = "G3"]
      /\ UNCHANGED << on, cur, want, kick, suspended, busy, stale, denied,
                      waiting, hold, t, was, n, done, slept, k, r >>

G3 == /\ pc["thread"] = "G3"
      /\ busy' = busy - 1
      /\ IF ok
            THEN /\ cur' = t
                 /\ denied' = 0
                 /\ waiting' = FALSE
                 /\ stale' = stale
            ELSE /\ IF Refused \/ was
                       THEN /\ stale' = TRUE
                       ELSE /\ TRUE
                            /\ stale' = stale
                 /\ denied' = t
                 /\ waiting' = TRUE
                 /\ cur' = cur
      /\ pc' = [pc EXCEPT !["thread"] = "G1"]
      /\ UNCHANGED << on, hw, want, kick, suspended, fails, hold, bad, t, ok,
                      was, n, done, slept, k, r >>

thread == G1 \/ Gs \/ Gw \/ Gt \/ G2 \/ G3

M0 == /\ pc["pmf"] = "M0"
      /\ IF n < 2
            THEN /\ n' = n + 1
                 /\ slept' = FALSE
                 /\ pc' = [pc EXCEPT !["pmf"] = "M1"]
            ELSE /\ pc' = [pc EXCEPT !["pmf"] = "Done"]
                 /\ UNCHANGED << n, slept >>
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, done, k, r >>

M1 == /\ pc["pmf"] = "M1"
      /\ IF done # CPUs /\ ~slept
            THEN /\ \/ /\ \E c \in CPUs \ done:
                            /\ suspended' = IF Count THEN suspended + 1 ELSE 1
                            /\ done' = (done \cup {c})
                       /\ pc' = [pc EXCEPT !["pmf"] = "M1w"]
                       /\ slept' = slept
                    \/ /\ slept' = TRUE
                       /\ pc' = [pc EXCEPT !["pmf"] = "M1"]
                       /\ UNCHANGED <<suspended, done>>
            ELSE /\ pc' = [pc EXCEPT !["pmf"] = "M2"]
                 /\ UNCHANGED << suspended, done, slept >>
      /\ UNCHANGED << on, hw, cur, want, kick, busy, stale, fails, denied,
                      waiting, hold, bad, t, ok, was, n, k, r >>

M1w == /\ pc["pmf"] = "M1w"
       /\ ~Wait \/ busy = 0
       /\ pc' = [pc EXCEPT !["pmf"] = "M1"]
       /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                       denied, waiting, hold, bad, t, ok, was, n, done, slept,
                       k, r >>

M2 == /\ pc["pmf"] = "M2"
      /\ IF done = CPUs /\ ~slept
            THEN /\ on' = [c \in CPUs |-> FALSE]
                 /\ hw' = [c \in CPUs |-> 0]
            ELSE /\ TRUE
                 /\ UNCHANGED << on, hw >>
      /\ pc' = [pc EXCEPT !["pmf"] = "M3"]
      /\ UNCHANGED << cur, want, kick, suspended, busy, stale, fails, denied,
                      waiting, hold, bad, t, ok, was, n, done, slept, k, r >>

M3 == /\ pc["pmf"] = "M3"
      /\ IF done # {}
            THEN /\ \E c \in done:
                      /\ on' = [on EXCEPT ![c] = TRUE]
                      /\ done' = done \ {c}
                 /\ pc' = [pc EXCEPT !["pmf"] = "M3b"]
            ELSE /\ pc' = [pc EXCEPT !["pmf"] = "M0"]
                 /\ UNCHANGED << on, done >>
      /\ UNCHANGED << hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, n, slept, k, r >>

M3b == /\ pc["pmf"] = "M3b"
       /\ IF Stale
             THEN /\ stale' = TRUE
             ELSE /\ TRUE
                  /\ stale' = stale
       /\ IF Count
             THEN /\ IF suspended = 1
                        THEN /\ kick' = TRUE
                        ELSE /\ TRUE
                             /\ kick' = kick
                  /\ suspended' = suspended - 1
             ELSE /\ suspended' = 0
                  /\ kick' = TRUE
       /\ pc' = [pc EXCEPT !["pmf"] = "M3"]
       /\ UNCHANGED << on, hw, cur, want, busy, fails, denied, waiting, hold,
                       bad, t, ok, was, n, done, slept, k, r >>

pmf == M0 \/ M1 \/ M1w \/ M2 \/ M3 \/ M3b

A0 == /\ pc["admin"] = "A0"
      /\ IF k < 2
            THEN /\ k' = k + 1
                 /\ pc' = [pc EXCEPT !["admin"] = "A1"]
            ELSE /\ pc' = [pc EXCEPT !["admin"] = "Done"]
                 /\ k' = k
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, n, done, slept,
                      r >>

A1 == /\ pc["admin"] = "A1"
      /\ \E v \in Vals:
           want' = v
      /\ kick' = TRUE
      /\ pc' = [pc EXCEPT !["admin"] = "A0"]
      /\ UNCHANGED << on, hw, cur, suspended, busy, stale, fails, denied,
                      waiting, hold, bad, t, ok, was, n, done, slept, k, r >>

admin == A0 \/ A1

Td == /\ pc["timer"] = "Td"
      /\ waiting
      /\ waiting' = FALSE
      /\ pc' = [pc EXCEPT !["timer"] = "Td"]
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, hold, bad, t, ok, was, n, done, slept, k, r >>

timer == Td

E0 == /\ pc["reader"] = "E0"
      /\ IF r < 2
            THEN /\ r' = r + 1
                 /\ pc' = [pc EXCEPT !["reader"] = "E1"]
            ELSE /\ pc' = [pc EXCEPT !["reader"] = "Done"]
                 /\ r' = r
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, bad, t, ok, was, n, done, slept,
                      k >>

E1 == /\ pc["reader"] = "E1"
      /\ IF ~Gate \/ suspended = 0
            THEN /\ busy' = busy + 1
                 /\ pc' = [pc EXCEPT !["reader"] = "E2"]
            ELSE /\ pc' = [pc EXCEPT !["reader"] = "E0"]
                 /\ busy' = busy
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, stale, fails, denied,
                      waiting, hold, bad, t, ok, was, n, done, slept, k, r >>

E2 == /\ pc["reader"] = "E2"
      /\ IF ~AllOn
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["reader"] = "E3"]
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, busy, stale, fails,
                      denied, waiting, hold, t, ok, was, n, done, slept, k, r >>

E3 == /\ pc["reader"] = "E3"
      /\ busy' = busy - 1
      /\ pc' = [pc EXCEPT !["reader"] = "E0"]
      /\ UNCHANGED << on, hw, cur, want, kick, suspended, stale, fails, denied,
                      waiting, hold, bad, t, ok, was, n, done, slept, k, r >>

reader == E0 \/ E1 \/ E2 \/ E3

Next == thread \/ pmf \/ admin \/ timer \/ reader

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

=============================================================================
