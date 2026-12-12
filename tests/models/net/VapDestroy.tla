----------------------------- MODULE VapDestroy -----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A vap destroyed while its management frame timer, its tasks and a
 * writer of raw frames may still be at work on it
 * (sys/net80211/ieee80211.c: ieee80211_vap_detach; the timer iv_mgtsend,
 * the state tasks iv_nstate_task, the radiotap write function set with
 * bpf_set_write).
 *
 * The timer's function and the tasks take the com lock and look at the
 * vap; while the vap runs, the function may queue a task or set the
 * timer again, and a task may set the timer.  ieee80211_stop() puts the
 * vap in INIT under the com lock and stops the timer (callout_stop: a
 * function already on its way to the lock still comes).  The destroy
 * then drains the tasks, halts the timer with no lock held, detaches
 * from bpf (which waits for writers under way) and frees the vap.
 *
 * NoUse: nothing looks at the vap once it is freed.  Ends: the destroy
 * finishes.
 *
 * Kept outside the tree, to fail (Variant):
 *   "nohalt"    the timer only stopped, not halted (the stack as
 *               imported: a function on its way to the com lock looks at
 *               a freed vap)
 *   "nodrain"   the tasks not drained
 *   "nobpfwait" bpf detach without waiting for writers under way
 *   "haltfirst" the timer halted before the vap is stopped (a task run
 *               afterwards sets it again)
 *)
EXTENDS Naturals

CONSTANTS MaxFire, MaxWrite, Variant

V(x) == Variant = x

(* --algorithm VapDestroy {
variables
  run = TRUE,           \* the vap's state is not INIT
  com = "free",         \* the com lock
  timer = "pending",    \* iv_mgtsend: idle or pending
  firing = FALSE,       \* its function taken off the wheel, not done
  tasks = 1,            \* state tasks queued
  trun = FALSE,         \* a task running
  detached = FALSE,     \* bpf detached: no new writers
  writers = 0,
  freed = FALSE,
  fires = 0, nwrites = 0,
  bad = FALSE;

define {
  NoUse == ~bad
  Ends == <>(pc["destroy"] = "Done")
}

\* The timer's function (softclock).
fair process (tmr = "timer") {
T0: while (fires < MaxFire) {
      await timer = "pending";
      timer := "idle";
      firing := TRUE;
      fires := fires + 1;
T1:   await com = "free";
      com := "timer";
      if (freed) { bad := TRUE };
      if (run) {
        either { tasks := tasks + 1 }
        or { timer := "pending" }
        or { skip };
      };
T2:   com := "free";
      firing := FALSE;
    };
}

\* The thread that runs the state tasks.
fair process (tq = "taskq") {
Q0: while (TRUE) {
      await tasks > 0;
      tasks := tasks - 1;
      trun := TRUE;
Q1:   await com = "free";
      com := "taskq";
      if (freed) { bad := TRUE };
      if (run) { either { timer := "pending" } or { skip } };
Q2:   com := "free";
      trun := FALSE;
    };
}

\* A writer of raw frames on the radiotap tap.
fair process (wr = "writer") {
W0: while (nwrites < MaxWrite) {
      await ~detached;
      writers := writers + 1;
      nwrites := nwrites + 1;
W1:   if (freed) { bad := TRUE };
      writers := writers - 1;
    };
}

fair process (des = "destroy") {
D0: if (V("haltfirst")) {
      timer := "idle";
      await ~firing;
    };
    \* ieee80211_stop(): INIT, the timer stopped, under the com lock
D1: await com = "free";
    com := "destroy";
    run := FALSE;
    timer := "idle";
D1b: com := "free";
    \* ieee80211_draintask() of every task
D2: if (~V("nodrain")) { await tasks = 0 /\ ~trun };
    \* callout_halt(&vap->iv_mgtsend, NULL)
D3: if (~V("nohalt") /\ ~V("haltfirst")) {
      timer := "idle";
      await ~firing;
    };
    \* ether_ifdetach: bpf_detach waits for writers under way
D4: detached := TRUE;
    if (~V("nobpfwait")) { await writers = 0 };
D5: freed := TRUE;
}
} *)
\* BEGIN TRANSLATION
VARIABLES run, com, timer, firing, tasks, trun, detached, writers, freed, 
          fires, nwrites, bad, pc

