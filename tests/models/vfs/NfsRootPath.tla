---------------------------- MODULE NfsRootPath ----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The path of a diskless root (sys/nfs/nfs_bootroot.c): the interface
 * that reaches the NFS server is lost when it detaches and taken back
 * when an interface with its link address attaches again.
 *
 * The code:
 * - nfs_bootroot_ifhook, PFIL_IFNET_ATTACH: runs in if_initialize(),
 *   before the interface has an index or a link address; if the path is
 *   lost it schedules a look (Kick);
 * - if_detach(): deactivates the interface and clears its index slot
 *   (D1), and later runs the PFIL_IFNET_DETACH hook, which under
 *   nbr.lock drops the path if it is this interface and schedules a
 *   look (D2);
 * - nfs_bootroot_work: a look (W1, nfs_bootroot_find: an attached
 *   interface with the link address, if any); if none, it schedules the
 *   next look (Rescan); else it sets the interface up, unlocked (W2),
 *   and takes it under nbr.lock if the path is still lost and the
 *   interface is still attached (W3, nfs_bootroot_take /
 *   nfs_bootroot_present).
 *
 * Instances 1..N of the interface come and go one after another; the
 * first carries the root at the start; the last stays.  Checked:
 * - the path is never an interface that is gone and whose detach hook
 *   has run (Consistent);
 * - the root ends on the last instance (Ends).
 *
 * NfsRootPath.cfg is the code (both TRUE).  Kept outside the tree, to
 * fail: a take that does not look at the interface again under the lock
 * (Present = FALSE): it takes an interface whose detach hook has run,
 * and the path stays on a gone interface; a look that finds nothing and
 * does not schedule the next (Rescan = FALSE): an attach whose link
 * address is not there yet when the look runs is never found.
 *
 * Not modelled: the address setup itself (W2 is one step); userland
 * configuring the interface (the take only changes which interface is
 * the path); policies taking another interface.
 *)
EXTENDS Naturals, TLC

CONSTANTS Present,  \* W3 looks at the interface under nbr.lock
          Rescan,   \* a look that finds nothing schedules the next
          N         \* interface instances

