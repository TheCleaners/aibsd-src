------------------------------- MODULE XhciHalt -------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * xhci(4) (sys/dev/usb/xhci.c): an endpoint that the controller has
 * halted after an error is brought back, against the abort of the
 * transfer and the close of the pipe.
 *
 * The rules:
 * - the controller halts an endpoint on an error (xHCI 4.8.3) and
 *   posts a transfer event; the TD stays where the dequeue pointer is;
 * - xhci_event_transfer, for a USB Transaction Error on a transfer
 *   still in progress that has soft retries left, keeps the transfer
 *   and asks for a soft retry; else it asks for a reset and completes
 *   the transfer with its error.  Either way the ring is held
 *   (is_halted): a transfer started meanwhile is not put on it;
 * - the task (xhci_pipe_restart_async_task) does a soft retry by
 *   Reset Endpoint with TSP and the doorbell, having looked again,
 *   after the command, that it is still wanted; a reset by
 *   xhci_pipe_restart (Reset Endpoint, then Set TR Dequeue Pointer
 *   to where the next transfer will be put, for which see
 *   XhciDequeue.tla); then, if the host's sequence state was reset,
 *   the device's is by a request (xhci_recover_request) whose
 *   completion (xhci_recover_request_done) runs the task again; and
 *   only then releases the ring and starts the first transfer queued;
 * - an abort (xhci_abortx) runs xhci_pipe_restart too: that turns a
 *   soft retry wanted into a reset, and when it is the one to reset
 *   a halted endpoint it asks the task for what follows;
 * - a command may fail or not be answered.  xhci_pipe_restart forgets
 *   what was on the ring only when Set TR Dequeue Pointer has succeeded,
 *   on an endpoint it has seen stopped; else the endpoint is given up
 *   (xhci_pipe_dead): the ring stays held, the transfer under way
 *   completes with an error, and nothing is put on a ring that the
 *   driver and the controller see differently;
 * - resets in a row with no transfer coming through between them are
 *   counted (xp_rcfails): from the WaitAt-th the task waits
 *   (xp_rccallout) before it releases the ring, and after MaxFail the
 *   endpoint is given up.  The task thread, which every pipe of every
 *   controller shares, does not sleep for it;
 * - the pipe's driver may clear the endpoint's halt
 *   (usbd_clear_endpoint_stall -> xhci_cleartoggle): an endpoint given
 *   up then gets the task's reset again, with the count of resets in a
 *   row started anew, and runs only once that has succeeded;
 * - the close (xhci_close_pipe) lets no further request be sent,
 *   stops the wait, waits for the request sent, and takes the task
 *   off or waits for it.
 *
 * A command sleeps with the lock released: the controller executes
 * it (the labels ending in r, s, c, q, e), and its caller goes on
 * when it has the lock again (the label after).  Events are handled
 * in the order the controller posts them, so a command's completion
 * is seen after the transfer events before it: a command step waits
 * for the event handler here.
 *
 * Checked, for two transfers on a serialised pipe whose queue runs on
 * after an abort, a bounded number of errors, a bounded number of
 * commands that fail, an abort of the first transfer in progress at
 * any moment, and the close once the queue is empty or the endpoint
 * given up:
 * - a TD runs only while host and device agree on the sequence state:
 *   never between a Reset Endpoint without TSP and the device's
 *   request done (Sync);
 * - a transfer is put on a ring only when it is empty for the driver
 *   and for the controller, and the endpoint is not halted (the
 *   asserts in Start and at T5);
 * - once the pipe is closed, no task runs or is queued, no request is
 *   out and no wait is running (Safe);
 * - every transfer completes or the endpoint is given up (Done), and
 *   the close finishes (Ends).
 *
 * The labels: H the controller.  I0-I9 xhci_event_transfer.  A0
 * usbd_xfer_abort, A1-A3w xhci_pipe_restart, A4-A5
 * usb_transfer_complete.  T0-T9 the task: T2 the soft retry (T2c the
 * command, T2d the second look), T3 xhci_pipe_restart, T4 the
 * request sent, T4b the count of resets in a row, T5 the ring
 * released, T6-T7 the endpoint given up.  R0 the request's
 * completion.  W0 the wait's callout.  C0-C2 xhci_close_pipe.
 *
 * XhciHalt.cfg is the code (all TRUE).  Kept outside the tree, to
 * fail: xhci_pipe_restart leaving a soft retry wanted (SoftToHard =
 * FALSE): the next transfer is never put on the ring; the task not
 * looking again after its command (Recheck = FALSE), the abort's
 * reset not noted (NoteReset = FALSE) and the ring released before
 * the device's request is done (WaitClear = FALSE): a TD runs with
 * the sequence states apart; the close not waiting for the request
 * (CloseWaits = FALSE): it completes on a closed pipe; the ring
 * emptied before the commands, whatever becomes of them (CheckCmd =
 * FALSE): a transfer is put on a ring whose dequeue pointer the
 * controller still has at the old TD, or on a halted endpoint.
 *
 * NeverDead and NeverWaits do not hold, and are not meant to: checked
 * as invariants, they show that the giving up and the wait are
 * reached.
 *
 * A command of the task's restart that gets no answer has all of the
 * restart tried once more, later, by the callout, as the same failure
 * (CmdRetry; MaxCmdFail = 2 has the second try fail too) -- unless an
 * abort gave the endpoint up meanwhile (RetryChecksDead; without it
 * the ring of an endpoint given up is released: kept outside, to fail).
 *)
EXTENDS Naturals, TLC

CONSTANTS SoftToHard, Recheck, NoteReset, WaitClear, CloseWaits, CheckCmd,
          CmdRetry, RetryChecksDead,
          MaxSoft, MaxErr, MaxAbort, MaxCmdFail, WaitAt, MaxFail,
          MaxRevive, ReviveRestart, ReviveSteps, RecoverClosing

N == 2

