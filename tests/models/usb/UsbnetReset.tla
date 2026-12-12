------------------------------ MODULE UsbnetReset ------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * usbnet_reset (sys/dev/usb/usbnet.c): a USB network device is reset
 * with its interface kept, against the interface's detach.
 *
 * The rules:
 * - a reset is asked for by usbnet_reset, which under unp_miilock
 *   reads the softc (unp_stopped, unp_dying, unp_reset_queued) and
 *   schedules the interface's job with the thread pool;
 * - the callers: the tick (usbnet_stall_check, usbnet_watchdog), which
 *   runs only while the interface runs -- usbnet_stop halts its
 *   callout and waits for its task -- and a driver's own handler
 *   (ure(4)'s hw.ureN.reset sysctl), which runs only while its node
 *   exists;
 * - the job (usbnet_reset_job) takes IFNET_LOCK and, if the
 *   interface runs and is not dying, stops it, has the device reset
 *   (usbd_reset_device, which sleeps until the bus's explore thread
 *   has done it; tests/models/usb/UsbDeviceReset.tla) and starts it
 *   again; then, under unp_miilock, it is done;
 * - a thread that brings the interface up (ifconfig up: IFNET_LOCK,
 *   the driver's uno_init) may find the device not answering and have
 *   it reset there and then (usbnet_reset_stopped), with the lock
 *   held and the interface stopped; nothing waits for that thread but
 *   IFNET_LOCK, and the interface's ioctls end with if_detach;
 * - the detach comes from the explore thread: usb_disconnect_port
 *   first ends a usbd_reset_device not yet begun and refuses later
 *   ones, then the driver's detach (ure_detach) tears its sysctl
 *   nodes down, which waits for a handler still running, and calls
 *   usbnet_detach: dying, then under unp_miilock the job taken back
 *   if it has not begun and waited for if it runs
 *   (threadpool_cancel_job) -- not under IFNET_LOCK --, the interface
 *   stopped under IFNET_LOCK, and the softc freed;
 * - or the driver alone is detached, by another thread (drvctl -d, a
 *   module unloaded), with the device staying: nobody has ended the
 *   usbd_reset_device then, so usbnet_detach does it itself
 *   (usbd_reset_device_block) while it takes the job back and until
 *   it has stopped the interface under IFNET_LOCK, and does not
 *   depend on the explore thread getting to the request.
 *
 * Checked, for a tick and a sysctl handler that ask any number of
 * times, the device reset succeeding or failing, and a detach at any
 * moment:
 * - nothing reads the softc once it is freed (Safe);
 * - every job scheduled is done or taken back (Served);
 * - a detach once begun finishes (Ends).
 *
 * The labels: T1 the tick asks.  H0 the handler enters (the node
 * exists), H1 asks, H2 leaves.  The job: W0 begins, W1 IFNET_LOCK,
 * W2 usbnet_stop (W2w: the tick waited for), W3 usbd_reset_device
 * asked (W3w: its result), W4 the interface started again, W5
 * IFNET_UNLOCK, W6 done.  The explore
 * thread: E0 serves a device reset or begins the detach, X0
 * usb_disconnect_port ends the device reset, E1 ure_detach:
 * sysctl_teardown (E1w: waits for the handler), E2 usbnet_detach:
 * dying, E2w the job taken back or waited for, E3 IFNET_LOCK and
 * usbnet_stop (E3w:
 * the tick waited for), E3b device resets allowed again, E3d
 * if_detach, E4 the softc freed.  The thread at the interface's
 * ioctls: I0 IFNET_LOCK, I1 down: usbnet_stop (I1w: the tick waited
 * for), or up: I2 usbnet_reset_stopped asks for the device reset
 * (I2w: its result), I3 the interface started, I4 IFNET_UNLOCK.
 *
 * UsbnetReset.cfg is the code (all TRUE).  Kept outside the tree, to
 * fail: neither usb_disconnect_port nor usbnet_detach ending the
 * device reset (Cancel = FALSE, DetachBlocks = FALSE): the job sleeps
 * for a thread that waits for the job; the
 * job neither taken back nor waited for (WaitWork = FALSE): it runs
 * on freed memory;
 * the sysctl nodes torn down after usbnet_detach (TeardownFirst =
 * FALSE): a handler asks on freed memory; usbnet_stop not waiting for
 * the tick (HaltTick = FALSE): a tick under way asks on freed memory;
 * the driver detached by another thread while the explore thread is
 * held up, with usbnet_detach not ending the device reset (Drvctl =
 * TRUE, ExploreRuns = FALSE, DetachBlocks = FALSE): the detach waits
 * for the job, which waits for the explore thread; the same detach
 * allowing device resets again before it has stopped the interface
 * (UnblockLate = FALSE): a thread bringing the interface up asks for
 * one after that, holds IFNET_LOCK and waits for the explore thread,
 * and the detach waits for IFNET_LOCK.
 *
 * UsbnetReset_drvctl.cfg is that detach with the explore thread held
 * up (ExploreRuns = FALSE), UsbnetReset_drvctl2.cfg with it running.
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Cancel,         \* usb_disconnect_port: usbd_reset_device_block
          WaitWork,       \* usbnet_detach: threadpool_cancel_job
          TeardownFirst,  \* ure_detach: sysctl_teardown before usbnet_detach
          HaltTick,       \* usbnet_stop: callout_halt + usb_rem_task_wait
          Drvctl,         \* the detach is another thread's (drvctl -d)
          ExploreRuns,    \* the explore thread gets to device resets
          DetachBlocks,   \* usbnet_detach: usbd_reset_device_block
          UnblockLate,    \* ... until the interface is stopped
          MaxIoctl        \* ifconfig down/up: so many

(* --algorithm UsbnetReset
variables
    nodes = TRUE,       \* the hw.ureN nodes exist
    inhandler = FALSE,  \* a sysctl handler is running
    tickon = TRUE,      \* the tick may run (callout and task live)
    intick = FALSE,     \* a tick is running
    running = TRUE,     \* IFF_RUNNING
    stopped = FALSE,    \* unp_stopped
    dying = FALSE,      \* unp_dying
    queued = FALSE,     \* unp_reset_queued: the job is scheduled or runs
    wrun = FALSE,       \* the job runs
    iflock = FALSE,     \* IFNET_LOCK
    devreq = FALSE,     \* usbd_reset_device: asked (ud_reset)
    devres = "none",    \* its result: none, ok, fail, cancel
    devgoing = FALSE,   \* usb_disconnect_port has begun
    detaching = FALSE,  \* a detach of the driver alone has begun
    blocked = FALSE,    \* ud_resetblock, by usbnet_detach
    ifgone = FALSE,     \* if_detach: no ioctl from here on
    ioctls = 0,
    freed = FALSE,
    detached = FALSE,
    bad = FALSE;

define
    Safe == ~bad
    Served == queued ~> ~queued
    Ends == (devgoing \/ detaching) ~> detached
end define;

macro request() begin
    if freed then
        bad := TRUE;
    elsif ~stopped /\ ~dying /\ ~queued then
        queued := TRUE;
    end if;
end macro;

\* ure_detach
procedure detach()
begin
E1: if TeardownFirst then
        nodes := FALSE;
E1w:    await ~inhandler;
    end if;
E2: dying := TRUE;
    if DetachBlocks then
        \* usbd_reset_device_block: one not yet begun ends here
        blocked := TRUE;
        if devreq then
            devreq := FALSE;
            devres := "cancel";
        end if;
    end if;
E2w: if WaitWork then
        if queued /\ ~wrun then
            \* scheduled, not begun: taken back
            queued := FALSE;
        else
            await ~wrun;
        end if;
    end if;
E2u: if ~UnblockLate then
        blocked := FALSE;
    end if;
E3: await ~iflock;
    iflock := TRUE;
    stopped := TRUE;
    running := FALSE;
    tickon := FALSE;
    if HaltTick then
E3w:    await ~intick;
    end if;
E3u: iflock := FALSE;
E3b: blocked := FALSE;
E3d: await ~iflock;
    ifgone := TRUE;
E4: freed := TRUE;
    if ~TeardownFirst then
E5:     nodes := FALSE;
E5w:    await ~inhandler;
    end if;
E6: detached := TRUE;
    return;
end procedure;

fair process tick = "tick"
begin
T0: while TRUE do
        await tickon /\ ~freed;
        intick := TRUE;
T1:     request();
T2:     intick := FALSE;
    end while;
end process;

fair process handler = "handler"
begin
H0: while TRUE do
        await nodes;
        inhandler := TRUE;
H1:     request();
H2:     inhandler := FALSE;
    end while;
end process;

fair process work = "work"
begin
W0: while TRUE do
        await queued;
        wrun := TRUE;
W1:     await ~iflock;
        iflock := TRUE;
        if freed then
            bad := TRUE;
        end if;
W2:     if freed then
            bad := TRUE;
            goto W5;
        elsif dying \/ ~running then
            goto W5;
        else
            \* usbnet_stop
            stopped := TRUE;
            running := FALSE;
            tickon := FALSE;
        end if;
W2w:    await ~intick;
W3:     if devgoing \/ blocked then
            devres := "cancel";
        else
            devreq := TRUE;
        end if;
W3w:    await devres # "none";
W4:     if freed then
            bad := TRUE;
        elsif devres = "ok" /\ ~dying then
            \* uno_reset, usbnet_if_init
            stopped := FALSE;
            running := TRUE;
            tickon := TRUE;
        end if;
        devres := "none";
W5:     iflock := FALSE;
W6:     if freed then
            bad := TRUE;
        end if;
        queued := FALSE;
        wrun := FALSE;
    end while;
end process;

\* ifconfig down, and up with a device that needs its reset first
\* (uno_init: usbnet_reset_stopped).
fair process ioctl = "ioctl"
begin
I0: while ioctls < MaxIoctl do
        await ~iflock /\ ~ifgone;
        iflock := TRUE;
        ioctls := ioctls + 1;
I1:     if freed then
            bad := TRUE;
            goto I4;
        elsif dying then
            goto I4;
        elsif running then
            \* down: usbnet_stop
            stopped := TRUE;
            running := FALSE;
            tickon := FALSE;
I1w:        await ~intick;
            goto I4;
        end if;
I2:     if devgoing \/ blocked then
            devres := "cancel";
        else
            devreq := TRUE;
        end if;
I2w:    await devres # "none";
I3:     if freed then
            bad := TRUE;
        elsif devres = "ok" /\ ~dying then
            \* uno_reset, the rest of uno_init, the interface started
            stopped := FALSE;
            running := TRUE;
            tickon := TRUE;
        end if;
        devres := "none";
I4:     iflock := FALSE;
    end while;
end process;

fair process explore = "explore"
begin
E0: while ~devgoing do
        either
            \* a device reset is asked for: done here
            await devreq /\ ExploreRuns;
            devreq := FALSE;
            either
                devres := "ok";
            or
                \* failed: the device is detached at once
                await ~detaching;
                devres := "fail";
                devgoing := TRUE;
            end either;
        or
            \* the device is unplugged
            await ~Drvctl /\ ~detaching;
X0:         devgoing := TRUE;
            if Cancel /\ devreq then
                devreq := FALSE;
                devres := "cancel";
            end if;
        end either;
    end while;
    call detach();
end process;

\* drvctl -d, a module unloaded: not through usb_disconnect_port, and
\* not from the explore thread.
fair process drvctl = "drvctl"
begin
K0: if Drvctl then
        await ~devgoing;
        detaching := TRUE;
        call detach();
    end if;
end process;
end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "a8feac65" /\ chksum(tla) = "e2e4b4a3")
VARIABLES nodes, inhandler, tickon, intick, running, stopped, dying, queued, 
          wrun, iflock, devreq, devres, devgoing, detaching, blocked, ifgone, 
          ioctls, freed, detached, bad, pc, stack

(* define statement *)
Safe == ~bad
Served == queued ~> ~queued
Ends == (devgoing \/ detaching) ~> detached


vars == << nodes, inhandler, tickon, intick, running, stopped, dying, queued, 
           wrun, iflock, devreq, devres, devgoing, detaching, blocked, ifgone, 
           ioctls, freed, detached, bad, pc, stack >>

ProcSet == {"tick"} \cup {"handler"} \cup {"work"} \cup {"ioctl"} \cup {"explore"} \cup {"drvctl"}

Init == (* Global variables *)
        /\ nodes = TRUE
        /\ inhandler = FALSE
        /\ tickon = TRUE
        /\ intick = FALSE
        /\ running = TRUE
        /\ stopped = FALSE
        /\ dying = FALSE
        /\ queued = FALSE
        /\ wrun = FALSE
        /\ iflock = FALSE
        /\ devreq = FALSE
        /\ devres = "none"
        /\ devgoing = FALSE
        /\ detaching = FALSE
        /\ blocked = FALSE
        /\ ifgone = FALSE
        /\ ioctls = 0
        /\ freed = FALSE
        /\ detached = FALSE
        /\ bad = FALSE
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self = "tick" -> "T0"
                                        [] self = "handler" -> "H0"
                                        [] self = "work" -> "W0"
                                        [] self = "ioctl" -> "I0"
                                        [] self = "explore" -> "E0"
                                        [] self = "drvctl" -> "K0"]

E1(self) == /\ pc[self] = "E1"
            /\ IF TeardownFirst
                  THEN /\ nodes' = FALSE
                       /\ pc' = [pc EXCEPT ![self] = "E1w"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "E2"]
                       /\ nodes' = nodes
            /\ UNCHANGED << inhandler, tickon, intick, running, stopped, dying, 
                            queued, wrun, iflock, devreq, devres, devgoing, 
                            detaching, blocked, ifgone, ioctls, freed, 
                            detached, bad, stack >>

E1w(self) == /\ pc[self] = "E1w"
             /\ ~inhandler
             /\ pc' = [pc EXCEPT ![self] = "E2"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, iflock, devreq, 
                             devres, devgoing, detaching, blocked, ifgone, 
                             ioctls, freed, detached, bad, stack >>

E2(self) == /\ pc[self] = "E2"
            /\ dying' = TRUE
            /\ IF DetachBlocks
                  THEN /\ blocked' = TRUE
                       /\ IF devreq
                             THEN /\ devreq' = FALSE
                                  /\ devres' = "cancel"
                             ELSE /\ TRUE
                                  /\ UNCHANGED << devreq, devres >>
                  ELSE /\ TRUE
                       /\ UNCHANGED << devreq, devres, blocked >>
            /\ pc' = [pc EXCEPT ![self] = "E2w"]
            /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                            queued, wrun, iflock, devgoing, detaching, ifgone, 
                            ioctls, freed, detached, bad, stack >>

E2w(self) == /\ pc[self] = "E2w"
             /\ IF WaitWork
                   THEN /\ IF queued /\ ~wrun
                              THEN /\ queued' = FALSE
                              ELSE /\ ~wrun
                                   /\ UNCHANGED queued
                   ELSE /\ TRUE
                        /\ UNCHANGED queued
             /\ pc' = [pc EXCEPT ![self] = "E2u"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, wrun, iflock, devreq, devres, 
                             devgoing, detaching, blocked, ifgone, ioctls, 
                             freed, detached, bad, stack >>

E2u(self) == /\ pc[self] = "E2u"
             /\ IF ~UnblockLate
                   THEN /\ blocked' = FALSE
                   ELSE /\ TRUE
                        /\ UNCHANGED blocked
             /\ pc' = [pc EXCEPT ![self] = "E3"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, iflock, devreq, 
                             devres, devgoing, detaching, ifgone, ioctls, 
                             freed, detached, bad, stack >>

E3(self) == /\ pc[self] = "E3"
            /\ ~iflock
            /\ iflock' = TRUE
            /\ stopped' = TRUE
            /\ running' = FALSE
            /\ tickon' = FALSE
            /\ IF HaltTick
                  THEN /\ pc' = [pc EXCEPT ![self] = "E3w"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "E3u"]
            /\ UNCHANGED << nodes, inhandler, intick, dying, queued, wrun, 
                            devreq, devres, devgoing, detaching, blocked, 
                            ifgone, ioctls, freed, detached, bad, stack >>

E3w(self) == /\ pc[self] = "E3w"
             /\ ~intick
             /\ pc' = [pc EXCEPT ![self] = "E3u"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, iflock, devreq, 
                             devres, devgoing, detaching, blocked, ifgone, 
                             ioctls, freed, detached, bad, stack >>

E3u(self) == /\ pc[self] = "E3u"
             /\ iflock' = FALSE
             /\ pc' = [pc EXCEPT ![self] = "E3b"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, devreq, devres, 
                             devgoing, detaching, blocked, ifgone, ioctls, 
                             freed, detached, bad, stack >>

E3b(self) == /\ pc[self] = "E3b"
             /\ blocked' = FALSE
             /\ pc' = [pc EXCEPT ![self] = "E3d"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, iflock, devreq, 
                             devres, devgoing, detaching, ifgone, ioctls, 
                             freed, detached, bad, stack >>

E3d(self) == /\ pc[self] = "E3d"
             /\ ~iflock
             /\ ifgone' = TRUE
             /\ pc' = [pc EXCEPT ![self] = "E4"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, iflock, devreq, 
                             devres, devgoing, detaching, blocked, ioctls, 
                             freed, detached, bad, stack >>

E4(self) == /\ pc[self] = "E4"
            /\ freed' = TRUE
            /\ IF ~TeardownFirst
                  THEN /\ pc' = [pc EXCEPT ![self] = "E5"]
                  ELSE /\ pc' = [pc EXCEPT ![self] = "E6"]
            /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                            dying, queued, wrun, iflock, devreq, devres, 
                            devgoing, detaching, blocked, ifgone, ioctls, 
                            detached, bad, stack >>

E5(self) == /\ pc[self] = "E5"
            /\ nodes' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "E5w"]
            /\ UNCHANGED << inhandler, tickon, intick, running, stopped, dying, 
                            queued, wrun, iflock, devreq, devres, devgoing, 
                            detaching, blocked, ifgone, ioctls, freed, 
                            detached, bad, stack >>

E5w(self) == /\ pc[self] = "E5w"
             /\ ~inhandler
             /\ pc' = [pc EXCEPT ![self] = "E6"]
             /\ UNCHANGED << nodes, inhandler, tickon, intick, running, 
                             stopped, dying, queued, wrun, iflock, devreq, 
                             devres, devgoing, detaching, blocked, ifgone, 
                             ioctls, freed, detached, bad, stack >>

E6(self) == /\ pc[self] = "E6"
            /\ detached' = TRUE
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                            dying, queued, wrun, iflock, devreq, devres, 
                            devgoing, detaching, blocked, ifgone, ioctls, 
                            freed, bad >>

detach(self) == E1(self) \/ E1w(self) \/ E2(self) \/ E2w(self) \/ E2u(self)
                   \/ E3(self) \/ E3w(self) \/ E3u(self) \/ E3b(self)
                   \/ E3d(self) \/ E4(self) \/ E5(self) \/ E5w(self)
                   \/ E6(self)

T0 == /\ pc["tick"] = "T0"
      /\ tickon /\ ~freed
      /\ intick' = TRUE
      /\ pc' = [pc EXCEPT !["tick"] = "T1"]
      /\ UNCHANGED << nodes, inhandler, tickon, running, stopped, dying, 
                      queued, wrun, iflock, devreq, devres, devgoing, 
                      detaching, blocked, ifgone, ioctls, freed, detached, bad, 
                      stack >>

T1 == /\ pc["tick"] = "T1"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ UNCHANGED queued
            ELSE /\ IF ~stopped /\ ~dying /\ ~queued
                       THEN /\ queued' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED queued
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["tick"] = "T2"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, wrun, iflock, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, stack >>

T2 == /\ pc["tick"] = "T2"
      /\ intick' = FALSE
      /\ pc' = [pc EXCEPT !["tick"] = "T0"]
      /\ UNCHANGED << nodes, inhandler, tickon, running, stopped, dying, 
                      queued, wrun, iflock, devreq, devres, devgoing, 
                      detaching, blocked, ifgone, ioctls, freed, detached, bad, 
                      stack >>

tick == T0 \/ T1 \/ T2

H0 == /\ pc["handler"] = "H0"
      /\ nodes
      /\ inhandler' = TRUE
      /\ pc' = [pc EXCEPT !["handler"] = "H1"]
      /\ UNCHANGED << nodes, tickon, intick, running, stopped, dying, queued, 
                      wrun, iflock, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, bad, stack >>

H1 == /\ pc["handler"] = "H1"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ UNCHANGED queued
            ELSE /\ IF ~stopped /\ ~dying /\ ~queued
                       THEN /\ queued' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED queued
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["handler"] = "H2"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, wrun, iflock, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, stack >>

H2 == /\ pc["handler"] = "H2"
      /\ inhandler' = FALSE
      /\ pc' = [pc EXCEPT !["handler"] = "H0"]
      /\ UNCHANGED << nodes, tickon, intick, running, stopped, dying, queued, 
                      wrun, iflock, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, bad, stack >>

handler == H0 \/ H1 \/ H2

W0 == /\ pc["work"] = "W0"
      /\ queued
      /\ wrun' = TRUE
      /\ pc' = [pc EXCEPT !["work"] = "W1"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, iflock, devreq, devres, devgoing, 
                      detaching, blocked, ifgone, ioctls, freed, detached, bad, 
                      stack >>

W1 == /\ pc["work"] = "W1"
      /\ ~iflock
      /\ iflock' = TRUE
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["work"] = "W2"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, stack >>

W2 == /\ pc["work"] = "W2"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ pc' = [pc EXCEPT !["work"] = "W5"]
                 /\ UNCHANGED << tickon, running, stopped >>
            ELSE /\ IF dying \/ ~running
                       THEN /\ pc' = [pc EXCEPT !["work"] = "W5"]
                            /\ UNCHANGED << tickon, running, stopped >>
                       ELSE /\ stopped' = TRUE
                            /\ running' = FALSE
                            /\ tickon' = FALSE
                            /\ pc' = [pc EXCEPT !["work"] = "W2w"]
                 /\ bad' = bad
      /\ UNCHANGED << nodes, inhandler, intick, dying, queued, wrun, iflock, 
                      devreq, devres, devgoing, detaching, blocked, ifgone, 
                      ioctls, freed, detached, stack >>

W2w == /\ pc["work"] = "W2w"
       /\ ~intick
       /\ pc' = [pc EXCEPT !["work"] = "W3"]
       /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                       dying, queued, wrun, iflock, devreq, devres, devgoing, 
                       detaching, blocked, ifgone, ioctls, freed, detached, 
                       bad, stack >>

W3 == /\ pc["work"] = "W3"
      /\ IF devgoing \/ blocked
            THEN /\ devres' = "cancel"
                 /\ UNCHANGED devreq
            ELSE /\ devreq' = TRUE
                 /\ UNCHANGED devres
      /\ pc' = [pc EXCEPT !["work"] = "W3w"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, iflock, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, bad, stack >>

W3w == /\ pc["work"] = "W3w"
       /\ devres # "none"
       /\ pc' = [pc EXCEPT !["work"] = "W4"]
       /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                       dying, queued, wrun, iflock, devreq, devres, devgoing, 
                       detaching, blocked, ifgone, ioctls, freed, detached, 
                       bad, stack >>

W4 == /\ pc["work"] = "W4"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ UNCHANGED << tickon, running, stopped >>
            ELSE /\ IF devres = "ok" /\ ~dying
                       THEN /\ stopped' = FALSE
                            /\ running' = TRUE
                            /\ tickon' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED << tickon, running, stopped >>
                 /\ bad' = bad
      /\ devres' = "none"
      /\ pc' = [pc EXCEPT !["work"] = "W5"]
      /\ UNCHANGED << nodes, inhandler, intick, dying, queued, wrun, iflock, 
                      devreq, devgoing, detaching, blocked, ifgone, ioctls, 
                      freed, detached, stack >>

W5 == /\ pc["work"] = "W5"
      /\ iflock' = FALSE
      /\ pc' = [pc EXCEPT !["work"] = "W6"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, bad, stack >>

W6 == /\ pc["work"] = "W6"
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ queued' = FALSE
      /\ wrun' = FALSE
      /\ pc' = [pc EXCEPT !["work"] = "W0"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, iflock, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, stack >>

work == W0 \/ W1 \/ W2 \/ W2w \/ W3 \/ W3w \/ W4 \/ W5 \/ W6

I0 == /\ pc["ioctl"] = "I0"
      /\ IF ioctls < MaxIoctl
            THEN /\ ~iflock /\ ~ifgone
                 /\ iflock' = TRUE
                 /\ ioctls' = ioctls + 1
                 /\ pc' = [pc EXCEPT !["ioctl"] = "I1"]
            ELSE /\ pc' = [pc EXCEPT !["ioctl"] = "Done"]
                 /\ UNCHANGED << iflock, ioctls >>
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, freed, detached, bad, stack >>

I1 == /\ pc["ioctl"] = "I1"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ pc' = [pc EXCEPT !["ioctl"] = "I4"]
                 /\ UNCHANGED << tickon, running, stopped >>
            ELSE /\ IF dying
                       THEN /\ pc' = [pc EXCEPT !["ioctl"] = "I4"]
                            /\ UNCHANGED << tickon, running, stopped >>
                       ELSE /\ IF running
                                  THEN /\ stopped' = TRUE
                                       /\ running' = FALSE
                                       /\ tickon' = FALSE
                                       /\ pc' = [pc EXCEPT !["ioctl"] = "I1w"]
                                  ELSE /\ pc' = [pc EXCEPT !["ioctl"] = "I2"]
                                       /\ UNCHANGED << tickon, running, 
                                                       stopped >>
                 /\ bad' = bad
      /\ UNCHANGED << nodes, inhandler, intick, dying, queued, wrun, iflock, 
                      devreq, devres, devgoing, detaching, blocked, ifgone, 
                      ioctls, freed, detached, stack >>

I1w == /\ pc["ioctl"] = "I1w"
       /\ ~intick
       /\ pc' = [pc EXCEPT !["ioctl"] = "I4"]
       /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                       dying, queued, wrun, iflock, devreq, devres, devgoing, 
                       detaching, blocked, ifgone, ioctls, freed, detached, 
                       bad, stack >>

I2 == /\ pc["ioctl"] = "I2"
      /\ IF devgoing \/ blocked
            THEN /\ devres' = "cancel"
                 /\ UNCHANGED devreq
            ELSE /\ devreq' = TRUE
                 /\ UNCHANGED devres
      /\ pc' = [pc EXCEPT !["ioctl"] = "I2w"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, iflock, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, bad, stack >>

I2w == /\ pc["ioctl"] = "I2w"
       /\ devres # "none"
       /\ pc' = [pc EXCEPT !["ioctl"] = "I3"]
       /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                       dying, queued, wrun, iflock, devreq, devres, devgoing, 
                       detaching, blocked, ifgone, ioctls, freed, detached, 
                       bad, stack >>

I3 == /\ pc["ioctl"] = "I3"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ UNCHANGED << tickon, running, stopped >>
            ELSE /\ IF devres = "ok" /\ ~dying
                       THEN /\ stopped' = FALSE
                            /\ running' = TRUE
                            /\ tickon' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED << tickon, running, stopped >>
                 /\ bad' = bad
      /\ devres' = "none"
      /\ pc' = [pc EXCEPT !["ioctl"] = "I4"]
      /\ UNCHANGED << nodes, inhandler, intick, dying, queued, wrun, iflock, 
                      devreq, devgoing, detaching, blocked, ifgone, ioctls, 
                      freed, detached, stack >>

I4 == /\ pc["ioctl"] = "I4"
      /\ iflock' = FALSE
      /\ pc' = [pc EXCEPT !["ioctl"] = "I0"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, devreq, devres, devgoing, detaching, 
                      blocked, ifgone, ioctls, freed, detached, bad, stack >>

ioctl == I0 \/ I1 \/ I1w \/ I2 \/ I2w \/ I3 \/ I4

E0 == /\ pc["explore"] = "E0"
      /\ IF ~devgoing
            THEN /\ \/ /\ devreq /\ ExploreRuns
                       /\ devreq' = FALSE
                       /\ \/ /\ devres' = "ok"
                             /\ UNCHANGED devgoing
                          \/ /\ ~detaching
                             /\ devres' = "fail"
                             /\ devgoing' = TRUE
                       /\ pc' = [pc EXCEPT !["explore"] = "E0"]
                    \/ /\ ~Drvctl /\ ~detaching
                       /\ pc' = [pc EXCEPT !["explore"] = "X0"]
                       /\ UNCHANGED <<devreq, devres, devgoing>>
                 /\ stack' = stack
            ELSE /\ stack' = [stack EXCEPT !["explore"] = << [ procedure |->  "detach",
                                                               pc        |->  "Done" ] >>
                                                           \o stack["explore"]]
                 /\ pc' = [pc EXCEPT !["explore"] = "E1"]
                 /\ UNCHANGED << devreq, devres, devgoing >>
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, iflock, detaching, blocked, ifgone, 
                      ioctls, freed, detached, bad >>