(* --algorithm NfsRootPath
variables
    \* "none" "init" (no index or link address yet) "up" "deact" "gone"
    inst = [x \in 1..N |-> IF x = 1 THEN "up" ELSE "none"],
    path = 1,           \* nbr.ifindex: the instance carrying the root, 0
    kick = FALSE;       \* a look is scheduled (callout, workqueue)

define
    Consistent == path # 0 => inst[path] \in {"up", "deact"}
    Ends == <>[](path = N)
end define;

fair process driver = "driver"
variables k = 1;
begin
D0: while k <= N do
        if k > 1 then
DA:         inst[k] := "init";
            if path = 0 then
                kick := TRUE;           \* the attach hook
            end if;
DU:         inst[k] := "up";            \* index and link address set
        end if;
DC:     if k < N then
D1:         inst[k] := "deact";         \* if_deactivate, index slot cleared
D2:         if path = k then            \* the detach hook, nbr.lock
                path := 0;
                kick := TRUE;
            end if;
            inst[k] := "gone";
        end if;
DN:     k := k + 1;
    end while;
end process;

fair process worker = "worker"
variables f = 0;
begin
W0: while TRUE do
        await kick;
        kick := FALSE;
W1:     if path = 0 then
            if \E j \in 1..N : inst[j] = "up" then
                f := CHOOSE j \in 1..N : inst[j] = "up";
            else
                f := 0;
                if Rescan then
                    kick := TRUE;       \* the next look
                end if;
            end if;
        else
            f := 0;
        end if;
W2:     if f # 0 then
            skip;                       \* set up, unlocked
W3:         if path = 0 /\ (~Present \/ inst[f] = "up") then
                path := f;
            elsif path = 0 then
                kick := TRUE;           \* gone again: look again
            end if;
        end if;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION (chksum(pcal) = "5375c1" /\ chksum(tla) = "360ed45e")
VARIABLES inst, path, kick, pc

(* define statement *)
Consistent == path # 0 => inst[path] \in {"up", "deact"}
Ends == <>[](path = N)

VARIABLES k, f

vars == << inst, path, kick, pc, k, f >>

ProcSet == {"driver"} \cup {"worker"}

Init == (* Global variables *)
        /\ inst = [x \in 1..N |-> IF x = 1 THEN "up" ELSE "none"]
        /\ path = 1
        /\ kick = FALSE
        (* Process driver *)
        /\ k = 1
        (* Process worker *)
        /\ f = 0
        /\ pc = [self \in ProcSet |-> CASE self = "driver" -> "D0"
                                        [] self = "worker" -> "W0"]

D0 == /\ pc["driver"] = "D0"
      /\ IF k <= N
            THEN /\ IF k > 1
                       THEN /\ pc' = [pc EXCEPT !["driver"] = "DA"]
                       ELSE /\ pc' = [pc EXCEPT !["driver"] = "DC"]
            ELSE /\ pc' = [pc EXCEPT !["driver"] = "Done"]
      /\ UNCHANGED << inst, path, kick, k, f >>

DC == /\ pc["driver"] = "DC"
      /\ IF k < N
            THEN /\ pc' = [pc EXCEPT !["driver"] = "D1"]
            ELSE /\ pc' = [pc EXCEPT !["driver"] = "DN"]
      /\ UNCHANGED << inst, path, kick, k, f >>

D1 == /\ pc["driver"] = "D1"
      /\ inst' = [inst EXCEPT ![k] = "deact"]
      /\ pc' = [pc EXCEPT !["driver"] = "D2"]
      /\ UNCHANGED << path, kick, k, f >>

D2 == /\ pc["driver"] = "D2"
      /\ IF path = k
            THEN /\ path' = 0
                 /\ kick' = TRUE
            ELSE /\ TRUE
                 /\ UNCHANGED << path, kick >>
      /\ inst' = [inst EXCEPT ![k] = "gone"]
      /\ pc' = [pc EXCEPT !["driver"] = "DN"]
      /\ UNCHANGED << k, f >>

DN == /\ pc["driver"] = "DN"
      /\ k' = k + 1
      /\ pc' = [pc EXCEPT !["driver"] = "D0"]
      /\ UNCHANGED << inst, path, kick, f >>

DA == /\ pc["driver"] = "DA"
      /\ inst' = [inst EXCEPT ![k] = "init"]
      /\ IF path = 0
            THEN /\ kick' = TRUE
            ELSE /\ TRUE
                 /\ kick' = kick
      /\ pc' = [pc EXCEPT !["driver"] = "DU"]
      /\ UNCHANGED << path, k, f >>

DU == /\ pc["driver"] = "DU"
      /\ inst' = [inst EXCEPT ![k] = "up"]
      /\ pc' = [pc EXCEPT !["driver"] = "DC"]
      /\ UNCHANGED << path, kick, k, f >>

driver == D0 \/ DC \/ D1 \/ D2 \/ DN \/ DA \/ DU

W0 == /\ pc["worker"] = "W0"
      /\ kick
      /\ kick' = FALSE
      /\ pc' = [pc EXCEPT !["worker"] = "W1"]
      /\ UNCHANGED << inst, path, k, f >>

W1 == /\ pc["worker"] = "W1"
      /\ IF path = 0
            THEN /\ IF \E j \in 1..N : inst[j] = "up"
                       THEN /\ f' = (CHOOSE j \in 1..N : inst[j] = "up")
                            /\ kick' = kick
                       ELSE /\ f' = 0
                            /\ IF Rescan
                                  THEN /\ kick' = TRUE
                                  ELSE /\ TRUE
                                       /\ kick' = kick
            ELSE /\ f' = 0
                 /\ kick' = kick
      /\ pc' = [pc EXCEPT !["worker"] = "W2"]
      /\ UNCHANGED << inst, path, k >>

W2 == /\ pc["worker"] = "W2"
      /\ IF f # 0
            THEN /\ TRUE
                 /\ pc' = [pc EXCEPT !["worker"] = "W3"]
            ELSE /\ pc' = [pc EXCEPT !["worker"] = "W0"]
      /\ UNCHANGED << inst, path, kick, k, f >>

W3 == /\ pc["worker"] = "W3"
      /\ IF path = 0 /\ (~Present \/ inst[f] = "up")
            THEN /\ path' = f
                 /\ kick' = kick
            ELSE /\ IF path = 0
                       THEN /\ kick' = TRUE
                       ELSE /\ TRUE
                            /\ kick' = kick
                 /\ path' = path
      /\ pc' = [pc EXCEPT !["worker"] = "W0"]
      /\ UNCHANGED << inst, k, f >>

worker == W0 \/ W1 \/ W2 \/ W3

Next == driver \/ worker

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(driver)
        /\ WF_vars(worker)

\* END TRANSLATION 
=============================================================================