(* --algorithm XhciHalt {
variables
  ep = "Running",      \* the endpoint context's state
  td = 1,              \* the transfer whose TD the controller is at
  cookie = 1,          \* the transfer whose TD is on the ring (xr_cookies)
  ev = "none",         \* a transfer event posted and not yet handled
  evx = 0,
  errs = 0,
  st = [x \in 1..N |-> IF x = 1 THEN "inprog" ELSE "queued"],
  head = 1,            \* the first transfer of the pipe's queue
  halted = FALSE,      \* is_halted: the ring is held
  want = "none",       \* xp_rcwant
  soft = 0,            \* xx_softretry
  steps = FALSE,       \* xp_rcsteps: a device request is to be sent
  busy = FALSE,        \* xp_rcbusy: one is out
  fails = 0,           \* xp_rcfails: recoveries in a row
  waited = FALSE,      \* xp_rcwaited
  waitq = FALSE,       \* xp_rccallout is running
  dead = FALSE,        \* xp_dead: the endpoint is given up
  cmdfails = 0,
  noans = {},        \* whose command of this restart got no answer
  retried = FALSE,   \* xp_rcretried
  taskq = FALSE,
  taskrun = FALSE,
  dirty = FALSE,       \* host sequence state reset, device's not yet
  closing = FALSE,
  closed = FALSE,
  aborts = 0,
  revives = 0,
  lock = "";

define {
  Final == {"done", "failed", "cancelled"}
  Sync == ~(ep = "Running" /\ td # 0 /\ dirty)
  Safe == closed => (~busy /\ ~taskrun /\ ~taskq /\ ~waitq)
  Done == <>(dead \/ \A x \in 1..N : st[x] \in Final)
  Ends == <>closed
  \* Not held: to see that the model gets there.
  NeverDead == ~dead
  NeverWaits == ~waitq
}

\* upm_start under the lock.  A TD is put on a ring that is empty for
\* us and for the controller, of an endpoint that can run it.
macro Start(x) {
  if (~halted) {
    assert cookie = 0 /\ td = 0 /\ ep # "Halted";
    cookie := x;
    td := x;
    if (ep = "Stopped") ep := "Running";
  };
  st[x] := "inprog";
}

\* A command executes, or the controller does not take it.
macro Reset(ok, who) {
  either {
    ok := (ep = "Halted");
    if (ep = "Halted") { ep := "Stopped"; dirty := TRUE; };
  } or {
    await cmdfails < MaxCmdFail; cmdfails := cmdfails + 1; ok := FALSE;
    noans := noans \cup {who};
  }
}
macro Stop(who) {
  either { if (ep = "Running") ep := "Stopped"; }
  or { await cmdfails < MaxCmdFail; cmdfails := cmdfails + 1; noans := noans \cup {who}; }
}
macro SetDeq(ok, who) {
  either {
    ok := (ep = "Stopped");
    if (ep = "Stopped") td := 0;
  } or {
    await cmdfails < MaxCmdFail; cmdfails := cmdfails + 1; ok := FALSE;
    noans := noans \cup {who};
  }
}

fair process (HW = "hw")
{
H:  while (TRUE) {
      await ep = "Running" /\ td # 0 /\ ev = "none";
      either { ev := "ok"; evx := td; td := 0; }
      or { await errs < MaxErr; errs := errs + 1;
           ev := "err"; evx := td; ep := "Halted"; }
    }
}

fair process (Intr = "intr")
{
I0: while (TRUE) {
      await ev # "none" /\ lock = ""; lock := "intr";
I1:   if (cookie = evx) {
        if (ev = "err" /\ st[evx] = "inprog" /\ soft < MaxSoft /\
            want = "none" /\ ~halted /\ ~closing) {
          soft := soft + 1;
          halted := TRUE; want := "soft"; taskq := TRUE;
          goto I9;
        } else {
          cookie := 0;
          if (ev = "err" /\ ~dead /\ (~RecoverClosing \/ ~closing)) {
            halted := TRUE; want := "hard"; taskq := TRUE;
          }
        }
      } else goto I9;
I2:   if (st[evx] = "inprog") {
        st[evx] := IF ev = "ok" THEN "done" ELSE "failed";
        head := head + 1;
        soft := 0;
        if (ev = "ok") fails := 0;
      } else goto I9;
I3:   if (head <= N) Start(head);
I9:   ev := "none"; lock := "";
    }
}

fair process (Abort = "abort")
variables ax = 0, aok = FALSE;
{
A0: while (aborts < MaxAbort) {
      either {
        await lock = "" /\ head <= N /\ st[head] = "inprog" /\ ~closing;
        lock := "abort";
        ax := head; st[ax] := "cancelled"; aborts := aborts + 1;
      } or {
        aborts := MaxAbort; goto A0;
      };
A1:   if (dead) goto A4;
      else {
        if (SoftToHard /\ want = "soft") want := "hard";
        if (ep = "Halted") { lock := ""; goto A1r; }
        else if (ep = "Running") { lock := ""; goto A1s; }
        else goto A3;
      };
A1r:  await ev = "none";
      Reset(aok, "a");
A1w:  await lock = ""; lock := "abort";
      if (aok /\ NoteReset) {
        steps := TRUE; halted := TRUE; want := "hard"; taskq := TRUE;
      };
      goto A2;
A1s:  await ev = "none";
      Stop("a");
A1x:  await lock = ""; lock := "abort";
A2:   if (ep = "Halted") {
        lock := "";
A2r:    await ev = "none";
        Reset(aok, "a");
A2w:    await lock = ""; lock := "abort";
        if (aok /\ NoteReset) {
          steps := TRUE; halted := TRUE; want := "hard"; taskq := TRUE;
        }
      };
A3:   if (CheckCmd /\ ep # "Stopped") {
        \* xhci_pipe_dead: it does not stop
        dead := TRUE; halted := TRUE; want := "none"; steps := FALSE;
        goto A4;
      } else {
        if (~CheckCmd) cookie := 0;
        lock := "";
      };
A3c:  await ev = "none";
      SetDeq(aok, "a");
A3w:  await lock = ""; lock := "abort";
      if (CheckCmd) {
        if (aok) cookie := 0;
        else {
          dead := TRUE; halted := TRUE; want := "none"; steps := FALSE;
        }
      };
A4:   head := ax + 1; soft := 0;
A5:   if (head <= N) Start(head);
      lock := "";
    }
}

fair process (Task = "task")
variable tok = FALSE;
{
T0: while (TRUE) {
      await taskq /\ lock = "";
      taskq := FALSE; taskrun := TRUE; lock := "task";
T1:   if (closing \/ (WaitClear /\ busy) \/ want = "none") goto T9;
T2:   if (want = "soft") {
        if (head <= N /\ st[head] = "inprog" /\ ep = "Halted") {
          lock := "";
T2c:      await ev = "none";
          either { if (ep = "Halted") ep := "Stopped"; }
          or { await cmdfails < MaxCmdFail; cmdfails := cmdfails + 1; };
T2w:      await lock = ""; lock := "task";
T2d:      if (~Recheck \/ (want = "soft" /\ head <= N /\
              st[head] = "inprog" /\ ep = "Stopped")) {
            want := "none"; halted := FALSE;
            if (ep = "Stopped") ep := "Running";
            goto T9;
          }
        };
T2e:    if (want = "soft") want := "hard";
      };
T3:   if (want = "hard") {
        want := "finish"; waited := FALSE; fails := fails + 1;
        noans := noans \ {"t"};
        if (ep = "Halted") { lock := ""; goto T3r; }
        else if (ep = "Running") { lock := ""; goto T3s; }
        else goto T3c;
T3r:    await ev = "none";
        Reset(tok, "t");
T3w:    await lock = ""; lock := "task";
        if (tok) steps := TRUE;
        goto T3b;
T3s:    await ev = "none";
        Stop("t");
T3x:    await lock = ""; lock := "task";
T3b:    if (ep = "Halted") {
          lock := "";
T3q:      await ev = "none";
          Reset(tok, "t");
T3y:      await lock = ""; lock := "task";
          if (tok) steps := TRUE;
        };
T3c:    if (CheckCmd /\ ep # "Stopped") {
          if (CmdRetry /\ "t" \in noans /\ ~retried /\ (~RetryChecksDead \/ ~dead)) {
            \* once more, by the callout, as the same failure
            retried := TRUE; want := "hard"; fails := fails - 1;
            if (~closing) waitq := TRUE;
            goto T9;
          } else {
            dead := TRUE; halted := TRUE; want := "none"; steps := FALSE;
            retried := FALSE;
            goto T6;
          }
        } else {
          if (~CheckCmd) cookie := 0;
          lock := "";
        };
T3e:    await ev = "none";
        SetDeq(tok, "t");
T3z:    await lock = ""; lock := "task";
        if (CheckCmd) {
          if (tok) { cookie := 0; retried := FALSE; }
          else if (CmdRetry /\ "t" \in noans /\ ~retried /\ (~RetryChecksDead \/ ~dead)) {
            retried := TRUE; want := "hard"; fails := fails - 1;
            if (~closing) waitq := TRUE;
            goto T9;
          } else {
            dead := TRUE; halted := TRUE; want := "none"; steps := FALSE;
            retried := FALSE;
            goto T6;
          }
        };
      };
T4:   if (want = "finish" /\ ~closing) {
        if (steps) {
          steps := FALSE; busy := TRUE;
          if (WaitClear) goto T9;
        };
T4b:    if (fails > MaxFail) {
          dead := TRUE; halted := TRUE; want := "none";
          goto T6;
        } else if (fails >= WaitAt /\ ~waited) {
          waited := TRUE; waitq := TRUE;
          goto T9;
        };
T5:     want := "none"; halted := FALSE; waited := FALSE;
        if (head <= N /\ st[head] = "inprog") {
          assert cookie = 0 /\ td = 0 /\ ep # "Halted";
          cookie := head; td := head;
          if (ep = "Stopped") ep := "Running";
        }
      };
T5x:  goto T9;
T6:   \* given up: the transfer that waited hears of it
      if (head <= N /\ st[head] = "inprog") {
        st[head] := "failed"; head := head + 1; soft := 0;
      } else goto T9;
T7:   if (head <= N) Start(head);
T9:   lock := ""; taskrun := FALSE;
    }
}

fair process (Req = "req")
{
R0: while (TRUE) {
      await busy /\ lock = "";
      assert ~closed;
      busy := FALSE; dirty := FALSE; taskq := TRUE;
    }
}

fair process (Timer = "timer")
{
W0: while (TRUE) {
      await waitq;
      assert ~closed;
      waitq := FALSE; taskq := TRUE;
    }
}

\* The pipe's driver clears the endpoint's halt (xhci_cleartoggle): an
\* endpoint given up is tried again, by the task, which brings it to a
\* stop with its ring empty before anything runs on it.  The driver
\* may never do so: not fair.
process (Revive = "revive")
{
V0: while (revives < MaxRevive) {
      await dead /\ ~closing /\ lock = "";
      revives := revives + 1;
      dead := FALSE; fails := 0; waited := FALSE;
      if (ReviveRestart) {
        \* the device's sequence state is reset too: what the give-up
        \* left of it is not known
        want := "hard"; taskq := TRUE; steps := ReviveSteps;
      } else {
        \* wrong: the ring released as it stands
        halted := FALSE;
        if (head <= N /\ st[head] = "inprog") {
          assert cookie = 0 /\ td = 0 /\ ep # "Halted";
          cookie := head; td := head;
          if (ep = "Stopped") ep := "Running";
        }
      }
    }
}

fair process (Close = "close")
{
C0: await (head > N \/ dead) /\ lock = "" /\
        pc["abort"] \in {"A0", "Done"};
    closing := TRUE; waitq := FALSE;
C1: await (~CloseWaits \/ ~busy) /\ lock = "";
    taskq := FALSE;
C2: await ~taskrun /\ lock = "";
    closed := TRUE;
}
} *)
\* BEGIN TRANSLATION (chksum(pcal) = "6741bfa1" /\ chksum(tla) = "4255e585")
VARIABLES ep, td, cookie, ev, evx, errs, st, head, halted, want, soft, steps, 
          busy, fails, waited, waitq, dead, cmdfails, noans, retried, taskq, 
          taskrun, dirty, closing, closed, aborts, revives, lock, pc

(* define statement *)
Final == {"done", "failed", "cancelled"}
Sync == ~(ep = "Running" /\ td # 0 /\ dirty)
Safe == closed => (~busy /\ ~taskrun /\ ~taskq /\ ~waitq)
Done == <>(dead \/ \A x \in 1..N : st[x] \in Final)
Ends == <>closed

NeverDead == ~dead
NeverWaits == ~waitq

VARIABLES ax, aok, tok

vars == << ep, td, cookie, ev, evx, errs, st, head, halted, want, soft, steps, 
           busy, fails, waited, waitq, dead, cmdfails, noans, retried, taskq, 
           taskrun, dirty, closing, closed, aborts, revives, lock, pc, ax, 
           aok, tok >>

ProcSet == {"hw"} \cup {"intr"} \cup {"abort"} \cup {"task"} \cup {"req"} \cup {"timer"} \cup {"revive"} \cup {"close"}

Init == (* Global variables *)
        /\ ep = "Running"
        /\ td = 1
        /\ cookie = 1
        /\ ev = "none"
        /\ evx = 0
        /\ errs = 0
        /\ st = [x \in 1..N |-> IF x = 1 THEN "inprog" ELSE "queued"]
        /\ head = 1
        /\ halted = FALSE
        /\ want = "none"
        /\ soft = 0
        /\ steps = FALSE
        /\ busy = FALSE
        /\ fails = 0
        /\ waited = FALSE
        /\ waitq = FALSE
        /\ dead = FALSE
        /\ cmdfails = 0
        /\ noans = {}
        /\ retried = FALSE
        /\ taskq = FALSE
        /\ taskrun = FALSE
        /\ dirty = FALSE
        /\ closing = FALSE
        /\ closed = FALSE
        /\ aborts = 0
        /\ revives = 0
        /\ lock = ""
        (* Process Abort *)
        /\ ax = 0
        /\ aok = FALSE
        (* Process Task *)
        /\ tok = FALSE
        /\ pc = [self \in ProcSet |-> CASE self = "hw" -> "H"
                                        [] self = "intr" -> "I0"
                                        [] self = "abort" -> "A0"
                                        [] self = "task" -> "T0"
                                        [] self = "req" -> "R0"
                                        [] self = "timer" -> "W0"
                                        [] self = "revive" -> "V0"
                                        [] self = "close" -> "C0"]

H == /\ pc["hw"] = "H"
     /\ ep = "Running" /\ td # 0 /\ ev = "none"
     /\ \/ /\ ev' = "ok"
           /\ evx' = td
           /\ td' = 0
           /\ UNCHANGED <<ep, errs>>
        \/ /\ errs < MaxErr
           /\ errs' = errs + 1
           /\ ev' = "err"
           /\ evx' = td
           /\ ep' = "Halted"
           /\ td' = td
     /\ pc' = [pc EXCEPT !["hw"] = "H"]
     /\ UNCHANGED << cookie, st, head, halted, want, soft, steps, busy, fails, 
                     waited, waitq, dead, cmdfails, noans, retried, taskq, 
                     taskrun, dirty, closing, closed, aborts, revives, lock, 
                     ax, aok, tok >>

HW == H

I0 == /\ pc["intr"] = "I0"
      /\ ev # "none" /\ lock = ""
      /\ lock' = "intr"
      /\ pc' = [pc EXCEPT !["intr"] = "I1"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskq, taskrun, dirty, closing, closed, 
                      aborts, revives, ax, aok, tok >>

I1 == /\ pc["intr"] = "I1"
      /\ IF cookie = evx
            THEN /\ IF ev = "err" /\ st[evx] = "inprog" /\ soft < MaxSoft /\
                       want = "none" /\ ~halted /\ ~closing
                       THEN /\ soft' = soft + 1
                            /\ halted' = TRUE
                            /\ want' = "soft"
                            /\ taskq' = TRUE
                            /\ pc' = [pc EXCEPT !["intr"] = "I9"]
                            /\ UNCHANGED cookie
                       ELSE /\ cookie' = 0
                            /\ IF ev = "err" /\ ~dead /\ (~RecoverClosing \/ ~closing)
                                  THEN /\ halted' = TRUE
                                       /\ want' = "hard"
                                       /\ taskq' = TRUE
                                  ELSE /\ TRUE
                                       /\ UNCHANGED << halted, want, taskq >>
                            /\ pc' = [pc EXCEPT !["intr"] = "I2"]
                            /\ soft' = soft
            ELSE /\ pc' = [pc EXCEPT !["intr"] = "I9"]
                 /\ UNCHANGED << cookie, halted, want, soft, taskq >>
      /\ UNCHANGED << ep, td, ev, evx, errs, st, head, steps, busy, fails, 
                      waited, waitq, dead, cmdfails, noans, retried, taskrun, 
                      dirty, closing, closed, aborts, revives, lock, ax, aok, 
                      tok >>

I2 == /\ pc["intr"] = "I2"
      /\ IF st[evx] = "inprog"
            THEN /\ st' = [st EXCEPT ![evx] = IF ev = "ok" THEN "done" ELSE "failed"]
                 /\ head' = head + 1
                 /\ soft' = 0
                 /\ IF ev = "ok"
                       THEN /\ fails' = 0
                       ELSE /\ TRUE
                            /\ fails' = fails
                 /\ pc' = [pc EXCEPT !["intr"] = "I3"]
            ELSE /\ pc' = [pc EXCEPT !["intr"] = "I9"]
                 /\ UNCHANGED << st, head, soft, fails >>
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, halted, want, steps, busy, 
                      waited, waitq, dead, cmdfails, noans, retried, taskq, 
                      taskrun, dirty, closing, closed, aborts, revives, lock, 
                      ax, aok, tok >>

I3 == /\ pc["intr"] = "I3"
      /\ IF head <= N
            THEN /\ IF ~halted
                       THEN /\ Assert(cookie = 0 /\ td = 0 /\ ep # "Halted", 
                                      "Failure of assertion at line 158, column 5 of macro called at line 223, column 22.")
                            /\ cookie' = head
                            /\ td' = head
                            /\ IF ep = "Stopped"
                                  THEN /\ ep' = "Running"
                                  ELSE /\ TRUE
                                       /\ ep' = ep
                       ELSE /\ TRUE
                            /\ UNCHANGED << ep, td, cookie >>
                 /\ st' = [st EXCEPT ![head] = "inprog"]
            ELSE /\ TRUE
                 /\ UNCHANGED << ep, td, cookie, st >>
      /\ pc' = [pc EXCEPT !["intr"] = "I9"]
      /\ UNCHANGED << ev, evx, errs, head, halted, want, soft, steps, busy, 
                      fails, waited, waitq, dead, cmdfails, noans, retried, 
                      taskq, taskrun, dirty, closing, closed, aborts, revives, 
                      lock, ax, aok, tok >>

I9 == /\ pc["intr"] = "I9"
      /\ ev' = "none"
      /\ lock' = ""
      /\ pc' = [pc EXCEPT !["intr"] = "I0"]
      /\ UNCHANGED << ep, td, cookie, evx, errs, st, head, halted, want, soft, 
                      steps, busy, fails, waited, waitq, dead, cmdfails, noans, 
                      retried, taskq, taskrun, dirty, closing, closed, aborts, 
                      revives, ax, aok, tok >>

Intr == I0 \/ I1 \/ I2 \/ I3 \/ I9

A0 == /\ pc["abort"] = "A0"
      /\ IF aborts < MaxAbort
            THEN /\ \/ /\ lock = "" /\ head <= N /\ st[head] = "inprog" /\ ~closing
                       /\ lock' = "abort"
                       /\ ax' = head
                       /\ st' = [st EXCEPT ![ax'] = "cancelled"]
                       /\ aborts' = aborts + 1
                       /\ pc' = [pc EXCEPT !["abort"] = "A1"]
                    \/ /\ aborts' = MaxAbort
                       /\ pc' = [pc EXCEPT !["abort"] = "A0"]
                       /\ UNCHANGED <<st, lock, ax>>
            ELSE /\ pc' = [pc EXCEPT !["abort"] = "Done"]
                 /\ UNCHANGED << st, aborts, lock, ax >>
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, head, halted, want, soft, 
                      steps, busy, fails, waited, waitq, dead, cmdfails, noans, 
                      retried, taskq, taskrun, dirty, closing, closed, revives, 
                      aok, tok >>

