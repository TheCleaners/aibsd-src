------------------------------ MODULE MsiMove ------------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * The messages of one PCI MSI while they move from CPU to CPU together
 * (intr_move and its cross-calls in sys/arch/x86/x86/intr.c, msi_addroute,
 * msi_delroute, msi_hwmask and msi_hwunmask in sys/arch/x86/pci/msipic.c).
 *
 * The device has one address register, which names the CPU, and one data
 * register, which names the vector, for all its messages: it puts the
 * number of the message into the low bits of the data.  It sends when it
 * likes.  A message then is on its way, waits in the local APIC, is taken
 * through the gate of its vector to the slot of its source, and there
 * runs the handlers or is held back: in ci_ipending while the CPU is at a
 * high level or while nobody has established a handler, in ci_imasked
 * while the source is masked by intr_mask().
 *
 * Meanwhile cpu_lock is held in turn by those who establish and remove
 * handlers, mask and unmask a source, and move the block.  A handler may
 * mask its own source, without the lock.
 *
 * Checked, for every order of these:
 * - when nobody holds cpu_lock, whatever the device wanted to say with a
 *   message that has a handler is still to be seen somewhere on the way
 *   to that handler, on the CPU the block is on now (NoLost);
 * - then exactly the messages that have a handler and are not masked are
 *   unmasked in the device, if it has mask bits (MaskRight);
 * - no message runs the handler of another, and none runs on a CPU that
 *   the block has left (RightHandler);
 * - no interrupt finds its vector without a gate (NoTrap).
 *
 * Maskable says whether the MSI has a mask bit for each message.  Without
 * them it can only be turned off, and what the device wants to say then is
 * gone: only the run of all handlers after the move makes up for it.  What
 * it wants to say then with a message that has no handler, or gets its
 * first one just now, is not promised to anyone: drivers let a device
 * interrupt after they have established the handlers.
 *
 * The labels follow the code.  intr_move: M1 intr_move_place, M2
 * pic_delroute of each message, M2f its read-back and the DELAY(1) in
 * intr_move_detach_xcall, M3 the rest of that, M4 intr_move_attach_xcall,
 * M5a to M5c msi_addroute (address, data, enable), M6
 * intr_move_unmask_xcall.  E1 to E5 intr_establish_xcall, msi_addroute and
 * pic_hwunmask; D1 intr_disestablish_xcall; K1 and U1 intr_mask_xcall.
 *
 * MsiMove.cfg and MsiMove_nomask.cfg are the code (Variant = "none"), with
 * and without mask bits.  Kept outside the tree, to fail:
 *   "nostop"	the registers change while the device may send
 *   "noflush"	step 3 does not wait for the messages sent before step 2
 *   "noirr"	step 3 does not look into the local APIC
 *   "nopend"	step 3 does not look at ci_ipending and ci_imasked
 *   "norerun"	the handlers do not run for what an MSI that was off
 *		could not say (without mask bits)
 *   "nogate"	the gates of the old vectors go with the sources
 *   "nocount"	step 6 does not ask whether a source is masked (with mask
 *		bits; without them the stub holds the message back)
 *   "unaligned" the vectors begin anywhere (Blocks = 2)
 *
 * Not modelled: other devices, which share the slots and the vectors (a
 * vector given up may be given away before the last message to it has been
 * taken; then a handler of its new owner runs once in vain, which any
 * handler of an edge has to bear); the level of a CPU beyond that it may
 * hold an interrupt back; a device that turns to INTx while its MSI is off;
 * pins of an IOAPIC, which move by the same steps but one by one and with
 * the pin's own state in step 3; how long a message takes: that it has
 * arrived 1 us after the read is assumed.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS CPUs,
          N,            \* messages: 2 or 4
          Blocks,       \* aligned places for them on each CPU
          Maskable,     \* the device has mask bits
          Variant

CONSTANT None

Msgs == 0 .. N - 1
Vecs == 0 .. N * Blocks - 1

Symmetry == Permutations(CPUs)

Max(a, b) == IF a > b THEN a ELSE b
\* a | b, for a, b < 4
Or(a, b) == Max(a % 2, b % 2) + 2 * Max(a \div 2, b \div 2)
\* What the device sends for message m
Data(b, m) == N * (b \div N) + Or(b % N, m)

