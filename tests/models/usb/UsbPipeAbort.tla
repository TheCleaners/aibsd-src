----------------------------- MODULE UsbPipeAbort -----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The queue of a USB pipe (sys/dev/usb/usbdi.c) against an abort of the
 * pipe: usbd_transfer, the host controller's completion
 * (usb_transfer_complete), and usbd_ar_pipe, under the bus lock.
 *
 * The rules:
 * - a pipe runs one transfer at a time: a transfer queued behind
 *   another is not handed to the host controller (not started) until
 *   the one ahead has completed and its callback has returned
 *   (usbd_start_next), while the pipe runs (up_running); the abort
 *   stops it running, and the next transfer queued starts it again;
 * - the callback of a transfer runs with the bus lock dropped, and the
 *   pipe records the transfer whose callback runs (up_callingxfer):
 *   one at a time;
 * - the host controller may refuse a transfer usbd_transfer hands it
 *   (a pipe given up): usbd_transfer takes that transfer, and no
 *   other, off the queue before the lock is dropped, and returns the
 *   error -- no callback runs for it;
 * - usbd_ar_pipe ends every transfer on the queue: one the host
 *   controller has is aborted there and completes; one not started is
 *   ended as cancelled (usbd_xfer_end_unstarted), its callback run --
 *   only once a callback still running for the transfer ahead has
 *   returned; one that another thread is ending already -- its
 *   timeout's task (usbd_xfer_timeout_task), which drops the lock in
 *   the host controller's abort to wait for the hardware -- is waited
 *   for until that thread has taken it off the queue
 *   (usb_transfer_complete wakes the abort); and before it returns, the
 *   abort waits for every callback still running;
 * - once a transfer's callback has begun, the transfer may be gone
 *   (the callback hands it to a task that frees it): nothing of it is
 *   read afterwards.
 *
 * Checked, for two transfers on one pipe, a host controller that
 * completes what it has, refuses at will, a timeout task that ends a
 * transfer the controller has, and an abort at any moment:
 * - at most one callback runs at a time on the pipe, nothing is taken
 *   off an empty queue, nothing is read of a transfer that may be
 *   gone, a transfer ends at most once, and one that usbd_transfer
 *   refused does not end (no callback) (Safe);
 * - every transfer usbd_transfer accepted ends (Ends), and the abort
 *   returns (AbortReturns).
 *
 * The labels.  A submitter: S0 takes the lock, S1 queues and hands the
 * transfer over (or is refused at once, the pipe aborting), S2 and S3
 * the old way of taking a refused transfer off, after the lock was
 * dropped; W waits for the end and frees the transfer.  The host
 * controller: C0 completes the head, C1 the callback, C2 the callback
 * returned, the next started.  The timeout task: T0 the status set,
 * the lock dropped in the controller's abort, T1 the transfer off the
 * queue, T2 the callback, T3 after it.  The abort: A0 begins, A1 looks
 * at the head, A1w waits for a callback under way, A1o for the
 * transfer another thread ends, A1c for the callbacks before it
 * returns, A2 the callback of what it ended, A3 after it.
 *
 * UsbPipeAbort.cfg is the code.  Kept outside the tree, to fail: not
 * started transfers only dropped (EndUnstarted = FALSE): their owner
 * waits for ever (Ends); no wait for a callback under way
 * (WaitCalling = FALSE): two callbacks at once (Safe); the transfer
 * read after its callback (CacheSync = FALSE): read when gone (Safe);
 * a refused transfer taken off the head after the lock was dropped
 * (RefuseUnderLock = FALSE): a callback for a refused transfer, the
 * wrong one taken off, or an empty queue (Safe, Ends); a transfer that
 * another thread ends aborted again and again (WaitOther = FALSE): the
 * abort spins with the lock held, and the timeout task, which needs
 * it to finish, never does (AbortReturns).
 *)
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS
  EndUnstarted,     \* usbd_ar_pipe ends a not started transfer
  WaitCalling,      \* ... once a callback under way has returned
  CacheSync,        \* usbd_xfer_end_unstarted reads nothing after the callback
  RefuseUnderLock,  \* usbd_transfer takes a refused transfer off under the lock
  WaitOther         \* usbd_ar_pipe waits for a transfer another thread ends