(* define statement *)
NoUse == ~bad
Ends == <>(pc["destroy"] = "Done")


vars == << run, com, timer, firing, tasks, trun, detached, writers, freed, 
           fires, nwrites, bad, pc >>

ProcSet == {"timer"} \cup {"taskq"} \cup {"writer"} \cup {"destroy"}

Init == (* Global variables *)
        /\ run = TRUE
        /\ com = "free"
        /\ timer = "pending"
        /\ firing = FALSE
        /\ tasks = 1
        /\ trun = FALSE
        /\ detached = FALSE
        /\ writers = 0
        /\ freed = FALSE
        /\ fires = 0
        /\ nwrites = 0
        /\ bad = FALSE
        /\ pc = [self \in ProcSet |-> CASE self = "timer" -> "T0"
                                        [] self = "taskq" -> "Q0"
                                        [] self = "writer" -> "W0"
                                        [] self = "destroy" -> "D0"]

T0 == /\ pc["timer"] = "T0"
      /\ IF fires < MaxFire
            THEN /\ timer = "pending"
                 /\ timer' = "idle"
                 /\ firing' = TRUE
                 /\ fires' = fires + 1
                 /\ pc' = [pc EXCEPT !["timer"] = "T1"]
            ELSE /\ pc' = [pc EXCEPT !["timer"] = "Done"]
                 /\ UNCHANGED << timer, firing, fires >>
      /\ UNCHANGED << run, com, tasks, trun, detached, writers, freed, nwrites, 
                      bad >>

T1 == /\ pc["timer"] = "T1"
      /\ com = "free"
      /\ com' = "timer"
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ IF run
            THEN /\ \/ /\ tasks' = tasks + 1
                       /\ timer' = timer
                    \/ /\ timer' = "pending"
                       /\ tasks' = tasks
                    \/ /\ TRUE
                       /\ UNCHANGED <<timer, tasks>>
            ELSE /\ TRUE
                 /\ UNCHANGED << timer, tasks >>
      /\ pc' = [pc EXCEPT !["timer"] = "T2"]
      /\ UNCHANGED << run, firing, trun, detached, writers, freed, fires, 
                      nwrites >>

T2 == /\ pc["timer"] = "T2"
      /\ com' = "free"
      /\ firing' = FALSE
      /\ pc' = [pc EXCEPT !["timer"] = "T0"]
      /\ UNCHANGED << run, timer, tasks, trun, detached, writers, freed, fires, 
                      nwrites, bad >>

tmr == T0 \/ T1 \/ T2

Q0 == /\ pc["taskq"] = "Q0"
      /\ tasks > 0
      /\ tasks' = tasks - 1
      /\ trun' = TRUE
      /\ pc' = [pc EXCEPT !["taskq"] = "Q1"]
      /\ UNCHANGED << run, com, timer, firing, detached, writers, freed, fires, 
                      nwrites, bad >>

Q1 == /\ pc["taskq"] = "Q1"
      /\ com = "free"
      /\ com' = "taskq"
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ IF run
            THEN /\ \/ /\ timer' = "pending"
                    \/ /\ TRUE
                       /\ timer' = timer
            ELSE /\ TRUE
                 /\ timer' = timer
      /\ pc' = [pc EXCEPT !["taskq"] = "Q2"]
      /\ UNCHANGED << run, firing, tasks, trun, detached, writers, freed, 
                      fires, nwrites >>

Q2 == /\ pc["taskq"] = "Q2"
      /\ com' = "free"
      /\ trun' = FALSE
      /\ pc' = [pc EXCEPT !["taskq"] = "Q0"]
      /\ UNCHANGED << run, timer, firing, tasks, detached, writers, freed, 
                      fires, nwrites, bad >>

