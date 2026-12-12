---------------------------- MODULE XhciDequeue ----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Where the controller goes on after a transfer ring was stopped
 * (sys/dev/usb/xhci.c: xhci_pipe_restart, xhci_set_dequeue,
 * xhci_ring_noop, xhci_ring_put).
 *
 * A ring of N places.  The driver puts a transfer of Len TRBs at its
 * enqueue position with its cycle state as the TRBs' cycle bit (the
 * ring wrapping in between flips it) and rings the doorbell; the
 * controller runs the TRB at its dequeue position when that TRB's
 * cycle bit is its own cycle state, and steps on; the last TRB of a
 * transfer completes it.  Both flip their cycle state where the ring
 * wraps.  The controller may halt on a TRB of the transfer out (an
 * error, a stall): it stands there, Halted, and the driver completes
 * the transfer with the error -- from then on its buffer may be in use
 * again.  A recovery (of a halt, or an abort) resets or stops the
 * endpoint, tells the controller where to go on (Set TR Dequeue
 * Pointer) and then lets transfers be put again.
 *
 * The controller modelled may start a stopped endpoint by itself
 * (SelfStart), any time, with no doorbell rung.  None should (xHCI
 * 1.2, 4.8.3, figure 4-5: a stopped endpoint runs again on a doorbell
 * or a Configure Endpoint Command); an emulated one does, when its
 * device has data.  The question is what it then finds to run.
 *
 * Mode = "enq" is the code: the new dequeue pointer is the driver's
 * enqueue position, with its cycle state.  Every TRB on the ring is
 * made a No Op TRB that keeps its cycle bit (xhci_ring_noop): before
 * the Reset Endpoint Command when the endpoint is halted -- the
 * controller touches nothing of a halted ring -- (NoopHalt), and
 * before the Set TR Dequeue Pointer Command in any case (Noop).  The
 * TRB at the enqueue position is never the controller's until a
 * transfer is put there.  An endpoint found running when the command
 * comes is stopped once more.  The rewrite before the reset is the one
 * that matters: with it the model holds without the other (Noop =
 * FALSE), which only spares the transfer being aborted.
 *
 * OnlyOurs: the controller runs nothing but the transfer the driver
 * has out, the one being aborted (alive until the recovery ends:
 * equivalent to its finishing before the stop) and No Op TRBs -- in
 * particular nothing of a transfer completed with an error.  AllRun:
 * every transfer put is run or taken back; none waits on the ring for
 * a controller that stands elsewhere.
 *
 * Kept outside the tree, to fail: no rewrite at all (NoopHalt = Noop
 * = FALSE: the rest of a halted transfer is run once the endpoint is
 * reset and starts by itself -- OnlyOurs); the rewrite only before the
 * Set TR Dequeue Pointer Command (NoopHalt = FALSE: the same, between
 * the reset and the rewrite); the pointer set to the start of the ring
 * and the ring emptied after the command (Mode = "start", which this
 * code did for a while: old TRBs with the right cycle bit stand at the
 * start meanwhile and are run, after which the controller is past the
 * place where the next transfer is put -- OnlyOurs, and the silence
 * seen in a test run); the ring emptied first and the pointer set
 * after, without a look at the command's result (Mode = "empty", the
 * code before that -- OnlyOurs or AllRun).  With SelfStart = FALSE all
 * of them hold: a controller that keeps to the specification shows
 * none of it.
 *)
EXTENDS Naturals

CONSTANTS N, Len, Mode, Noop, NoopHalt, SelfStart, MaxXfer, MaxRec,
          MaxSelf, MaxHalt