A1 == /\ pc["abort"] = "A1"
      /\ IF dead
            THEN /\ pc' = [pc EXCEPT !["abort"] = "A4"]
                 /\ UNCHANGED << want, lock >>
            ELSE /\ IF SoftToHard /\ want = "soft"
                       THEN /\ want' = "hard"
                       ELSE /\ TRUE
                            /\ want' = want
                 /\ IF ep = "Halted"
                       THEN /\ lock' = ""
                            /\ pc' = [pc EXCEPT !["abort"] = "A1r"]
                       ELSE /\ IF ep = "Running"
                                  THEN /\ lock' = ""
                                       /\ pc' = [pc EXCEPT !["abort"] = "A1s"]
                                  ELSE /\ pc' = [pc EXCEPT !["abort"] = "A3"]
                                       /\ lock' = lock
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, soft, 
                      steps, busy, fails, waited, waitq, dead, cmdfails, noans, 
                      retried, taskq, taskrun, dirty, closing, closed, aborts, 
                      revives, ax, aok, tok >>

A1r == /\ pc["abort"] = "A1r"
       /\ ev = "none"
       /\ \/ /\ aok' = (ep = "Halted")
             /\ IF ep = "Halted"
                   THEN /\ ep' = "Stopped"
                        /\ dirty' = TRUE
                   ELSE /\ TRUE
                        /\ UNCHANGED << ep, dirty >>
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ aok' = FALSE
             /\ noans' = (noans \cup {"a"})
             /\ UNCHANGED <<ep, dirty>>
       /\ pc' = [pc EXCEPT !["abort"] = "A1w"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, closing, closed, aborts, revives, lock, ax, 
                       tok >>

