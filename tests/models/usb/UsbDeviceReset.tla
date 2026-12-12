---------------------------- MODULE UsbDeviceReset ----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * usbd_reset_device (sys/dev/usb/usb_subr.c): a device is reset at its
 * hub port and brought back to its address and configuration with its
 * driver still attached, against the device's detach and against
 * transfers and pipes of others on the same device.
 *
 * The rules:
 * - the driver closes its pipes and calls usbd_reset_device, which
 *   records the request in the device (ud_reset) and sleeps;
 * - the reset itself is done by the bus's explore thread
 *   (uhub_explore -> usbd_reset_device_run), the only thread that
 *   enumerates and detaches, so no second device sits at address 0 and
 *   a device is not detached in the middle of its reset;
 * - the explore thread locks every interface (no pipe opens while it
 *   is locked; an open pipe refuses the reset with nothing touched),
 *   suspends the default pipe (transfers in flight end, new ones are
 *   refused), resets the port and the controller's state (xhci: the
 *   ring of the default endpoint starts anew), resumes the pipe, sets
 *   address and configuration, unlocks, and wakes the driver;
 * - a device that has another driver attached as well (one of several
 *   functions) is not reset, with nothing touched: that driver's
 *   requests on the default pipe would be cut off, or reach the
 *   device between the reset and its address and configuration.  The
 *   driver that asks keeps its own threads off the default pipe;
 * - the port's reset change that comes after the reset is done is
 *   that reset's (usbd_reset_device_recent), not a new device's as it
 *   is taken to be otherwise: the device is not detached for it;
 * - a reset that fails after the port was reset wakes the driver with
 *   the error and detaches the device at once, to enumerate it anew;
 * - usb_disconnect_port first marks the device as going
 *   (usbd_reset_device_block): a request not yet begun is ended with
 *   "cancelled", later ones are refused, and a reset under way in the
 *   explore thread is waited for (the disconnect of a whole bus comes
 *   from another thread, usb_detach); only then are the drivers
 *   detached, and each driver's detach waits for its own thread to be
 *   out of usbd_reset_device;
 * - usb_detach first closes the bus to the explore thread
 *   (ub_detaching): the pass under way (ub_exploring) is waited for,
 *   and no new pass begins, so the bus's devices are not walked,
 *   attached under or reset while they are taken off.
 *
 * Checked, for a driver that resets any number of times, another user
 * of the device (ugen(4), a second interface's driver) that sends
 * control requests and opens pipes, and a detach from the explore
 * thread or from another thread at any moment:
 * - the controller's state of the default endpoint is reset only with
 *   no transfer in flight and no other pipe open, the default pipe is
 *   suspended by one thread at a time, and nobody touches the device
 *   once it is freed (Safe);
 * - a device reset with success is not detached for the port change
 *   of that reset (Kept);
 * - every usbd_reset_device returns (Returns);
 * - a detach once begun ends with the device freed (Ends).
 *
 * The labels.  The driver: D1 closes its pipes, D2 asks, D3 sleeps and
 * takes the result, D4 opens its pipes again.  The other user: U1 a
 * control transfer starts (or a pipe opens), U2 it ends (the pipe
 * closes).  The explore thread: E0 looks at the port and takes
 * the request, E1 the interfaces locked, E2 the default pipe suspended
 * (E2w: its transfers have ended), E3 port and controller reset, E4
 * the pipe resumed, E4a address and configuration set, E5 the result,
 * EX the pass over.  usb_detach: B0 the bus closed to new passes, B1
 * the pass under way waited for, B2 the devices taken off.  A pass
 * that finds nothing to do changes nothing and is not shown.
 * usb_disconnect_port: X0 usbd_reset_device_block (X0w: a reset
 * under way has ended), X1 the default pipe suspended, X2 the drivers
 * detached (X2w: their threads have left), X3 the device freed.
 * The explore thread's "device gone" stands as well for a device taken
 * off because the host controller gave its default pipe up
 * (usbd_pipe0_lost, USBD_REATTACH_LOST): the same disconnect, taken up
 * by the explore thread between resets.  A request left on the port by
 * a default pipe given up during a reset in place or a disconnect is
 * withdrawn when the pipe comes back or the device is gone; this model
 * has no port flag and does not show that.
 *
 * UsbDeviceReset.cfg has the explore thread detach,
 * UsbDeviceReset_busdetach.cfg another thread, and in
 * UsbDeviceReset_other.cfg the other user is another driver.  With
 * the bus closed to the explore thread (Gate), a bus detach meets no
 * reset under way: the busdetach configuration passes without
 * WaitRunning as well.  Kept
 * outside the tree, to fail: no cancel (Cancel = FALSE): the driver
 * sleeps for ever and so does the detach waiting for it; the default pipe not
 * suspended (Suspend = FALSE): the ring is reset under a transfer;
 * the interfaces not locked (IfaceLock = FALSE): a pipe opens in the
 * middle; a detach from another thread that does not wait for the
 * reset under way, by either rule (WaitRunning = FALSE, Gate =
 * FALSE): both suspend the default pipe, and the reset's resume opens it under the detach; a device
 * with another driver reset all the same (Other = TRUE, Refuse =
 * FALSE): that driver's request reaches a device not yet set up; the
 * late port change taken for a new device (LateOk = FALSE): the
 * device just reset in place is detached.
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Cancel,       \* usb_disconnect_port ends a request not begun
          Suspend,      \* the default pipe is suspended for the reset
          IfaceLock,    \* the interfaces are locked for the reset
          WaitRunning,  \* a disconnect waits for a reset under way
          BusDetach,    \* the detach comes from another thread
          Other,        \* the other user is another driver's
          Refuse,       \* a device with another driver is not reset
          LateOk,       \* a reset's late port change is known for one
          Gate          \* usb_detach waits for the explore pass under
                        \* way, and no new pass begins

(* --algorithm UsbDeviceReset
variables
    freed = FALSE,
    rst = "idle",       \* ud_reset: idle, req, run, done
    rsterr = "ok",      \* ud_reseterr: ok, inuse, cancel, fail
    going = FALSE,      \* ud_resetblock
    setup = FALSE,      \* reset, and not yet at its address and
                        \* configuration again
    late = FALSE,       \* the port reports a reset change, late
    recent = FALSE,     \* ud_resettime: reset in place just now
    spurious = FALSE,   \* detached for its own reset's port change
    p0susp = FALSE,     \* the default pipe refuses transfers
    p0flight = FALSE,   \* a transfer is in flight on the default pipe
    p0held = FALSE,     \* the reset holds the default pipe suspended
    iflock = FALSE,     \* the interfaces are locked
    dpipes = FALSE,     \* the driver has pipes open
    upipes = FALSE,     \* the other user has a pipe open
    indrv = FALSE,      \* the driver's thread is at work
    drvstop = FALSE,    \* the driver is detached: its thread stops
    inuser = FALSE,
    userstop = FALSE,
    res = "ok",
    exploring = FALSE,  \* ub_exploring: a pass of uhub_explore
    detaching = FALSE,  \* ub_detaching: usb_detach has begun
    bad = FALSE;

define
    Safe == ~bad
    Kept == ~spurious
    Returns == (rst = "req") ~> (rst = "idle")
    Ends == going ~> freed
end define;

procedure disconnect()
begin
X0: if going then
        \* the other thread detaches it
        return;
    else
        going := TRUE;
        if Cancel /\ rst = "req" then
            rsterr := "cancel";
            rst := "done";
        end if;
    end if;
X0w: if WaitRunning then
        await rst # "run";
    end if;
X1: if p0held then
        \* two threads suspend one pipe; the first to resume lets
        \* transfers through under the other
        bad := TRUE;
    end if;
    p0susp := TRUE;
X1w: await ~p0flight;
X2: drvstop := TRUE;
    userstop := TRUE;
X2w: await ~indrv /\ ~inuser;
X3: freed := TRUE;
    return;
end procedure;

fair process driver = "driver"
begin
D0: while TRUE do
        await ~drvstop;
        indrv := TRUE;
D1:     if freed then
            bad := TRUE;
        else
            dpipes := FALSE;
        end if;
D2:     if freed then
            bad := TRUE;
        elsif going \/ rst # "idle" then
            res := "cancel";
            goto D5;
        else
            rst := "req";
        end if;
D3:     await rst = "done";
        if freed then
            bad := TRUE;
        end if;
        res := rsterr;
        rst := "idle";
D4:     if freed then
            bad := TRUE;
        elsif res = "ok" /\ ~iflock then
            dpipes := TRUE;
        end if;
D5:     indrv := FALSE;
    end while;
end process;

fair process user = "user"
begin
U0: while TRUE do
        await ~userstop;
        inuser := TRUE;
U1:     if freed then
            bad := TRUE;
            goto U3;
        else
            either
                \* a control request
                if ~p0susp then
                    p0flight := TRUE;
                    if setup /\ Other then
                        \* another driver's request, to a device
                        \* that is not where that driver left it
                        bad := TRUE;
                    end if;
                else
                    goto U3;
                end if;
            or
                \* a pipe
                if ~iflock then
                    upipes := TRUE;
                else
                    goto U3;
                end if;
            end either;
        end if;
U2:     p0flight := FALSE;
        upipes := FALSE;
U3:     inuser := FALSE;
    end while;
end process;

fair process explore = "explore"
begin
E0: while ~freed /\ ~going do
        \* usb_discover: no pass begins while the bus is being detached
        await ~(Gate /\ detaching);
        either
            \* nothing to do this time
            goto E0;
        or
            \* the port reports a reset change with the device there:
            \* its own reset's, if it was just reset; else some
            \* controllers' way of telling of a new device
            await late;
            exploring := TRUE;
            late := FALSE;
            if ~(LateOk /\ recent) /\ ~BusDetach then
                spurious := TRUE;
                call disconnect();
            end if;
        or
            \* the port reports the device gone
            if ~BusDetach then
                exploring := TRUE;
                call disconnect();
            else
                \* (another thread detaches: nothing to do here)
                goto E0;
            end if;
        or
            await rst = "req";
            exploring := TRUE;
            rst := "run";
E1:         if dpipes \/ upipes \/ (Other /\ Refuse) then
                \* a pipe is open, or another driver is attached:
                \* refused, nothing touched
                rsterr := "inuse";
                rst := "done";
            else
                if IfaceLock then
                    iflock := TRUE;
                end if;
E2:             if Suspend then
                    p0susp := TRUE;
                    p0held := TRUE;
E2w:                await ~p0flight;
                end if;
E3:             if freed \/ p0flight \/ dpipes \/ upipes then
                    bad := TRUE;
                end if;
E4:             if freed then
                    bad := TRUE;
                end if;
                p0susp := FALSE;
                p0held := FALSE;
                setup := TRUE;
E4a:            setup := FALSE;
E5:             iflock := FALSE;
                either
                    rsterr := "ok";
                    rst := "done";
                    recent := TRUE;
                    \* some ports report the reset's change only now
                    either late := TRUE; or skip; end either;
                or
                    \* failed, or it came back another device
                    rsterr := "fail";
                    rst := "done";
E6:                 call disconnect();
                end either;
            end if;
        end either;
EX:     exploring := FALSE;
    end while;
end process;

fair process busdetach = "busdetach"
begin
B0: if BusDetach then
        either
            detaching := TRUE;
            \* the pass under way is waited for
B1:         if Gate then
                await ~exploring;
            end if;
B2:         call disconnect();
        or
            skip;
        end either;
    end if;
end process;
end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES freed, rst, rsterr, going, setup, late, recent, spurious, p0susp, 
          p0flight, p0held, iflock, dpipes, upipes, indrv, drvstop, inuser, 
          userstop, res, exploring, detaching, bad, pc, stack

(* define statement *)
Safe == ~bad
Kept == ~spurious
Returns == (rst = "req") ~> (rst = "idle")
Ends == going ~> freed


vars == << freed, rst, rsterr, going, setup, late, recent, spurious, p0susp, 
           p0flight, p0held, iflock, dpipes, upipes, indrv, drvstop, inuser, 
           userstop, res, exploring, detaching, bad, pc, stack >>

ProcSet == {"driver"} \cup {"user"} \cup {"explore"} \cup {"busdetach"}

Init == (* Global variables *)
        /\ freed = FALSE
        /\ rst = "idle"
        /\ rsterr = "ok"
        /\ going = FALSE
        /\ setup = FALSE
        /\ late = FALSE
        /\ recent = FALSE
        /\ spurious = FALSE
        /\ p0susp = FALSE
        /\ p0flight = FALSE
        /\ p0held = FALSE
        /\ iflock = FALSE
        /\ dpipes = FALSE
        /\ upipes = FALSE
        /\ indrv = FALSE
        /\ drvstop = FALSE
        /\ inuser = FALSE
        /\ userstop = FALSE
        /\ res = "ok"
        /\ exploring = FALSE
        /\ detaching = FALSE
        /\ bad = FALSE
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self = "driver" -> "D0"
                                        [] self = "user" -> "U0"
                                        [] self = "explore" -> "E0"
                                        [] self = "busdetach" -> "B0"]

X0(self) == /\ pc[self] = "X0"
            /\ IF going
                  THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                       /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                       /\ UNCHANGED << rst, rsterr, going >>
                  ELSE /\ going' = TRUE
                       /\ IF Cancel /\ rst = "req"
                             THEN /\ rsterr' = "cancel"
                                  /\ rst' = "done"
                             ELSE /\ TRUE
                                  /\ UNCHANGED << rst, rsterr >>
                       /\ pc' = [pc EXCEPT ![self] = "X0w"]
                       /\ stack' = stack
            /\ UNCHANGED << freed, setup, late, recent, spurious, p0susp, 
                            p0flight, p0held, iflock, dpipes, upipes, indrv, 
                            drvstop, inuser, userstop, res, exploring, 
                            detaching, bad >>

X0w(self) == /\ pc[self] = "X0w"
             /\ IF WaitRunning
                   THEN /\ rst # "run"
                   ELSE /\ TRUE
             /\ pc' = [pc EXCEPT ![self] = "X1"]
             /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, 
                             spurious, p0susp, p0flight, p0held, iflock, 
                             dpipes, upipes, indrv, drvstop, inuser, userstop, 
                             res, exploring, detaching, bad, stack >>

X1(self) == /\ pc[self] = "X1"
            /\ IF p0held
                  THEN /\ bad' = TRUE
                  ELSE /\ TRUE
                       /\ bad' = bad
            /\ p0susp' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "X1w"]
            /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, 
                            spurious, p0flight, p0held, iflock, dpipes, upipes, 
                            indrv, drvstop, inuser, userstop, res, exploring, 
                            detaching, stack >>

X1w(self) == /\ pc[self] = "X1w"
             /\ ~p0flight
             /\ pc' = [pc EXCEPT ![self] = "X2"]
             /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, 
                             spurious, p0susp, p0flight, p0held, iflock, 
                             dpipes, upipes, indrv, drvstop, inuser, userstop, 
                             res, exploring, detaching, bad, stack >>

X2(self) == /\ pc[self] = "X2"
            /\ drvstop' = TRUE
            /\ userstop' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "X2w"]
            /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, 
                            spurious, p0susp, p0flight, p0held, iflock, dpipes, 
                            upipes, indrv, inuser, res, exploring, detaching, 
                            bad, stack >>

X2w(self) == /\ pc[self] = "X2w"
             /\ ~indrv /\ ~inuser
             /\ pc' = [pc EXCEPT ![self] = "X3"]
             /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, 
                             spurious, p0susp, p0flight, p0held, iflock, 
                             dpipes, upipes, indrv, drvstop, inuser, userstop, 
                             res, exploring, detaching, bad, stack >>

X3(self) == /\ pc[self] = "X3"
            /\ freed' = TRUE
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << rst, rsterr, going, setup, late, recent, spurious, 
                            p0susp, p0flight, p0held, iflock, dpipes, upipes, 
                            indrv, drvstop, inuser, userstop, res, exploring, 
                            detaching, bad >>

disconnect(self) == X0(self) \/ X0w(self) \/ X1(self) \/ X1w(self)
                       \/ X2(self) \/ X2w(self) \/ X3(self)

D0 == /\ pc["driver"] = "D0"
      /\ ~drvstop
      /\ indrv' = TRUE
      /\ pc' = [pc EXCEPT !["driver"] = "D1"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, 
                      drvstop, inuser, userstop, res, exploring, detaching, 
                      bad, stack >>

D1 == /\ pc["driver"] = "D1"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ UNCHANGED dpipes
            ELSE /\ dpipes' = FALSE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["driver"] = "D2"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, upipes, indrv, drvstop, 
                      inuser, userstop, res, exploring, detaching, stack >>

D2 == /\ pc["driver"] = "D2"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ pc' = [pc EXCEPT !["driver"] = "D3"]
                 /\ UNCHANGED << rst, res >>
            ELSE /\ IF going \/ rst # "idle"
                       THEN /\ res' = "cancel"
                            /\ pc' = [pc EXCEPT !["driver"] = "D5"]
                            /\ rst' = rst
                       ELSE /\ rst' = "req"
                            /\ pc' = [pc EXCEPT !["driver"] = "D3"]
                            /\ res' = res
                 /\ bad' = bad
      /\ UNCHANGED << freed, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, exploring, detaching, stack >>

D3 == /\ pc["driver"] = "D3"
      /\ rst = "done"
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ res' = rsterr
      /\ rst' = "idle"
      /\ pc' = [pc EXCEPT !["driver"] = "D4"]
      /\ UNCHANGED << freed, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, exploring, detaching, stack >>

D4 == /\ pc["driver"] = "D4"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ UNCHANGED dpipes
            ELSE /\ IF res = "ok" /\ ~iflock
                       THEN /\ dpipes' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED dpipes
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["driver"] = "D5"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, upipes, indrv, drvstop, 
                      inuser, userstop, res, exploring, detaching, stack >>

D5 == /\ pc["driver"] = "D5"
      /\ indrv' = FALSE
      /\ pc' = [pc EXCEPT !["driver"] = "D0"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, 
                      drvstop, inuser, userstop, res, exploring, detaching, 
                      bad, stack >>

driver == D0 \/ D1 \/ D2 \/ D3 \/ D4 \/ D5

U0 == /\ pc["user"] = "U0"
      /\ ~userstop
      /\ inuser' = TRUE
      /\ pc' = [pc EXCEPT !["user"] = "U1"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, userstop, res, exploring, detaching, bad, stack >>

U1 == /\ pc["user"] = "U1"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ pc' = [pc EXCEPT !["user"] = "U3"]
                 /\ UNCHANGED << p0flight, upipes >>
            ELSE /\ \/ /\ IF ~p0susp
                             THEN /\ p0flight' = TRUE
                                  /\ IF setup /\ Other
                                        THEN /\ bad' = TRUE
                                        ELSE /\ TRUE
                                             /\ bad' = bad
                                  /\ pc' = [pc EXCEPT !["user"] = "U2"]
                             ELSE /\ pc' = [pc EXCEPT !["user"] = "U3"]
                                  /\ UNCHANGED << p0flight, bad >>
                       /\ UNCHANGED upipes
                    \/ /\ IF ~iflock
                             THEN /\ upipes' = TRUE
                                  /\ pc' = [pc EXCEPT !["user"] = "U2"]
                             ELSE /\ pc' = [pc EXCEPT !["user"] = "U3"]
                                  /\ UNCHANGED upipes
                       /\ UNCHANGED <<p0flight, bad>>
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0held, iflock, dpipes, indrv, drvstop, inuser, 
                      userstop, res, exploring, detaching, stack >>

U2 == /\ pc["user"] = "U2"
      /\ p0flight' = FALSE
      /\ upipes' = FALSE
      /\ pc' = [pc EXCEPT !["user"] = "U3"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0held, iflock, dpipes, indrv, drvstop, inuser, 
                      userstop, res, exploring, detaching, bad, stack >>

U3 == /\ pc["user"] = "U3"
      /\ inuser' = FALSE
      /\ pc' = [pc EXCEPT !["user"] = "U0"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, userstop, res, exploring, detaching, bad, stack >>

user == U0 \/ U1 \/ U2 \/ U3

E0 == /\ pc["explore"] = "E0"
      /\ IF ~freed /\ ~going
            THEN /\ ~(Gate /\ detaching)
                 /\ \/ /\ pc' = [pc EXCEPT !["explore"] = "E0"]
                       /\ UNCHANGED <<rst, late, spurious, exploring, stack>>
                    \/ /\ late
                       /\ exploring' = TRUE
                       /\ late' = FALSE
                       /\ IF ~(LateOk /\ recent) /\ ~BusDetach
                             THEN /\ spurious' = TRUE
                                  /\ stack' = [stack EXCEPT !["explore"] = << [ procedure |->  "disconnect",
                                                                                pc        |->  "EX" ] >>
                                                                            \o stack["explore"]]
                                  /\ pc' = [pc EXCEPT !["explore"] = "X0"]
                             ELSE /\ pc' = [pc EXCEPT !["explore"] = "EX"]
                                  /\ UNCHANGED << spurious, stack >>
                       /\ rst' = rst
                    \/ /\ IF ~BusDetach
                             THEN /\ exploring' = TRUE
                                  /\ stack' = [stack EXCEPT !["explore"] = << [ procedure |->  "disconnect",
                                                                                pc        |->  "EX" ] >>
                                                                            \o stack["explore"]]
                                  /\ pc' = [pc EXCEPT !["explore"] = "X0"]
                             ELSE /\ pc' = [pc EXCEPT !["explore"] = "E0"]
                                  /\ UNCHANGED << exploring, stack >>
                       /\ UNCHANGED <<rst, late, spurious>>
                    \/ /\ rst = "req"
                       /\ exploring' = TRUE
                       /\ rst' = "run"
                       /\ pc' = [pc EXCEPT !["explore"] = "E1"]
                       /\ UNCHANGED <<late, spurious, stack>>
            ELSE /\ pc' = [pc EXCEPT !["explore"] = "Done"]
                 /\ UNCHANGED << rst, late, spurious, exploring, stack >>
      /\ UNCHANGED << freed, rsterr, going, setup, recent, p0susp, p0flight, 
                      p0held, iflock, dpipes, upipes, indrv, drvstop, inuser, 
                      userstop, res, detaching, bad >>