tq == Q0 \/ Q1 \/ Q2

W0 == /\ pc["writer"] = "W0"
      /\ IF nwrites < MaxWrite
            THEN /\ ~detached
                 /\ writers' = writers + 1
                 /\ nwrites' = nwrites + 1
                 /\ pc' = [pc EXCEPT !["writer"] = "W1"]
            ELSE /\ pc' = [pc EXCEPT !["writer"] = "Done"]
                 /\ UNCHANGED << writers, nwrites >>
      /\ UNCHANGED << run, com, timer, firing, tasks, trun, detached, freed, 
                      fires, bad >>

W1 == /\ pc["writer"] = "W1"
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ writers' = writers - 1
      /\ pc' = [pc EXCEPT !["writer"] = "W0"]
      /\ UNCHANGED << run, com, timer, firing, tasks, trun, detached, freed, 
                      fires, nwrites >>

wr == W0 \/ W1

D0 == /\ pc["destroy"] = "D0"
      /\ IF V("haltfirst")
            THEN /\ timer' = "idle"
                 /\ ~firing
            ELSE /\ TRUE
                 /\ timer' = timer
      /\ pc' = [pc EXCEPT !["destroy"] = "D1"]
      /\ UNCHANGED << run, com, firing, tasks, trun, detached, writers, freed, 
                      fires, nwrites, bad >>

D1 == /\ pc["destroy"] = "D1"
      /\ com = "free"
      /\ com' = "destroy"
      /\ run' = FALSE
      /\ timer' = "idle"
      /\ pc' = [pc EXCEPT !["destroy"] = "D1b"]
      /\ UNCHANGED << firing, tasks, trun, detached, writers, freed, fires, 
                      nwrites, bad >>

D1b == /\ pc["destroy"] = "D1b"
       /\ com' = "free"
       /\ pc' = [pc EXCEPT !["destroy"] = "D2"]
       /\ UNCHANGED << run, timer, firing, tasks, trun, detached, writers, 
                       freed, fires, nwrites, bad >>

D2 == /\ pc["destroy"] = "D2"
      /\ IF ~V("nodrain")
            THEN /\ tasks = 0 /\ ~trun
            ELSE /\ TRUE
      /\ pc' = [pc EXCEPT !["destroy"] = "D3"]
      /\ UNCHANGED << run, com, timer, firing, tasks, trun, detached, writers, 
                      freed, fires, nwrites, bad >>

D3 == /\ pc["destroy"] = "D3"
      /\ IF ~V("nohalt") /\ ~V("haltfirst")
            THEN /\ timer' = "idle"
                 /\ ~firing
            ELSE /\ TRUE
                 /\ timer' = timer
      /\ pc' = [pc EXCEPT !["destroy"] = "D4"]
      /\ UNCHANGED << run, com, firing, tasks, trun, detached, writers, freed, 
                      fires, nwrites, bad >>

D4 == /\ pc["destroy"] = "D4"
      /\ detached' = TRUE
      /\ IF ~V("nobpfwait")
            THEN /\ writers = 0
            ELSE /\ TRUE
      /\ pc' = [pc EXCEPT !["destroy"] = "D5"]
      /\ UNCHANGED << run, com, timer, firing, tasks, trun, writers, freed, 
                      fires, nwrites, bad >>

D5 == /\ pc["destroy"] = "D5"
      /\ freed' = TRUE
      /\ pc' = [pc EXCEPT !["destroy"] = "Done"]
      /\ UNCHANGED << run, com, timer, firing, tasks, trun, detached, writers, 
                      fires, nwrites, bad >>

des == D0 \/ D1 \/ D1b \/ D2 \/ D3 \/ D4 \/ D5

Next == tmr \/ tq \/ wr \/ des

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(tmr)
        /\ WF_vars(tq)
        /\ WF_vars(wr)
        /\ WF_vars(des)

\* END TRANSLATION
=============================================================================
