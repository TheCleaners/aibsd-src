----------------------------- MODULE UsbnetRxPipe -----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The receive pipe of a USB network interface (sys/dev/usb/usbnet.c)
 * and those that act on it: the completion of its transfers
 * (usbnet_rxeof), the tick task -- which starts the pipe anew for the
 * stall watchdog (usbnet_stall_check) and, for a pipe known to be
 * dead, on a timer of its own (usbnet_rx_dead_check), both through
 * usbnet_restart_rx --, the interface stopped and started again
 * (ifconfig down and up, the device's reset: usbnet_stop,
 * usbnet_if_init), and the detach.
 *
 * The rules:
 * - a transfer that completes is handed back to the pipe unless the
 *   receive side is stopped (unp_rxstopped, under unp_rxlock); a host
 *   controller that has given the endpoint up takes none, and
 *   usbnet_rxeof notes that (unp_rx_refused) -- or the transfer was
 *   handed back before the controller gave up, and then waits on the
 *   pipe without ever completing (stuck): the controller tells the
 *   pipe's owner (usbd_pipe_set_state_callback; usbnet_rx_pipe_state
 *   notes it, the tick reads the note).  It calls with its lock held,
 *   the lock under which usbd_close_pipe takes the callback away: no
 *   call comes or is under way once the pipe is closed;
 * - usbnet_restart_rx runs in the tick task only: it stops the receive
 *   side, takes the transfers back, closes the pipe, opens it again
 *   -- a fresh endpoint --, and starts the receive side unless the
 *   interface is being stopped (unp_stopped).  Where the opening or
 *   what follows it fails, it leaves one state: no pipe, no
 *   transfers, unp_rx_lost; called in that state it begins at the
 *   opening;
 * - the dead pipe's check restarts a pipe that has refused a transfer,
 *   whose endpoint is given up, or that is lost, every so often
 *   (here: whenever the tick runs);
 * - usbnet_stop marks the interface stopped and the receive side
 *   stopped, forgets what was known of a dead pipe, halts the tick
 *   and waits for its task, and only then aborts and closes the
 *   pipes; it runs under IFNET_LOCK, as does the start;
 * - the detach stops the interface and frees the softc.
 *
 * Checked, for an endpoint given up or a transfer not taken MaxDead
 * times in all, MaxFail failed
 * openings, MaxCycle times down and up and a detach at any moment:
 * - nothing is done to a pipe that is not there, no pipe is opened
 *   over one that is, no transfer is handed to a pipe without its
 *   transfers, the lost state is what usbnet_restart_rx expects, and
 *   nothing runs on the freed softc (Safe);
 * - a stopped interface has no pipe (Closed);
 * - an interface that runs with nothing on its receive pipe gets
 *   transfers on it again, or is stopped (Heals) -- with the stall
 *   watchdog switched off (StallOn = FALSE) too.
 *
 * usbnet_rxeof's check of unp_rxstopped and its handing the transfer
 * back are one step here; in the code the lock is dropped between
 * them, and what makes that safe is usbd_abort_pipe waiting for the
 * callback: not this model's subject.
 *
 * The labels: C0 a transfer completes and is handed back.  G0 the
 * host controller gives the endpoint up.  T0 the tick: T1 the dead
 * pipe's check, T2 the stall watchdog; usbnet_restart_rx: R0 under
 * the lock, R1 abort and close, R2 open, R3 the halt cleared and the
 * transfers made, R4 started, RF failed.  The thread at the
 * interface: S0 IFNET_LOCK, S1 usbnet_stop marks (S1w: the tick
 * waited for), S2 the pipes aborted and closed, U1, U2 usbnet_if_init,
 * S9 unlock.  D0 the detach.
 *
 * UsbnetRxPipe.cfg is the code, with the stall watchdog off.  Kept
 * outside the tree, to fail: the return value of usbd_transfer not
 * looked at (CountRefused = FALSE): a transfer the controller did not
 * take, for want of memory say, is off the pipe for ever (Heals); no
 * callback registered (Registers = FALSE): a transfer waiting on an
 * endpoint given up waits for ever (Heals -- the first version of
 * this code, found out by a test run, and what a controller that
 * gave up without telling would do); the controller calling after it
 * has dropped its lock (CbLocked = FALSE): the call arrives on a
 * softc freed meanwhile (Safe); usbnet_stop not waiting for the
 * tick (HaltTick = FALSE): the restart closes or opens a pipe under
 * the stop (Safe, Closed); usbnet_restart_rx starting the receive
 * side on an interface being stopped (ChecksStopped = FALSE): the
 * stop closes the pipe with the receive side marked running, which
 * the next start asserts against (Safe); a failure leaving the
 * pipe open (OneState = FALSE): the next try opens a second one
 * (Safe).
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS CountRefused,   \* usbnet_rxeof: usbd_transfer's result noted
          Registers,      \* usbd_pipe_set_state_callback after each open
          CbLocked,       \* the controller calls with the bus lock held
          HaltTick,       \* usbnet_stop: waits for the tick task
          ChecksStopped,  \* usbnet_restart_rx: unp_stopped before the start
          OneState,       \* usbnet_restart_rx: a failure closes the pipe
          StallOn,        \* hw.usbnet.stall_reset
          MaxDead, MaxFail, MaxCycle

