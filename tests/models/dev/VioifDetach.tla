---------------------------- MODULE VioifDetach ----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Detaching vioif(4) (vioif_detach in sys/dev/pci/if_vioif.c) while the
 * device raises interrupts, soft interrupts are pending and a control
 * command may be in flight.
 *
 * The code:
 * - the device raises queue interrupts and completes control commands
 *   until it is reset (virtio_reset in vioif_stop, again in
 *   virtio_child_detach);
 * - an interrupt handler runs while the interrupts are established and
 *   schedules the queue's soft interrupt (vioif_rx_intr, vioif_tx_intr),
 *   or marks the control command done (vioif_ctrl_intr);
 *   disestablishing waits for a handler that runs (one step here);
 * - the soft interrupt uses the queues and the interface
 *   (vioif_rx_handle, vioif_tx_handle: if_percpuq_enqueue,
 *   if_schedule_deferred_start); disestablishing waits for one that
 *   runs and drops one pending;
 * - a control command (vioif_ctrl_acquire .. send .. wait for DONE ..
 *   release) is refused once sc_dying is set;
 * - detach: D1 sc_dying under ctrlq_wait_lock and wait for a command in
 *   flight (Drain); D2 vioif_stop: reset; D3 virtio_child_detach:
 *   interrupts disestablished; D4 soft interrupts disestablished; D5
 *   if_detach; D6 the queues freed.
 *
 * - freeing a queue after the reset (virtio_free_vq_after_reset) frees
 *   memory only; virtio_free_vq() also writes the device's queue
 *   registers through the transport (setup_queue), which reads the
 *   transport's queue table -- gone after virtio_child_detach().
 *
 * Checked: no soft interrupt runs on freed queues or a detached
 * interface, none is scheduled after it is disestablished, no interrupt
 * handler reads a freed ring, no queue register is written after the
 * child detach (Safe); the control command and detach both end (Ends).
 *
 * VioifDetach.cfg is the code (Drain TRUE, Order "code", FreeRegs
 * FALSE).  Kept outside
 * the tree, to fail: without D1 (Drain = FALSE) a command sent after
 * the reset waits for good; the interface detached before the soft
 * interrupts (Order = "ifearly") lets one pending since before the
 * reset run on a detached interface; the queues freed before the soft
 * interrupts (Order = "qearly") lets it run on freed queues; freeing a
 * queue with virtio_free_vq() after the child detach (FreeRegs = TRUE)
 * writes queue registers through a transport without its queue table
 * (the panic in virtio_pci_setup_queue_10 this was found with); and
 * freeing the queues before the child detach, while the registers can
 * still be written (Order = "beforechild"), lets an interrupt raised
 * before the reset read a freed ring; deregistering the network
 * console after the child detach (NcLate = TRUE) lets a message be
 * sent through a transport without its queues.
 *
 * The network console (sys/net/netcons.c): a printer looks whether a
 * driver is registered (nc.ops), takes the send lock (nc.sending, a CAS
 * that gives up when held), looks again (NcRecheck) and only then calls
 * the driver; netcons_getc polls the same way.  Deregistering takes the
 * send lock before it clears nc.ops (NcLockFirst).  Kept outside the
 * tree, to fail: clearing nc.ops first and waiting for the sender after
 * it (NcLockFirst = FALSE), or calling the driver without the second
 * look (NcRecheck = FALSE), lets a printer call through a NULL nc.ops.
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Drain,    \* D1: sc_dying, refuse and wait for a command in flight
          Order,    \* "code", "ifearly", "qearly", "beforechild"
          FreeRegs, \* the queue free writes the device's queue registers
          NcLate,   \* netcons_deregister after the child detach
          NcLockFirst, \* deregister takes the send lock, then clears
          NcRecheck \* the sender looks at nc.ops again under the lock