X == {1, 2}                       \* the transfers; submitter i has transfer i
C == 3                            \* the host controller
A == 4                            \* the abort
T == 5                            \* a transfer's timeout task
Procs == X \cup {C, A, T}
None == 0

VARIABLES
  pc,         \* each thread's label
  lock,       \* who holds the bus lock (None: nobody)
  queue,      \* the pipe's queue
  started,    \* the host controller has the transfer
  running,    \* up_running
  aborting,   \* up_aborting
  ncalling,   \* callbacks under way
  calling,    \* up_callingxfer
  ended,      \* times a transfer ended (its callback begun)
  result,     \* what usbd_transfer returned: "none", "accepted", "refused"
  freed,      \* the owner freed the transfer
  crash,      \* taken off an empty queue
  uaf,        \* a transfer read once it may be gone
  ccur,       \* the transfer the host controller completes
  acur,       \* the transfer the abort ends (or waits for)
  ending,     \* the transfer the timeout task ends, its status no longer
              \* "in progress" (None: none)
  tcur        \* the transfer the timeout task completes

vars == <<pc, lock, queue, started, running, aborting, ncalling, calling,
          ended, result, freed, crash, uaf, ccur, acur, ending, tcur>>

Init ==
  /\ pc = [p \in Procs |-> CASE p \in X -> "S0" [] p = C -> "C0"
                                [] p = A -> "A0" [] p = T -> "T0"]
  /\ lock = None
  /\ queue = << >>
  /\ started = [x \in X |-> FALSE]
  /\ running = FALSE
  /\ aborting = FALSE
  /\ ncalling = 0
  /\ calling = None
  /\ ended = [x \in X |-> 0]
  /\ result = [x \in X |-> "none"]
  /\ freed = [x \in X |-> FALSE]
  /\ crash = FALSE
  /\ uaf = FALSE
  /\ ccur = None
  /\ acur = None
  /\ ending = None
  /\ tcur = None

Free == lock = None