EX == /\ pc["explore"] = "EX"
      /\ exploring' = FALSE
      /\ pc' = [pc EXCEPT !["explore"] = "E0"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, res, detaching, bad, stack >>

E1 == /\ pc["explore"] = "E1"
      /\ IF dpipes \/ upipes \/ (Other /\ Refuse)
            THEN /\ rsterr' = "inuse"
                 /\ rst' = "done"
                 /\ pc' = [pc EXCEPT !["explore"] = "EX"]
                 /\ UNCHANGED iflock
            ELSE /\ IF IfaceLock
                       THEN /\ iflock' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED iflock
                 /\ pc' = [pc EXCEPT !["explore"] = "E2"]
                 /\ UNCHANGED << rst, rsterr >>
      /\ UNCHANGED << freed, going, setup, late, recent, spurious, p0susp, 
                      p0flight, p0held, dpipes, upipes, indrv, drvstop, inuser, 
                      userstop, res, exploring, detaching, bad, stack >>

E2 == /\ pc["explore"] = "E2"
      /\ IF Suspend
            THEN /\ p0susp' = TRUE
                 /\ p0held' = TRUE
                 /\ pc' = [pc EXCEPT !["explore"] = "E2w"]
            ELSE /\ pc' = [pc EXCEPT !["explore"] = "E3"]
                 /\ UNCHANGED << p0susp, p0held >>
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0flight, iflock, dpipes, upipes, indrv, drvstop, inuser, 
                      userstop, res, exploring, detaching, bad, stack >>