(* --algorithm VioifDetach
variables
    reset = FALSE,      \* the device was reset: raises nothing more
    intr = TRUE,        \* interrupts established
    raised = 0,         \* interrupts raised, not handled (0..1)
    si_est = TRUE,      \* soft interrupt established
    si_pend = FALSE,    \* soft interrupt pending
    ifatt = TRUE,       \* interface attached
    queues = TRUE,      \* queues allocated
    regs = TRUE,        \* the transport can address the queues
    ncreg = TRUE,       \* nc.ops: the network console is registered
    sending = FALSE,    \* nc.sending: the send lock
    dying = FALSE,
    inuse = "FREE",     \* ctrlq_inuse: "FREE" "INUSE" "DONE"
    posted = FALSE,     \* a command is in the control queue
    bad = FALSE;

define
    Safe == ~bad
    Ends == <>(pc["client"] = "Done" /\ pc["detach"] = "Done")
end define;

\* netcons_deregister.
procedure deregister()
begin
R1: if NcLockFirst then
        await ~sending;                 \* spin on the CAS
        sending := TRUE;
R2:     ncreg := FALSE;
    else
        ncreg := FALSE;
R3:     await ~sending;
        sending := TRUE;
    end if;
R4: sending := FALSE;
    return;
end procedure;

fair process device = "device"
begin
Dev: while ~reset do
        await raised = 0;
        raised := 1;                    \* a queue interrupt
    end while;
end process;

fair process ctrldev = "ctrldev"
begin
Cd: while ~reset do
        await posted \/ reset;
        if posted /\ ~reset then       \* completes the command
            posted := FALSE;
            raised := 1;
            inuse := "DONE";
        end if;
    end while;
end process;

fair process handler = "handler"
begin
H:  while TRUE do
        await raised = 1 /\ intr;
        raised := 0;
        if ~queues then
            bad := TRUE;                \* reads a freed ring
        elsif ~si_est then
            bad := TRUE;                \* scheduling a dead soft interrupt
        else
            si_pend := TRUE;
        end if;
    end while;
end process;

fair process softint = "softint"
begin
S:  while TRUE do
        await si_pend /\ si_est;
        si_pend := FALSE;
        if ~queues \/ ~ifatt then
            bad := TRUE;
        end if;
    end while;
end process;

\* Any CPU that prints: the console enqueues a frame and notifies the
\* device (virtio_enqueue_commit -> the transport's kick, which reads
\* its queue table).  netcons_flush: look at nc.ops, take nc.sending by
\* CAS (give up when held), look again, send, release.
fair process printer = "printer"
begin
P1: while TRUE do
        if ~ncreg then
            goto P1;                    \* nothing registered: returns
        end if;
P2:     if sending then
            goto P1;                    \* CAS lost: the holder sends it
        else
            sending := TRUE;
        end if;
P3:     if NcRecheck /\ ~ncreg then
            sending := FALSE;           \* deregistered meanwhile
            goto P1;
        end if;
P4:     if ~ncreg then
            bad := TRUE;                \* nco_send through a NULL nc.ops
        elsif ~regs \/ ~queues then
            bad := TRUE;
        end if;
P5:     sending := FALSE;
    end while;
end process;

fair process client = "client"
begin
C1: await inuse = "FREE" \/ (Drain /\ dying);
    if Drain /\ dying then             \* one hold of ctrlq_wait_lock
        goto Done;                      \* ENXIO
    else
        inuse := "INUSE";
    end if;
C2: if ~reset then
        posted := TRUE;
    end if;                             \* sent after a reset: never done
C3: await inuse = "DONE";
    inuse := "FREE";
end process;

fair+ process detach = "detach"  \* netcons_deregister wins its CAS: strong fairness
begin
D1: if Drain then
        dying := TRUE;
D1w:    await inuse = "FREE";
    end if;
D2: if ~NcLate then
        call deregister();
    end if;
D2r: reset := TRUE;
    if Order = "beforechild" then
        queues := FALSE;                \* virtio_free_vq while it can
    end if;
D3: intr := FALSE;                     \* virtio_child_detach
    raised := 0;
    regs := FALSE;
D3n: if NcLate then
        call deregister();
    end if;
D4: if Order \in {"code", "beforechild"} then
        si_est := FALSE;
        si_pend := FALSE;
D5:     ifatt := FALSE;
D6:     if FreeRegs /\ ~regs then bad := TRUE; end if;
        queues := FALSE;
    elsif Order = "ifearly" then
        ifatt := FALSE;
D4b:    si_est := FALSE;
        si_pend := FALSE;
D6b:    if FreeRegs /\ ~regs then bad := TRUE; end if;
        queues := FALSE;
    else
        if FreeRegs /\ ~regs then bad := TRUE; end if;
        queues := FALSE;
D4c:    si_est := FALSE;
        si_pend := FALSE;
D5c:    ifatt := FALSE;
    end if;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "c8654f93" /\ chksum(tla) = "3824767c")
