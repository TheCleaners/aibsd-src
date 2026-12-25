------------------------------ MODULE ReqLife ------------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The life of a request to a device: a slot is taken, the device works
 * on it and posts a completion that names the slot (not the request),
 * a handler on another CPU finishes the request; against a submitter
 * that gives up after a timeout and against detach.
 *
 * One template; the switches choose what a driver does:
 *
 * Timeout    the submitter gives up some time.
 * GiveUp     "free": slot, frame and buffer are given back at once;
 *            "keep": the frame goes, slot and buffer stay until the
 *            completion comes; "stop": the device is told to abandon
 *            the request first, then all is given back.
 * LateEvent  after "stop" a completion may still be on its way.
 * Fresh      a slot is not used again soon: here, not at all.
 * StopEvent  "stop" posts an event that names the next slot;
 * IgnoreStop the handler knows it and drops it.
 * Clear      "stop" removes the request from the ring; else the device
 *            finds it again once the ring runs.
 * Locked     the handler holds a lock that submitters take too, from
 *            taking the completion to the end.
 * Claim      handler and timeout decide under a lock who has the
 *            request; the loser leaves it alone.
 * Announce   the handler says "finished" as its "last" access to the
 *            submitter's frame, or "first".
 * Detach     "free": interrupts off, memory freed; "drain": first waits
 *            until no slot is taken; "fail": stops the device, turns
 *            interrupts off, finishes what is left with an error, waits
 *            for the submitters, frees.
 * MayDie     the device may stop answering for good.
 *
 * Checked: nobody uses a frame, buffer or driver memory that is gone,
 * the device neither (Safe); no request gets the result of another
 * (Right); all submitters return and detach ends (Ends).
 *
 * Not modelled: the contents of rings and phase bits, more than one
 * queue, memory order (a step is atomic and seen at once), retries of a
 * failed request, a "stop" that the device ignores.
 *
 * ReqLife_nvme: nvme_poll; ReqLife_xhci: xhci_abort_command;
 * ReqLife_ata: ata_timeout with ata_kill_active; ReqLife_ldvirtio: the
 * detach of ld_virtio(4).
 *
 * Kept outside the tree, to fail: nvme with GiveUp "free", with
 * Announce "first", without Claim; xhci without IgnoreStop, without
 * Clear, with Detach "free"; ldvirtio with Detach "free", and with
 * "drain" when the device may die; ata without its timeout.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS Reqs, Slots, Timeout, GiveUp, LateEvent, Fresh, StopEvent,
          IgnoreStop, Clear, Locked, Claim, Announce, Detach,
          MayDie

