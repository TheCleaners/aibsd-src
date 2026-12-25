----------------------------- MODULE WapblError -----------------------------
(*
 * $NetBSD$
 *
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Write errors in the journal of WAPBL (sys/kern/vfs_wapbl.c), and a
 * crash at any time.
 *
 * Every transaction changes metadata blocks 1 and 2 to its number, and
 * from the second on the metadata does not refer to block d any more
 * (a file was removed).  wapbl_flush writes the changed blocks into the
 * log (two buffers), then the header with the new head; then the blocks
 * are written home (wapbl_biodone).  The tail moves when all blocks are
 * home.  The log has four slots.
 *
 * Any write may fail; a failed header write may have reached the disk
 * nevertheless.
 *
 * AllErrors  a flush sees the error of either buffer; else only that of
 *            the last (wapbl_buffered_flush).
 * StopMeta   after a block could not be written home the tail stays and
 *            no transaction follows; else nobody looks unless
 *            wapbl_truncate has to wait.
 * StopFlush  nothing is written to the log after a flush that failed;
 *            else it is tried again, with one more change in it.
 * KeepDealloc the blocks to free stay registered until the commit; else
 *            a flush that fails has forgotten them, and d is free in the
 *            block map while the metadata on disk refers to it.
 *
 * Checked in every state, as if the machine crashed there (Safe): the
 * log replays valid records only, blocks 1 and 2 come out of the same
 * transaction, not older than the last one reported committed; and if
 * that transaction refers to d, d was not given to another file.
 *
 * Not modelled: revocation and inode records, the generations of the
 * two header copies, unmount, reads of a block whose write failed, a
 * cache flush that fails, a flush whose second try frees a block twice
 * (snapshots).  wapbl_begin refuses changes when the log is dead; here
 * the other file may still get d then, which is stricter.
 *
 * Kept outside the tree, to fail: each of the four constants FALSE.
 *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS MaxTx, AllErrors, StopMeta, StopFlush, KeepDealloc

Blocks == {1, 2}
Slots == 0..3
Junk == [b |-> 0, v |-> 0]

(* --algorithm WapblError
variables
    home = [b \in Blocks |-> 1],
    log = [s \in Slots |-> Junk],
    dtail = 0, dlen = 0,            \* the header on disk
    tail = 0, len = 0,              \* the same in memory
    v = 1,                          \* the transaction being made
    acked = 1,                      \* the last one reported committed
    dirty = {},                     \* committed, not yet written home
    werr = FALSE,                   \* a block could not be written home
    dead = FALSE,                   \* the journal takes nothing more
    dfree = FALSE, dused = FALSE;   \* d is free in the map; given away

define
    \* The value of block b after a replay.
    Idx(b) == {i \in 0..3 : i < dlen /\ log[(dtail + i) % 4].b = b}
    Rec(b) == IF Idx(b) = {} THEN home[b]
              ELSE log[(dtail + (CHOOSE i \in Idx(b) :
                         \A j \in Idx(b) : j <= i)) % 4].v
    Safe == /\ \A i \in 0..3 : i < dlen => log[(dtail + i) % 4] # Junk
            /\ Rec(1) = Rec(2)
            /\ Rec(1) >= acked
            /\ Rec(1) < 2 => ~dused
end define;

fair process flush = "flush"
variables e1 = FALSE, e2 = FALSE;
begin
F1: while v < MaxTx /\ ~dead do
        v := v + 1;
F2:     if StopMeta /\ werr then
            dead := TRUE;
            goto F1;
        end if;
        \* wapbl_truncate: move the tail, if all is home or if needed
F3:     either
            await dirty = {} /\ len # 0;
            if StopMeta /\ werr then
                dead := TRUE;
                goto F1;
            else
                tail := (tail + len) % 4;
                len := 0;
                dtail := tail;
                dlen := 0;
            end if;
        or
            await len <= 2;
        end either;
F4:     either
            log[(tail + len) % 4] := [b |-> 1, v |-> v];
            e1 := FALSE;
        or
            log[(tail + len) % 4] := Junk;
            e1 := TRUE;
        end either;
F5:     either
            log[(tail + len + 1) % 4] := [b |-> 2, v |-> v];
            e2 := FALSE;
        or
            log[(tail + len + 1) % 4] := Junk;
            e2 := TRUE;
        end either;
F6:     if e2 \/ (AllErrors /\ e1) then
            if ~KeepDealloc then
                dfree := TRUE;
            end if;
            if StopFlush then
                dead := TRUE;
            end if;
            goto F1;
        end if;
F7:     either
            len := len + 2;             \* committed
            dtail := tail;
            dlen := len;
            acked := v;
            dirty := Blocks;
            dfree := TRUE;
        or
            either                      \* reported failed, but written
                dtail := tail;
                dlen := len + 2;
            or
                skip;
            end either;
            if StopFlush then
                dead := TRUE;
            end if;
            if ~KeepDealloc then
                dfree := TRUE;
            end if;
        end either;
    end while;
end process;

\* Writes the buffers home.  A buffer changed again by a transaction in
\* the making waits for its commit: the value is that of the last commit.
fair process writeback = "writeback"
begin
W1: while TRUE do
        with b \in dirty do
            dirty := dirty \ {b};
            either
                home[b] := acked;
            or
                werr := TRUE;
            end either;
        end with;
    end while;
end process;

\* Another file gets a block that is free in the map, and writes to it.
fair process writer = "writer"
begin
A1: await dfree;
    dused := TRUE;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES home, log, dtail, dlen, tail, len, v, acked, dirty, werr, dead, 
          dfree, dused, pc

(* define statement *)
Idx(b) == {i \in 0..3 : i < dlen /\ log[(dtail + i) % 4].b = b}
Rec(b) == IF Idx(b) = {} THEN home[b]
          ELSE log[(dtail + (CHOOSE i \in Idx(b) :
                     \A j \in Idx(b) : j <= i)) % 4].v
Safe == /\ \A i \in 0..3 : i < dlen => log[(dtail + i) % 4] # Junk
        /\ Rec(1) = Rec(2)
        /\ Rec(1) >= acked
        /\ Rec(1) < 2 => ~dused

VARIABLES e1, e2

vars == << home, log, dtail, dlen, tail, len, v, acked, dirty, werr, dead, 
           dfree, dused, pc, e1, e2 >>

ProcSet == {"flush"} \cup {"writeback"} \cup {"writer"}

Init == (* Global variables *)
        /\ home = [b \in Blocks |-> 1]
        /\ log = [s \in Slots |-> Junk]
        /\ dtail = 0
        /\ dlen = 0
        /\ tail = 0
        /\ len = 0
        /\ v = 1
        /\ acked = 1
        /\ dirty = {}
        /\ werr = FALSE
        /\ dead = FALSE
        /\ dfree = FALSE
        /\ dused = FALSE
        (* Process flush *)
        /\ e1 = FALSE
        /\ e2 = FALSE
        /\ pc = [self \in ProcSet |-> CASE self = "flush" -> "F1"
                                        [] self = "writeback" -> "W1"
                                        [] self = "writer" -> "A1"]

F1 == /\ pc["flush"] = "F1"
      /\ IF v < MaxTx /\ ~dead
            THEN /\ v' = v + 1
                 /\ pc' = [pc EXCEPT !["flush"] = "F2"]
            ELSE /\ pc' = [pc EXCEPT !["flush"] = "Done"]
                 /\ v' = v
      /\ UNCHANGED << home, log, dtail, dlen, tail, len, acked, dirty, werr, 
                      dead, dfree, dused, e1, e2 >>

F2 == /\ pc["flush"] = "F2"
      /\ IF StopMeta /\ werr
            THEN /\ dead' = TRUE
                 /\ pc' = [pc EXCEPT !["flush"] = "F1"]
            ELSE /\ pc' = [pc EXCEPT !["flush"] = "F3"]
                 /\ dead' = dead
      /\ UNCHANGED << home, log, dtail, dlen, tail, len, v, acked, dirty, werr, 
                      dfree, dused, e1, e2 >>

F3 == /\ pc["flush"] = "F3"
      /\ \/ /\ dirty = {} /\ len # 0
            /\ IF StopMeta /\ werr
                  THEN /\ dead' = TRUE
                       /\ pc' = [pc EXCEPT !["flush"] = "F1"]
                       /\ UNCHANGED << dtail, dlen, tail, len >>
                  ELSE /\ tail' = (tail + len) % 4
                       /\ len' = 0
                       /\ dtail' = tail'
                       /\ dlen' = 0
                       /\ pc' = [pc EXCEPT !["flush"] = "F4"]
                       /\ dead' = dead
         \/ /\ len <= 2
            /\ pc' = [pc EXCEPT !["flush"] = "F4"]
            /\ UNCHANGED <<dtail, dlen, tail, len, dead>>
      /\ UNCHANGED << home, log, v, acked, dirty, werr, dfree, dused, e1, e2 >>

F4 == /\ pc["flush"] = "F4"
      /\ \/ /\ log' = [log EXCEPT ![(tail + len) % 4] = [b |-> 1, v |-> v]]
            /\ e1' = FALSE
         \/ /\ log' = [log EXCEPT ![(tail + len) % 4] = Junk]
            /\ e1' = TRUE
      /\ pc' = [pc EXCEPT !["flush"] = "F5"]
      /\ UNCHANGED << home, dtail, dlen, tail, len, v, acked, dirty, werr, 
                      dead, dfree, dused, e2 >>

F5 == /\ pc["flush"] = "F5"
      /\ \/ /\ log' = [log EXCEPT ![(tail + len + 1) % 4] = [b |-> 2, v |-> v]]
            /\ e2' = FALSE
         \/ /\ log' = [log EXCEPT ![(tail + len + 1) % 4] = Junk]
            /\ e2' = TRUE
      /\ pc' = [pc EXCEPT !["flush"] = "F6"]
      /\ UNCHANGED << home, dtail, dlen, tail, len, v, acked, dirty, werr, 
                      dead, dfree, dused, e1 >>

F6 == /\ pc["flush"] = "F6"
      /\ IF e2 \/ (AllErrors /\ e1)
            THEN /\ IF ~KeepDealloc
                       THEN /\ dfree' = TRUE
                       ELSE /\ TRUE
                            /\ dfree' = dfree
                 /\ IF StopFlush
                       THEN /\ dead' = TRUE
                       ELSE /\ TRUE
                            /\ dead' = dead
                 /\ pc' = [pc EXCEPT !["flush"] = "F1"]
            ELSE /\ pc' = [pc EXCEPT !["flush"] = "F7"]
                 /\ UNCHANGED << dead, dfree >>
      /\ UNCHANGED << home, log, dtail, dlen, tail, len, v, acked, dirty, werr, 
                      dused, e1, e2 >>

F7 == /\ pc["flush"] = "F7"
      /\ \/ /\ len' = len + 2
            /\ dtail' = tail
            /\ dlen' = len'
            /\ acked' = v
            /\ dirty' = Blocks
            /\ dfree' = TRUE
            /\ dead' = dead
         \/ /\ \/ /\ dtail' = tail
                  /\ dlen' = len + 2
               \/ /\ TRUE
                  /\ UNCHANGED <<dtail, dlen>>
            /\ IF StopFlush
                  THEN /\ dead' = TRUE
                  ELSE /\ TRUE
                       /\ dead' = dead
            /\ IF ~KeepDealloc
                  THEN /\ dfree' = TRUE
                  ELSE /\ TRUE
                       /\ dfree' = dfree
            /\ UNCHANGED <<len, acked, dirty>>
      /\ pc' = [pc EXCEPT !["flush"] = "F1"]
      /\ UNCHANGED << home, log, tail, v, werr, dused, e1, e2 >>

flush == F1 \/ F2 \/ F3 \/ F4 \/ F5 \/ F6 \/ F7

W1 == /\ pc["writeback"] = "W1"
      /\ \E b \in dirty:
           /\ dirty' = dirty \ {b}
           /\ \/ /\ home' = [home EXCEPT ![b] = acked]
                 /\ werr' = werr
              \/ /\ werr' = TRUE
                 /\ home' = home
      /\ pc' = [pc EXCEPT !["writeback"] = "W1"]
      /\ UNCHANGED << log, dtail, dlen, tail, len, v, acked, dead, dfree, 
                      dused, e1, e2 >>

writeback == W1

A1 == /\ pc["writer"] = "A1"
      /\ dfree
      /\ dused' = TRUE
      /\ pc' = [pc EXCEPT !["writer"] = "Done"]
      /\ UNCHANGED << home, log, dtail, dlen, tail, len, v, acked, dirty, werr, 
                      dead, dfree, e1, e2 >>

writer == A1

Next == flush \/ writeback \/ writer

Spec == /\ Init /\ [][Next]_vars
        /\ WF_vars(flush)
        /\ WF_vars(writeback)
        /\ WF_vars(writer)

\* END TRANSLATION
=============================================================================