(* --algorithm UsbnetRxPipe
variables
    pipe = TRUE,        \* unp_ep[USBNET_ENDPT_RX] is open
    list = TRUE,        \* the receive transfers exist
    onpipe = 1,         \* transfers with the host controller (0 or 1)
    epdead = FALSE,     \* the host controller has given the endpoint up
    stuck = FALSE,      \* ... with a transfer waiting on it
    givenup = FALSE,    \* unp_rx_givenup
    cbreg = Registers,  \* the pipe has our callback
    ev = FALSE,         \* unp_rx_givenup_ev: told
    late = FALSE,       \* a call the controller still owes
    rxstopped = FALSE,  \* unp_rxstopped
    stopped = FALSE,    \* unp_stopped
    refused = FALSE,    \* unp_rx_refused > 0
    lost = FALSE,       \* unp_rx_lost
    tickon = TRUE,      \* the tick may run
    intick = FALSE,
    iflock = FALSE,
    down = FALSE,       \* usbnet_stop has finished
    dying = FALSE,
    freed = FALSE,
    deads = 0, fails = 0, cycles = 0,
    had = FALSE,        \* usbnet_restart_rx: there was a pipe
    bad = FALSE;

define
    Safe == ~bad
    Closed == down => ~pipe
    Deaf == tickon /\ ~stopped /\ ~dying /\ ~rxstopped /\ (onpipe = 0 \/ stuck)
    Heals == Deaf ~> ~Deaf
end define;

macro rx_start() begin
    rxstopped := FALSE;
    refused := FALSE;
    givenup := FALSE;
    lost := FALSE;
    if ~pipe \/ ~list then
        bad := TRUE;
    else
        onpipe := 1;
    end if;
end macro;

macro stop_mark() begin
    stopped := TRUE;
    rxstopped := TRUE;
    refused := FALSE;
    givenup := FALSE;
    lost := FALSE;
    tickon := FALSE;
end macro;

macro stop_pipes() begin
    onpipe := 0;
    stuck := FALSE;
    list := FALSE;
    pipe := FALSE;
    cbreg := FALSE;
    down := TRUE;
end macro;

\* usbnet_restart_rx
procedure restart()
begin
R0: if lost then
        if ~rxstopped \/ pipe then
            bad := TRUE;
        end if;
        lost := FALSE;
        had := FALSE;
    elsif rxstopped \/ ~pipe then
        return;
    else
        had := TRUE;
    end if;
R0a: rxstopped := TRUE;
R1: if had then
        if ~pipe then
            bad := TRUE;    \* aborted and closed under us
        end if;
        onpipe := 0;
        stuck := FALSE;
        list := FALSE;
        pipe := FALSE;
        cbreg := FALSE;
    end if;
R2: either
        await fails < MaxFail;
        fails := fails + 1;
        goto RF;
    or
        if pipe then
            bad := TRUE;    \* a second pipe on the endpoint
        end if;
        pipe := TRUE;
        epdead := FALSE;
        cbreg := Registers;
        ev := FALSE;
    end either;
R3: either
        await fails < MaxFail;
        fails := fails + 1;
        goto RF;
    or
        list := TRUE;
    end either;
R4: if ~ChecksStopped \/ (~stopped /\ ~dying) then
        rx_start();
    end if;
    return;
RF: list := FALSE;
    if OneState then
        pipe := FALSE;
        cbreg := FALSE;
    end if;
    lost := TRUE;
    return;
end procedure;

\* usbnet_rxeof
fair process done = "done"
begin
C0: while TRUE do
        await onpipe = 1 /\ ~stuck /\ ~freed;
        if rxstopped \/ dying then
            onpipe := 0;
        elsif ~pipe \/ ~list then
            bad := TRUE;
        elsif epdead then
            \* not taken: off the pipe
            onpipe := 0;
            if CountRefused then
                refused := TRUE;
            end if;
        else
            either
                skip;       \* taken
            or
                \* not taken for another reason (no memory)
                await deads < MaxDead;
                deads := deads + 1;
                onpipe := 0;
                if CountRefused then
                    refused := TRUE;
                end if;
            end either;
        end if;
    end while;
end process;

\* the host controller gives the endpoint up
fair process hc = "hc"
begin
G0:- while deads < MaxDead do
        await pipe /\ ~epdead;
        epdead := TRUE;
        deads := deads + 1;
        if onpipe = 1 then
            either stuck := TRUE; or skip; end either;
        end if;
        if CbLocked then
            if cbreg then
                if freed then
                    bad := TRUE;
                end if;
                ev := TRUE;
            end if;
        else
            late := cbreg;
        end if;
G1:     if late then
            \* the call, after the lock was dropped
            if freed then
                bad := TRUE;
            end if;
            ev := TRUE;
            late := FALSE;
        end if;
    end while;
end process;

fair process tick = "tick"
begin
T0: while TRUE do
        await tickon /\ ~freed;
        intick := TRUE;
T1:     if freed then
            bad := TRUE;
        else
            if ev /\ ~rxstopped then
                givenup := TRUE;
            end if;
T1a:        if ~stopped /\ (lost \/ ((refused \/ givenup) /\ ~rxstopped)) then
                call restart();
            end if;
        end if;
T2:     if StallOn /\ ~freed /\ ~stopped /\ ~rxstopped then
            either
                call restart();
            or
                skip;
            end either;
        end if;
T3:     intick := FALSE;
    end while;
end process;

\* ifconfig down and up; the device's reset is the two in one hold
fair process ctl = "ctl"
begin
S0:- while cycles < MaxCycle do
        await ~iflock /\ ~dying;
        iflock := TRUE;
        cycles := cycles + 1;
S1:     if ~stopped /\ ~dying then
            stop_mark();
            if HaltTick then
S1w:            await ~intick;
            end if;
S2:         stop_pipes();
        end if;
U0:     either
            skip;
        or
            if stopped /\ ~dying then
U1:             if pipe \/ ~rxstopped then
                    \* KASSERT(unp_rxstopped) in the start
                    bad := TRUE;
                end if;
                pipe := TRUE;
                epdead := FALSE;
                cbreg := Registers;
                ev := FALSE;
                list := TRUE;
                stopped := FALSE;
                down := FALSE;
U2:             rx_start();
                tickon := TRUE;
            end if;
        end either;
S9:     iflock := FALSE;
    end while;
end process;

fair process detach = "detach"
begin
D0:- dying := TRUE;
D1: await ~iflock;
    iflock := TRUE;
    if ~stopped then
        stop_mark();
        if HaltTick then
D1w:        await ~intick;
        end if;
D2:     stop_pipes();
    end if;
D3: iflock := FALSE;
    tickon := FALSE;
D4: await HaltTick => ~intick;
    freed := TRUE;
end process;
end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "83c54b12" /\ chksum(tla) = "7385cd57")
VARIABLES pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, late, 
          rxstopped, stopped, refused, lost, tickon, intick, iflock, down, 
          dying, freed, deads, fails, cycles, had, bad, pc, stack