A1w == /\ pc["abort"] = "A1w"
       /\ lock = ""
       /\ lock' = "abort"
       /\ IF aok /\ NoteReset
             THEN /\ steps' = TRUE
                  /\ halted' = TRUE
                  /\ want' = "hard"
                  /\ taskq' = TRUE
             ELSE /\ TRUE
                  /\ UNCHANGED << halted, want, steps, taskq >>
       /\ pc' = [pc EXCEPT !["abort"] = "A2"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, soft, busy, 
                       fails, waited, waitq, dead, cmdfails, noans, retried, 
                       taskrun, dirty, closing, closed, aborts, revives, ax, 
                       aok, tok >>

A1s == /\ pc["abort"] = "A1s"
       /\ ev = "none"
       /\ \/ /\ IF ep = "Running"
                   THEN /\ ep' = "Stopped"
                   ELSE /\ TRUE
                        /\ ep' = ep
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ noans' = (noans \cup {"a"})
             /\ ep' = ep
       /\ pc' = [pc EXCEPT !["abort"] = "A1x"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, dirty, closing, closed, aborts, revives, lock, 
                       ax, aok, tok >>

A1x == /\ pc["abort"] = "A1x"
       /\ lock = ""
       /\ lock' = "abort"
       /\ pc' = [pc EXCEPT !["abort"] = "A2"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                       noans, retried, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, ax, aok, tok >>