Bases == IF Variant = "unaligned"
         THEN {b \in Vecs : b + N - 1 \in Vecs}
         ELSE {b \in Vecs : b % N = 0}

(* --algorithm MsiMove
variables
    \* The device
    enabled = FALSE,
    addr = None,
    data = 0,
    hwmask = IF Maskable THEN Msgs ELSE {},
    held = {},                          \* pending bits: masked, to be sent
    wire = {},                          \* on their way: <<cpu, vec, msg>>
    \* The CPUs
    irr = [c \in CPUs |-> {}],          \* in the local APIC: <<vec, msg>>
    gate = [c \in CPUs |-> {}],
    slot = [c \in CPUs |-> [v \in Vecs |-> None]],
    ipending = [c \in CPUs |-> {}],
    imasked = [c \in CPUs |-> {}],
    \* The sources
    where \in CPUs,
    base = 0,
    handlers = {},                      \* messages that have one
    routed = {},                        \* mp_routed
    promised = {},                      \* established, all of it
    masked = {},                        \* is_mask_count > 0
    \* What there is to see
    owed = {},                          \* the device wants a handler to run
    trap = FALSE,
    wrong = FALSE;

define
    NoTrap == ~trap
    RightHandler == ~wrong
end define;

process device = "device"
begin
V0: while TRUE do
        either                          \* something happens
            with m \in Msgs do
                if m \in hwmask then
                    owed := owed \cup {m};
                    held := held \cup {m};
                elsif enabled then
                    owed := owed \cup {m};
                    wire := wire \cup {<<addr, Data(data, m), m>>};
                elsif m \in promised then
                    owed := owed \cup {m};
                end if;
            end with;
        or                              \* no longer masked
            with m \in held \ hwmask do
                await enabled;
                held := held \ {m};
                wire := wire \cup {<<addr, Data(data, m), m>>};
            end with;
        or                              \* one arrives
            with w \in wire do
                wire := wire \ {w};
                irr[w[1]] := irr[w[1]] \cup {<<w[2], w[3]>>};
                trap := trap \/ w[2] \notin gate[w[1]];
            end with;
        end either;
    end while;
end process;

process cpu \in CPUs
begin
C0: while TRUE do
        either                          \* the edge stub of a vector
            with i \in irr[self], m = slot[self][i[1]] do
                irr[self] := irr[self] \ {i};
                trap := trap \/ i[1] \notin gate[self];
                if m # None then        \* else stray: acknowledged only
                    wrong := wrong \/ m # i[2];
                    if m \in handlers /\ m \in masked then
                        imasked[self] := imasked[self] \cup {m};
                    else                \* 10: held, or run right after
                        ipending[self] := ipending[self] \cup {m};
                    end if;
                end if;
            end with;
        or                              \* splx: Xresume
            with m \in ipending[self] \cap handlers do
                ipending[self] := ipending[self] \ {m};
                if m \in masked then
                    imasked[self] := imasked[self] \cup {m};
                else
                    wrong := wrong \/ where # self;
                    owed := owed \ {m};
                    either
                        skip;
                    or                  \* the handler masks its source
                        masked := masked \cup {m};
                        imasked[self] := imasked[self] \cup {m};
                        hwmask := IF Maskable THEN hwmask \cup {m}
                                  ELSE hwmask;
                    end either;
                end if;
            end with;
        end either;
    end while;
end process;

\* Whoever holds cpu_lock
process owner = "owner"
variables todo = {}, new = None, nbase = 0, again = {}, msg = 0,
    first = FALSE;
begin
A0: \* intr_allocate_msi_block
    slot[where] := [v \in Vecs |-> IF v - base \in Msgs /\ v >= base
                                   THEN v - base ELSE None];
    gate[where] := {base + m : m \in Msgs};
L0: while TRUE do
        either
            goto M1;
        or
            with m \in Msgs \ handlers do msg := m; end with;
            goto E1;
        or
            with m \in handlers do msg := m; end with;
            goto D1;
        or
            with m \in handlers \ masked do msg := m; end with;
            goto K1;
        or
            with m \in handlers \cap masked do msg := m; end with;
            goto U1;
        end either;

        \* intr_move
M1:     await handlers # {};            \* the first of them asks
        with c \in CPUs \ {where}, b \in Bases do
            new := c;
            nbase := b;
        end with;
        todo := handlers;
M2:     while todo # {} /\ Variant # "nostop" do
            with m \in todo do
                todo := todo \ {m};
                routed := routed \ {m};
                if Maskable then
                    hwmask := hwmask \cup {m};
                elsif routed = {} then
                    enabled := FALSE;
                end if;
            end with;
        end while;
        todo := {};
        routed := {};
M2f:    await wire = {} \/ Variant \in {"noflush", "nostop"};
M3:     again := {m \in Msgs :
            \/ m \in ipending[where] \cup imasked[where] /\
                Variant # "nopend"
            \/ (\E i \in irr[where] : i[1] = base + m) /\
                Variant # "noirr"
            \/ ~Maskable /\ m \in handlers /\ Variant # "norerun"};
        ipending[where] := {};
        imasked[where] := {};
        slot[where] := [v \in Vecs |-> None];
        if Variant = "nogate" then
            gate[where] := {};
        end if;
M4:     slot[new] := [v \in Vecs |-> IF v - nbase \in Msgs /\ v >= nbase
                                     THEN v - nbase ELSE None];
        gate[new] := gate[new] \cup {nbase + m : m \in Msgs};
        where := new;
        base := nbase;
M5a:    addr := where;
M5b:    data := base;
M5c:    routed := handlers;
        enabled := TRUE;
M6:     ipending[where] := ipending[where] \cup
            {m \in again : m \notin masked \/ Variant = "nocount"};
        imasked[where] := imasked[where] \cup
            {m \in again : m \in masked /\ Variant # "nocount"};
        if Maskable then
            hwmask := Msgs \ {m \in handlers :
                                m \notin masked \/ Variant = "nocount"};
        end if;
        again := {};
        new := None;
        nbase := 0;
        goto L0;

        \* intr_establish
E1:     handlers := handlers \cup {msg};
        first := routed = {};
E2:     if first then
            addr := where;
        end if;
E3:     if first then
            data := base;
        end if;
E4:     routed := routed \cup {msg};
        promised := promised \cup {msg};
        enabled := TRUE;
        first := FALSE;
E5:     if msg \notin masked then
            hwmask := hwmask \ {msg};
        end if;
        msg := 0;
        goto L0;

        \* intr_disestablish
D1:     handlers := handlers \ {msg};
        promised := promised \ {msg};
        routed := routed \ {msg};
        masked := masked \ {msg};
        owed := owed \ {msg};
        ipending[where] := ipending[where] \ {msg};
        imasked[where] := imasked[where] \ {msg};
        if Maskable then
            hwmask := hwmask \cup {msg};
        elsif routed = {} then
            enabled := FALSE;
        end if;
        msg := 0;
        goto L0;

        \* intr_mask, intr_unmask
K1:     masked := masked \cup {msg};
        if Maskable then
            hwmask := hwmask \cup {msg};
        end if;
        msg := 0;
        goto L0;
U1:     masked := masked \ {msg};
        hwmask := hwmask \ {msg};
        if msg \in imasked[where] then
            imasked[where] := imasked[where] \ {msg};
            ipending[where] := ipending[where] \cup {msg};
        end if;
        msg := 0;
        goto L0;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES enabled, addr, data, hwmask, held, wire, irr, gate, slot, ipending,
          imasked, where, base, handlers, routed, promised, masked, owed,
          trap, wrong, pc

(* define statement *)
NoTrap == ~trap
RightHandler == ~wrong

VARIABLES todo, new, nbase, again, msg, first

vars == << enabled, addr, data, hwmask, held, wire, irr, gate, slot, ipending,
           imasked, where, base, handlers, routed, promised, masked, owed,
           trap, wrong, pc, todo, new, nbase, again, msg, first >>

ProcSet == {"device"} \cup (CPUs) \cup {"owner"}

Init == (* Global variables *)
        /\ enabled = FALSE
        /\ addr = None
        /\ data = 0
        /\ hwmask = IF Maskable THEN Msgs ELSE {}
        /\ held = {}
        /\ wire = {}
        /\ irr = [c \in CPUs |-> {}]
        /\ gate = [c \in CPUs |-> {}]
        /\ slot = [c \in CPUs |-> [v \in Vecs |-> None]]
        /\ ipending = [c \in CPUs |-> {}]
        /\ imasked = [c \in CPUs |-> {}]
        /\ where \in CPUs
        /\ base = 0
        /\ handlers = {}
        /\ routed = {}
        /\ promised = {}
        /\ masked = {}
        /\ owed = {}
        /\ trap = FALSE
        /\ wrong = FALSE
        (* Process owner *)
        /\ todo = {}
        /\ new = None
        /\ nbase = 0
        /\ again = {}
        /\ msg = 0
        /\ first = FALSE
        /\ pc = [self \in ProcSet |-> CASE self = "device" -> "V0"
                                        [] self \in CPUs -> "C0"
                                        [] self = "owner" -> "A0"]

V0 == /\ pc["device"] = "V0"
      /\ \/ /\ \E m \in Msgs:
                 IF m \in hwmask
                    THEN /\ owed' = (owed \cup {m})
                         /\ held' = (held \cup {m})
                         /\ wire' = wire
                    ELSE /\ IF enabled
                               THEN /\ owed' = (owed \cup {m})
                                    /\ wire' = (wire \cup {<<addr, Data(data, m), m>>})
                               ELSE /\ IF m \in promised
                                          THEN /\ owed' = (owed \cup {m})
                                          ELSE /\ TRUE
                                               /\ owed' = owed
                                    /\ wire' = wire
                         /\ held' = held
            /\ UNCHANGED <<irr, trap>>
         \/ /\ \E m \in held \ hwmask:
                 /\ enabled
                 /\ held' = held \ {m}
                 /\ wire' = (wire \cup {<<addr, Data(data, m), m>>})
            /\ UNCHANGED <<irr, owed, trap>>
         \/ /\ \E w \in wire:
                 /\ wire' = wire \ {w}
                 /\ irr' = [irr EXCEPT ![w[1]] = irr[w[1]] \cup {<<w[2], w[3]>>}]
                 /\ trap' = (trap \/ w[2] \notin gate[w[1]])
            /\ UNCHANGED <<held, owed>>
      /\ pc' = [pc EXCEPT !["device"] = "V0"]
      /\ UNCHANGED << enabled, addr, data, hwmask, gate, slot, ipending,
                      imasked, where, base, handlers, routed, promised, masked,
                      wrong, todo, new, nbase, again, msg, first >>

device == V0

C0(self) == /\ pc[self] = "C0"
            /\ \/ /\ \E i \in irr[self]:
                       LET m == slot[self][i[1]] IN
                         /\ irr' = [irr EXCEPT ![self] = irr[self] \ {i}]
                         /\ trap' = (trap \/ i[1] \notin gate[self])
                         /\ IF m # None
                               THEN /\ wrong' = (wrong \/ m # i[2])
                                    /\ IF m \in handlers /\ m \in masked
                                          THEN /\ imasked' = [imasked EXCEPT ![self] = imasked[self] \cup {m}]
                                               /\ UNCHANGED ipending
                                          ELSE /\ ipending' = [ipending EXCEPT ![self] = ipending[self] \cup {m}]
                                               /\ UNCHANGED imasked
                               ELSE /\ TRUE
                                    /\ UNCHANGED << ipending, imasked, wrong >>
                  /\ UNCHANGED <<hwmask, masked, owed>>
               \/ /\ \E m \in ipending[self] \cap handlers:
                       /\ ipending' = [ipending EXCEPT ![self] = ipending[self] \ {m}]
                       /\ IF m \in masked
                             THEN /\ imasked' = [imasked EXCEPT ![self] = imasked[self] \cup {m}]
                                  /\ UNCHANGED << hwmask, masked, owed, wrong >>
                             ELSE /\ wrong' = (wrong \/ where # self)
                                  /\ owed' = owed \ {m}
                                  /\ \/ /\ TRUE
                                        /\ UNCHANGED <<hwmask, imasked, masked>>
                                     \/ /\ masked' = (masked \cup {m})
                                        /\ imasked' = [imasked EXCEPT ![self] = imasked[self] \cup {m}]
                                        /\ hwmask' = (IF Maskable THEN hwmask \cup {m}
                                                      ELSE hwmask)
                  /\ UNCHANGED <<irr, trap>>
            /\ pc' = [pc EXCEPT ![self] = "C0"]
            /\ UNCHANGED << enabled, addr, data, held, wire, gate, slot, where,
                            base, handlers, routed, promised, todo, new, nbase,
                            again, msg, first >>

cpu(self) == C0(self)

A0 == /\ pc["owner"] = "A0"
      /\ slot' = [slot EXCEPT ![where] = [v \in Vecs |-> IF v - base \in Msgs /\ v >= base
                                                         THEN v - base ELSE None]]
      /\ gate' = [gate EXCEPT ![where] = {base + m : m \in Msgs}]
      /\ pc' = [pc EXCEPT !["owner"] = "L0"]
      /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, ipending,
                      imasked, where, base, handlers, routed, promised, masked,
                      owed, trap, wrong, todo, new, nbase, again, msg, first >>