(* define statement *)
Safe == ~bad
Closed == down => ~pipe
Deaf == tickon /\ ~stopped /\ ~dying /\ ~rxstopped /\ (onpipe = 0 \/ stuck)
Heals == Deaf ~> ~Deaf


vars == << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, late, 
           rxstopped, stopped, refused, lost, tickon, intick, iflock, down, 
           dying, freed, deads, fails, cycles, had, bad, pc, stack >>

ProcSet == {"done"} \cup {"hc"} \cup {"tick"} \cup {"ctl"} \cup {"detach"}

Init == (* Global variables *)
        /\ pipe = TRUE
        /\ list = TRUE
        /\ onpipe = 1
        /\ epdead = FALSE
        /\ stuck = FALSE
        /\ givenup = FALSE
        /\ cbreg = Registers
        /\ ev = FALSE
        /\ late = FALSE
        /\ rxstopped = FALSE
        /\ stopped = FALSE
        /\ refused = FALSE
        /\ lost = FALSE
        /\ tickon = TRUE
        /\ intick = FALSE
        /\ iflock = FALSE
        /\ down = FALSE
        /\ dying = FALSE
        /\ freed = FALSE
        /\ deads = 0
        /\ fails = 0
        /\ cycles = 0
        /\ had = FALSE
        /\ bad = FALSE
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self = "done" -> "C0"
                                        [] self = "hc" -> "G0"
                                        [] self = "tick" -> "T0"
                                        [] self = "ctl" -> "S0"
                                        [] self = "detach" -> "D0"]