A2 == /\ pc["abort"] = "A2"
      /\ IF ep = "Halted"
            THEN /\ lock' = ""
                 /\ pc' = [pc EXCEPT !["abort"] = "A2r"]
            ELSE /\ pc' = [pc EXCEPT !["abort"] = "A3"]
                 /\ lock' = lock
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskq, taskrun, dirty, closing, closed, 
                      aborts, revives, ax, aok, tok >>

A2r == /\ pc["abort"] = "A2r"
       /\ ev = "none"
       /\ \/ /\ aok' = (ep = "Halted")
             /\ IF ep = "Halted"
                   THEN /\ ep' = "Stopped"
                        /\ dirty' = TRUE
                   ELSE /\ TRUE
                        /\ UNCHANGED << ep, dirty >>
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ aok' = FALSE
             /\ noans' = (noans \cup {"a"})
             /\ UNCHANGED <<ep, dirty>>
       /\ pc' = [pc EXCEPT !["abort"] = "A2w"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, closing, closed, aborts, revives, lock, ax, 
                       tok >>

A2w == /\ pc["abort"] = "A2w"
       /\ lock = ""
       /\ lock' = "abort"
       /\ IF aok /\ NoteReset
             THEN /\ steps' = TRUE
                  /\ halted' = TRUE
                  /\ want' = "hard"
                  /\ taskq' = TRUE
             ELSE /\ TRUE
                  /\ UNCHANGED << halted, want, steps, taskq >>
       /\ pc' = [pc EXCEPT !["abort"] = "A3"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, soft, busy, 
                       fails, waited, waitq, dead, cmdfails, noans, retried, 
                       taskrun, dirty, closing, closed, aborts, revives, ax, 
                       aok, tok >>

A3 == /\ pc["abort"] = "A3"
      /\ IF CheckCmd /\ ep # "Stopped"
            THEN /\ dead' = TRUE
                 /\ halted' = TRUE
                 /\ want' = "none"
                 /\ steps' = FALSE
                 /\ pc' = [pc EXCEPT !["abort"] = "A4"]
                 /\ UNCHANGED << cookie, lock >>
            ELSE /\ IF ~CheckCmd
                       THEN /\ cookie' = 0
                       ELSE /\ TRUE
                            /\ UNCHANGED cookie
                 /\ lock' = ""
                 /\ pc' = [pc EXCEPT !["abort"] = "A3c"]
                 /\ UNCHANGED << halted, want, steps, dead >>
      /\ UNCHANGED << ep, td, ev, evx, errs, st, head, soft, busy, fails, 
                      waited, waitq, cmdfails, noans, retried, taskq, taskrun, 
                      dirty, closing, closed, aborts, revives, ax, aok, tok >>

A3c == /\ pc["abort"] = "A3c"
       /\ ev = "none"
       /\ \/ /\ aok' = (ep = "Stopped")
             /\ IF ep = "Stopped"
                   THEN /\ td' = 0
                   ELSE /\ TRUE
                        /\ td' = td
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ aok' = FALSE
             /\ noans' = (noans \cup {"a"})
             /\ td' = td
       /\ pc' = [pc EXCEPT !["abort"] = "A3w"]
       /\ UNCHANGED << ep, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, dirty, closing, closed, aborts, revives, lock, 
                       ax, tok >>

A3w == /\ pc["abort"] = "A3w"
       /\ lock = ""
       /\ lock' = "abort"
       /\ IF CheckCmd
             THEN /\ IF aok
                        THEN /\ cookie' = 0
                             /\ UNCHANGED << halted, want, steps, dead >>
                        ELSE /\ dead' = TRUE
                             /\ halted' = TRUE
                             /\ want' = "none"
                             /\ steps' = FALSE
                             /\ UNCHANGED cookie
             ELSE /\ TRUE
                  /\ UNCHANGED << cookie, halted, want, steps, dead >>
       /\ pc' = [pc EXCEPT !["abort"] = "A4"]
       /\ UNCHANGED << ep, td, ev, evx, errs, st, head, soft, busy, fails, 
                       waited, waitq, cmdfails, noans, retried, taskq, taskrun, 
                       dirty, closing, closed, aborts, revives, ax, aok, tok >>

A4 == /\ pc["abort"] = "A4"
      /\ head' = ax + 1
      /\ soft' = 0
      /\ pc' = [pc EXCEPT !["abort"] = "A5"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, halted, want, steps, 
                      busy, fails, waited, waitq, dead, cmdfails, noans, 
                      retried, taskq, taskrun, dirty, closing, closed, aborts, 
                      revives, lock, ax, aok, tok >>

A5 == /\ pc["abort"] = "A5"
      /\ IF head <= N
            THEN /\ IF ~halted
                       THEN /\ Assert(cookie = 0 /\ td = 0 /\ ep # "Halted", 
                                      "Failure of assertion at line 158, column 5 of macro called at line 283, column 22.")
                            /\ cookie' = head
                            /\ td' = head
                            /\ IF ep = "Stopped"
                                  THEN /\ ep' = "Running"
                                  ELSE /\ TRUE
                                       /\ ep' = ep
                       ELSE /\ TRUE
                            /\ UNCHANGED << ep, td, cookie >>
                 /\ st' = [st EXCEPT ![head] = "inprog"]
            ELSE /\ TRUE
                 /\ UNCHANGED << ep, td, cookie, st >>
      /\ lock' = ""
      /\ pc' = [pc EXCEPT !["abort"] = "A0"]
      /\ UNCHANGED << ev, evx, errs, head, halted, want, soft, steps, busy, 
                      fails, waited, waitq, dead, cmdfails, noans, retried, 
                      taskq, taskrun, dirty, closing, closed, aborts, revives, 
                      ax, aok, tok >>

Abort == A0 \/ A1 \/ A1r \/ A1w \/ A1s \/ A1x \/ A2 \/ A2r \/ A2w \/ A3
            \/ A3c \/ A3w \/ A4 \/ A5

T0 == /\ pc["task"] = "T0"
      /\ taskq /\ lock = ""
      /\ taskq' = FALSE
      /\ taskrun' = TRUE
      /\ lock' = "task"
      /\ pc' = [pc EXCEPT !["task"] = "T1"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, dirty, closing, closed, aborts, revives, 
                      ax, aok, tok >>