L0 == /\ pc["owner"] = "L0"
      /\ \/ /\ pc' = [pc EXCEPT !["owner"] = "M1"]
            /\ msg' = msg
         \/ /\ \E m \in Msgs \ handlers:
                 msg' = m
            /\ pc' = [pc EXCEPT !["owner"] = "E1"]
         \/ /\ \E m \in handlers:
                 msg' = m
            /\ pc' = [pc EXCEPT !["owner"] = "D1"]
         \/ /\ \E m \in handlers \ masked:
                 msg' = m
            /\ pc' = [pc EXCEPT !["owner"] = "K1"]
         \/ /\ \E m \in handlers \cap masked:
                 msg' = m
            /\ pc' = [pc EXCEPT !["owner"] = "U1"]
      /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, routed,
                      promised, masked, owed, trap, wrong, todo, new, nbase,
                      again, first >>

M1 == /\ pc["owner"] = "M1"
      /\ handlers # {}
      /\ \E c \in CPUs \ {where}:
           \E b \in Bases:
             /\ new' = c
             /\ nbase' = b
      /\ todo' = handlers
      /\ pc' = [pc EXCEPT !["owner"] = "M2"]
      /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, routed,
                      promised, masked, owed, trap, wrong, again, msg, first >>

M2 == /\ pc["owner"] = "M2"
      /\ IF todo # {} /\ Variant # "nostop"
            THEN /\ \E m \in todo:
                      /\ todo' = todo \ {m}
                      /\ routed' = routed \ {m}
                      /\ IF Maskable
                            THEN /\ hwmask' = (hwmask \cup {m})
                                 /\ UNCHANGED enabled
                            ELSE /\ IF routed' = {}
                                       THEN /\ enabled' = FALSE
                                       ELSE /\ TRUE
                                            /\ UNCHANGED enabled
                                 /\ UNCHANGED hwmask
                 /\ pc' = [pc EXCEPT !["owner"] = "M2"]
            ELSE /\ todo' = {}
                 /\ routed' = {}
                 /\ pc' = [pc EXCEPT !["owner"] = "M2f"]
                 /\ UNCHANGED << enabled, hwmask >>
      /\ UNCHANGED << addr, data, held, wire, irr, gate, slot, ipending,
                      imasked, where, base, handlers, promised, masked, owed,
                      trap, wrong, new, nbase, again, msg, first >>