E2w == /\ pc["explore"] = "E2w"
       /\ ~p0flight
       /\ pc' = [pc EXCEPT !["explore"] = "E3"]
       /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, 
                       spurious, p0susp, p0flight, p0held, iflock, dpipes, 
                       upipes, indrv, drvstop, inuser, userstop, res, 
                       exploring, detaching, bad, stack >>

E3 == /\ pc["explore"] = "E3"
      /\ IF freed \/ p0flight \/ dpipes \/ upipes
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pc' = [pc EXCEPT !["explore"] = "E4"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, res, exploring, detaching, 
                      stack >>

E4 == /\ pc["explore"] = "E4"
      /\ IF freed
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ p0susp' = FALSE
      /\ p0held' = FALSE
      /\ setup' = TRUE
      /\ pc' = [pc EXCEPT !["explore"] = "E4a"]
      /\ UNCHANGED << freed, rst, rsterr, going, late, recent, spurious, 
                      p0flight, iflock, dpipes, upipes, indrv, drvstop, inuser, 
                      userstop, res, exploring, detaching, stack >>

E4a == /\ pc["explore"] = "E4a"
       /\ setup' = FALSE
       /\ pc' = [pc EXCEPT !["explore"] = "E5"]
       /\ UNCHANGED << freed, rst, rsterr, going, late, recent, spurious, 
                       p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                       drvstop, inuser, userstop, res, exploring, detaching, 
                       bad, stack >>