X0 == /\ pc["explore"] = "X0"
      /\ devgoing' = TRUE
      /\ IF Cancel /\ devreq
            THEN /\ devreq' = FALSE
                 /\ devres' = "cancel"
            ELSE /\ TRUE
                 /\ UNCHANGED << devreq, devres >>
      /\ pc' = [pc EXCEPT !["explore"] = "E0"]
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, iflock, detaching, blocked, ifgone, 
                      ioctls, freed, detached, bad, stack >>

explore == E0 \/ X0

K0 == /\ pc["drvctl"] = "K0"
      /\ IF Drvctl
            THEN /\ ~devgoing
                 /\ detaching' = TRUE
                 /\ stack' = [stack EXCEPT !["drvctl"] = << [ procedure |->  "detach",
                                                              pc        |->  "Done" ] >>
                                                          \o stack["drvctl"]]
                 /\ pc' = [pc EXCEPT !["drvctl"] = "E1"]
            ELSE /\ pc' = [pc EXCEPT !["drvctl"] = "Done"]
                 /\ UNCHANGED << detaching, stack >>
      /\ UNCHANGED << nodes, inhandler, tickon, intick, running, stopped, 
                      dying, queued, wrun, iflock, devreq, devres, devgoing, 
                      blocked, ifgone, ioctls, freed, detached, bad >>

drvctl == K0

Next == tick \/ handler \/ work \/ ioctl \/ explore \/ drvctl
           \/ (\E self \in ProcSet: detach(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(tick)
        /\ WF_vars(handler)
        /\ WF_vars(work)
        /\ WF_vars(ioctl)
        /\ WF_vars(explore) /\ WF_vars(detach("explore"))
        /\ WF_vars(drvctl) /\ WF_vars(detach("drvctl"))

\* END TRANSLATION 
\* END TRANSLATION 
================================================================================