\* The queue without transfer x.
Without(q, x) == SelectSeq(q, LAMBDA y: y # x)

\* usbd_start_next, the lock held: the head is started, or the pipe idles.
StartNext(q) ==
  IF q = << >> THEN /\ running' = FALSE /\ UNCHANGED started
  ELSE /\ started' = [started EXCEPT ![Head(q)] = TRUE]
       /\ UNCHANGED running

\* A transfer ends: its callback begins.  Ending one that may be gone
\* is a use after free.
EndOf(x) ==
  /\ ended' = [ended EXCEPT ![x] = @ + 1]
  /\ uaf' = (uaf \/ freed[x])

(* --- a submitter --- *)
S0(i) == pc[i] = "S0" /\ Free /\ lock' = i /\ pc' = [pc EXCEPT ![i] = "S1"]
         /\ UNCHANGED <<queue, started, running, aborting, ncalling, calling,
                        ended, result, freed, crash, uaf, ccur, acur>>

S1(i) ==
  /\ pc[i] = "S1"
  /\ IF aborting
     THEN \* refused at once: the pipe is being aborted
          /\ lock' = None /\ result' = [result EXCEPT ![i] = "refused"]
          /\ pc' = [pc EXCEPT ![i] = "W"]
          /\ UNCHANGED <<queue, started, running>>
     ELSE IF running
     THEN \* queued behind the transfer ahead
          /\ queue' = Append(queue, i) /\ lock' = None
          /\ result' = [result EXCEPT ![i] = "accepted"]
          /\ pc' = [pc EXCEPT ![i] = "W"]
          /\ UNCHANGED <<started, running>>
     ELSE \/ \* the host controller takes it
             /\ queue' = Append(queue, i) /\ running' = TRUE
             /\ started' = [started EXCEPT ![i] = TRUE]
             /\ lock' = None /\ result' = [result EXCEPT ![i] = "accepted"]
             /\ pc' = [pc EXCEPT ![i] = "W"]
          \/ \* the host controller refuses it
             /\ IF RefuseUnderLock
                THEN /\ queue' = Without(Append(queue, i), i)
                     /\ StartNext(Without(Append(queue, i), i))
                     /\ lock' = None
                     /\ result' = [result EXCEPT ![i] = "refused"]
                     /\ pc' = [pc EXCEPT ![i] = "W"]
                ELSE /\ queue' = Append(queue, i) /\ running' = TRUE
                     /\ lock' = None
                     /\ pc' = [pc EXCEPT ![i] = "S2"]
                     /\ UNCHANGED <<started, result>>
  /\ UNCHANGED <<aborting, ncalling, calling, ended, freed, crash, uaf,
                 ccur, acur>>

\* The old way: the lock taken again, the head of the queue taken off.
S2(i) == pc[i] = "S2" /\ Free /\ lock' = i /\ pc' = [pc EXCEPT ![i] = "S3"]
         /\ UNCHANGED <<queue, started, running, aborting, ncalling, calling,
                        ended, result, freed, crash, uaf, ccur, acur>>

S3(i) ==
  /\ pc[i] = "S3"
  /\ IF queue = << >>
     THEN /\ crash' = TRUE /\ UNCHANGED <<queue, started, running>>
     ELSE /\ queue' = Tail(queue) /\ StartNext(Tail(queue))
          /\ UNCHANGED crash
  /\ lock' = None /\ result' = [result EXCEPT ![i] = "refused"]
  /\ pc' = [pc EXCEPT ![i] = "W"]
  /\ UNCHANGED <<aborting, ncalling, calling, ended, freed, uaf, ccur, acur>>

\* The owner: a refused transfer is its own at once, an accepted one
\* once its callback has begun; then it frees it.
W(i) ==
  /\ pc[i] = "W"
  /\ result[i] = "refused" \/ ended[i] > 0
  /\ freed' = [freed EXCEPT ![i] = TRUE]
  /\ pc' = [pc EXCEPT ![i] = "Done"]
  /\ UNCHANGED <<lock, queue, started, running, aborting, ncalling, calling,
                 ended, result, crash, uaf, ccur, acur>>

(* --- the host controller: completes the transfer it has --- *)
C0 == /\ pc[C] = "C0" /\ Free
      /\ queue # << >> /\ started[Head(queue)] /\ Head(queue) # ending
      /\ ccur' = Head(queue) /\ queue' = Tail(queue)
      /\ ncalling' = ncalling + 1 /\ calling' = Head(queue)
      /\ pc' = [pc EXCEPT ![C] = "C1"]
      /\ UNCHANGED <<lock, started, running, aborting, ended, result, freed,
                     crash, uaf, acur>>

C1 == /\ pc[C] = "C1" /\ EndOf(ccur)
      /\ pc' = [pc EXCEPT ![C] = "C2"]
      /\ UNCHANGED <<lock, queue, started, running, aborting, ncalling,
                     calling, result, freed, crash, ccur, acur>>

C2 == /\ pc[C] = "C2" /\ Free
      /\ ncalling' = ncalling - 1 /\ calling' = None
      /\ IF running THEN StartNext(queue) ELSE UNCHANGED <<running, started>>
      /\ ccur' = None /\ pc' = [pc EXCEPT ![C] = "C0"]
      /\ UNCHANGED <<lock, queue, aborting, ended, result, freed, crash, uaf,
                     acur>>

(* --- the abort: usbd_ar_pipe --- *)
A0 == /\ pc[A] = "A0" /\ Free
      /\ lock' = A /\ aborting' = TRUE /\ running' = FALSE
      /\ pc' = [pc EXCEPT ![A] = "A1"]
      /\ UNCHANGED <<queue, started, ncalling, calling, ended,
                     result, freed, crash, uaf, ccur, acur>>

A1 ==
  /\ pc[A] = "A1"
  /\ (queue # << >> /\ started[Head(queue)] /\ Head(queue) = ending)
     => WaitOther   \* else the abort spins here, the lock held
  /\ IF queue = << >>
     THEN (IF ncalling > 0
           THEN \* a callback taken off before: waited for
                /\ lock' = None /\ pc' = [pc EXCEPT ![A] = "A1c"]
                /\ UNCHANGED <<queue, aborting, ncalling, calling, acur>>
           ELSE \* all ended: the abort returns
                /\ aborting' = FALSE /\ lock' = None
                /\ pc' = [pc EXCEPT ![A] = "Done"]
                /\ UNCHANGED <<queue, ncalling, calling, acur>>)
     ELSE LET h == Head(queue) IN
          IF started[h] /\ h = ending
          THEN \* another thread ends it: wait until it is off the queue
               /\ lock' = None /\ acur' = h
               /\ pc' = [pc EXCEPT ![A] = "A1o"]
               /\ UNCHANGED <<queue, aborting, ncalling, calling>>
          ELSE IF started[h]
          THEN \* the host controller aborts it; it completes here
               /\ queue' = Tail(queue) /\ acur' = h
               /\ ncalling' = ncalling + 1 /\ calling' = h
               /\ lock' = None /\ pc' = [pc EXCEPT ![A] = "A2"]
               /\ UNCHANGED aborting
          ELSE IF ~EndUnstarted
          THEN \* only dropped
               /\ queue' = Tail(queue)
               /\ UNCHANGED <<lock, pc, aborting, ncalling, calling, acur>>
          ELSE IF WaitCalling /\ calling # None
          THEN \* a callback under way: wait for it
               /\ lock' = None /\ pc' = [pc EXCEPT ![A] = "A1w"]
               /\ UNCHANGED <<queue, aborting, ncalling, calling, acur>>
          ELSE \* ended as cancelled
               /\ queue' = Tail(queue) /\ acur' = h
               /\ ncalling' = ncalling + 1 /\ calling' = h
               /\ lock' = None /\ pc' = [pc EXCEPT ![A] = "A2"]
               /\ UNCHANGED aborting
  /\ UNCHANGED <<started, running, ended, result, freed, crash, uaf, ccur>>

A1w == /\ pc[A] = "A1w" /\ Free /\ calling = None
       /\ lock' = A /\ pc' = [pc EXCEPT ![A] = "A1"]
       /\ UNCHANGED <<queue, started, running, aborting, ncalling, calling,
                      ended, result, freed, crash, uaf, ccur, acur>>

A1o == /\ pc[A] = "A1o" /\ Free
       /\ IF queue = << >> THEN TRUE ELSE Head(queue) # acur
       /\ lock' = A /\ acur' = None /\ pc' = [pc EXCEPT ![A] = "A1"]
       /\ UNCHANGED <<queue, started, running, aborting, ncalling, calling,
                      ended, result, freed, crash, uaf, ccur>>

A1c == /\ pc[A] = "A1c" /\ Free /\ ncalling = 0
       /\ lock' = A /\ pc' = [pc EXCEPT ![A] = "A1"]
       /\ UNCHANGED <<queue, started, running, aborting, ncalling, calling,
                      ended, result, freed, crash, uaf, ccur, acur>>

A2 == /\ pc[A] = "A2" /\ EndOf(acur)
      /\ pc' = [pc EXCEPT ![A] = "A3"]
      /\ UNCHANGED <<lock, queue, started, running, aborting, ncalling,
                     calling, result, freed, crash, ccur, acur>>

\* After the callback: the lock again; the old code read the transfer's
\* flags here.
A3 == /\ pc[A] = "A3" /\ Free
      /\ uaf' = (uaf \/ (~CacheSync /\ freed[acur]))
      /\ lock' = A /\ ncalling' = ncalling - 1 /\ calling' = None
      /\ acur' = None /\ pc' = [pc EXCEPT ![A] = "A1"]
      /\ UNCHANGED <<queue, started, running, aborting, ended, result, freed,
                     crash, ccur>>

(* --- a transfer's timeout task: usbd_xfer_timeout_task --- *)
\* Under the lock: the status set to "timed out"; then the host
\* controller's abort drops the lock to wait for the hardware.
T0 == /\ pc[T] = "T0" /\ Free
      /\ queue # << >> /\ started[Head(queue)] /\ calling # Head(queue)
      /\ ending' = Head(queue) /\ tcur' = Head(queue)
      /\ pc' = [pc EXCEPT ![T] = "T1"]
      /\ UNCHANGED <<lock, queue, started, running, aborting, ncalling,
                     calling, ended, result, freed, crash, uaf, ccur, acur>>

\* The lock again: usb_transfer_complete takes it off the queue.
T1 == /\ pc[T] = "T1" /\ Free
      /\ IF queue # << >> /\ Head(queue) = tcur
         THEN /\ queue' = Tail(queue)
              /\ ncalling' = ncalling + 1 /\ calling' = tcur
              /\ UNCHANGED crash
         ELSE /\ crash' = TRUE /\ UNCHANGED <<queue, ncalling, calling>>
      /\ ending' = None /\ pc' = [pc EXCEPT ![T] = "T2"]
      /\ UNCHANGED <<lock, started, running, aborting, ended, result, freed,
                     uaf, ccur, acur, tcur>>

T2 == /\ pc[T] = "T2" /\ EndOf(tcur)
      /\ pc' = [pc EXCEPT ![T] = "T3"]
      /\ UNCHANGED <<lock, queue, started, running, aborting, ncalling,
                     calling, result, freed, crash, ccur, acur, ending, tcur>>

T3 == /\ pc[T] = "T3" /\ Free
      /\ ncalling' = ncalling - 1 /\ calling' = None
      /\ IF running THEN StartNext(queue) ELSE UNCHANGED <<running, started>>
      /\ tcur' = None /\ pc' = [pc EXCEPT ![T] = "Done"]
      /\ UNCHANGED <<lock, queue, aborting, ended, result, freed, crash, uaf,
                     ccur, acur, ending>>

Sub(i) == S0(i) \/ S1(i) \/ S2(i) \/ S3(i) \/ W(i)
Ctl == C0 \/ C1 \/ C2
Abt == A0 \/ A1 \/ A1w \/ A1o \/ A1c \/ A2 \/ A3
Tmo == T0 \/ T1 \/ T2 \/ T3

\* The actions written before the timeout task leave its variables be.
Next == (((\E i \in X: Sub(i)) \/ Ctl \/ Abt) /\ UNCHANGED <<ending, tcur>>)
        \/ Tmo

Spec == Init /\ [][Next]_vars
        /\ \A i \in X: WF_vars(Sub(i) /\ UNCHANGED <<ending, tcur>>)
        /\ WF_vars(Ctl /\ UNCHANGED <<ending, tcur>>)
        /\ WF_vars(Abt /\ UNCHANGED <<ending, tcur>>)
        /\ WF_vars(Tmo)

TypeOK ==
  /\ lock \in Procs \cup {None}
  /\ ncalling \in 0..3
  /\ \A x \in X: ended[x] \in 0..3

Safe ==
  /\ TypeOK
  /\ ncalling <= 1
  /\ ~crash
  /\ ~uaf
  /\ \A x \in X: ended[x] <= 1
  /\ \A x \in X: result[x] = "refused" => ended[x] = 0

\* Every transfer usbd_transfer accepted ends.
Ends == \A x \in X: (result[x] = "accepted") ~> (ended[x] > 0)

\* The abort returns.
AbortReturns == <>(pc[A] = "Done")
=============================================================================
