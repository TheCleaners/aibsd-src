---------------------------- MODULE HoldReplay ----------------------------
(*	$NetBSD$	*)

(*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *)

(*
 * A journalled file system on a disk that can reset under it and come
 * back: what has to be kept, and by whom, for the disk to hold a
 * consistent file system at every moment (sys/kern/vfs_wapbl.c, and
 * the layer that is to hold I/O while a disk is away).
 *
 * The disk has a write cache.  A write is acknowledged once it is in
 * the cache; the cache reaches the medium in any order at any time,
 * and wholly at a cache flush.  A reset may lose any part of the
 * cache, acknowledged or not.  The journal's commit
 * (wapbl_write_commit) rests on two flushes: the transaction's blocks
 * and all earlier metadata are on the medium before the commit header
 * is written, and the commit header is on the medium before the
 * transaction's metadata is written in place.
 *
 * A layer that only repeats the requests that were in flight when the
 * disk went away does not keep that: an acknowledged write lost with
 * the cache is not repeated, and the flush that follows succeeds over
 * what is left.  Two ways to keep it are told apart here.
 *
 * - The layer keeps every acknowledged write until a flush that
 *   covers it has succeeded, and writes them all again when the disk
 *   is back, before anything else (Hold = "shadow").  The file system
 *   above never learns of the reset.
 * - The layer repeats nothing but fails the first flush after a reset
 *   (Hold = "failflush"), and the journal answers by writing again
 *   what it still has -- the transaction's blocks or commit header,
 *   and, from its log, the metadata of every transaction it has
 *   committed and not yet given up -- and flushing again
 *   (Journal = "reapply").
 *
 * Checked, for every moment at which the machine could stop and the
 * log be replayed from the medium (Consistent): with c the newest
 * commit header on the medium,
 * - the blocks of every transaction that c still covers are on the
 *   medium (the log can be replayed);
 * - the metadata of every transaction that c has given up is on the
 *   medium (nothing is forgotten);
 * - no metadata of a transaction newer than c is on the medium
 *   (nothing is written ahead of its commit).
 *
 * The labels follow wapbl_flush and wapbl_write_commit: J1 the
 * transaction's blocks are written to the log, J2 the first cache
 * flush (wapbl_cache_sync "1"), after which the journal takes all
 * metadata written so far to be on the medium, J3 the commit header,
 * recording which transactions it gives up, J4 the second flush
 * ("2"), J5 the transaction's metadata written in place.  The disk:
 * E1 a reset, losing some of the cache, E2 it is back.  B1: one block
 * of the cache reaches the medium.
 *
 * HoldReplay.cfg is the design for the layer with the journal as it
 * is today (Hold = "shadow", Journal = "ignore": wapbl_write_commit
 * does not look at what wapbl_cache_sync returns).
 * HoldReplay_reapply.cfg is the other way.  Both hold.  Kept outside
 * the tree because they are to fail, and do: Hold = "inflight" with
 * any journal; Hold = "failflush" with the journal as it is; and
 * Hold = "failflush" with a journal that writes again only the step
 * it was at (Journal = "redo").
 *
 * Not modelled: a medium that comes back changed or is another one
 * (the identity check), more than one path, a flush that fails for a
 * reason other than a reset, blocks written more than once with
 * different contents, file data.
 *)
EXTENDS Naturals, FiniteSets, TLC

CONSTANTS N,            \* transactions
          MaxResets,    \* how often the disk resets
          Hold,         \* the layer: "inflight", "shadow", "failflush"
          Journal       \* a failed flush: "ignore", "redo", "reapply"

Txns == 1..N
Blk(kind, n) == <<kind, n>>     \* "J" log blocks, "C" commit, "M" metadata