R0(self) == /\ pc[self] = "R0"
            /\ IF lost
                  THEN /\ IF ~rxstopped \/ pipe
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ lost' = FALSE
                       /\ had' = FALSE
                       /\ pc' = [pc EXCEPT ![self] = "R0a"]
                       /\ stack' = stack
                  ELSE /\ IF rxstopped \/ ~pipe
                             THEN /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
                                  /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
                                  /\ had' = had
                             ELSE /\ had' = TRUE
                                  /\ pc' = [pc EXCEPT ![self] = "R0a"]
                                  /\ stack' = stack
                       /\ UNCHANGED << lost, bad >>
            /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, 
                            ev, late, rxstopped, stopped, refused, tickon, 
                            intick, iflock, down, dying, freed, deads, fails, 
                            cycles >>

R0a(self) == /\ pc[self] = "R0a"
             /\ rxstopped' = TRUE
             /\ pc' = [pc EXCEPT ![self] = "R1"]
             /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, 
                             ev, late, stopped, refused, lost, tickon, intick, 
                             iflock, down, dying, freed, deads, fails, cycles, 
                             had, bad, stack >>

R1(self) == /\ pc[self] = "R1"
            /\ IF had
                  THEN /\ IF ~pipe
                             THEN /\ bad' = TRUE
                             ELSE /\ TRUE
                                  /\ bad' = bad
                       /\ onpipe' = 0
                       /\ stuck' = FALSE
                       /\ list' = FALSE
                       /\ pipe' = FALSE
                       /\ cbreg' = FALSE
                  ELSE /\ TRUE
                       /\ UNCHANGED << pipe, list, onpipe, stuck, cbreg, bad >>
            /\ pc' = [pc EXCEPT ![self] = "R2"]
            /\ UNCHANGED << epdead, givenup, ev, late, rxstopped, stopped, 
                            refused, lost, tickon, intick, iflock, down, dying, 
                            freed, deads, fails, cycles, had, stack >>

R2(self) == /\ pc[self] = "R2"
            /\ \/ /\ fails < MaxFail
                  /\ fails' = fails + 1
                  /\ pc' = [pc EXCEPT ![self] = "RF"]
                  /\ UNCHANGED <<pipe, epdead, cbreg, ev, bad>>
               \/ /\ IF pipe
                        THEN /\ bad' = TRUE
                        ELSE /\ TRUE
                             /\ bad' = bad
                  /\ pipe' = TRUE
                  /\ epdead' = FALSE
                  /\ cbreg' = Registers
                  /\ ev' = FALSE
                  /\ pc' = [pc EXCEPT ![self] = "R3"]
                  /\ fails' = fails
            /\ UNCHANGED << list, onpipe, stuck, givenup, late, rxstopped, 
                            stopped, refused, lost, tickon, intick, iflock, 
                            down, dying, freed, deads, cycles, had, stack >>