VARIABLES reset, intr, raised, si_est, si_pend, ifatt, queues, regs, ncreg, 
          sending, dying, inuse, posted, bad, pc, stack

(* define statement *)
Safe == ~bad
Ends == <>(pc["client"] = "Done" /\ pc["detach"] = "Done")


vars == << reset, intr, raised, si_est, si_pend, ifatt, queues, regs, ncreg, 
           sending, dying, inuse, posted, bad, pc, stack >>

ProcSet == {"device"} \cup {"ctrldev"} \cup {"handler"} \cup {"softint"} \cup {"printer"} \cup {"client"} \cup {"detach"}

Init == (* Global variables *)
        /\ reset = FALSE
        /\ intr = TRUE
        /\ raised = 0
        /\ si_est = TRUE
        /\ si_pend = FALSE
        /\ ifatt = TRUE
        /\ queues = TRUE
        /\ regs = TRUE
        /\ ncreg = TRUE
        /\ sending = FALSE
        /\ dying = FALSE
        /\ inuse = "FREE"
        /\ posted = FALSE
        /\ bad = FALSE
        /\ stack = [self \in ProcSet |-> << >>]
        /\ pc = [self \in ProcSet |-> CASE self = "device" -> "Dev"
                                        [] self = "ctrldev" -> "Cd"
                                        [] self = "handler" -> "H"
                                        [] self = "softint" -> "S"
                                        [] self = "printer" -> "P1"
                                        [] self = "client" -> "C1"
                                        [] self = "detach" -> "D1"]

R1(self) == /\ pc[self] = "R1"
            /\ IF NcLockFirst
                  THEN /\ ~sending
                       /\ sending' = TRUE
                       /\ pc' = [pc EXCEPT ![self] = "R2"]
                       /\ ncreg' = ncreg
                  ELSE /\ ncreg' = FALSE
                       /\ pc' = [pc EXCEPT ![self] = "R3"]
                       /\ UNCHANGED sending
            /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, 
                            queues, regs, dying, inuse, posted, bad, stack >>

R2(self) == /\ pc[self] = "R2"
            /\ ncreg' = FALSE
            /\ pc' = [pc EXCEPT ![self] = "R4"]
            /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, 
                            queues, regs, sending, dying, inuse, posted, bad, 
                            stack >>

R3(self) == /\ pc[self] = "R3"
            /\ ~sending
            /\ sending' = TRUE
            /\ pc' = [pc EXCEPT ![self] = "R4"]
            /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, 
                            queues, regs, ncreg, dying, inuse, posted, bad, 
                            stack >>

R4(self) == /\ pc[self] = "R4"
            /\ sending' = FALSE
            /\ pc' = [pc EXCEPT ![self] = Head(stack[self]).pc]
            /\ stack' = [stack EXCEPT ![self] = Tail(stack[self])]
            /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, 
                            queues, regs, ncreg, dying, inuse, posted, bad >>