(* --algorithm HoldReplay
variables
    cache = {},         \* acknowledged, in the disk's write cache
    stable = {},        \* on the medium
    shadow = {},        \* the layer's copies of what no flush has covered
    path = "up",
    lost = FALSE,       \* a reset since the last flush result given out
    resets = 0,
    ok = TRUE,          \* what the last flush returned
    mwritten = 0,       \* metadata of transactions <= this was written
    ckpt = 0,           \* the journal takes these to be on the medium
    ctail = [i \in 0..N |-> 0];  \* given up by commit header n

macro dwrite(b) begin
    await path = "up";
    cache := cache \cup {b};
    if Hold = "shadow" then
        shadow := shadow \cup {b};
    end if;
end macro;

macro dflush() begin
    await path = "up";
    if Hold = "failflush" /\ lost then
        lost := FALSE;
        ok := FALSE;
    else
        stable := stable \cup cache;
        cache := {};
        shadow := {};
        lost := FALSE;
        ok := TRUE;
    end if;
end macro;

process journal = "journal"
variables n = 1;
begin
J0: while n <= N do
J1:     dwrite(Blk("J", n));
J2:     dflush();
J2r:    if ~ok /\ Journal = "redo" then
            goto J1;
        elsif ~ok /\ Journal = "reapply" then
            await path = "up";
            cache := cache \cup {Blk("J", n)}
                \cup {Blk("M", k) : k \in (ckpt + 1)..mwritten};
            goto J2;
        else
            ckpt := mwritten;
        end if;
J3:     ctail[n] := ckpt;
        dwrite(Blk("C", n));
J4:     dflush();
J4r:    if ~ok /\ Journal \in {"redo", "reapply"} then
            await path = "up";
            cache := cache \cup {Blk("C", n)};
            goto J4;
        end if;
J5:     dwrite(Blk("M", n));
        mwritten := n;
        n := n + 1;
    end while;
end process;

process disk = "disk"
begin
E0: while resets < MaxResets do
E1:     await path = "up";
        path := "down";
        resets := resets + 1;
        lost := TRUE;
        with gone \in SUBSET cache do
            cache := cache \ gone;
        end with;
E2:     path := "up";
        if Hold = "shadow" then
            cache := cache \cup shadow;     \* written again, first
        end if;
    end while;
end process;

process writeback = "writeback"
begin
B0: while TRUE do
B1:     await path = "up" /\ cache # {};
        with b \in cache do
            stable := stable \cup {b};
            cache := cache \ {b};
        end with;
    end while;
end process;

end algorithm; *)
\* BEGIN TRANSLATION
VARIABLES cache, stable, shadow, path, lost, resets, ok, mwritten, ckpt, 
          ctail, pc, n

vars == << cache, stable, shadow, path, lost, resets, ok, mwritten, ckpt, 
           ctail, pc, n >>

ProcSet == {"journal"} \cup {"disk"} \cup {"writeback"}

Init == (* Global variables *)
        /\ cache = {}
        /\ stable = {}
        /\ shadow = {}
        /\ path = "up"
        /\ lost = FALSE
        /\ resets = 0
        /\ ok = TRUE
        /\ mwritten = 0
        /\ ckpt = 0
        /\ ctail = [i \in 0..N |-> 0]
        (* Process journal *)
        /\ n = 1
        /\ pc = [self \in ProcSet |-> CASE self = "journal" -> "J0"
                                        [] self = "disk" -> "E0"
                                        [] self = "writeback" -> "B0"]

J0 == /\ pc["journal"] = "J0"
      /\ IF n <= N
            THEN /\ pc' = [pc EXCEPT !["journal"] = "J1"]
            ELSE /\ pc' = [pc EXCEPT !["journal"] = "Done"]
      /\ UNCHANGED << cache, stable, shadow, path, lost, resets, ok, mwritten, 
                      ckpt, ctail, n >>

J1 == /\ pc["journal"] = "J1"
      /\ path = "up"
      /\ cache' = (cache \cup {(Blk("J", n))})
      /\ IF Hold = "shadow"
            THEN /\ shadow' = (shadow \cup {(Blk("J", n))})
            ELSE /\ TRUE
                 /\ UNCHANGED shadow
      /\ pc' = [pc EXCEPT !["journal"] = "J2"]
      /\ UNCHANGED << stable, path, lost, resets, ok, mwritten, ckpt, ctail, n >>

J2 == /\ pc["journal"] = "J2"
      /\ path = "up"
      /\ IF Hold = "failflush" /\ lost
            THEN /\ lost' = FALSE
                 /\ ok' = FALSE
                 /\ UNCHANGED << cache, stable, shadow >>
            ELSE /\ stable' = (stable \cup cache)
                 /\ cache' = {}
                 /\ shadow' = {}
                 /\ lost' = FALSE
                 /\ ok' = TRUE
      /\ pc' = [pc EXCEPT !["journal"] = "J2r"]
      /\ UNCHANGED << path, resets, mwritten, ckpt, ctail, n >>

J2r == /\ pc["journal"] = "J2r"
       /\ IF ~ok /\ Journal = "redo"
             THEN /\ pc' = [pc EXCEPT !["journal"] = "J1"]
                  /\ UNCHANGED << cache, ckpt >>
             ELSE /\ IF ~ok /\ Journal = "reapply"
                        THEN /\ path = "up"
                             /\ cache' = (     cache \cup {Blk("J", n)}
                                          \cup {Blk("M", k) : k \in (ckpt + 1)..mwritten})
                             /\ pc' = [pc EXCEPT !["journal"] = "J2"]
                             /\ ckpt' = ckpt
                        ELSE /\ ckpt' = mwritten
                             /\ pc' = [pc EXCEPT !["journal"] = "J3"]
                             /\ cache' = cache
       /\ UNCHANGED << stable, shadow, path, lost, resets, ok, mwritten, ctail, 
                       n >>