R3(self) == /\ pc[self] = "R3"
            /\ \/ /\ fails < MaxFail
                  /\ fails' = fails + 1
                  /\ pc' = [pc EXCEPT ![self] = "RF"]
                  /\ list' = list
               \/ /\ list' = TRUE
                  /\ pc' = [pc EXCEPT ![self] = "R4"]
                  /\ fails' = fails
            /\ UNCHANGED << pipe, onpipe, epdead, stuck, givenup, cbreg, ev, 
                            late, rxstopped, stopped, refused, lost, tickon, 
                            intick, iflock, down, dying, freed, deads, cycles, 
                            had, bad, stack >>

R4(self) == /\ pc[self] = "R4"
            /\ IF ~ChecksStopped \/ (~stopped /\ ~dying)
                  THEN /\ rxstopped' = FALSE
                       /\ refused' = FALSE
                       /\ givenup' = FALSE
                       /\ lost' = FALSE
                       /\ IF ~pipe \/ ~list
                             THEN /\ bad' = TRUE
                                  /\ UNCHANGED onpipe
                             ELSE /\ onpipe' = 1
                                  /\ bad' = bad
                  ELSE /\ TRUE
                       /\ UNCHANGED << onpipe, givenup, rxstopped, refused, 
                                       lost, bad >>
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << pipe, list, epdead, stuck, cbreg, ev, late, 
                            stopped, tickon, intick, iflock, down, dying, 
                            freed, deads, fails, cycles, had >>

RF(self) == /\ pc[self] = "RF"
            /\ list' = FALSE
            /\ IF OneState
                  THEN /\ pipe' = FALSE
                       /\ cbreg' = FALSE
                  ELSE /\ TRUE
                       /\ UNCHANGED << pipe, cbreg >>
            /\ lost' = TRUE
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << onpipe, epdead, stuck, givenup, ev, late, 
                            rxstopped, stopped, refused, tickon, intick, 
                            iflock, down, dying, freed, deads, fails, cycles, 
                            had, bad >>

restart(self) == R0(self) \/ R0a(self) \/ R1(self) \/ R2(self) \/ R3(self)
                    \/ R4(self) \/ RF(self)

C0 == /\ pc["done"] = "C0"
      /\ onpipe = 1 /\ ~stuck /\ ~freed
      /\ IF rxstopped \/ dying
            THEN /\ onpipe' = 0
                 /\ UNCHANGED << refused, deads, bad >>
            ELSE /\ IF ~pipe \/ ~list
                       THEN /\ bad' = TRUE
                            /\ UNCHANGED << onpipe, refused, deads >>
                       ELSE /\ IF epdead
                                  THEN /\ onpipe' = 0
                                       /\ IF CountRefused
                                             THEN /\ refused' = TRUE
                                             ELSE /\ TRUE
                                                  /\ UNCHANGED refused
                                       /\ deads' = deads
                                  ELSE /\ \/ /\ TRUE
                                             /\ UNCHANGED <<onpipe, refused, deads>>
                                          \/ /\ deads < MaxDead
                                             /\ deads' = deads + 1
                                             /\ onpipe' = 0
                                             /\ IF CountRefused
                                                   THEN /\ refused' = TRUE
                                                   ELSE /\ TRUE
                                                        /\ UNCHANGED refused
                            /\ bad' = bad
      /\ pc' = [pc EXCEPT !["done"] = "C0"]
      /\ UNCHANGED << pipe, list, epdead, stuck, givenup, cbreg, ev, late, 
                      rxstopped, stopped, lost, tickon, intick, iflock, down, 
                      dying, freed, fails, cycles, had, stack >>

done == C0