T1 == /\ pc["task"] = "T1"
      /\ IF closing \/ (WaitClear /\ busy) \/ want = "none"
            THEN /\ pc' = [pc EXCEPT !["task"] = "T9"]
            ELSE /\ pc' = [pc EXCEPT !["task"] = "T2"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskq, taskrun, dirty, closing, closed, 
                      aborts, revives, lock, ax, aok, tok >>

T2 == /\ pc["task"] = "T2"
      /\ IF want = "soft"
            THEN /\ IF head <= N /\ st[head] = "inprog" /\ ep = "Halted"
                       THEN /\ lock' = ""
                            /\ pc' = [pc EXCEPT !["task"] = "T2c"]
                       ELSE /\ pc' = [pc EXCEPT !["task"] = "T2e"]
                            /\ lock' = lock
            ELSE /\ pc' = [pc EXCEPT !["task"] = "T3"]
                 /\ lock' = lock
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskq, taskrun, dirty, closing, closed, 
                      aborts, revives, ax, aok, tok >>

T2e == /\ pc["task"] = "T2e"
       /\ IF want = "soft"
             THEN /\ want' = "hard"
             ELSE /\ TRUE
                  /\ want' = want
       /\ pc' = [pc EXCEPT !["task"] = "T3"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, soft, 
                       steps, busy, fails, waited, waitq, dead, cmdfails, 
                       noans, retried, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, lock, ax, aok, tok >>

T2c == /\ pc["task"] = "T2c"
       /\ ev = "none"
       /\ \/ /\ IF ep = "Halted"
                   THEN /\ ep' = "Stopped"
                   ELSE /\ TRUE
                        /\ ep' = ep
             /\ UNCHANGED cmdfails
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ ep' = ep
       /\ pc' = [pc EXCEPT !["task"] = "T2w"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, noans, retried, 
                       taskq, taskrun, dirty, closing, closed, aborts, revives, 
                       lock, ax, aok, tok >>

T2w == /\ pc["task"] = "T2w"
       /\ lock = ""
       /\ lock' = "task"
       /\ pc' = [pc EXCEPT !["task"] = "T2d"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                       noans, retried, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, ax, aok, tok >>

T2d == /\ pc["task"] = "T2d"
       /\ IF ~Recheck \/ (want = "soft" /\ head <= N /\
             st[head] = "inprog" /\ ep = "Stopped")
             THEN /\ want' = "none"
                  /\ halted' = FALSE
                  /\ IF ep = "Stopped"
                        THEN /\ ep' = "Running"
                        ELSE /\ TRUE
                             /\ ep' = ep
                  /\ pc' = [pc EXCEPT !["task"] = "T9"]
             ELSE /\ pc' = [pc EXCEPT !["task"] = "T2e"]
                  /\ UNCHANGED << ep, halted, want >>
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, soft, steps, busy, 
                       fails, waited, waitq, dead, cmdfails, noans, retried, 
                       taskq, taskrun, dirty, closing, closed, aborts, revives, 
                       lock, ax, aok, tok >>

T3 == /\ pc["task"] = "T3"
      /\ IF want = "hard"
            THEN /\ want' = "finish"
                 /\ waited' = FALSE
                 /\ fails' = fails + 1
                 /\ noans' = noans \ {"t"}
                 /\ IF ep = "Halted"
                       THEN /\ lock' = ""
                            /\ pc' = [pc EXCEPT !["task"] = "T3r"]
                       ELSE /\ IF ep = "Running"
                                  THEN /\ lock' = ""
                                       /\ pc' = [pc EXCEPT !["task"] = "T3s"]
                                  ELSE /\ pc' = [pc EXCEPT !["task"] = "T3c"]
                                       /\ lock' = lock
            ELSE /\ pc' = [pc EXCEPT !["task"] = "T4"]
                 /\ UNCHANGED << want, fails, waited, noans, lock >>
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, soft, 
                      steps, busy, waitq, dead, cmdfails, retried, taskq, 
                      taskrun, dirty, closing, closed, aborts, revives, ax, 
                      aok, tok >>

T3r == /\ pc["task"] = "T3r"
       /\ ev = "none"
       /\ \/ /\ tok' = (ep = "Halted")
             /\ IF ep = "Halted"
                   THEN /\ ep' = "Stopped"
                        /\ dirty' = TRUE
                   ELSE /\ TRUE
                        /\ UNCHANGED << ep, dirty >>
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ tok' = FALSE
             /\ noans' = (noans \cup {"t"})
             /\ UNCHANGED <<ep, dirty>>
       /\ pc' = [pc EXCEPT !["task"] = "T3w"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, closing, closed, aborts, revives, lock, ax, 
                       aok >>

T3w == /\ pc["task"] = "T3w"
       /\ lock = ""
       /\ lock' = "task"
       /\ IF tok
             THEN /\ steps' = TRUE
             ELSE /\ TRUE
                  /\ steps' = steps
       /\ pc' = [pc EXCEPT !["task"] = "T3b"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, busy, fails, waited, waitq, dead, cmdfails, noans, 
                       retried, taskq, taskrun, dirty, closing, closed, aborts, 
                       revives, ax, aok, tok >>

T3s == /\ pc["task"] = "T3s"
       /\ ev = "none"
       /\ \/ /\ IF ep = "Running"
                   THEN /\ ep' = "Stopped"
                   ELSE /\ TRUE
                        /\ ep' = ep
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ noans' = (noans \cup {"t"})
             /\ ep' = ep
       /\ pc' = [pc EXCEPT !["task"] = "T3x"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, dirty, closing, closed, aborts, revives, lock, 
                       ax, aok, tok >>

T3x == /\ pc["task"] = "T3x"
       /\ lock = ""
       /\ lock' = "task"
       /\ pc' = [pc EXCEPT !["task"] = "T3b"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                       noans, retried, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, ax, aok, tok >>

T3b == /\ pc["task"] = "T3b"
       /\ IF ep = "Halted"
             THEN /\ lock' = ""
                  /\ pc' = [pc EXCEPT !["task"] = "T3q"]
             ELSE /\ pc' = [pc EXCEPT !["task"] = "T3c"]
                  /\ lock' = lock
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                       noans, retried, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, ax, aok, tok >>

T3q == /\ pc["task"] = "T3q"
       /\ ev = "none"
       /\ \/ /\ tok' = (ep = "Halted")
             /\ IF ep = "Halted"
                   THEN /\ ep' = "Stopped"
                        /\ dirty' = TRUE
                   ELSE /\ TRUE
                        /\ UNCHANGED << ep, dirty >>
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ tok' = FALSE
             /\ noans' = (noans \cup {"t"})
             /\ UNCHANGED <<ep, dirty>>
       /\ pc' = [pc EXCEPT !["task"] = "T3y"]
       /\ UNCHANGED << td, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, closing, closed, aborts, revives, lock, ax, 
                       aok >>