E5 == /\ pc["explore"] = "E5"
      /\ iflock' = FALSE
      /\ \/ /\ rsterr' = "ok"
            /\ rst' = "done"
            /\ recent' = TRUE
            /\ \/ /\ late' = TRUE
               \/ /\ TRUE
                  /\ late' = late
            /\ pc' = [pc EXCEPT !["explore"] = "EX"]
         \/ /\ rsterr' = "fail"
            /\ rst' = "done"
            /\ pc' = [pc EXCEPT !["explore"] = "E6"]
            /\ UNCHANGED <<late, recent>>
      /\ UNCHANGED << freed, going, setup, spurious, p0susp, p0flight, p0held, 
                      dpipes, upipes, indrv, drvstop, inuser, userstop, res, 
                      exploring, detaching, bad, stack >>

E6 == /\ pc["explore"] = "E6"
      /\ stack' = [stack EXCEPT !["explore"] = << [ procedure |->  "disconnect",
                                                    pc        |->  "EX" ] >>
                                                \o stack["explore"]]
      /\ pc' = [pc EXCEPT !["explore"] = "X0"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, res, exploring, detaching, 
                      bad >>

explore == E0 \/ EX \/ E1 \/ E2 \/ E2w \/ E3 \/ E4 \/ E4a \/ E5 \/ E6