(* --algorithm XhciDequeue {
variables
  ring = [i \in 0..N-1 |-> [cyc |-> 0, id |-> 0, last |-> FALSE]],
  enq = 0, cs = 1,     \* xr_ep, xr_cs
  deq = 0, ccs = 1,    \* the controller's dequeue pointer, cycle state
  ep = "Stopped",      \* the endpoint context's state
  cur = 0,             \* the transfer the driver has out
  aborting = 0,        \* the one a recovery under way takes back
  next = 1,
  held = FALSE,        \* is_halted, or an abort under way
  needrec = FALSE,     \* halted: a recovery is due
  recs = 0, selfs = 0, halts = 0,
  bad = FALSE;

define {
  NoopId == 99
  \* xhci_ring_noop: every TRB a No Op TRB, its cycle bit kept
  NoopRing(r) == [i \in 0..N-1 |-> [cyc |-> r[i].cyc, id |-> NoopId,
                                     last |-> FALSE]]
  \* xhci_ring_put: Len TRBs from e on, the cycle bit flipped past the
  \* end of the ring
  PutRing(r, e, c, x) ==
    [i \in 0..N-1 |->
      LET j == (i + N - e) % N IN
      IF j < Len
      THEN [cyc |-> IF e + j >= N THEN 1 - c ELSE c, id |-> x,
            last |-> j = Len - 1]
      ELSE r[i]]
  OnlyOurs == ~bad
  AllRun == <>[](next > MaxXfer /\ cur = 0)
}

macro adv(p, c) {
  if (p = N - 1) { p := 0; c := 1 - c } else { p := p + 1 }
}

\* The controller: runs what stands at its dequeue pointer with its
\* cycle state as cycle bit, and steps on -- or halts on it.
fair process (ctrl = "ctrl") {
C0: while (TRUE) {
      await ep = "Running" /\ ring[deq].cyc = ccs;
      either {
        if (ring[deq].id = NoopId) {
          skip;
        } else if (cur # 0 /\ ring[deq].id = cur) {
          if (ring[deq].last) { cur := 0 };
        } else if (aborting = 0 \/ ring[deq].id # aborting) {
          bad := TRUE;
        };
        adv(deq, ccs);
      } or {
        \* an error or a stall on a TRB of the transfer out: the
        \* driver completes the transfer with it (its buffer may be
        \* used again) and holds the ring for the recovery
        await halts < MaxHalt /\ cur # 0 /\ ring[deq].id = cur;
        halts := halts + 1;
        ep := "Halted";
        cur := 0;
        held := TRUE;
        needrec := TRUE;
      }
    }
}

\* A stopped endpoint started with no doorbell.
process (self = "self") {
S0: while (selfs < MaxSelf) {
      await SelfStart /\ ep = "Stopped";
      ep := "Running";
      selfs := selfs + 1;
    }
}

fair process (drv = "drv") {
D0: while (TRUE) {
      either {
        \* xhci_ring_put and the doorbell
        await cur = 0 /\ next <= MaxXfer /\ ~held;
        ring := PutRing(ring, enq, cs, next);
        cs := IF enq + Len >= N THEN 1 - cs ELSE cs;
        enq := (enq + Len) % N;
        cur := next;
        next := next + 1;
        ep := "Running";
      } or {
        \* xhci_pipe_restart: the recovery of a halt, or an abort
        await needrec \/ recs < MaxRec;
        if (~needrec) { recs := recs + 1 };
        held := TRUE;
R1:     needrec := FALSE;
        if (cur # 0) {
          aborting := cur;
          cur := 0;
        };
        \* halted: nothing of the ring is run until the reset
        if (ep = "Halted" /\ NoopHalt) { ring := NoopRing(ring) };
R1b:    ep := "Stopped";                   \* Reset or Stop Endpoint
R1n:    if (Noop) { ring := NoopRing(ring) };
R2:     if (Mode = "enq") {
          \* xhci_set_dequeue; refused on a running endpoint
          if (ep = "Stopped") {
            deq := enq;
            ccs := cs;
          } else {
            goto R1;
          }
        } else if (Mode = "start") {
          if (ep = "Stopped") {
            deq := 0;
            ccs := 1;
          } else {
            goto R1;
          };
R3a:      ring := [i \in 0..N-1 |-> [cyc |-> 0, id |-> 0, last |-> FALSE]];
          enq := 0;
          cs := 1;
        } else {
          ring := [i \in 0..N-1 |-> [cyc |-> 0, id |-> 0, last |-> FALSE]];
          enq := 0;
          cs := 1;
R3b:      if (ep = "Stopped") {
            deq := 0;
            ccs := 1;
          }
        };
R4:     aborting := 0;
        held := FALSE;
      }
    }
}
} *)
\* BEGIN TRANSLATION
VARIABLES ring, enq, cs, deq, ccs, ep, cur, aborting, next, held, needrec, 
          recs, selfs, halts, bad, pc

(* define statement *)
NoopId == 99

NoopRing(r) == [i \in 0..N-1 |-> [cyc |-> r[i].cyc, id |-> NoopId,
                                   last |-> FALSE]]