M2f == /\ pc["owner"] = "M2f"
       /\ wire = {} \/ Variant \in {"noflush", "nostop"}
       /\ pc' = [pc EXCEPT !["owner"] = "M3"]
       /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, gate,
                       slot, ipending, imasked, where, base, handlers, routed,
                       promised, masked, owed, trap, wrong, todo, new, nbase,
                       again, msg, first >>

M3 == /\ pc["owner"] = "M3"
      /\ again' =      {m \in Msgs :
                  \/ m \in ipending[where] \cup imasked[where] /\
                      Variant # "nopend"
                  \/ (\E i \in irr[where] : i[1] = base + m) /\
                      Variant # "noirr"
                  \/ ~Maskable /\ m \in handlers /\ Variant # "norerun"}
      /\ ipending' = [ipending EXCEPT ![where] = {}]
      /\ imasked' = [imasked EXCEPT ![where] = {}]
      /\ slot' = [slot EXCEPT ![where] = [v \in Vecs |-> None]]
      /\ IF Variant = "nogate"
            THEN /\ gate' = [gate EXCEPT ![where] = {}]
            ELSE /\ TRUE
                 /\ gate' = gate
      /\ pc' = [pc EXCEPT !["owner"] = "M4"]
      /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, where,
                      base, handlers, routed, promised, masked, owed, trap,
                      wrong, todo, new, nbase, msg, first >>