J3 == /\ pc["journal"] = "J3"
      /\ ctail' = [ctail EXCEPT ![n] = ckpt]
      /\ path = "up"
      /\ cache' = (cache \cup {(Blk("C", n))})
      /\ IF Hold = "shadow"
            THEN /\ shadow' = (shadow \cup {(Blk("C", n))})
            ELSE /\ TRUE
                 /\ UNCHANGED shadow
      /\ pc' = [pc EXCEPT !["journal"] = "J4"]
      /\ UNCHANGED << stable, path, lost, resets, ok, mwritten, ckpt, n >>

J4 == /\ pc["journal"] = "J4"
      /\ path = "up"
      /\ IF Hold = "failflush" /\ lost
            THEN /\ lost' = FALSE
                 /\ ok' = FALSE
                 /\ UNCHANGED << cache, stable, shadow >>
            ELSE /\ stable' = (stable \cup cache)
                 /\ cache' = {}
                 /\ shadow' = {}
                 /\ lost' = FALSE
                 /\ ok' = TRUE
      /\ pc' = [pc EXCEPT !["journal"] = "J4r"]
      /\ UNCHANGED << path, resets, mwritten, ckpt, ctail, n >>

J4r == /\ pc["journal"] = "J4r"
       /\ IF ~ok /\ Journal \in {"redo", "reapply"}
             THEN /\ path = "up"
                  /\ cache' = (cache \cup {Blk("C", n)})
                  /\ pc' = [pc EXCEPT !["journal"] = "J4"]
             ELSE /\ pc' = [pc EXCEPT !["journal"] = "J5"]
                  /\ cache' = cache
       /\ UNCHANGED << stable, shadow, path, lost, resets, ok, mwritten, ckpt, 
                       ctail, n >>

J5 == /\ pc["journal"] = "J5"
      /\ path = "up"
      /\ cache' = (cache \cup {(Blk("M", n))})
      /\ IF Hold = "shadow"
            THEN /\ shadow' = (shadow \cup {(Blk("M", n))})
            ELSE /\ TRUE
                 /\ UNCHANGED shadow
      /\ mwritten' = n
      /\ n' = n + 1
      /\ pc' = [pc EXCEPT !["journal"] = "J0"]
      /\ UNCHANGED << stable, path, lost, resets, ok, ckpt, ctail >>

journal == J0 \/ J1 \/ J2 \/ J2r \/ J3 \/ J4 \/ J4r \/ J5

E0 == /\ pc["disk"] = "E0"
      /\ IF resets < MaxResets
            THEN /\ pc' = [pc EXCEPT !["disk"] = "E1"]
            ELSE /\ pc' = [pc EXCEPT !["disk"] = "Done"]
      /\ UNCHANGED << cache, stable, shadow, path, lost, resets, ok, mwritten, 
                      ckpt, ctail, n >>

E1 == /\ pc["disk"] = "E1"
      /\ path = "up"
      /\ path' = "down"
      /\ resets' = resets + 1
      /\ lost' = TRUE
      /\ \E gone \in SUBSET cache:
           cache' = cache \ gone
      /\ pc' = [pc EXCEPT !["disk"] = "E2"]
      /\ UNCHANGED << stable, shadow, ok, mwritten, ckpt, ctail, n >>

E2 == /\ pc["disk"] = "E2"
      /\ path' = "up"
      /\ IF Hold = "shadow"
            THEN /\ cache' = (cache \cup shadow)
            ELSE /\ TRUE
                 /\ cache' = cache
      /\ pc' = [pc EXCEPT !["disk"] = "E0"]
      /\ UNCHANGED << stable, shadow, lost, resets, ok, mwritten, ckpt, ctail, 
                      n >>

disk == E0 \/ E1 \/ E2

B0 == /\ pc["writeback"] = "B0"
      /\ pc' = [pc EXCEPT !["writeback"] = "B1"]
      /\ UNCHANGED << cache, stable, shadow, path, lost, resets, ok, mwritten, 
                      ckpt, ctail, n >>

B1 == /\ pc["writeback"] = "B1"
      /\ path = "up" /\ cache # {}
      /\ \E b \in cache:
           /\ stable' = (stable \cup {b})
           /\ cache' = cache \ {b}
      /\ pc' = [pc EXCEPT !["writeback"] = "B0"]
      /\ UNCHANGED << shadow, path, lost, resets, ok, mwritten, ckpt, ctail, n >>

writeback == B0 \/ B1

Next == journal \/ disk \/ writeback

Spec == Init /\ [][Next]_vars

\* END TRANSLATION

Top == IF \E k \in Txns : Blk("C", k) \in stable
       THEN CHOOSE k \in Txns : /\ Blk("C", k) \in stable
                                /\ \A j \in Txns : Blk("C", j) \in stable
                                                    => j <= k
       ELSE 0

Consistent ==
    /\ \A k \in Txns : ctail[Top] < k /\ k <= Top => Blk("J", k) \in stable
    /\ \A k \in Txns : k <= ctail[Top] => Blk("M", k) \in stable
    /\ \A k \in Txns : k > Top => Blk("M", k) \notin stable

=============================================================================