PutRing(r, e, c, x) ==
  [i \in 0..N-1 |->
    LET j == (i + N - e) % N IN
    IF j < Len
    THEN [cyc |-> IF e + j >= N THEN 1 - c ELSE c, id |-> x,
          last |-> j = Len - 1]
    ELSE r[i]]
OnlyOurs == ~bad
AllRun == <>[](next > MaxXfer /\ cur = 0)


vars == << ring, enq, cs, deq, ccs, ep, cur, aborting, next, held, needrec, 
           recs, selfs, halts, bad, pc >>

ProcSet == {"ctrl"} \cup {"self"} \cup {"drv"}

Init == (* Global variables *)
        /\ ring = [i \in 0..N-1 |-> [cyc |-> 0, id |-> 0, last |-> FALSE]]
        /\ enq = 0
        /\ cs = 1
        /\ deq = 0
        /\ ccs = 1
        /\ ep = "Stopped"
        /\ cur = 0
        /\ aborting = 0
        /\ next = 1
        /\ held = FALSE
        /\ needrec = FALSE
        /\ recs = 0
        /\ selfs = 0
        /\ halts = 0
        /\ bad = FALSE
        /\ pc = [self \in ProcSet |-> CASE self = "ctrl" -> "C0"
                                        [] self = "self" -> "S0"
                                        [] self = "drv" -> "D0"]

C0 == /\ pc["ctrl"] = "C0"
      /\ ep = "Running" /\ ring[deq].cyc = ccs
      /\ \/ /\ IF ring[deq].id = NoopId
                  THEN /\ TRUE
                       /\ UNCHANGED << cur, bad >>
                  ELSE /\ IF cur # 0 /\ ring[deq].id = cur
                             THEN /\ IF ring[deq].last
                                        THEN /\ cur' = 0
                                        ELSE /\ TRUE
                                             /\ cur' = cur
                                  /\ bad' = bad
                             ELSE /\ IF aborting = 0 \/ ring[deq].id # aborting
                                        THEN /\ bad' = TRUE
                                        ELSE /\ TRUE
                                             /\ bad' = bad
                                  /\ cur' = cur
            /\ IF deq = N - 1
                  THEN /\ deq' = 0
                       /\ ccs' = 1 - ccs
                  ELSE /\ deq' = deq + 1
                       /\ ccs' = ccs
            /\ UNCHANGED <<ep, held, needrec, halts>>
         \/ /\ halts < MaxHalt /\ cur # 0 /\ ring[deq].id = cur
            /\ halts' = halts + 1
            /\ ep' = "Halted"
            /\ cur' = 0
            /\ held' = TRUE
            /\ needrec' = TRUE
            /\ UNCHANGED <<deq, ccs, bad>>
      /\ pc' = [pc EXCEPT !["ctrl"] = "C0"]
      /\ UNCHANGED << ring, enq, cs, aborting, next, recs, selfs >>

ctrl == C0

S0 == /\ pc["self"] = "S0"
      /\ IF selfs < MaxSelf
            THEN /\ SelfStart /\ ep = "Stopped"
                 /\ ep' = "Running"
                 /\ selfs' = selfs + 1
                 /\ pc' = [pc EXCEPT !["self"] = "S0"]
            ELSE /\ pc' = [pc EXCEPT !["self"] = "Done"]
                 /\ UNCHANGED << ep, selfs >>
      /\ UNCHANGED << ring, enq, cs, deq, ccs, cur, aborting, next, held, 
                      needrec, recs, halts, bad >>

self == S0

D0 == /\ pc["drv"] = "D0"
      /\ \/ /\ cur = 0 /\ next <= MaxXfer /\ ~held
            /\ ring' = PutRing(ring, enq, cs, next)
            /\ cs' = (IF enq + Len >= N THEN 1 - cs ELSE cs)
            /\ enq' = (enq + Len) % N
            /\ cur' = next
            /\ next' = next + 1
            /\ ep' = "Running"
            /\ pc' = [pc EXCEPT !["drv"] = "D0"]
            /\ UNCHANGED <<held, recs>>
         \/ /\ needrec \/ recs < MaxRec
            /\ IF ~needrec
                  THEN /\ recs' = recs + 1
                  ELSE /\ TRUE
                       /\ recs' = recs
            /\ held' = TRUE
            /\ pc' = [pc EXCEPT !["drv"] = "R1"]
            /\ UNCHANGED <<ring, enq, cs, ep, cur, next>>
      /\ UNCHANGED << deq, ccs, aborting, needrec, selfs, halts, bad >>