B0 == /\ pc["busdetach"] = "B0"
      /\ IF BusDetach
            THEN /\ \/ /\ detaching' = TRUE
                       /\ pc' = [pc EXCEPT !["busdetach"] = "B1"]
                    \/ /\ TRUE
                       /\ pc' = [pc EXCEPT !["busdetach"] = "Done"]
                       /\ UNCHANGED detaching
            ELSE /\ pc' = [pc EXCEPT !["busdetach"] = "Done"]
                 /\ UNCHANGED detaching
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, res, exploring, bad, stack >>

B1 == /\ pc["busdetach"] = "B1"
      /\ IF Gate
            THEN /\ ~exploring
            ELSE /\ TRUE
      /\ pc' = [pc EXCEPT !["busdetach"] = "B2"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, res, exploring, detaching, 
                      bad, stack >>

B2 == /\ pc["busdetach"] = "B2"
      /\ stack' = [stack EXCEPT !["busdetach"] = << [ procedure |->  "disconnect",
                                                      pc        |->  "Done" ] >>
                                                  \o stack["busdetach"]]
      /\ pc' = [pc EXCEPT !["busdetach"] = "X0"]
      /\ UNCHANGED << freed, rst, rsterr, going, setup, late, recent, spurious, 
                      p0susp, p0flight, p0held, iflock, dpipes, upipes, indrv, 
                      drvstop, inuser, userstop, res, exploring, detaching, 
                      bad >>

busdetach == B0 \/ B1 \/ B2

Next == driver \/ user \/ explore \/ busdetach
           \/ (\E self \in ProcSet: disconnect(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(driver)
        /\ WF_vars(user)
        /\ WF_vars(explore) /\ WF_vars(disconnect("explore"))
        /\ WF_vars(busdetach) /\ WF_vars(disconnect("busdetach"))

\* END TRANSLATION
====
