--------------------------- MODULE CalloutMove ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A callout scheduled again while its function runs, and halted
 * (callout_schedule_locked, callout_halt, callout_wait and
 * callout_softclock in sys/kern/kern_timeout.c).
 *
 * A callout belongs to one CPU (c_cpu): it is on that CPU's lists
 * when pending, and that CPU's cc_active names it while its function
 * runs.  callout_schedule() may move a callout that is not pending to
 * the CPU of its caller.  callout_halt() takes the callout off its
 * list and, if the callout's CPU has it as cc_active, waits for the
 * function to return.
 *
 * So everything that asks whether the function is running looks at
 * the callout's CPU only: a callout must not move while it runs.
 * The code leaves it where it is in that case.
 *
 * Checked, for a thread on another CPU that schedules the callout
 * again and halts it, any number of times, while the first CPU runs
 * it:
 * - when callout_halt() returns the function is not running, and the
 *   function never runs twice at once (NoAssert);
 * - every halt returns (Returns).
 *
 * The labels follow the code.  callout_softclock, for each CPU: S1
 * the callout taken off the list, cc_active set, the lock given up,
 * S2 the function runs, S3 it has returned, cc_active cleared.
 * callout_schedule_locked: T1.  callout_halt: T2, with callout_wait's
 * loop at T2w.  T3 what the caller may now do (free it).
 *
 * CalloutMove.cfg is the code (Move = "idle": a callout moves only
 * when it is not running).  Kept outside the tree, to fail: a callout
 * moved whenever it is not pending (Move = "always"), as it was.
 *
 * Not modelled: the wheel and its times, a callout bound to a CPU,
 * the lock of the destination CPU being busy (the callout then stays,
 * as if Move were "never"), the interlock callout_halt() gives up
 * while it waits, the kernel lock of callouts that are not MP-safe.
 *)
EXTENDS Naturals, TLC

CONSTANTS CPUs,         \* at least two
          Home,         \* the CPU the callout starts on
          Other,        \* the CPU of the thread that reschedules
          Rounds,
          Move          \* "idle" or "always"

(* --fair algorithm CalloutMove
variables
    ccpu = Home,                        \* c_cpu
    pending = TRUE,                     \* CALLOUT_PENDING
    active = [p \in CPUs |-> FALSE],    \* cc_active == c
    inside = 0,                         \* invocations in progress
    bad = FALSE;

process softclock \in CPUs
begin
S0: while TRUE do
S1:     await pending /\ ccpu = self;
        pending := FALSE;
        active[self] := TRUE;
S2:     inside := inside + 1;
        if inside > 1 then
            bad := TRUE;                \* twice at once
        end if;
S3:     inside := inside - 1;
        active[self] := FALSE;
    end while;
end process;

process thread = "thread"
variables n = 0;
begin
T0: while n < Rounds do
        n := n + 1;
T1:     if ~pending then                \* callout_schedule_locked
            if Other # ccpu /\
                (Move = "always" \/ ~active[ccpu]) then
                ccpu := Other;
            end if;
            pending := TRUE;
        end if;
T2:     pending := FALSE;               \* callout_halt
T2w:    if active[ccpu] then            \* callout_wait
            await ~active[ccpu];
            pending := FALSE;
            goto T2w;
        end if;
T3:     if inside > 0 then
            bad := TRUE;                \* halted, and still running
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES ccpu, pending, active, inside, bad, pc, n

vars == << ccpu, pending, active, inside, bad, pc, n >>

ProcSet == (CPUs) \cup {"thread"}

Init == (* Global variables *)
        /\ ccpu = Home
        /\ pending = TRUE
        /\ active = [p \in CPUs |-> FALSE]
        /\ inside = 0
        /\ bad = FALSE
        (* Process thread *)
        /\ n = 0
        /\ pc = [self \in ProcSet |-> CASE self \in CPUs -> "S0"
                                        [] self = "thread" -> "T0"]

S0(self) == /\ pc[self] = "S0"
            /\ pc' = [pc EXCEPT ![self] = "S1"]
            /\ UNCHANGED << ccpu, pending, active, inside, bad, n >>

S1(self) == /\ pc[self] = "S1"
            /\ pending /\ ccpu = self
            /\ pending' = FALSE
            /\ active' = [active EXCEPT ![self] = TRUE]
            /\ pc' = [pc EXCEPT ![self] = "S2"]
            /\ UNCHANGED << ccpu, inside, bad, n >>

S2(self) == /\ pc[self] = "S2"
            /\ inside' = inside + 1
            /\ IF inside' > 1
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "S3"]
            /\ UNCHANGED << ccpu, pending, active, n >>

S3(self) == /\ pc[self] = "S3"
            /\ inside' = inside - 1
            /\ active' = [active EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "S0"]
            /\ UNCHANGED << ccpu, pending, bad, n >>

softclock(self) == S0(self) \/ S1(self) \/ S2(self) \/ S3(self)

T0 == /\ pc["thread"] = "T0"
      /\ IF n < Rounds
            THEN /\ n' = n + 1
                 /\ pc' = [pc EXCEPT !["thread"] = "T1"]
            ELSE /\ pc' = [pc EXCEPT !["thread"] = "Done"]
                 /\ n' = n
      /\ UNCHANGED << ccpu, pending, active, inside, bad >>

T1 == /\ pc["thread"] = "T1"
      /\ IF ~pending
            THEN /\ IF Other # ccpu /\
                        (Move = "always" \/ ~active[ccpu])
                       THEN /\ ccpu' = Other
                       ELSE /\ TRUE
                            /\ ccpu' = ccpu
                 /\ pending' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED << ccpu, pending >>
      /\ pc' = [pc EXCEPT !["thread"] = "T2"]
      /\ UNCHANGED << active, inside, bad, n >>

T2 == /\ pc["thread"] = "T2"
      /\ pending' = FALSE
      /\ pc' = [pc EXCEPT !["thread"] = "T2w"]
      /\ UNCHANGED << ccpu, active, inside, bad, n >>

T2w == /\ pc["thread"] = "T2w"
       /\ IF active[ccpu]
             THEN /\ ~active[ccpu]
                  /\ pending' = FALSE
                  /\ pc' = [pc EXCEPT !["thread"] = "T2w"]
             ELSE /\ pc' = [pc EXCEPT !["thread"] = "T3"]
                  /\ UNCHANGED pending
       /\ UNCHANGED << ccpu, active, inside, bad, n >>

T3 == /\ pc["thread"] = "T3"
      /\ IF inside > 0
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["thread"] = "T0"]
      /\ UNCHANGED << ccpu, pending, active, inside, n >>

thread == T0 \/ T1 \/ T2 \/ T2w \/ T3

Next == thread
           \/ (\E self \in CPUs: softclock(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(Next)

\* END TRANSLATION

NoAssert == ~bad

Returns == <>(pc["thread"] = "Done")

=============================================================================