M4 == /\ pc["owner"] = "M4"
      /\ slot' = [slot EXCEPT ![new] = [v \in Vecs |-> IF v - nbase \in Msgs /\ v >= nbase
                                                       THEN v - nbase ELSE None]]
      /\ gate' = [gate EXCEPT ![new] = gate[new] \cup {nbase + m : m \in Msgs}]
      /\ where' = new
      /\ base' = nbase
      /\ pc' = [pc EXCEPT !["owner"] = "M5a"]
      /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, ipending,
                      imasked, handlers, routed, promised, masked, owed, trap,
                      wrong, todo, new, nbase, again, msg, first >>

M5a == /\ pc["owner"] = "M5a"
       /\ addr' = where
       /\ pc' = [pc EXCEPT !["owner"] = "M5b"]
       /\ UNCHANGED << enabled, data, hwmask, held, wire, irr, gate, slot,
                       ipending, imasked, where, base, handlers, routed,
                       promised, masked, owed, trap, wrong, todo, new, nbase,
                       again, msg, first >>

M5b == /\ pc["owner"] = "M5b"
       /\ data' = base
       /\ pc' = [pc EXCEPT !["owner"] = "M5c"]
       /\ UNCHANGED << enabled, addr, hwmask, held, wire, irr, gate, slot,
                       ipending, imasked, where, base, handlers, routed,
                       promised, masked, owed, trap, wrong, todo, new, nbase,
                       again, msg, first >>