deregister(self) == R1(self) \/ R2(self) \/ R3(self) \/ R4(self)

Dev == /\ pc["device"] = "Dev"
       /\ IF ~reset
             THEN /\ raised = 0
                  /\ raised' = 1
                  /\ pc' = [pc EXCEPT !["device"] = "Dev"]
             ELSE /\ pc' = [pc EXCEPT !["device"] = "Done"]
                  /\ UNCHANGED raised
       /\ UNCHANGED << reset, intr, si_est, si_pend, ifatt, queues, regs, 
                       ncreg, sending, dying, inuse, posted, bad, stack >>

device == Dev

Cd == /\ pc["ctrldev"] = "Cd"
      /\ IF ~reset
            THEN /\ posted \/ reset
                 /\ IF posted /\ ~reset
                       THEN /\ posted' = FALSE
                            /\ raised' = 1
                            /\ inuse' = "DONE"
                       ELSE /\ TRUE
                            /\ UNCHANGED << raised, inuse, posted >>
                 /\ pc' = [pc EXCEPT !["ctrldev"] = "Cd"]
            ELSE /\ pc' = [pc EXCEPT !["ctrldev"] = "Done"]
                 /\ UNCHANGED << raised, inuse, posted >>
      /\ UNCHANGED << reset, intr, si_est, si_pend, ifatt, queues, regs, ncreg, 
                      sending, dying, bad, stack >>

ctrldev == Cd

H == /\ pc["handler"] = "H"
     /\ raised = 1 /\ intr
     /\ raised' = 0
     /\ IF ~queues
           THEN /\ bad' = TRUE
                /\ UNCHANGED si_pend
           ELSE /\ IF ~si_est
                      THEN /\ bad' = TRUE
                           /\ UNCHANGED si_pend
                      ELSE /\ si_pend' = TRUE
                           /\ bad' = bad
     /\ pc' = [pc EXCEPT !["handler"] = "H"]
     /\ UNCHANGED << reset, intr, si_est, ifatt, queues, regs, ncreg, sending, 
                     dying, inuse, posted, stack >>

handler == H

S == /\ pc["softint"] = "S"
     /\ si_pend /\ si_est
     /\ si_pend' = FALSE
     /\ IF ~queues \/ ~ifatt
           THEN /\ bad' = TRUE
           ELSE /\ TRUE
                /\ bad' = bad
     /\ pc' = [pc EXCEPT !["softint"] = "S"]
     /\ UNCHANGED << reset, intr, raised, si_est, ifatt, queues, regs, ncreg, 
                     sending, dying, inuse, posted, stack >>

softint == S

P1 == /\ pc["printer"] = "P1"
      /\ IF ~ncreg
            THEN /\ pc' = [pc EXCEPT !["printer"] = "P1"]
            ELSE /\ pc' = [pc EXCEPT !["printer"] = "P2"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, dying, inuse, posted, bad, stack >>

P2 == /\ pc["printer"] = "P2"
      /\ IF sending
            THEN /\ pc' = [pc EXCEPT !["printer"] = "P1"]
                 /\ UNCHANGED sending
            ELSE /\ sending' = TRUE
                 /\ pc' = [pc EXCEPT !["printer"] = "P3"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, dying, inuse, posted, bad, stack >>

P3 == /\ pc["printer"] = "P3"
      /\ IF NcRecheck /\ ~ncreg
            THEN /\ sending' = FALSE
                 /\ pc' = [pc EXCEPT !["printer"] = "P1"]
            ELSE /\ pc' = [pc EXCEPT !["printer"] = "P4"]
                 /\ UNCHANGED sending
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, dying, inuse, posted, bad, stack >>

P4 == /\ pc["printer"] = "P4"
      /\ IF ~ncreg
            THEN /\ bad' = TRUE
            ELSE /\ IF ~regs \/ ~queues
                       THEN /\ bad' = TRUE
                       ELSE /\ TRUE
                            /\ bad' = bad
      /\ pc' = [pc EXCEPT !["printer"] = "P5"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, dying, inuse, posted, stack >>