(* --algorithm ReqLife
variables
    owner = [s \in Slots |-> 0],    \* who has the slot, 0: free
    used = {},                      \* slots used so far
    cookie = [s \in Slots |-> 0],   \* the handler's way to the request
    claimed = [s \in Slots |-> 0],
    frame = [r \in Reqs |-> FALSE], \* the submitter's stack frame
    buf = [r \in Reqs |-> FALSE],   \* the memory the device uses
    fin = [r \in Reqs |-> FALSE],
    res = [r \in Reqs |-> "none"],
    inflight = {},                  \* <<slot, request>> at the device
    stale = {},                     \* abandoned, still in the ring
    cq = {},                        \* completions: <<slot, request>>
    running = TRUE,                 \* the device was not stopped
    alive = TRUE,                   \* the device answers
    intr = TRUE, busy = FALSE,      \* established; a handler runs
    softc = TRUE,                   \* the driver's memory
    dying = FALSE,
    bad = FALSE;

define
    Safe == ~bad
    Right == \A r \in Reqs : res[r] # "other"
    Ends == <>((\A r \in Reqs : pc[r] = "Done") /\ pc[103] = "Done")
end define;

fair process client \in Reqs
variables sl = 0;
begin
C1: await ~(Locked /\ busy);
    await dying \/ \E s \in Slots : owner[s] = 0 /\ (Fresh => s \notin used);
    if dying then
        goto Done;
    else
        with s \in {x \in Slots : owner[x] = 0 /\ (Fresh => x \notin used)} do
            sl := s;
            owner[s] := self;
            cookie[s] := self;
            claimed[s] := 0;
            used := used \cup {s};
        end with;
        frame[self] := TRUE;
        buf[self] := TRUE;
    end if;
C2: if ~softc then
        bad := TRUE;
    elsif running then
        inflight := inflight \cup {<<sl, self>>}
            \cup {x \in stale : x[1] # sl};
        stale := {};
    elsif ~fin[self] then           \* refused: the device was stopped
        res[self] := "err";
        fin[self] := TRUE;
        cookie[sl] := 0;
    end if;
C3: either
        await fin[self];
        \* a slot found empty by detach was given back there
        if owner[sl] = self then
            owner[sl] := 0;
        end if;
        frame[self] := FALSE;
        buf[self] := FALSE;
    or
        await Timeout /\ ~fin[self];
        await ~(Claim /\ claimed[sl] = self) /\ ~(Locked /\ busy);
        if GiveUp = "free" then
            \* the cookie is left behind
            owner[sl] := 0;
            frame[self] := FALSE;
            buf[self] := FALSE;
        elsif GiveUp = "keep" then
            cookie[sl] := 0;
            frame[self] := FALSE;
        else
            if ~Clear then
                stale := stale \cup {<<sl, self>>};
            end if;
            cq := (IF LateEvent THEN cq ELSE cq \ {<<sl, self>>})
                \cup (IF StopEvent
                      THEN {<<s, 0>> : s \in Slots \ {sl}} ELSE {});
            inflight := inflight \ {<<sl, self>>};
            owner[sl] := 0;
            cookie[sl] := 0;
            frame[self] := FALSE;
            buf[self] := FALSE;
        end if;
    end either;
end process;

fair process device = 101
variables cur = <<0, 0>>;
begin
V1: while running /\ alive do
        either
            await inflight # {};
            with x \in inflight do      \* DMA, then the completion
                if ~buf[x[2]] \/ ~softc then
                    bad := TRUE;
                end if;
                inflight := inflight \ {x};
                cq := cq \cup {x};
            end with;
        or
            await MayDie;
            alive := FALSE;
        or
            await ~running;
        end either;
    end while;
end process;

fair process handler = 102
variables ev = <<0, 0>>, hr = 0;
begin
H1: while TRUE do
        await intr /\ cq # {};
        with x \in cq do
            ev := x;
            cq := cq \ {x};
        end with;
        busy := TRUE;
H2:     if ~softc then
            bad := TRUE;
        end if;
        hr := IF ev[2] = 0 /\ IgnoreStop THEN 0 ELSE cookie[ev[1]];
        if hr = 0 then
            \* given up: now slot and buffer are free
            if GiveUp = "keep" /\ owner[ev[1]] = ev[2] /\ ev[2] # 0 then
                owner[ev[1]] := 0;
                buf[ev[2]] := FALSE;
            end if;
        elsif Claim then
            claimed[ev[1]] := hr;
        end if;
H3:     if hr # 0 then
            if ~frame[hr] then
                bad := TRUE;
            end if;
            res[hr] := IF hr = ev[2] THEN "own" ELSE "other";
            if Announce = "first" then
                fin[hr] := TRUE;
            end if;
H4:         if ~frame[hr] then
                bad := TRUE;
            end if;
            fin[hr] := TRUE;
        end if;
H5:     busy := FALSE;
        hr := 0;
        ev := <<0, 0>>;
    end while;
end process;

fair process detach = 103
begin
D1: dying := TRUE;                  \* at any time
D2: if Detach = "drain" then
        await \A s \in Slots : owner[s] = 0;
    elsif Detach = "fail" then
        running := FALSE;
        inflight := {};
    end if;
D3: await ~busy;
    intr := FALSE;
D4: if Detach = "fail" then
        res := [q \in Reqs |-> IF ~fin[q] /\ \E s \in Slots : cookie[s] = q
                               THEN "err" ELSE res[q]];
        fin := [q \in Reqs |-> fin[q] \/ \E s \in Slots : cookie[s] = q];
        \* slots of requests that were given up
        buf := [q \in Reqs |-> buf[q] /\
            ~\E s \in Slots : owner[s] = q /\ cookie[s] = 0 /\ ~frame[q]];
        owner := [s \in Slots |->
            IF owner[s] # 0 /\ cookie[s] = 0 /\ ~frame[owner[s]]
            THEN 0 ELSE owner[s]];
D5:     await \A s \in Slots : owner[s] = 0;
    end if;
D6: softc := FALSE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES owner, used, cookie, claimed, frame, buf, fin, res, inflight, stale, 
          cq, running, alive, intr, busy, softc, dying, bad, pc

(* define statement *)
Safe == ~bad
Right == \A r \in Reqs : res[r] # "other"
Ends == <>((\A r \in Reqs : pc[r] = "Done") /\ pc[103] = "Done")

VARIABLES sl, cur, ev, hr

vars == << owner, used, cookie, claimed, frame, buf, fin, res, inflight, 
           stale, cq, running, alive, intr, busy, softc, dying, bad, pc, sl, 
           cur, ev, hr >>

ProcSet == (Reqs) \cup {101} \cup {102} \cup {103}

Init == (* Global variables *)
        /\ owner = [s \in Slots |-> 0]
        /\ used = {}
        /\ cookie = [s \in Slots |-> 0]
        /\ claimed = [s \in Slots |-> 0]
        /\ frame = [r \in Reqs |-> FALSE]
        /\ buf = [r \in Reqs |-> FALSE]
        /\ fin = [r \in Reqs |-> FALSE]
        /\ res = [r \in Reqs |-> "none"]
        /\ inflight = {}
        /\ stale = {}
        /\ cq = {}
        /\ running = TRUE
        /\ alive = TRUE
        /\ intr = TRUE
        /\ busy = FALSE
        /\ softc = TRUE
        /\ dying = FALSE
        /\ bad = FALSE
        (* Process client *)
        /\ sl = [self \in Reqs |-> 0]
        (* Process device *)
        /\ cur = <<0, 0>>
        (* Process handler *)
        /\ ev = <<0, 0>>
        /\ hr = 0
        /\ pc = [self \in ProcSet |-> CASE self \in Reqs -> "C1"
                                        [] self = 101 -> "V1"
                                        [] self = 102 -> "H1"
                                        [] self = 103 -> "D1"]

C1(self) == /\ pc[self] = "C1"
            /\ ~(Locked /\ busy)
            /\ dying \/ \E s \in Slots : owner[s] = 0 /\ (Fresh => s \notin used)
            /\ IF dying
                  THEN /\ pc' = [pc EXCEPT ![self] = "Done"]
                       /\ UNCHANGED << owner, used, cookie, claimed, frame, 
                                       buf, sl >>
                  ELSE /\ \E s \in {x \in Slots : owner[x] = 0 /\ (Fresh => x \notin used)}:
                            /\ sl' = [sl EXCEPT ![self] = s]
                            /\ owner' = [owner EXCEPT ![s] = self]
                            /\ cookie' = [cookie EXCEPT ![s] = self]
                            /\ claimed' = [claimed EXCEPT ![s] = 0]
                            /\ used' = (used \cup {s})
                       /\ frame' = [frame EXCEPT ![self] = TRUE]
                       /\ buf' = [buf EXCEPT ![self] = TRUE]
                       /\ pc' = [pc EXCEPT ![self] = "C2"]
            /\ UNCHANGED << fin, res, inflight, stale, cq, running, alive, 
                            intr, busy, softc, dying, bad, cur, ev, hr >>

C2(self) == /\ pc[self] = "C2"
            /\ IF ~softc
                  THEN /\ bad' = TRUE
                       /\ UNCHANGED << cookie, fin, res, inflight, stale >>
                  ELSE /\ IF running
                             THEN /\ inflight' = (        inflight \cup {<<sl[self], self>>}
                                                  \cup {x \in stale : x[1] # sl[self]})
                                  /\ stale' = {}
                                  /\ UNCHANGED << cookie, fin, res >>
                             ELSE /\ IF ~fin[self]
                                        THEN /\ res' = [res EXCEPT ![self] = "err"]
                                             /\ fin' = [fin EXCEPT ![self] = TRUE]
                                             /\ cookie' = [cookie EXCEPT ![sl[self]] = 0]
                                        ELSE /\ TRUE
                                             /\ UNCHANGED << cookie, fin, res >>
                                  /\ UNCHANGED << inflight, stale >>
                       /\ bad' = bad
            /\ pc' = [pc EXCEPT ![self] = "C3"]
            /\ UNCHANGED << owner, used, claimed, frame, buf, cq, running, 
                            alive, intr, busy, softc, dying, sl, cur, ev, hr >>

C3(self) == /\ pc[self] = "C3"
            /\ \/ /\ fin[self]
                  /\ IF owner[sl[self]] = self
                        THEN /\ owner' = [owner EXCEPT ![sl[self]] = 0]
                        ELSE /\ TRUE
                             /\ owner' = owner
                  /\ frame' = [frame EXCEPT ![self] = FALSE]
                  /\ buf' = [buf EXCEPT ![self] = FALSE]
                  /\ UNCHANGED <<cookie, inflight, stale, cq>>
               \/ /\ Timeout /\ ~fin[self]
                  /\ ~(Claim /\ claimed[sl[self]] = self) /\ ~(Locked /\ busy)
                  /\ IF GiveUp = "free"
                        THEN /\ owner' = [owner EXCEPT ![sl[self]] = 0]
                             /\ frame' = [frame EXCEPT ![self] = FALSE]
                             /\ buf' = [buf EXCEPT ![self] = FALSE]
                             /\ UNCHANGED << cookie, inflight, stale, cq >>
                        ELSE /\ IF GiveUp = "keep"
                                   THEN /\ cookie' = [cookie EXCEPT ![sl[self]] = 0]
                                        /\ frame' = [frame EXCEPT ![self] = FALSE]
                                        /\ UNCHANGED << owner, buf, inflight, 
                                                        stale, cq >>
                                   ELSE /\ IF ~Clear
                                              THEN /\ stale' = (stale \cup {<<sl[self], self>>})
                                              ELSE /\ TRUE
                                                   /\ stale' = stale
                                        /\ cq' =   (IF LateEvent THEN cq ELSE cq \ {<<sl[self], self>>})
                                                 \cup (IF StopEvent
                                                       THEN {<<s, 0>> : s \in Slots \ {sl[self]}} ELSE {})
                                        /\ inflight' = inflight \ {<<sl[self], self>>}
                                        /\ owner' = [owner EXCEPT ![sl[self]] = 0]
                                        /\ cookie' = [cookie EXCEPT ![sl[self]] = 0]
                                        /\ frame' = [frame EXCEPT ![self] = FALSE]
                                        /\ buf' = [buf EXCEPT ![self] = FALSE]
            /\ pc' = [pc EXCEPT ![self] = "Done"]
            /\ UNCHANGED << used, claimed, fin, res, running, alive, intr, 
                            busy, softc, dying, bad, sl, cur, ev, hr >>

client(self) == C1(self) \/ C2(self) \/ C3(self)

V1 == /\ pc[101] = "V1"
      /\ IF running /\ alive
            THEN /\ \/ /\ inflight # {}
                       /\ \E x \in inflight:
                            /\ IF ~buf[x[2]] \/ ~softc
                                  THEN /\ bad' = TRUE
                                  ELSE /\ TRUE
                                       /\ bad' = bad
                            /\ inflight' = inflight \ {x}
                            /\ cq' = (cq \cup {x})
                       /\ alive' = alive
                    \/ /\ MayDie
                       /\ alive' = FALSE
                       /\ UNCHANGED <<inflight, cq, bad>>
                    \/ /\ ~running
                       /\ UNCHANGED <<inflight, cq, alive, bad>>
                 /\ pc' = [pc EXCEPT ![101] = "V1"]
            ELSE /\ pc' = [pc EXCEPT ![101] = "Done"]
                 /\ UNCHANGED << inflight, cq, alive, bad >>
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      stale, running, intr, busy, softc, dying, sl, cur, ev, 
                      hr >>

device == V1

H1 == /\ pc[102] = "H1"
      /\ intr /\ cq # {}
      /\ \E x \in cq:
           /\ ev' = x
           /\ cq' = cq \ {x}
      /\ busy' = TRUE
      /\ pc' = [pc EXCEPT ![102] = "H2"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      inflight, stale, running, alive, intr, softc, dying, bad, 
                      sl, cur, hr >>

H2 == /\ pc[102] = "H2"
      /\ IF ~softc
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ hr' = (IF ev[2] = 0 /\ IgnoreStop THEN 0 ELSE cookie[ev[1]])
      /\ IF hr' = 0
            THEN /\ IF GiveUp = "keep" /\ owner[ev[1]] = ev[2] /\ ev[2] # 0
                       THEN /\ owner' = [owner EXCEPT ![ev[1]] = 0]
                            /\ buf' = [buf EXCEPT ![ev[2]] = FALSE]
                       ELSE /\ TRUE
                            /\ UNCHANGED << owner, buf >>
                 /\ UNCHANGED claimed
            ELSE /\ IF Claim
                       THEN /\ claimed' = [claimed EXCEPT ![ev[1]] = hr']
                       ELSE /\ TRUE
                            /\ UNCHANGED claimed
                 /\ UNCHANGED << owner, buf >>
      /\ pc' = [pc EXCEPT ![102] = "H3"]
      /\ UNCHANGED << used, cookie, frame, fin, res, inflight, stale, cq, 
                      running, alive, intr, busy, softc, dying, sl, cur, ev >>

H3 == /\ pc[102] = "H3"
      /\ IF hr # 0
            THEN /\ IF ~frame[hr]
                       THEN /\ bad' = TRUE
                       ELSE /\ TRUE
                            /\ bad' = bad
                 /\ res' = [res EXCEPT ![hr] = IF hr = ev[2] THEN "own" ELSE "other"]
                 /\ IF Announce = "first"
                       THEN /\ fin' = [fin EXCEPT ![hr] = TRUE]
                       ELSE /\ TRUE
                            /\ fin' = fin
                 /\ pc' = [pc EXCEPT ![102] = "H4"]
            ELSE /\ pc' = [pc EXCEPT ![102] = "H5"]
                 /\ UNCHANGED << fin, res, bad >>
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, inflight, 
                      stale, cq, running, alive, intr, busy, softc, dying, sl, 
                      cur, ev, hr >>

H4 == /\ pc[102] = "H4"
      /\ IF ~frame[hr]
            THEN /\ bad' = TRUE
            ELSE /\ TRUE
                 /\ bad' = bad
      /\ fin' = [fin EXCEPT ![hr] = TRUE]
      /\ pc' = [pc EXCEPT ![102] = "H5"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, res, inflight, 
                      stale, cq, running, alive, intr, busy, softc, dying, sl, 
                      cur, ev, hr >>

H5 == /\ pc[102] = "H5"
      /\ busy' = FALSE
      /\ hr' = 0
      /\ ev' = <<0, 0>>
      /\ pc' = [pc EXCEPT ![102] = "H1"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      inflight, stale, cq, running, alive, intr, softc, dying, 
                      bad, sl, cur >>

handler == H1 \/ H2 \/ H3 \/ H4 \/ H5

D1 == /\ pc[103] = "D1"
      /\ dying' = TRUE
      /\ pc' = [pc EXCEPT ![103] = "D2"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      inflight, stale, cq, running, alive, intr, busy, softc, 
                      bad, sl, cur, ev, hr >>

D2 == /\ pc[103] = "D2"
      /\ IF Detach = "drain"
            THEN /\ \A s \in Slots : owner[s] = 0
                 /\ UNCHANGED << inflight, running >>
            ELSE /\ IF Detach = "fail"
                       THEN /\ running' = FALSE
                            /\ inflight' = {}
                       ELSE /\ TRUE
                            /\ UNCHANGED << inflight, running >>
      /\ pc' = [pc EXCEPT ![103] = "D3"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      stale, cq, alive, intr, busy, softc, dying, bad, sl, cur, 
                      ev, hr >>

D3 == /\ pc[103] = "D3"
      /\ ~busy
      /\ intr' = FALSE
      /\ pc' = [pc EXCEPT ![103] = "D4"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      inflight, stale, cq, running, alive, busy, softc, dying, 
                      bad, sl, cur, ev, hr >>

D4 == /\ pc[103] = "D4"
      /\ IF Detach = "fail"
            THEN /\ res' = [q \in Reqs |-> IF ~fin[q] /\ \E s \in Slots : cookie[s] = q
                                           THEN "err" ELSE res[q]]
                 /\ fin' = [q \in Reqs |-> fin[q] \/ \E s \in Slots : cookie[s] = q]
                 /\ buf' =    [q \in Reqs |-> buf[q] /\
                           ~\E s \in Slots : owner[s] = q /\ cookie[s] = 0 /\ ~frame[q]]
                 /\ owner' =      [s \in Slots |->
                             IF owner[s] # 0 /\ cookie[s] = 0 /\ ~frame[owner[s]]
                             THEN 0 ELSE owner[s]]
                 /\ pc' = [pc EXCEPT ![103] = "D5"]
            ELSE /\ pc' = [pc EXCEPT ![103] = "D6"]
                 /\ UNCHANGED << owner, buf, fin, res >>
      /\ UNCHANGED << used, cookie, claimed, frame, inflight, stale, cq, 
                      running, alive, intr, busy, softc, dying, bad, sl, cur, 
                      ev, hr >>