M5c == /\ pc["owner"] = "M5c"
       /\ routed' = handlers
       /\ enabled' = TRUE
       /\ pc' = [pc EXCEPT !["owner"] = "M6"]
       /\ UNCHANGED << addr, data, hwmask, held, wire, irr, gate, slot,
                       ipending, imasked, where, base, handlers, promised,
                       masked, owed, trap, wrong, todo, new, nbase, again, msg,
                       first >>

M6 == /\ pc["owner"] = "M6"
      /\ ipending' = [ipending EXCEPT ![where] =                ipending[where] \cup
                                                 {m \in again : m \notin masked \/ Variant = "nocount"}]
      /\ imasked' = [imasked EXCEPT ![where] =               imasked[where] \cup
                                               {m \in again : m \in masked /\ Variant # "nocount"}]
      /\ IF Maskable
            THEN /\ hwmask' = Msgs \ {m \in handlers :
                                        m \notin masked \/ Variant = "nocount"}
            ELSE /\ TRUE
                 /\ UNCHANGED hwmask
      /\ again' = {}
      /\ new' = None
      /\ nbase' = 0
      /\ pc' = [pc EXCEPT !["owner"] = "L0"]
      /\ UNCHANGED << enabled, addr, data, held, wire, irr, gate, slot, where,
                      base, handlers, routed, promised, masked, owed, trap,
                      wrong, todo, msg, first >>

E1 == /\ pc["owner"] = "E1"
      /\ handlers' = (handlers \cup {msg})
      /\ first' = (routed = {})
      /\ pc' = [pc EXCEPT !["owner"] = "E2"]
      /\ UNCHANGED << enabled, addr, data, hwmask, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, routed, promised, masked,
                      owed, trap, wrong, todo, new, nbase, again, msg >>

E2 == /\ pc["owner"] = "E2"
      /\ IF first
            THEN /\ addr' = where
            ELSE /\ TRUE
                 /\ addr' = addr
      /\ pc' = [pc EXCEPT !["owner"] = "E3"]
      /\ UNCHANGED << enabled, data, hwmask, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, routed,
                      promised, masked, owed, trap, wrong, todo, new, nbase,
                      again, msg, first >>

E3 == /\ pc["owner"] = "E3"
      /\ IF first
            THEN /\ data' = base
            ELSE /\ TRUE
                 /\ data' = data
      /\ pc' = [pc EXCEPT !["owner"] = "E4"]
      /\ UNCHANGED << enabled, addr, hwmask, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, routed,
                      promised, masked, owed, trap, wrong, todo, new, nbase,
                      again, msg, first >>