R1 == /\ pc["drv"] = "R1"
      /\ needrec' = FALSE
      /\ IF cur # 0
            THEN /\ aborting' = cur
                 /\ cur' = 0
            ELSE /\ TRUE
                 /\ UNCHANGED << cur, aborting >>
      /\ IF ep = "Halted" /\ NoopHalt
            THEN /\ ring' = NoopRing(ring)
            ELSE /\ TRUE
                 /\ ring' = ring
      /\ pc' = [pc EXCEPT !["drv"] = "R1b"]
      /\ UNCHANGED << enq, cs, deq, ccs, ep, next, held, recs, selfs, halts, 
                      bad >>

R1b == /\ pc["drv"] = "R1b"
       /\ ep' = "Stopped"
       /\ pc' = [pc EXCEPT !["drv"] = "R1n"]
       /\ UNCHANGED << ring, enq, cs, deq, ccs, cur, aborting, next, held, 
                       needrec, recs, selfs, halts, bad >>

R1n == /\ pc["drv"] = "R1n"
       /\ IF Noop
             THEN /\ ring' = NoopRing(ring)
             ELSE /\ TRUE
                  /\ ring' = ring
       /\ pc' = [pc EXCEPT !["drv"] = "R2"]
       /\ UNCHANGED << enq, cs, deq, ccs, ep, cur, aborting, next, held, 
                       needrec, recs, selfs, halts, bad >>

R2 == /\ pc["drv"] = "R2"
      /\ IF Mode = "enq"
            THEN /\ IF ep = "Stopped"
                       THEN /\ deq' = enq
                            /\ ccs' = cs
                            /\ pc' = [pc EXCEPT !["drv"] = "R4"]
                       ELSE /\ pc' = [pc EXCEPT !["drv"] = "R1"]
                            /\ UNCHANGED << deq, ccs >>
                 /\ UNCHANGED << ring, enq, cs >>
            ELSE /\ IF Mode = "start"
                       THEN /\ IF ep = "Stopped"
                                  THEN /\ deq' = 0
                                       /\ ccs' = 1
                                       /\ pc' = [pc EXCEPT !["drv"] = "R3a"]
                                  ELSE /\ pc' = [pc EXCEPT !["drv"] = "R1"]
                                       /\ UNCHANGED << deq, ccs >>
                            /\ UNCHANGED << ring, enq, cs >>
                       ELSE /\ ring' = [i \in 0..N-1 |-> [cyc |-> 0, id |-> 0, last |-> FALSE]]
                            /\ enq' = 0
                            /\ cs' = 1
                            /\ pc' = [pc EXCEPT !["drv"] = "R3b"]
                            /\ UNCHANGED << deq, ccs >>
      /\ UNCHANGED << ep, cur, aborting, next, held, needrec, recs, selfs, 
                      halts, bad >>

R3a == /\ pc["drv"] = "R3a"
       /\ ring' = [i \in 0..N-1 |-> [cyc |-> 0, id |-> 0, last |-> FALSE]]
       /\ enq' = 0
       /\ cs' = 1
       /\ pc' = [pc EXCEPT !["drv"] = "R4"]
       /\ UNCHANGED << deq, ccs, ep, cur, aborting, next, held, needrec, recs, 
                       selfs, halts, bad >>

R3b == /\ pc["drv"] = "R3b"
       /\ IF ep = "Stopped"
             THEN /\ deq' = 0
                  /\ ccs' = 1
             ELSE /\ TRUE
                  /\ UNCHANGED << deq, ccs >>
       /\ pc' = [pc EXCEPT !["drv"] = "R4"]
       /\ UNCHANGED << ring, enq, cs, ep, cur, aborting, next, held, needrec, 
                       recs, selfs, halts, bad >>

R4 == /\ pc["drv"] = "R4"
      /\ aborting' = 0
      /\ held' = FALSE
      /\ pc' = [pc EXCEPT !["drv"] = "D0"]
      /\ UNCHANGED << ring, enq, cs, deq, ccs, ep, cur, next, needrec, recs, 
                      selfs, halts, bad >>

drv == D0 \/ R1 \/ R1b \/ R1n \/ R2 \/ R3a \/ R3b \/ R4

Next == ctrl \/ self \/ drv

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(ctrl)
        /\ WF_vars(drv)

\* END TRANSLATION
=============================================================================