D5 == /\ pc[103] = "D5"
      /\ \A s \in Slots : owner[s] = 0
      /\ pc' = [pc EXCEPT ![103] = "D6"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      inflight, stale, cq, running, alive, intr, busy, softc, 
                      dying, bad, sl, cur, ev, hr >>

D6 == /\ pc[103] = "D6"
      /\ softc' = FALSE
      /\ pc' = [pc EXCEPT ![103] = "Done"]
      /\ UNCHANGED << owner, used, cookie, claimed, frame, buf, fin, res, 
                      inflight, stale, cq, running, alive, intr, busy, dying, 
                      bad, sl, cur, ev, hr >>

detach == D1 \/ D2 \/ D3 \/ D4 \/ D5 \/ D6

(* Allow infinite stuttering to prevent deadlock on termination. *)
Terminating == /\ \A self \in ProcSet: pc[self] = "Done"
               /\ UNCHANGED vars

Next == device \/ handler \/ detach
           \/ (\E self \in Reqs: client(self))
           \/ Terminating

Spec == /\ Init /\ [][Next]_vars
        /\ \A self \in Reqs : WF_vars(client(self))
        /\ WF_vars(device)
        /\ WF_vars(handler)
        /\ WF_vars(detach)

Termination == <>(\A self \in ProcSet: pc[self] = "Done")

\* END TRANSLATION
=============================================================================