G0 == /\ pc["hc"] = "G0"
      /\ IF deads < MaxDead
            THEN /\ pipe /\ ~epdead
                 /\ epdead' = TRUE
                 /\ deads' = deads + 1
                 /\ IF onpipe = 1
                       THEN /\ \/ /\ stuck' = TRUE
                               \/ /\ TRUE
                                  /\ stuck' = stuck
                       ELSE /\ TRUE
                            /\ stuck' = stuck
                 /\ IF CbLocked
                       THEN /\ IF cbreg
                                  THEN /\ IF freed
                                             THEN /\ bad' = TRUE
                                             ELSE /\ TRUE
                                                  /\ bad' = bad
                                       /\ ev' = TRUE
                                  ELSE /\ TRUE
                                       /\ UNCHANGED << ev, bad >>
                            /\ late' = late
                       ELSE /\ late' = cbreg
                            /\ UNCHANGED << ev, bad >>
                 /\ pc' = [pc EXCEPT !["hc"] = "G1"]
            ELSE /\ pc' = [pc EXCEPT !["hc"] = "Done"]
                 /\ UNCHANGED << epdead, stuck, ev, late, deads, bad >>
      /\ UNCHANGED << pipe, list, onpipe, givenup, cbreg, rxstopped, stopped, 
                      refused, lost, tickon, intick, iflock, down, dying, 
                      freed, fails, cycles, had, stack >>

G1 == /\ pc["hc"] = "G1"
      /\ IF late
            THEN /\ IF freed
                       THEN /\ bad' = TRUE
                       ELSE /\ TRUE
                            /\ bad' = bad
                 /\ ev' = TRUE
                 /\ late' = FALSE
            ELSE /\ TRUE
                 /\ UNCHANGED << ev, late, bad >>
      /\ pc' = [pc EXCEPT !["hc"] = "G0"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, 
                      rxstopped, stopped, refused, lost, tickon, intick, 
                      iflock, down, dying, freed, deads, fails, cycles, had, 
                      stack >>

hc == G0 \/ G1

T0 == /\ pc["tick"] = "T0"
      /\ tickon /\ ~freed
      /\ intick' = TRUE
      /\ pc' = [pc EXCEPT !["tick"] = "T1"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, iflock, 
                      down, dying, freed, deads, fails, cycles, had, bad, 
                      stack >>

T1 == /\ pc["tick"] = "T1"
      /\ IF freed
            THEN /\ bad' = TRUE
                 /\ pc' = [pc EXCEPT !["tick"] = "T2"]
                 /\ UNCHANGED givenup
            ELSE /\ IF ev /\ ~rxstopped
                       THEN /\ givenup' = TRUE
                       ELSE /\ TRUE
                            /\ UNCHANGED givenup
                 /\ pc' = [pc EXCEPT !["tick"] = "T1a"]
                 /\ bad' = bad
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, cbreg, ev, late, 
                      rxstopped, stopped, refused, lost, tickon, intick, 
                      iflock, down, dying, freed, deads, fails, cycles, had, 
                      stack >>

T1a == /\ pc["tick"] = "T1a"
       /\ IF ~stopped /\ (lost \/ ((refused \/ givenup) /\ ~rxstopped))
             THEN /\ stack' = [stack EXCEPT !["tick"] = << [ procedure |->  "restart",
                                                             pc        |->  "T2" ] >>
                                                         \o stack["tick"]]
                  /\ pc' = [pc EXCEPT !["tick"] = "R0"]
             ELSE /\ pc' = [pc EXCEPT !["tick"] = "T2"]
                  /\ stack' = stack
       /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                       late, rxstopped, stopped, refused, lost, tickon, intick, 
                       iflock, down, dying, freed, deads, fails, cycles, had, 
                       bad >>

T2 == /\ pc["tick"] = "T2"
      /\ IF StallOn /\ ~freed /\ ~stopped /\ ~rxstopped
            THEN /\ \/ /\ stack' = [stack EXCEPT !["tick"] = << [ procedure |->  "restart",
                                                                  pc        |->  "T3" ] >>
                                                              \o stack["tick"]]
                       /\ pc' = [pc EXCEPT !["tick"] = "R0"]
                    \/ /\ TRUE
                       /\ pc' = [pc EXCEPT !["tick"] = "T3"]
                       /\ stack' = stack
            ELSE /\ pc' = [pc EXCEPT !["tick"] = "T3"]
                 /\ stack' = stack
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, intick, 
                      iflock, down, dying, freed, deads, fails, cycles, had, 
                      bad >>