T3y == /\ pc["task"] = "T3y"
       /\ lock = ""
       /\ lock' = "task"
       /\ IF tok
             THEN /\ steps' = TRUE
             ELSE /\ TRUE
                  /\ steps' = steps
       /\ pc' = [pc EXCEPT !["task"] = "T3c"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, busy, fails, waited, waitq, dead, cmdfails, noans, 
                       retried, taskq, taskrun, dirty, closing, closed, aborts, 
                       revives, ax, aok, tok >>

T3c == /\ pc["task"] = "T3c"
       /\ IF CheckCmd /\ ep # "Stopped"
             THEN /\ IF CmdRetry /\ "t" \in noans /\ ~retried /\ (~RetryChecksDead \/ ~dead)
                        THEN /\ retried' = TRUE
                             /\ want' = "hard"
                             /\ fails' = fails - 1
                             /\ IF ~closing
                                   THEN /\ waitq' = TRUE
                                   ELSE /\ TRUE
                                        /\ waitq' = waitq
                             /\ pc' = [pc EXCEPT !["task"] = "T9"]
                             /\ UNCHANGED << halted, steps, dead >>
                        ELSE /\ dead' = TRUE
                             /\ halted' = TRUE
                             /\ want' = "none"
                             /\ steps' = FALSE
                             /\ retried' = FALSE
                             /\ pc' = [pc EXCEPT !["task"] = "T6"]
                             /\ UNCHANGED << fails, waitq >>
                  /\ UNCHANGED << cookie, lock >>
             ELSE /\ IF ~CheckCmd
                        THEN /\ cookie' = 0
                        ELSE /\ TRUE
                             /\ UNCHANGED cookie
                  /\ lock' = ""
                  /\ pc' = [pc EXCEPT !["task"] = "T3e"]
                  /\ UNCHANGED << halted, want, steps, fails, waitq, dead, 
                                  retried >>
       /\ UNCHANGED << ep, td, ev, evx, errs, st, head, soft, busy, waited, 
                       cmdfails, noans, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, ax, aok, tok >>

T3e == /\ pc["task"] = "T3e"
       /\ ev = "none"
       /\ \/ /\ tok' = (ep = "Stopped")
             /\ IF ep = "Stopped"
                   THEN /\ td' = 0
                   ELSE /\ TRUE
                        /\ td' = td
             /\ UNCHANGED <<cmdfails, noans>>
          \/ /\ cmdfails < MaxCmdFail
             /\ cmdfails' = cmdfails + 1
             /\ tok' = FALSE
             /\ noans' = (noans \cup {"t"})
             /\ td' = td
       /\ pc' = [pc EXCEPT !["task"] = "T3z"]
       /\ UNCHANGED << ep, cookie, ev, evx, errs, st, head, halted, want, soft, 
                       steps, busy, fails, waited, waitq, dead, retried, taskq, 
                       taskrun, dirty, closing, closed, aborts, revives, lock, 
                       ax, aok >>

T3z == /\ pc["task"] = "T3z"
       /\ lock = ""
       /\ lock' = "task"
       /\ IF CheckCmd
             THEN /\ IF tok
                        THEN /\ cookie' = 0
                             /\ retried' = FALSE
                             /\ pc' = [pc EXCEPT !["task"] = "T4"]
                             /\ UNCHANGED << halted, want, steps, fails, waitq, 
                                             dead >>
                        ELSE /\ IF CmdRetry /\ "t" \in noans /\ ~retried /\ (~RetryChecksDead \/ ~dead)
                                   THEN /\ retried' = TRUE
                                        /\ want' = "hard"
                                        /\ fails' = fails - 1
                                        /\ IF ~closing
                                              THEN /\ waitq' = TRUE
                                              ELSE /\ TRUE
                                                   /\ waitq' = waitq
                                        /\ pc' = [pc EXCEPT !["task"] = "T9"]
                                        /\ UNCHANGED << halted, steps, dead >>
                                   ELSE /\ dead' = TRUE
                                        /\ halted' = TRUE
                                        /\ want' = "none"
                                        /\ steps' = FALSE
                                        /\ retried' = FALSE
                                        /\ pc' = [pc EXCEPT !["task"] = "T6"]
                                        /\ UNCHANGED << fails, waitq >>
                             /\ UNCHANGED cookie
             ELSE /\ pc' = [pc EXCEPT !["task"] = "T4"]
                  /\ UNCHANGED << cookie, halted, want, steps, fails, waitq, 
                                  dead, retried >>
       /\ UNCHANGED << ep, td, ev, evx, errs, st, head, soft, busy, waited, 
                       cmdfails, noans, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, ax, aok, tok >>

T4 == /\ pc["task"] = "T4"
      /\ IF want = "finish" /\ ~closing
            THEN /\ IF steps
                       THEN /\ steps' = FALSE
                            /\ busy' = TRUE
                            /\ IF WaitClear
                                  THEN /\ pc' = [pc EXCEPT !["task"] = "T9"]
                                  ELSE /\ pc' = [pc EXCEPT !["task"] = "T4b"]
                       ELSE /\ pc' = [pc EXCEPT !["task"] = "T4b"]
                            /\ UNCHANGED << steps, busy >>
            ELSE /\ pc' = [pc EXCEPT !["task"] = "T5x"]
                 /\ UNCHANGED << steps, busy >>
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, fails, waited, waitq, dead, cmdfails, noans, 
                      retried, taskq, taskrun, dirty, closing, closed, aborts, 
                      revives, lock, ax, aok, tok >>

T4b == /\ pc["task"] = "T4b"
       /\ IF fails > MaxFail
             THEN /\ dead' = TRUE
                  /\ halted' = TRUE
                  /\ want' = "none"
                  /\ pc' = [pc EXCEPT !["task"] = "T6"]
                  /\ UNCHANGED << waited, waitq >>
             ELSE /\ IF fails >= WaitAt /\ ~waited
                        THEN /\ waited' = TRUE
                             /\ waitq' = TRUE
                             /\ pc' = [pc EXCEPT !["task"] = "T9"]
                        ELSE /\ pc' = [pc EXCEPT !["task"] = "T5"]
                             /\ UNCHANGED << waited, waitq >>
                  /\ UNCHANGED << halted, want, dead >>
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, soft, steps, 
                       busy, fails, cmdfails, noans, retried, taskq, taskrun, 
                       dirty, closing, closed, aborts, revives, lock, ax, aok, 
                       tok >>

T5 == /\ pc["task"] = "T5"
      /\ want' = "none"
      /\ halted' = FALSE
      /\ waited' = FALSE
      /\ IF head <= N /\ st[head] = "inprog"
            THEN /\ Assert(cookie = 0 /\ td = 0 /\ ep # "Halted", 
                           "Failure of assertion at line 377, column 11.")
                 /\ cookie' = head
                 /\ td' = head
                 /\ IF ep = "Stopped"
                       THEN /\ ep' = "Running"
                       ELSE /\ TRUE
                            /\ ep' = ep
            ELSE /\ TRUE
                 /\ UNCHANGED << ep, td, cookie >>
      /\ pc' = [pc EXCEPT !["task"] = "T5x"]
      /\ UNCHANGED << ev, evx, errs, st, head, soft, steps, busy, fails, waitq, 
                      dead, cmdfails, noans, retried, taskq, taskrun, dirty, 
                      closing, closed, aborts, revives, lock, ax, aok, tok >>