P5 == /\ pc["printer"] = "P5"
      /\ sending' = FALSE
      /\ pc' = [pc EXCEPT !["printer"] = "P1"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, dying, inuse, posted, bad, stack >>

printer == P1 \/ P2 \/ P3 \/ P4 \/ P5

C1 == /\ pc["client"] = "C1"
      /\ inuse = "FREE" \/ (Drain /\ dying)
      /\ IF Drain /\ dying
            THEN /\ pc' = [pc EXCEPT !["client"] = "Done"]
                 /\ inuse' = inuse
            ELSE /\ inuse' = "INUSE"
                 /\ pc' = [pc EXCEPT !["client"] = "C2"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, dying, posted, bad, stack >>

C2 == /\ pc["client"] = "C2"
      /\ IF ~reset
            THEN /\ posted' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED posted
      /\ pc' = [pc EXCEPT !["client"] = "C3"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, dying, inuse, bad, stack >>

C3 == /\ pc["client"] = "C3"
      /\ inuse = "DONE"
      /\ inuse' = "FREE"
      /\ pc' = [pc EXCEPT !["client"] = "Done"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, dying, posted, bad, stack >>

client == C1 \/ C2 \/ C3

D1 == /\ pc["detach"] = "D1"
      /\ IF Drain
            THEN /\ dying' = TRUE
                 /\ pc' = [pc EXCEPT !["detach"] = "D1w"]
            ELSE /\ pc' = [pc EXCEPT !["detach"] = "D2"]
                 /\ dying' = dying
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, inuse, posted, bad, stack >>

D1w == /\ pc["detach"] = "D1w"
       /\ inuse = "FREE"
       /\ pc' = [pc EXCEPT !["detach"] = "D2"]
       /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                       regs, ncreg, sending, dying, inuse, posted, bad, stack >>

D2 == /\ pc["detach"] = "D2"
      /\ IF ~NcLate
            THEN /\ stack' = [stack EXCEPT !["detach"] = << [ procedure |->  "deregister",
                                                              pc        |->  "D2r" ] >>
                                                          \o stack["detach"]]
                 /\ pc' = [pc EXCEPT !["detach"] = "R1"]
            ELSE /\ pc' = [pc EXCEPT !["detach"] = "D2r"]
                 /\ stack' = stack
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                      regs, ncreg, sending, dying, inuse, posted, bad >>

D2r == /\ pc["detach"] = "D2r"
       /\ reset' = TRUE
       /\ IF Order = "beforechild"
             THEN /\ queues' = FALSE
             ELSE /\ TRUE
                  /\ UNCHANGED queues
       /\ pc' = [pc EXCEPT !["detach"] = "D3"]
       /\ UNCHANGED << intr, raised, si_est, si_pend, ifatt, regs, ncreg, 
                       sending, dying, inuse, posted, bad, stack >>

D3 == /\ pc["detach"] = "D3"
      /\ intr' = FALSE
      /\ raised' = 0
      /\ regs' = FALSE
      /\ pc' = [pc EXCEPT !["detach"] = "D3n"]
      /\ UNCHANGED << reset, si_est, si_pend, ifatt, queues, ncreg, sending, 
                      dying, inuse, posted, bad, stack >>

D3n == /\ pc["detach"] = "D3n"
       /\ IF NcLate
             THEN /\ stack' = [stack EXCEPT !["detach"] = << [ procedure |->  "deregister",
                                                               pc        |->  "D4" ] >>
                                                           \o stack["detach"]]
                  /\ pc' = [pc EXCEPT !["detach"] = "R1"]
             ELSE /\ pc' = [pc EXCEPT !["detach"] = "D4"]
                  /\ stack' = stack
       /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, queues, 
                       regs, ncreg, sending, dying, inuse, posted, bad >>