T3 == /\ pc["tick"] = "T3"
      /\ intick' = FALSE
      /\ pc' = [pc EXCEPT !["tick"] = "T0"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, iflock, 
                      down, dying, freed, deads, fails, cycles, had, bad, 
                      stack >>

tick == T0 \/ T1 \/ T1a \/ T2 \/ T3

S0 == /\ pc["ctl"] = "S0"
      /\ IF cycles < MaxCycle
            THEN /\ ~iflock /\ ~dying
                 /\ iflock' = TRUE
                 /\ cycles' = cycles + 1
                 /\ pc' = [pc EXCEPT !["ctl"] = "S1"]
            ELSE /\ pc' = [pc EXCEPT !["ctl"] = "Done"]
                 /\ UNCHANGED << iflock, cycles >>
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, intick, 
                      down, dying, freed, deads, fails, had, bad, stack >>

S1 == /\ pc["ctl"] = "S1"
      /\ IF ~stopped /\ ~dying
            THEN /\ stopped' = TRUE
                 /\ rxstopped' = TRUE
                 /\ refused' = FALSE
                 /\ givenup' = FALSE
                 /\ lost' = FALSE
                 /\ tickon' = FALSE
                 /\ IF HaltTick
                       THEN /\ pc' = [pc EXCEPT !["ctl"] = "S1w"]
                       ELSE /\ pc' = [pc EXCEPT !["ctl"] = "S2"]
            ELSE /\ pc' = [pc EXCEPT !["ctl"] = "U0"]
                 /\ UNCHANGED << givenup, rxstopped, stopped, refused, lost, 
                                 tickon >>
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, cbreg, ev, late, 
                      intick, iflock, down, dying, freed, deads, fails, cycles, 
                      had, bad, stack >>

S2 == /\ pc["ctl"] = "S2"
      /\ onpipe' = 0
      /\ stuck' = FALSE
      /\ list' = FALSE
      /\ pipe' = FALSE
      /\ cbreg' = FALSE
      /\ down' = TRUE
      /\ pc' = [pc EXCEPT !["ctl"] = "U0"]
      /\ UNCHANGED << epdead, givenup, ev, late, rxstopped, stopped, refused, 
                      lost, tickon, intick, iflock, dying, freed, deads, fails, 
                      cycles, had, bad, stack >>

S1w == /\ pc["ctl"] = "S1w"
       /\ ~intick
       /\ pc' = [pc EXCEPT !["ctl"] = "S2"]
       /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                       late, rxstopped, stopped, refused, lost, tickon, intick, 
                       iflock, down, dying, freed, deads, fails, cycles, had, 
                       bad, stack >>

U0 == /\ pc["ctl"] = "U0"
      /\ \/ /\ TRUE
            /\ pc' = [pc EXCEPT !["ctl"] = "S9"]
         \/ /\ IF stopped /\ ~dying
                  THEN /\ pc' = [pc EXCEPT !["ctl"] = "U1"]
                  ELSE /\ pc' = [pc EXCEPT !["ctl"] = "S9"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, intick, 
                      iflock, down, dying, freed, deads, fails, cycles, had, 
                      bad, stack >>

U1 == /\ pc["ctl"] = "U1"
      /\ IF pipe \/ ~rxstopped
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ pipe' = TRUE
      /\ epdead' = FALSE
      /\ cbreg' = Registers
      /\ ev' = FALSE
      /\ list' = TRUE
      /\ stopped' = FALSE
      /\ down' = FALSE
      /\ pc' = [pc EXCEPT !["ctl"] = "U2"]
      /\ UNCHANGED << onpipe, stuck, givenup, late, rxstopped, refused, lost, 
                      tickon, intick, iflock, dying, freed, deads, fails, 
                      cycles, had, stack >>