T5x == /\ pc["task"] = "T5x"
       /\ pc' = [pc EXCEPT !["task"] = "T9"]
       /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                       soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                       noans, retried, taskq, taskrun, dirty, closing, closed, 
                       aborts, revives, lock, ax, aok, tok >>

T6 == /\ pc["task"] = "T6"
      /\ IF head <= N /\ st[head] = "inprog"
            THEN /\ st' = [st EXCEPT ![head] = "failed"]
                 /\ head' = head + 1
                 /\ soft' = 0
                 /\ pc' = [pc EXCEPT !["task"] = "T7"]
            ELSE /\ pc' = [pc EXCEPT !["task"] = "T9"]
                 /\ UNCHANGED << st, head, soft >>
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, halted, want, steps, busy, 
                      fails, waited, waitq, dead, cmdfails, noans, retried, 
                      taskq, taskrun, dirty, closing, closed, aborts, revives, 
                      lock, ax, aok, tok >>

T7 == /\ pc["task"] = "T7"
      /\ IF head <= N
            THEN /\ IF ~halted
                       THEN /\ Assert(cookie = 0 /\ td = 0 /\ ep # "Halted", 
                                      "Failure of assertion at line 158, column 5 of macro called at line 387, column 22.")
                            /\ cookie' = head
                            /\ td' = head
                            /\ IF ep = "Stopped"
                                  THEN /\ ep' = "Running"
                                  ELSE /\ TRUE
                                       /\ ep' = ep
                       ELSE /\ TRUE
                            /\ UNCHANGED << ep, td, cookie >>
                 /\ st' = [st EXCEPT ![head] = "inprog"]
            ELSE /\ TRUE
                 /\ UNCHANGED << ep, td, cookie, st >>
      /\ pc' = [pc EXCEPT !["task"] = "T9"]
      /\ UNCHANGED << ev, evx, errs, head, halted, want, soft, steps, busy, 
                      fails, waited, waitq, dead, cmdfails, noans, retried, 
                      taskq, taskrun, dirty, closing, closed, aborts, revives, 
                      lock, ax, aok, tok >>

T9 == /\ pc["task"] = "T9"
      /\ lock' = ""
      /\ taskrun' = FALSE
      /\ pc' = [pc EXCEPT !["task"] = "T0"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskq, dirty, closing, closed, aborts, 
                      revives, ax, aok, tok >>

Task == T0 \/ T1 \/ T2 \/ T2e \/ T2c \/ T2w \/ T2d \/ T3 \/ T3r \/ T3w
           \/ T3s \/ T3x \/ T3b \/ T3q \/ T3y \/ T3c \/ T3e \/ T3z \/ T4
           \/ T4b \/ T5 \/ T5x \/ T6 \/ T7 \/ T9

R0 == /\ pc["req"] = "R0"
      /\ busy /\ lock = ""
      /\ Assert(~closed, "Failure of assertion at line 396, column 7.")
      /\ busy' = FALSE
      /\ dirty' = FALSE
      /\ taskq' = TRUE
      /\ pc' = [pc EXCEPT !["req"] = "R0"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, fails, waited, waitq, dead, cmdfails, noans, 
                      retried, taskrun, closing, closed, aborts, revives, lock, 
                      ax, aok, tok >>

Req == R0

W0 == /\ pc["timer"] = "W0"
      /\ waitq
      /\ Assert(~closed, "Failure of assertion at line 405, column 7.")
      /\ waitq' = FALSE
      /\ taskq' = TRUE
      /\ pc' = [pc EXCEPT !["timer"] = "W0"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, dead, cmdfails, noans, 
                      retried, taskrun, dirty, closing, closed, aborts, 
                      revives, lock, ax, aok, tok >>

Timer == W0

V0 == /\ pc["revive"] = "V0"
      /\ IF revives < MaxRevive
            THEN /\ dead /\ ~closing /\ lock = ""
                 /\ revives' = revives + 1
                 /\ dead' = FALSE
                 /\ fails' = 0
                 /\ waited' = FALSE
                 /\ IF ReviveRestart
                       THEN /\ want' = "hard"
                            /\ taskq' = TRUE
                            /\ steps' = ReviveSteps
                            /\ UNCHANGED << ep, td, cookie, halted >>
                       ELSE /\ halted' = FALSE
                            /\ IF head <= N /\ st[head] = "inprog"
                                  THEN /\ Assert(cookie = 0 /\ td = 0 /\ ep # "Halted", 
                                                 "Failure of assertion at line 428, column 11.")
                                       /\ cookie' = head
                                       /\ td' = head
                                       /\ IF ep = "Stopped"
                                             THEN /\ ep' = "Running"
                                             ELSE /\ TRUE
                                                  /\ ep' = ep
                                  ELSE /\ TRUE
                                       /\ UNCHANGED << ep, td, cookie >>
                            /\ UNCHANGED << want, steps, taskq >>
                 /\ pc' = [pc EXCEPT !["revive"] = "V0"]
            ELSE /\ pc' = [pc EXCEPT !["revive"] = "Done"]
                 /\ UNCHANGED << ep, td, cookie, halted, want, steps, fails, 
                                 waited, dead, taskq, revives >>
      /\ UNCHANGED << ev, evx, errs, st, head, soft, busy, waitq, cmdfails, 
                      noans, retried, taskrun, dirty, closing, closed, aborts, 
                      lock, ax, aok, tok >>

Revive == V0

C0 == /\ pc["close"] = "C0"
      /\   (head > N \/ dead) /\ lock = "" /\
         pc["abort"] \in {"A0", "Done"}
      /\ closing' = TRUE
      /\ waitq' = FALSE
      /\ pc' = [pc EXCEPT !["close"] = "C1"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, dead, cmdfails, noans, 
                      retried, taskq, taskrun, dirty, closed, aborts, revives, 
                      lock, ax, aok, tok >>

C1 == /\ pc["close"] = "C1"
      /\ (~CloseWaits \/ ~busy) /\ lock = ""
      /\ taskq' = FALSE
      /\ pc' = [pc EXCEPT !["close"] = "C2"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskrun, dirty, closing, closed, aborts, 
                      revives, lock, ax, aok, tok >>

C2 == /\ pc["close"] = "C2"
      /\ ~taskrun /\ lock = ""
      /\ closed' = TRUE
      /\ pc' = [pc EXCEPT !["close"] = "Done"]
      /\ UNCHANGED << ep, td, cookie, ev, evx, errs, st, head, halted, want, 
                      soft, steps, busy, fails, waited, waitq, dead, cmdfails, 
                      noans, retried, taskq, taskrun, dirty, closing, aborts, 
                      revives, lock, ax, aok, tok >>

Close == C0 \/ C1 \/ C2

Next == HW \/ Intr \/ Abort \/ Task \/ Req \/ Timer \/ Revive \/ Close

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(HW)
        /\ WF_vars(Intr)
        /\ WF_vars(Abort)
        /\ WF_vars(Task)
        /\ WF_vars(Req)
        /\ WF_vars(Timer)
        /\ WF_vars(Close)

\* END TRANSLATION 
\* END TRANSLATION 
\* END TRANSLATION 
\* END TRANSLATION 
=============================================================================