E4 == /\ pc["owner"] = "E4"
      /\ routed' = (routed \cup {msg})
      /\ promised' = (promised \cup {msg})
      /\ enabled' = TRUE
      /\ first' = FALSE
      /\ pc' = [pc EXCEPT !["owner"] = "E5"]
      /\ UNCHANGED << addr, data, hwmask, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, masked, owed,
                      trap, wrong, todo, new, nbase, again, msg >>

E5 == /\ pc["owner"] = "E5"
      /\ IF msg \notin masked
            THEN /\ hwmask' = hwmask \ {msg}
            ELSE /\ TRUE
                 /\ UNCHANGED hwmask
      /\ msg' = 0
      /\ pc' = [pc EXCEPT !["owner"] = "L0"]
      /\ UNCHANGED << enabled, addr, data, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, routed,
                      promised, masked, owed, trap, wrong, todo, new, nbase,
                      again, first >>

D1 == /\ pc["owner"] = "D1"
      /\ handlers' = handlers \ {msg}
      /\ promised' = promised \ {msg}
      /\ routed' = routed \ {msg}
      /\ masked' = masked \ {msg}
      /\ owed' = owed \ {msg}
      /\ ipending' = [ipending EXCEPT ![where] = ipending[where] \ {msg}]
      /\ imasked' = [imasked EXCEPT ![where] = imasked[where] \ {msg}]
      /\ IF Maskable
            THEN /\ hwmask' = (hwmask \cup {msg})
                 /\ UNCHANGED enabled
            ELSE /\ IF routed' = {}
                       THEN /\ enabled' = FALSE
                       ELSE /\ TRUE
                            /\ UNCHANGED enabled
                 /\ UNCHANGED hwmask
      /\ msg' = 0
      /\ pc' = [pc EXCEPT !["owner"] = "L0"]
      /\ UNCHANGED << addr, data, held, wire, irr, gate, slot, where, base,
                      trap, wrong, todo, new, nbase, again, first >>

K1 == /\ pc["owner"] = "K1"
      /\ masked' = (masked \cup {msg})
      /\ IF Maskable
            THEN /\ hwmask' = (hwmask \cup {msg})
            ELSE /\ TRUE
                 /\ UNCHANGED hwmask
      /\ msg' = 0
      /\ pc' = [pc EXCEPT !["owner"] = "L0"]
      /\ UNCHANGED << enabled, addr, data, held, wire, irr, gate, slot,
                      ipending, imasked, where, base, handlers, routed,
                      promised, owed, trap, wrong, todo, new, nbase, again,
                      first >>

U1 == /\ pc["owner"] = "U1"
      /\ masked' = masked \ {msg}
      /\ hwmask' = hwmask \ {msg}
      /\ IF msg \in imasked[where]
            THEN /\ imasked' = [imasked EXCEPT ![where] = imasked[where] \ {msg}]
                 /\ ipending' = [ipending EXCEPT ![where] = ipending[where] \cup {msg}]
            ELSE /\ TRUE
                 /\ UNCHANGED << ipending, imasked >>
      /\ msg' = 0
      /\ pc' = [pc EXCEPT !["owner"] = "L0"]
      /\ UNCHANGED << enabled, addr, data, held, wire, irr, gate, slot, where,
                      base, handlers, routed, promised, owed, trap, wrong,
                      todo, new, nbase, again, first >>

owner == A0 \/ L0 \/ M1 \/ M2 \/ M2f \/ M3 \/ M4 \/ M5a \/ M5b \/ M5c \/ M6
            \/ E1 \/ E2 \/ E3 \/ E4 \/ E5 \/ D1 \/ K1 \/ U1

Next == device \/ owner
           \/ (\E self \in CPUs: cpu(self))

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

Idle == pc["owner"] = "L0"

NoLost == Idle => \A m \in owed \cap promised :
    \/ m \in held
    \/ \E w \in wire : w = <<where, base + m, m>>
    \/ <<base + m, m>> \in irr[where]
    \/ m \in ipending[where] \cup imasked[where]

MaskRight == Idle /\ Maskable => hwmask = Msgs \ (handlers \ masked)
=============================================================================