U2 == /\ pc["ctl"] = "U2"
      /\ rxstopped' = FALSE
      /\ refused' = FALSE
      /\ givenup' = FALSE
      /\ lost' = FALSE
      /\ IF ~pipe \/ ~list
            THEN /\ bad' = TRUE
                 /\ UNCHANGED onpipe
            ELSE /\ onpipe' = 1
                 /\ bad' = bad
      /\ tickon' = TRUE
      /\ pc' = [pc EXCEPT !["ctl"] = "S9"]
      /\ UNCHANGED << pipe, list, epdead, stuck, cbreg, ev, late, stopped, 
                      intick, iflock, down, dying, freed, deads, fails, cycles, 
                      had, stack >>

S9 == /\ pc["ctl"] = "S9"
      /\ iflock' = FALSE
      /\ pc' = [pc EXCEPT !["ctl"] = "S0"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, intick, 
                      down, dying, freed, deads, fails, cycles, had, bad, 
                      stack >>

ctl == S0 \/ S1 \/ S2 \/ S1w \/ U0 \/ U1 \/ U2 \/ S9

D0 == /\ pc["detach"] = "D0"
      /\ dying' = TRUE
      /\ pc' = [pc EXCEPT !["detach"] = "D1"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, intick, 
                      iflock, down, freed, deads, fails, cycles, had, bad, 
                      stack >>

D1 == /\ pc["detach"] = "D1"
      /\ ~iflock
      /\ iflock' = TRUE
      /\ IF ~stopped
            THEN /\ stopped' = TRUE
                 /\ rxstopped' = TRUE
                 /\ refused' = FALSE
                 /\ givenup' = FALSE
                 /\ lost' = FALSE
                 /\ tickon' = FALSE
                 /\ IF HaltTick
                       THEN /\ pc' = [pc EXCEPT !["detach"] = "D1w"]
                       ELSE /\ pc' = [pc EXCEPT !["detach"] = "D2"]
            ELSE /\ pc' = [pc EXCEPT !["detach"] = "D3"]
                 /\ UNCHANGED << givenup, rxstopped, stopped, refused, lost, 
                                 tickon >>
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, cbreg, ev, late, 
                      intick, down, dying, freed, deads, fails, cycles, had, 
                      bad, stack >>

D2 == /\ pc["detach"] = "D2"
      /\ onpipe' = 0
      /\ stuck' = FALSE
      /\ list' = FALSE
      /\ pipe' = FALSE
      /\ cbreg' = FALSE
      /\ down' = TRUE
      /\ pc' = [pc EXCEPT !["detach"] = "D3"]
      /\ UNCHANGED << epdead, givenup, ev, late, rxstopped, stopped, refused, 
                      lost, tickon, intick, iflock, dying, freed, deads, fails, 
                      cycles, had, bad, stack >>

D1w == /\ pc["detach"] = "D1w"
       /\ ~intick
       /\ pc' = [pc EXCEPT !["detach"] = "D2"]
       /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                       late, rxstopped, stopped, refused, lost, tickon, intick, 
                       iflock, down, dying, freed, deads, fails, cycles, had, 
                       bad, stack >>

D3 == /\ pc["detach"] = "D3"
      /\ iflock' = FALSE
      /\ tickon' = FALSE
      /\ pc' = [pc EXCEPT !["detach"] = "D4"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, intick, down, 
                      dying, freed, deads, fails, cycles, had, bad, stack >>

D4 == /\ pc["detach"] = "D4"
      /\ HaltTick => ~intick
      /\ freed' = TRUE
      /\ pc' = [pc EXCEPT !["detach"] = "Done"]
      /\ UNCHANGED << pipe, list, onpipe, epdead, stuck, givenup, cbreg, ev, 
                      late, rxstopped, stopped, refused, lost, tickon, intick, 
                      iflock, down, dying, deads, fails, cycles, had, bad, 
                      stack >>

detach == D0 \/ D1 \/ D2 \/ D1w \/ D3 \/ D4

Next == done \/ hc \/ tick \/ ctl \/ detach
           \/ (\E self \in ProcSet: restart(self))

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(done)
        /\ WF_vars((pc["hc"] # "G0") /\ hc)
        /\ WF_vars(tick) /\ WF_vars(restart("tick"))
        /\ WF_vars((pc["ctl"] # "S0") /\ ctl)
        /\ WF_vars((pc["detach"] # "D0") /\ detach)

\* END TRANSLATION 
=============================================================================