D4 == /\ pc["detach"] = "D4"
      /\ IF Order \in {"code", "beforechild"}
            THEN /\ si_est' = FALSE
                 /\ si_pend' = FALSE
                 /\ pc' = [pc EXCEPT !["detach"] = "D5"]
                 /\ UNCHANGED << ifatt, queues, bad >>
            ELSE /\ IF Order = "ifearly"
                       THEN /\ ifatt' = FALSE
                            /\ pc' = [pc EXCEPT !["detach"] = "D4b"]
                            /\ UNCHANGED << queues, bad >>
                       ELSE /\ IF FreeRegs /\ ~regs
                                  THEN /\ bad' = TRUE
                                  ELSE /\ TRUE
                                       /\ bad' = bad
                            /\ queues' = FALSE
                            /\ pc' = [pc EXCEPT !["detach"] = "D4c"]
                            /\ ifatt' = ifatt
                 /\ UNCHANGED << si_est, si_pend >>
      /\ UNCHANGED << reset, intr, raised, regs, ncreg, sending, dying, inuse, 
                      posted, stack >>

D5 == /\ pc["detach"] = "D5"
      /\ ifatt' = FALSE
      /\ pc' = [pc EXCEPT !["detach"] = "D6"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, queues, regs, 
                      ncreg, sending, dying, inuse, posted, bad, stack >>

D6 == /\ pc["detach"] = "D6"
      /\ IF FreeRegs /\ ~regs
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ queues' = FALSE
      /\ pc' = [pc EXCEPT !["detach"] = "Done"]
      /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, regs, ncreg, 
                      sending, dying, inuse, posted, stack >>

D4b == /\ pc["detach"] = "D4b"
       /\ si_est' = FALSE
       /\ si_pend' = FALSE
       /\ pc' = [pc EXCEPT !["detach"] = "D6b"]
       /\ UNCHANGED << reset, intr, raised, ifatt, queues, regs, ncreg, 
                       sending, dying, inuse, posted, bad, stack >>

D6b == /\ pc["detach"] = "D6b"
       /\ IF FreeRegs /\ ~regs
             THEN /\ bad' = TRUE
             ELSE /\ TRUE
                  /\ bad' = bad
       /\ queues' = FALSE
       /\ pc' = [pc EXCEPT !["detach"] = "Done"]
       /\ UNCHANGED << reset, intr, raised, si_est, si_pend, ifatt, regs, 
                       ncreg, sending, dying, inuse, posted, stack >>

D4c == /\ pc["detach"] = "D4c"
       /\ si_est' = FALSE
       /\ si_pend' = FALSE
       /\ pc' = [pc EXCEPT !["detach"] = "D5c"]
       /\ UNCHANGED << reset, intr, raised, ifatt, queues, regs, ncreg, 
                       sending, dying, inuse, posted, bad, stack >>

D5c == /\ pc["detach"] = "D5c"
       /\ ifatt' = FALSE
       /\ pc' = [pc EXCEPT !["detach"] = "Done"]
       /\ UNCHANGED << reset, intr, raised, si_est, si_pend, queues, regs, 
                       ncreg, sending, dying, inuse, posted, bad, stack >>

detach == D1 \/ D1w \/ D2 \/ D2r \/ D3 \/ D3n \/ D4 \/ D5 \/ D6 \/ D4b
             \/ D6b \/ D4c \/ D5c

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == device \/ ctrldev \/ handler \/ softint \/ printer \/ client
           \/ detach
           \/ (\E self \in ProcSet: deregister(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(device)
        /\ WF_vars(ctrldev)
        /\ WF_vars(handler)
        /\ WF_vars(softint)
        /\ WF_vars(printer)
        /\ WF_vars(client)
        /\ SF_vars(detach) /\ SF_vars(deregister("detach"))

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION 
=============================================================================
